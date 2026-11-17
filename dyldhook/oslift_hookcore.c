// The two dyld patches and what they take: the symbols' offsets, read from the jailbreak's copy of
// dyld on disk; dyld's base in the suspended task; a hook page within branch range of it; and text
// writes into another task, which the jailbreak permits once the process is marked debugged.
#include "oslift_hookcore.h"

#include <fcntl.h>
#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

// The iOS SDK ships mach/vm_map.h but not mach/mach_vm.h; these live in libSystem.
extern kern_return_t mach_vm_allocate(vm_map_t, mach_vm_address_t *, mach_vm_size_t, int);
extern kern_return_t mach_vm_protect(vm_map_t, mach_vm_address_t, mach_vm_size_t, boolean_t,
                                     vm_prot_t);
extern kern_return_t mach_vm_write(vm_map_t, mach_vm_address_t, vm_offset_t,
                                   mach_msg_type_number_t);
extern kern_return_t mach_vm_read_overwrite(vm_map_t, mach_vm_address_t, mach_vm_size_t,
                                            mach_vm_address_t, mach_vm_size_t *);
extern kern_return_t mach_vm_region(vm_map_t, mach_vm_address_t *, mach_vm_size_t *,
                                    vm_region_flavor_t, vm_region_info_t,
                                    mach_msg_type_number_t *, mach_port_t *);

// Loader::resolveSymbol(Diagnostics&, RuntimeState&, int libOrdinal, const char *symbolName,
// bool weakImport, ...) takes libOrdinal in w3 and weakImport in w5.
//
// A two-level ordinal (>= 1) becomes -2, so the lookup searches every loaded image instead of
// only the library the import names. Ordinals below 1 are already special -- -3 weak-def,
// -2 flat, -1 main executable, 0 self -- and forcing those to flat would change coalescing
// semantics, so they pass through. weakImport is forced on because every not-found branch
// tests it and then binds the symbol absolute 0 rather than calling Diagnostics::error.
//
// oslift_hook.s is the authority for these encodings; assemble it rather than editing them.
static const uint32_t kHookTemplate[] = {
	0x7100007f,  // cmp  w3, #0
	0x5400004d,  // b.le Lskip (+0x8, the mov w5)
	0x12800023,  // mov  w3, #-2
	0x52800025,  // Lskip: mov w5, #1
	0xd503237f,  // placeholder, replaced with resolveSymbol's own first instruction
	0x58000050,  // ldr  x16, Llit (+0x8)
	0xd61f0200,  // br   x16
};
#define HOOK_STOLEN_INDEX 4
#define HOOK_WORDS (sizeof(kHookTemplate) / sizeof(kHookTemplate[0]))

uint64_t oslift_symbol_offset(const char *dyld_path, const char *symbol) {
	int fd = open(dyld_path, O_RDONLY);
	if (fd < 0) {
		return 0;
	}
	struct stat st;
	if (fstat(fd, &st) != 0 || (size_t)st.st_size < sizeof(struct mach_header_64)) {
		close(fd);
		return 0;
	}
	uint8_t *map = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
	close(fd);
	if (map == MAP_FAILED) {
		return 0;
	}

	uint64_t found = 0;
	const struct mach_header_64 *mh = (const struct mach_header_64 *)map;
	if (mh->magic == MH_MAGIC_64) {
		const uint8_t *cmd = map + sizeof(*mh);
		for (uint32_t i = 0; i < mh->ncmds && !found; i++) {
			const struct load_command *lc = (const struct load_command *)cmd;
			if (lc->cmdsize == 0 || (size_t)(cmd - map) + lc->cmdsize > (size_t)st.st_size) {
				break;
			}
			if (lc->cmd == LC_SYMTAB) {
				const struct symtab_command *sym = (const struct symtab_command *)lc;
				const struct nlist_64 *nl = (const struct nlist_64 *)(map + sym->symoff);
				const char *strs = (const char *)(map + sym->stroff);
				for (uint32_t s = 0; s < sym->nsyms; s++) {
					if (nl[s].n_un.n_strx == 0 || nl[s].n_un.n_strx >= sym->strsize) {
						continue;
					}
					if (strcmp(strs + nl[s].n_un.n_strx, symbol) == 0) {
						found = nl[s].n_value;
						break;
					}
				}
			}
			cmd += lc->cmdsize;
		}
	}
	munmap(map, (size_t)st.st_size);
	return found;
}

uint64_t oslift_find_dyld(task_t task) {
	mach_vm_address_t addr = 0;
	for (int i = 0; i < 4096; i++) {
		mach_vm_size_t size = 0;
		vm_region_basic_info_data_64_t info;
		mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
		mach_port_t object = MACH_PORT_NULL;
		if (mach_vm_region(task, &addr, &size, VM_REGION_BASIC_INFO_64, (vm_region_info_t)&info,
		                   &count, &object) != KERN_SUCCESS) {
			return 0;
		}
		if ((info.protection & VM_PROT_EXECUTE) != 0) {
			struct mach_header_64 header;
			mach_vm_size_t got = sizeof(header);
			if (mach_vm_read_overwrite(task, addr, sizeof(header), (mach_vm_address_t)&header,
			                           &got) == KERN_SUCCESS &&
			    got == sizeof(header) && header.magic == MH_MAGIC_64 &&
			    header.filetype == MH_DYLINKER) {
				return (uint64_t)addr;
			}
		}
		addr += size;
	}
	return 0;
}

// A branch reaches +-128 MB, so the hook page has to land near dyld.
static bool alloc_near(task_t task, uint64_t near, mach_vm_address_t *out) {
	for (uint64_t delta = 0x100000; delta < 0x4000000; delta += 0x100000) {
		mach_vm_address_t addr = (mach_vm_address_t)(near + delta);
		if (mach_vm_allocate(task, &addr, 0x4000, VM_FLAGS_FIXED) == KERN_SUCCESS) {
			*out = addr;
			return true;
		}
	}
	return false;
}

static bool write_text(task_t task, mach_vm_address_t addr, const void *data, size_t len) {
	if (mach_vm_protect(task, addr, len, false, VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY) !=
	    KERN_SUCCESS) {
		return false;
	}
	if (mach_vm_write(task, addr, (vm_offset_t)data, (mach_msg_type_number_t)len) !=
	    KERN_SUCCESS) {
		return false;
	}
	return mach_vm_protect(task, addr, len, false, VM_PROT_READ | VM_PROT_EXECUTE) ==
	       KERN_SUCCESS;
}

// An unconditional B: what oslift_install_hook leaves at resolveSymbol's entry. dyld's own first
// instruction there is pacibsp (17.0's), never a branch.
static bool is_branch(uint32_t insn) {
	return (insn & 0xFC000000u) == 0x14000000u;
}

static bool read_word(task_t task, mach_vm_address_t at, uint32_t *out) {
	mach_vm_size_t got = 0;
	return mach_vm_read_overwrite(task, at, sizeof(*out), (mach_vm_address_t)out, &got) ==
	           KERN_SUCCESS &&
	       got == sizeof(*out);
}

bool oslift_hook_installed(task_t task, uint64_t dyld_base, uint64_t resolve_offset) {
	uint32_t insn = 0;
	return read_word(task, (mach_vm_address_t)(dyld_base + resolve_offset), &insn) &&
	       is_branch(insn);
}

bool oslift_install_hook(task_t task, uint64_t dyld_base, uint64_t resolve_offset) {
	mach_vm_address_t target = (mach_vm_address_t)(dyld_base + resolve_offset);

	uint32_t stolen = 0;
	if (!read_word(task, target, &stolen)) {
		return false;
	}
	// Hooked already. Stealing this branch into a second hook page would move it, and a moved
	// PC-relative branch lands somewhere else entirely.
	if (is_branch(stolen)) {
		return true;
	}

	mach_vm_address_t page = 0;
	if (!alloc_near(task, dyld_base, &page)) {
		return false;
	}

	uint32_t hook[HOOK_WORDS + 2];
	memcpy(hook, kHookTemplate, sizeof(kHookTemplate));
	hook[HOOK_STOLEN_INDEX] = stolen;
	uint64_t ret = (uint64_t)target + 4;
	memcpy(&hook[HOOK_WORDS], &ret, sizeof(ret));
	if (!write_text(task, page, hook, sizeof(hook))) {
		return false;
	}

	int64_t disp = (int64_t)page - (int64_t)target;
	if (disp > 0x7FFFFFF || disp < -0x8000000) {
		return false;
	}
	uint32_t br = 0x14000000u | (uint32_t)((disp >> 2) & 0x3FFFFFF);
	return write_text(task, target, &br, sizeof(br));
}

// An app built against the iOS 18 SDK or later keeps __objc_protorefs and __objc_superrefs in
// __DATA_CONST, which carries SG_READ_ONLY, because that OS's libobjc no longer writes them.
// 17.0's libobjc still does, from _read_images, and faults. Returning before the function
// protects anything leaves every image's const segments writable for the life of the process.
// A plain ret is correct at the entry point -- nothing has signed LR yet.
bool oslift_keep_data_const_writable(task_t task, uint64_t dyld_base, uint64_t offset) {
	uint32_t ret_insn = 0xd65f03c0;  // ret
	return write_text(task, (mach_vm_address_t)(dyld_base + offset), &ret_insn,
	                  sizeof(ret_insn));
}

bool oslift_set_debugged(pid_t pid, char **envp) {
	char pidstr[16];
	snprintf(pidstr, sizeof(pidstr), "%d", pid);
	char *argv[] = {"/var/jb/basebin/jbctl", "proc_set_debugged", pidstr, NULL};
	pid_t helper = 0;
	if (posix_spawn(&helper, argv[0], NULL, NULL, argv, envp) != 0) {
		return false;
	}
	int status = 0;
	waitpid(helper, &status, 0);
	return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

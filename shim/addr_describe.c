// Says what an address is, so a register dump reads as meaning rather than as hex. What it can be,
// in the order worth trying:
//   an image          dladdr places it, which also covers the shared cache
//   a malloc block    malloc_size answers for the block's own start, so a short scan back finds it
//   Swift metadata    not in any image and not a malloc block, but its descriptor is in an image
//   a slot            whatever it is, what it points at is usually the point: a null there is the
//                     reason the caller branched to zero
//
// Every read goes through vm_read_overwrite: an address in a register at the moment of a crash is
// not known to be mapped, and a diagnostic that faults while describing a fault reports nothing.
#include <dlfcn.h>
#include <mach/mach.h>
#include <mach-o/loader.h>
#include <malloc/malloc.h>
#include <objc/runtime.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "oslift_shim.h"

// Class metadata keeps its nominal descriptor here; a descriptor inside an image is what makes a
// heap-allocated metadata recognisable as one.
#define META_DESCRIPTION_WORD 8

// And the first word has to agree with it: a struct's, an enum's, an Optional's or a foreign
// class's metadata holds its kind there, and a class's its isa, a pointer that can be read once
// its signature is masked off. Without this a heap block whose second word happened to lead into
// an image -- a mangled name built at run time, its descriptor in the slot after it -- was taken
// for metadata, and swift_getTypeName on it faulted in objc.
#define METADATA_KIND_STRUCT 0x200u
#define METADATA_KIND_ENUM 0x201u
#define METADATA_KIND_OPTIONAL 0x202u
#define METADATA_KIND_FOREIGN_CLASS 0x203u
#define METADATA_KIND_LAST_NON_CLASS 0x7FFu
#define ISA_ADDRESS_MASK 0x000000FFFFFFFFFFULL

// How far back a pointer can sit inside its block before the search for the start gives up.
#define MAX_BLOCK_SPAN 4096

// A struct's or enum's generic arguments follow its descriptor; two is enough for the pair of a
// ModifiedContent, which is what a composed view type is made of.
#define GENERIC_ARGS_OFFSET 0x10
#define GENERIC_ARGS_SHOWN 2

// The window of words around what a register points at. It starts before the address because a
// value read from the wrong offset is a common cause of a null field, and the well-formed value
// is then next to the one that was read.
#define WORDS_BEFORE 2
#define WORDS_SHOWN 8

// Whether an address really lies inside the image dladdr named, which dladdr does not say: it
// reports the nearest image below, so an address in an unrelated mapping comes back attributed to
// whatever was loaded before it. The image's segments are the authority.
static int in_image(const Dl_info *info, uint64_t addr) {
	const struct mach_header_64 *mh = (const struct mach_header_64 *)info->dli_fbase;
	if (!mh || mh->magic != MH_MAGIC_64) {
		return 0;
	}
	// The slide is only known once __TEXT is seen, and a segment before it in the list would be
	// tested against the wrong base, so the list is walked twice.
	uintptr_t slide = 0;
	int have_text = 0;
	const uint8_t *cmd = (const uint8_t *)mh + sizeof(*mh);
	for (uint32_t i = 0; i < mh->ncmds; i++) {
		const struct load_command *lc = (const struct load_command *)cmd;
		const struct segment_command_64 *sc = (const struct segment_command_64 *)lc;
		if (lc->cmd == LC_SEGMENT_64 && strcmp(sc->segname, "__TEXT") == 0) {
			slide = (uintptr_t)mh - (uintptr_t)sc->vmaddr;
			have_text = 1;
			break;
		}
		cmd += lc->cmdsize;
	}
	if (!have_text) {
		return 0;
	}

	cmd = (const uint8_t *)mh + sizeof(*mh);
	for (uint32_t i = 0; i < mh->ncmds; i++) {
		const struct load_command *lc = (const struct load_command *)cmd;
		const struct segment_command_64 *sc = (const struct segment_command_64 *)lc;
		if (lc->cmd == LC_SEGMENT_64 && sc->vmsize) {
			uintptr_t start = slide + sc->vmaddr;
			if (addr >= start && addr < start + sc->vmsize) {
				return 1;
			}
		}
		cmd += lc->cmdsize;
	}
	return 0;
}

// Whether an address is mapped, asked without touching it, which is what tells a signed return
// address apart from the address inside it.
int oslift_address_is_readable(uint64_t addr) {
	uint64_t word = 0;
	mach_vm_size_t got = 0;
	return addr && !(addr & 3) &&
	       vm_read_overwrite(mach_task_self(), (vm_address_t)addr, sizeof(word),
	                         (vm_address_t)&word, (vm_size_t *)&got) == KERN_SUCCESS &&
	       got == sizeof(word);
}

int oslift_read_word(uint64_t addr, uint64_t *out) {
	mach_vm_size_t got = 0;
	return vm_read_overwrite(mach_task_self(), (vm_address_t)addr, sizeof(*out),
	                         (vm_address_t)out, (vm_size_t *)&got) == KERN_SUCCESS &&
	       got == sizeof(*out);
}

// The shortest run of printable bytes worth calling a string rather than a coincidence.
#define MIN_STRING 4

// The printable, nul-terminated string at this address and its length, or -1. Read a byte at a
// time, because a string is not aligned and probe() requires that.
static long printable_at(uint64_t addr, char *out, size_t size) {
	if (!addr) {
		return -1;
	}
	for (size_t i = 0; i + 1 < size; i++) {
		char c;
		mach_vm_size_t got = 0;
		if (vm_read_overwrite(mach_task_self(), (vm_address_t)(addr + i), 1, (vm_address_t)&c,
		                      (vm_size_t *)&got) != KERN_SUCCESS ||
		    got != 1) {
			return -1;
		}
		if (!c) {
			out[i] = '\0';
			return (long)i;
		}
		if ((unsigned char)c < 0x20 || (unsigned char)c >= 0x7f) {
			return -1;
		}
		out[i] = c;
	}
	return -1;
}

// A short printable string at this address, which is what a selector is: objc_msgSend takes one in
// x1, and the name of the method says more than the name of the image the name sits in.
static int string_at(uint64_t addr, char *out, size_t size) {
	return printable_at(addr, out, size) >= MIN_STRING;
}

// The kinds a nominal type descriptor has, in the low bits of its flags: class, struct, enum.
#define DESCRIPTOR_KIND_MASK 0x1f
#define DESCRIPTOR_KIND_CLASS 16
#define DESCRIPTOR_KIND_STRUCT 17
#define DESCRIPTOR_KIND_ENUM 18

// The name a nominal type descriptor carries, read out of the descriptor: its flags, its parent,
// then a relative pointer to the name. Only reads, so unlike swift_getTypeName it is safe inside a
// fault -- and an app's own types are named by nothing else there, its binary being encrypted on
// disk.
static int descriptor_name(uint64_t descriptor, char *out, size_t size) {
	struct {
		uint32_t flags;
		int32_t parent, name;
	} d;
	mach_vm_size_t got = 0;
	if (!descriptor || (descriptor & 3) ||
	    vm_read_overwrite(mach_task_self(), (vm_address_t)descriptor, sizeof(d), (vm_address_t)&d,
	                      (vm_size_t *)&got) != KERN_SUCCESS ||
	    got != sizeof(d)) {
		return 0;
	}
	unsigned kind = d.flags & DESCRIPTOR_KIND_MASK;
	return kind >= DESCRIPTOR_KIND_CLASS && kind <= DESCRIPTOR_KIND_ENUM &&
	       printable_at(descriptor + 8 + (int64_t)d.name, out, size) > 0;
}

static int probe(uint64_t addr, void *into, size_t size) {
	if (!addr || (addr & 7)) {
		return 0;
	}
	mach_vm_size_t got = 0;
	return vm_read_overwrite(mach_task_self(), (vm_address_t)addr, size, (vm_address_t)into,
	                         (vm_size_t *)&got) == KERN_SUCCESS && got == size;
}

// The leaf name of the image holding an address, and the offset into it, or 0 if it is in none.
static int placed_in(uint64_t addr, char *out, size_t size) {
	Dl_info info;
	if (!addr || !dladdr((const void *)(uintptr_t)addr, &info) || !info.dli_fname ||
	    !in_image(&info, addr)) {
		return 0;
	}
	const char *slash = strrchr(info.dli_fname, '/');
	int n = snprintf(out, size, "%s+%#lx", slash ? slash + 1 : info.dli_fname,
	                 (unsigned long)(addr - (uintptr_t)info.dli_fbase));
	// The symbol, where the address is one: a zero record the layer answers a descriptor with
	// says nothing by its offset and everything by its name.
	if (info.dli_sname && (uintptr_t)info.dli_saddr == addr && n > 0 && (size_t)n < size) {
		snprintf(out + n, size - (size_t)n, " %s", info.dli_sname);
	}
	return 1;
}

// The image and offset of a descriptor, and the type's name when the descriptor gives one.
static int placed_descriptor(uint64_t descriptor, char *out, size_t size) {
	if (!placed_in(descriptor, out, size)) {
		return 0;
	}
	char name[96];
	size_t used = strlen(out);
	if (descriptor_name(descriptor, name, sizeof(name)) && used < size) {
		snprintf(out + used, size - used, " (%s)", name);
	}
	return 1;
}

// Whether the first word of what may be metadata agrees with the descriptor found in it.
static int kind_agrees(uint64_t first, uint64_t descriptor, int class_position) {
	uint32_t flags = 0;
	uint64_t isa = 0;
	mach_vm_size_t got = 0;
	if (!descriptor || (descriptor & 3) ||
	    vm_read_overwrite(mach_task_self(), (vm_address_t)descriptor, sizeof(flags),
	                      (vm_address_t)&flags, (vm_size_t *)&got) != KERN_SUCCESS ||
	    got != sizeof(flags)) {
		return 0;
	}
	uint32_t kind = flags & DESCRIPTOR_KIND_MASK;
	if (class_position) {
		return kind == DESCRIPTOR_KIND_CLASS && first > METADATA_KIND_LAST_NON_CLASS &&
		       probe(first & ISA_ADDRESS_MASK, &isa, sizeof(isa));
	}
	return (first == METADATA_KIND_STRUCT && kind == DESCRIPTOR_KIND_STRUCT) ||
	       ((first == METADATA_KIND_ENUM || first == METADATA_KIND_OPTIONAL) &&
	        kind == DESCRIPTOR_KIND_ENUM) ||
	       (first == METADATA_KIND_FOREIGN_CLASS && kind == DESCRIPTOR_KIND_CLASS);
}

// Metadata is recognised by its descriptor lying in an image. `name` gets the type's name, which
// only a caller that is not inside a fault can ask for; `where` gets the descriptor's address,
// which anything can. Both places a descriptor can be are checked: a struct or enum keeps it in
// the second word, a class much further in, and checking only the class position would describe a
// generic struct's metadata as the heap block it was allocated in.
static int metadata_at(uint64_t addr, int during_fault, const char **name, char *where,
                       size_t size) {
	static const int at[] = {1, META_DESCRIPTION_WORD};
	char found[192] = {0};
	uint64_t first = 0;
	if (!probe(addr, &first, sizeof(first))) {
		return 0;
	}
	for (size_t i = 0; i < sizeof(at) / sizeof(at[0]); i++) {
		uint64_t descriptor = 0;
		if (probe(addr + (uint64_t)at[i] * 8, &descriptor, sizeof(descriptor)) &&
		    kind_agrees(first, descriptor, at[i] == META_DESCRIPTION_WORD) &&
		    placed_descriptor(descriptor, found, sizeof(found))) {
			snprintf(where, size, "%s", found);
			break;
		}
	}
	if (!found[0]) {
		return 0;
	}
	// The generic arguments too: a composed view type is a tree of these, and the outermost
	// descriptor alone says only "ModifiedContent".
	size_t used = strlen(where);
	for (int i = 0; i < GENERIC_ARGS_SHOWN; i++) {
		uint64_t arg = 0, inner = 0;
		char arg_where[192] = {0};
		if (!probe(addr + GENERIC_ARGS_OFFSET + (uint64_t)i * 8, &arg, sizeof(arg)) || !arg) {
			break;
		}
		if (!probe(arg + 8, &inner, sizeof(inner)) ||
		    !placed_descriptor(inner, arg_where, sizeof(arg_where))) {
			break;
		}
		used += (size_t)snprintf(where + used, used < size ? size - used : 0, "%s%s",
		                         i ? ", " : " of ", arg_where);
	}
	*name = NULL;
	// The runtime's name for it takes the runtime's locks, which a fault inside the runtime may
	// hold, so a fault report names only the descriptors -- unless OSLIFT_FAULT_TYPENAMES=1 asks for
	// the whole name, for a fault where no runtime lock is held (a retain of a bad value, the app's
	// own code), at the risk of the report hanging instead.
	static int full_names = -1;
	if (full_names < 0) {
		const char *wanted = getenv("OSLIFT_FAULT_TYPENAMES");
		full_names = wanted && wanted[0] == '1';
	}
	if (during_fault && !full_names) {
		return 1;
	}
	*name = swift_getTypeName((const void *)(uintptr_t)addr, true).data;
	return 1;
}

static void describe(uint64_t addr, char *out, size_t size, int during_fault) {
	if (!size) {
		return;
	}
	out[0] = '\0';
	if (!addr) {
		snprintf(out, size, "null");
		return;
	}

	char text[80];
	if (string_at(addr, text, sizeof(text))) {
		snprintf(out, size, "the string \"%s\"", text);
		return;
	}

	if (placed_in(addr, out, size)) {
		return;
	}

	// Metadata before the heap: metadata the runtime instantiated is itself a heap block, so
	// asking malloc first always answers "a block", which is true and useless.
	const char *type = NULL;
	char descriptor_where[512] = {0};
	if (metadata_at(addr, during_fault, &type, descriptor_where, sizeof(descriptor_where))) {
		if (type) {
			snprintf(out, size, "runtime-allocated metadata for %s", type);
		} else {
			snprintf(out, size, "runtime-allocated metadata, descriptor %s", descriptor_where);
		}
		return;
	}

	// A malloc block, found by scanning back to the start that malloc_size will answer for.
	for (size_t back = 0; back <= MAX_BLOCK_SPAN; back += 16) {
		const void *candidate = (const void *)(uintptr_t)(addr - back);
		size_t block = malloc_size(candidate);
		if (!block || back >= block) {
			continue;
		}
		const char *name = NULL;
		char isa_where[160];
		isa_where[0] = '\0';
		uint64_t isa = 0;
		// A first word pointing into an image is what makes the block look like an object.
		if (probe((uint64_t)(uintptr_t)candidate, &isa, sizeof(isa)) &&
		    placed_in(isa, isa_where, sizeof(isa_where)) && !during_fault) {
			name = object_getClassName((id)candidate);
		}
		snprintf(out, size, "%s%s at +%#lx of a %zu-byte block at %p%s%s",
		         name ? "an instance of " : "a ", name ? name : "heap block",
		         (unsigned long)back, block, candidate,
		         (!name && isa_where[0]) ? ", first word " : "", (!name) ? isa_where : "");
		return;
	}

	// Not placeable, so what it points at is the useful part -- and a slot holding null is the
	// usual reason a caller ended up branching to zero. More than one word, because a struct
	// whose second word is null means something different depending on the rest of it.
	uint64_t pointee = 0;
	if (probe(addr, &pointee, sizeof(pointee))) {
		char words[256];
		size_t used = 0;
		words[0] = '\0';
		for (int w = -WORDS_BEFORE; w < WORDS_SHOWN - WORDS_BEFORE; w++) {
			uint64_t v = 0;
			if (!probe(addr + (uint64_t)(w * 8), &v, sizeof(v))) {
				continue;
			}
			used += (size_t)snprintf(words + used, sizeof(words) - used, "%s%+d:%#llx",
			                         used ? " " : "", w * 8, (unsigned long long)v);
		}
		if (!pointee) {
			snprintf(out, size, "a readable slot holding null, words: %s", words);
			return;
		}
		char inner[160];
		inner[0] = '\0';
		char at[160];
		if (placed_in(pointee, at, sizeof(at))) {
			snprintf(inner, sizeof(inner), " (%s)", at);
		}
		snprintf(out, size, "a slot holding %#llx%s, words: %s", (unsigned long long)pointee,
		         inner, words);
		return;
	}
	snprintf(out, size, "not readable");
}

void oslift_describe_address(uint64_t addr, char *out, size_t size) {
	describe(addr, out, size, 0);
}

// Answers with the address of a class or a descriptor where the other form answers with its name:
// asking the objc or Swift runtime for a name takes a lock the faulting thread may already hold,
// and the objc runtime traps outright on a word that only looked like a class pointer.
// tools/symbolicate.py turns the addresses into names afterwards.
void oslift_describe_address_in_fault(uint64_t addr, char *out, size_t size) {
	describe(addr, out, size, 1);
}

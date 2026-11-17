// Fills a generated layer's bind table. The layer is written on the phone with no linker, so it
// carries no chained fixups: every word that holds an address only load can know -- a stand-in's
// value witness table, which is in the OS, and its descriptor, an absolute address in the layer
// itself; a forwarder's target; a runtime entry point or a pack helper -- is left a zero word and
// described by an exported table instead.
//
// This is the shipped half of what shim/ondevice/trystandins.c does for the test harness. It knows
// nothing about any OS version or any app: the layer says which words to write and what to write
// into them, so this code is the same for every OS pair.
#include "layer_plan.h"

#include <dlfcn.h>
#include <mach/mach.h>
#include <mach-o/getsect.h>
#include <mach-o/loader.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define CLASS_CONSTRAINT_BIT 0x00010000u

// The table's head; the binds follow it (shim/layer_plan.h has their kinds).
struct bind_table { uint32_t count, strings_offset; };

// The head of a frozen field table, which says how many field offsets follow the metadata.
struct frozen_table_head { uint32_t version, fields; };

// A forwarder's unit, as shim/ondevice/mklayer_forward.c writes it (FWD_UNIT there): an async
// function pointer that starts out on the forwarder's abort stub, the forwarder's own offset from
// the record, and the slot the forwarder branches through.
struct fwd_unit {
	int32_t entry;
	uint32_t context_size;
	int32_t forwarder;
	uint32_t reserved;
	const void *target;
};

// How far past its slot a bind writes. A frozen layout writes the metadata's witness word and,
// past its kind and descriptor, a 32-bit offset per property.
static size_t bind_extent(const unsigned char *base, const struct bind *b) {
	if (b->kind == BIND_FROZEN_LAYOUT) {
		const struct frozen_table_head *t = (const void *)(base + b->arg);
		return 3 * sizeof(void *) + t->fields * sizeof(uint32_t);
	}
	return b->kind == BIND_TU_SIZE         ? sizeof(struct fwd_unit)
	       : b->kind == BIND_WITNESS_TABLE ? OSLIFT_WITNESS_TABLE_WORDS * sizeof(void *)
	                                       : sizeof(void *);
}

// Lays out a plain frozen stand-in. The code is shim/frozen_witnesses.c, found by name rather than
// called, because a test harness compiles this file in without it -- and then the stand-in keeps
// the empty tuple's witnesses, which is all a layer without this kind ever gave it.
static int lay_out_frozen(void **slot, const void *table) {
	typedef int (*layout_fn)(void *type, const void *table);
	static layout_fn layout;
	void *empty = dlsym(RTLD_DEFAULT, "$sytWV");
	if (!empty) {
		return 0;
	}
	*slot = empty;
	if (!layout) {
		layout = (layout_fn)dlsym(RTLD_DEFAULT, "oslift_frozen_layout");
	}
	return layout && layout(slot + 1, table);
}

// A stand-in's conformance borrows a neutral type's: the donor's witness table is copied in, its
// header word and as many requirements as the protocol has on this OS -- the protocol is named
// after the donor, and its descriptor's count is what says how long the table is. The bind after
// this one points the first word back at the stand-in's own record.
static int copy_witness_table(void **table, const char *donor) {
	const char *protocol = donor + strlen(donor) + 1;
	void *const *from = dlsym(RTLD_DEFAULT, donor);
	const uint32_t *descriptor = dlsym(RTLD_DEFAULT, protocol);
	if (!from || !descriptor) {
		fprintf(stderr, "[oslift] no %s on this OS for a stand-in's conformance\n",
		        from ? protocol : donor);
		return 0;
	}
	uint32_t words = 1 + descriptor[OSLIFT_PROTOCOL_NUM_REQUIREMENTS];
	if (words > OSLIFT_WITNESS_TABLE_WORDS) {
		fprintf(stderr, "[oslift] %s has %u requirements, more than a stand-in's table holds\n",
		        protocol, words - 1);
		return 0;
	}
	memcpy(table, from, words * sizeof *table);
	return 1;
}

static int region_protection(uintptr_t at, vm_prot_t *out) {
	vm_address_t addr = (vm_address_t)at;
	vm_size_t size = 0;
	vm_region_basic_info_data_64_t info;
	mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
	mach_port_t object = MACH_PORT_NULL;
	if (vm_region_64(mach_task_self(), &addr, &size, VM_REGION_BASIC_INFO_64,
	                 (vm_region_info_t)&info, &count, &object) != KERN_SUCCESS) {
		return 0;
	}
	*out = info.protection;
	return 1;
}

static int page_protect(uintptr_t at, size_t len, int prot) {
	long page = sysconf(_SC_PAGESIZE);
	uintptr_t start = at & ~(uintptr_t)(page - 1);
	return mprotect((void *)start, (at + len) - start, prot) == 0;
}

// Arms a forwarder, or leaves it on its abort stub. The target is named by its Tu record, which
// says both where its entry is and how large a frame it needs -- the caller allocates the frame
// from the forwarder's record before entering it, so the record has to say the target's size, and
// a record of size zero is no answer. The library is checked because the name alone does not say
// that what answers it is the code the layer was written against.
static int arm_forwarder(struct fwd_unit *unit, const char *name) {
	const char *library = name + strlen(name) + 1;
	const int32_t *record = dlsym(RTLD_DEFAULT, name);
	Dl_info where;
	if (!record || !dladdr(record, &where) || !where.dli_fname ||
	    strcmp(where.dli_fname, library) != 0) {
		fprintf(stderr, "[oslift] forwarder target %s is not in %s; left on its abort stub\n",
		        name, library);
		return 0;
	}
	if (record[1] == 0) {
		fprintf(stderr, "[oslift] forwarder target %s declares no context size; left on its "
		        "abort stub\n", name);
		return 0;
	}
	// The target first and the entry last, and each a plain overwrite, so a second filler -- a
	// probe that links this file beside a shim that does too -- writes the same values again.
	unit->target = (const char *)record + record[0];
	unit->context_size = (uint32_t)record[1];
	unit->entry = unit->forwarder;
	return 1;
}

// The layer's conformance records, handed to the runtime once the binds have filled in what they
// point through. The runtime does not read the layer's __swift5_proto by itself -- measured: the
// records were well formed and swift_conformsToProtocol answered null until they were registered
// -- so this is the only way they count. The registrar is libswiftCore's, looked up rather than
// linked because test harnesses that compile this file in have no Swift runtime.
static void register_conformances(const void *image) {
	typedef void (*register_fn)(const int32_t *begin, const int32_t *end);
	unsigned long size = 0;
	const int32_t *records = (const int32_t *)(const void *)getsectiondata(
	    (const struct mach_header_64 *)image, "__TEXT", "__swift5_proto", &size);
	register_fn add = (register_fn)dlsym(RTLD_DEFAULT, "swift_registerProtocolConformances");
	if (records && size >= sizeof *records && add) {
		add(records, records + size / sizeof *records);
	}
}

// One table: the layer's, or one a test harness opened itself. Hidden, so the shim exports nothing
// new; a harness compiles this file in to check the code that ships.
__attribute__((visibility("hidden"))) void oslift_fill_binds(const void *table) {
	const struct bind_table *tbl = table;
	if (!tbl || !tbl->count) {
		return;
	}
	Dl_info info;
	if (!dladdr(tbl, &info) || !info.dli_fbase) {
		fprintf(stderr, "[oslift] layer bind table at %p has no image\n", (const void *)tbl);
		return;
	}
	const unsigned char *base = info.dli_fbase;
	const struct bind *b = (const void *)((const unsigned char *)tbl + sizeof *tbl);
	const char *strs = (const char *)tbl + tbl->strings_offset;

	uintptr_t low = (uintptr_t)base + b[0].slot, high = low + bind_extent(base, &b[0]);
	for (uint32_t i = 1; i < tbl->count; i++) {
		uintptr_t at = (uintptr_t)base + b[i].slot;
		if (at < low) low = at;
		if (at + bind_extent(base, &b[i]) > high) high = at + bind_extent(base, &b[i]);
	}
	vm_prot_t was = VM_PROT_READ;
	int known = region_protection(low, &was);
	int opened = !known || !(was & VM_PROT_WRITE);
	if (opened && !page_protect(low, high - low, PROT_READ | PROT_WRITE)) {
		fprintf(stderr, "[oslift] layer bind slots cannot be made writable\n");
		return;
	}

	unsigned filled = 0, unresolved = 0;
	for (uint32_t i = 0; i < tbl->count; i++) {
		void **slot = (void **)(void *)(base + b[i].slot);
		if (b[i].kind == BIND_DLSYM || b[i].kind == BIND_CLASS_CONSTRAINT) {
			const char *name = strs + b[i].arg;
			void *p = dlsym(RTLD_DEFAULT, name);
			if (!p) {
				if (unresolved++ < 3) {
					fprintf(stderr, "[oslift] layer bind unresolved: %s\n", name);
				}
				continue;
			}
			if (b[i].kind == BIND_CLASS_CONSTRAINT) {
				// Whether `any P` is one word or five, copied off a real descriptor rather
				// than assumed. A uint32 field, not a pointer.
				uint32_t *flags = (uint32_t *)(void *)(base + b[i].slot);
				*flags = (*flags & ~CLASS_CONSTRAINT_BIT) | (*(uint32_t *)p & CLASS_CONSTRAINT_BIT);
			} else {
				*slot = p;
			}
		} else if (b[i].kind == BIND_IMAGE_RELATIVE) {
			*slot = (void *)(base + b[i].arg);
		} else if (b[i].kind == BIND_TU_SIZE) {
			if (!arm_forwarder((struct fwd_unit *)(void *)(base + b[i].slot), strs + b[i].arg)) {
				unresolved++;
				continue;
			}
		} else if (b[i].kind == BIND_WITNESS_TABLE) {
			if (!copy_witness_table(slot, strs + b[i].arg)) {
				unresolved++;
				continue;
			}
		} else if (b[i].kind == BIND_FROZEN_LAYOUT) {
			if (!lay_out_frozen(slot, base + b[i].arg)) {
				unresolved++;
				continue;
			}
		} else {
			fprintf(stderr, "[oslift] layer bind kind %u is not one this shim knows\n", b[i].kind);
			unresolved++;
			continue;
		}
		filled++;
	}
	if (opened) {
		page_protect(low, high - low, known ? (int)was : PROT_READ);
	}
	fprintf(stderr, "[oslift] layer binds: filled %u of %u (%u unresolved)\n",
	        filled, tbl->count, unresolved);
	register_conformances(info.dli_fbase);
}

// The layer's __DATA is written read-write, but a slot is only ever touched once and getting this
// wrong is a crash in the app rather than here, so the protection is checked rather than assumed.
__attribute__((constructor)) static void oslift_fill_layer_binds(void) {
	oslift_fill_binds(dlsym(RTLD_DEFAULT, "oslift_layer_binds"));
}

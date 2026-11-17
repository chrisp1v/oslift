// Points an app's reference to a witness table this OS has none of at the one the runtime builds
// from a stand-in's conformance.
//
// Every reference to one of these is a __got slot -- the app's fixups bind them all there -- so the
// substitution is a word written into that slot. The shim defines each missing name over a zero
// word for one reason: dyld then binds those slots to an address of ours, and a slot holding that
// anchor is exactly a reference to the table the app wanted. That is what makes them findable
// without parsing anyone's fixups.
//
// Only conformances: an opaque type descriptor the app lacks is the layer's, which re-exports the
// app's name to a donor of the same signature (shim/ondevice/mklayer_donor.c), so dyld binds the
// slot to it and there is nothing to rewrite. A witness table cannot be answered that way: there is
// no symbol to re-export to, the table existing only once the runtime has built it.
#include <dlfcn.h>
#include <mach/mach.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include "../oslift_shim.h"

// A witness table the app imports for a conformance this OS has none of. The stand-in type the
// shim compiled has the conformance for real, so the donor is not a symbol to look up but a table
// the runtime builds from it -- which is also why it is asked for by metadata and protocol rather
// than by the conformance's own name: that is the question swift_conformsToProtocol answers, and
// it puts the table together against this OS's protocol descriptor rather than the SDK's.
typedef struct {
	void *anchor;
	const char *name;
	const char *metadata;
	const char *protocol;
} OsliftConformance;

// One per conformance a generated table registers: four for the iPhoneOS27.0 SDK. The arrays are
// zero-filled BSS, so rows not used cost no memory.
#define MAX_ROWS 256

struct row {
	void *anchor;
	const char *name;
};

// Copied in rather than pointed at, because the generated tables are separate and each adds its
// own rows. Published by raising the count last, before the image callback can see them, and
// read-only afterwards. The counters are written from the callback without a lock: nothing reads
// them but the report, a lost increment undercounts a line of it, and the writes into the slots
// are the same word every time. A lock here would be the deadlock instead -- dyld calls the
// callback holding its own.
static struct row entries[MAX_ROWS];
static unsigned entry_count;
static const void *donor_of[MAX_ROWS];
static const char *donor_name[MAX_ROWS];
static unsigned slots_found[MAX_ROWS];

// The rows by anchor address, and the range every anchor lies in. Every word of every __got of
// every loaded image is asked whether it is an anchor, so the question is a range test and then a
// binary search rather than a comparison with each row.
static unsigned by_anchor[MAX_ROWS];
static uintptr_t anchor_low = UINTPTR_MAX, anchor_high;

static int anchor_order(const void *a, const void *b) {
	uintptr_t x = (uintptr_t)entries[*(const unsigned *)a].anchor;
	uintptr_t y = (uintptr_t)entries[*(const unsigned *)b].anchor;
	return x < y ? -1 : x > y;
}

// The row whose anchor `word` is, or -1. `count` is the published count the caller read once, so
// a table registered while a sweep is running is not half seen.
static int row_of(const void *word, unsigned count) {
	uintptr_t w = (uintptr_t)word;
	if (w < anchor_low || w > anchor_high) {
		return -1;
	}
	unsigned lo = 0, hi = count;
	while (lo < hi) {
		unsigned mid = lo + (hi - lo) / 2;
		uintptr_t a = (uintptr_t)entries[by_anchor[mid]].anchor;
		if (a == w) {
			return (int)by_anchor[mid];
		}
		if (a < w) {
			lo = mid + 1;
		} else {
			hi = mid;
		}
	}
	return -1;
}

// What a region is already allowed, so that what is restored is what was there. The launch hook
// leaves the app's __DATA_CONST writable on purpose, and putting it back to read-only because that
// is what the segment is normally would take away something another part of oslift relies on.
static int protection_of(uintptr_t at, vm_prot_t *out) {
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

static int page_protect(uintptr_t at, size_t len, vm_prot_t prot) {
	long page = sysconf(_SC_PAGESIZE);
	uintptr_t start = at & ~(uintptr_t)(page - 1);
	return mprotect((void *)start, (at + len) - start, prot) == 0;
}

// One __got section: the words holding an anchor become the table that anchor stands for. The
// section is made writable only once a hit is known, because __DATA_CONST is read-only after dyld
// has applied the fixups and most sections hold nothing of ours.
static void redirect_section(const char *image, uintptr_t at, size_t size) {
	const void **words = (const void **)at;
	size_t count = size / sizeof(*words);
	unsigned rows = __atomic_load_n(&entry_count, __ATOMIC_ACQUIRE);
	unsigned hits = 0;
	for (size_t w = 0; w < count; w++) {
		hits += row_of(words[w], rows) >= 0;
	}
	if (!hits) {
		return;
	}
	vm_prot_t was = VM_PROT_READ;
	int known = protection_of(at, &was);
	int opened = !known || !(was & VM_PROT_WRITE);
	if (opened && !page_protect(at, size, PROT_READ | PROT_WRITE)) {
		fprintf(stderr, "[oslift] %s holds %u witness table reference(s) in a __got that cannot "
		                "be made writable\n", image, hits);
		return;
	}
	for (size_t w = 0; w < count; w++) {
		int i = row_of(words[w], rows);
		if (i >= 0) {
			words[w] = donor_of[i];
			slots_found[i]++;
		}
	}
	// Only what this changed is changed back, and to what it found rather than to what the segment
	// would normally be.
	if (opened) {
		page_protect(at, size, known ? (int)was : PROT_READ);
	}
}

// A signed slot is left alone and reported. dyld signs a __got entry with a discriminator this
// cannot derive from the slot alone, so a word written here would fail authentication at its first
// use -- a worse answer than the null the app already has a branch for. An arm64 app has no signed
// __got and never reaches this; the report is here so an arm64e one would say so rather than crash
// somewhere unrelated.
static void report_signed(const char *image, uintptr_t at, size_t size) {
	const void **words = (const void **)at;
	unsigned rows = __atomic_load_n(&entry_count, __ATOMIC_ACQUIRE);
	for (size_t w = 0; w < size / sizeof(*words); w++) {
		const void *bare = (const void *)((uintptr_t)words[w] & 0x0000007fffffffffULL);
		int i = row_of(bare, rows);
		if (i >= 0) {
			fprintf(stderr, "[oslift] %s refers to %s through a signed __auth_got slot, which "
			                "this does not rewrite\n", image, entries[i].name);
		}
	}
}

// The image's own name, taken from its load commands rather than from dladdr: this runs inside
// dyld's image-added callback, and asking dyld a question from there re-enters it.
static const char *image_name(const struct mach_header_64 *mh) {
	if (mh->filetype == MH_EXECUTE) {
		return "the app";
	}
	const uint8_t *cmd = (const uint8_t *)mh + sizeof(*mh);
	for (uint32_t c = 0; c < mh->ncmds; c++) {
		const struct load_command *lc = (const struct load_command *)cmd;
		if (lc->cmd == LC_ID_DYLIB) {
			const struct dylib_command *dc = (const struct dylib_command *)lc;
			const char *name = (const char *)lc + dc->dylib.name.offset;
			const char *slash = strrchr(name, '/');
			return slash ? slash + 1 : name;
		}
		cmd += lc->cmdsize;
	}
	return "an image";
}

static void image_added(const struct mach_header *header, intptr_t slide) {
	const struct mach_header_64 *mh = (const struct mach_header_64 *)header;
	if (!entry_count || mh->magic != MH_MAGIC_64) {
		return;
	}
	const char *leaf = image_name(mh);
	const uint8_t *cmd = (const uint8_t *)mh + sizeof(*mh);
	for (uint32_t c = 0; c < mh->ncmds; c++) {
		const struct load_command *lc = (const struct load_command *)cmd;
		if (lc->cmd == LC_SEGMENT_64) {
			const struct segment_command_64 *sc = (const struct segment_command_64 *)lc;
			const struct section_64 *sect = (const struct section_64 *)(sc + 1);
			for (uint32_t s = 0; s < sc->nsects; s++) {
				uintptr_t at = (uintptr_t)sect[s].addr + (uintptr_t)slide;
				if (strncmp(sect[s].sectname, "__got", 16) == 0) {
					redirect_section(leaf, at, (size_t)sect[s].size);
				} else if (strncmp(sect[s].sectname, "__auth_got", 16) == 0) {
					report_signed(leaf, at, (size_t)sect[s].size);
				}
			}
		}
		cmd += lc->cmdsize;
	}
}

// How many rows can still be taken, and where they go. A generated table larger than what is left
// is cut rather than dropped: the rows that fit are still answered.
static unsigned room_for(unsigned count, const char *what) {
	if (entry_count + count <= MAX_ROWS) {
		return count;
	}
	unsigned fits = MAX_ROWS - entry_count;
	fprintf(stderr, "[oslift] %u %s is %u more than the %u rows this holds\n", count, what,
	        count - fits, MAX_ROWS);
	return fits;
}

// The first call registers the image callback, which dyld runs at once for every image already
// loaded and later for each one loaded after. dyld runs a callback for the images already there
// only when it is first registered -- registering it again sweeps nothing -- so a table added
// after the first sweeps them itself: every probe and app reported each later table's rows as
// referred to by no slot, and Swift.UInt128's Hashable table stayed the pack's zero word in the
// slot that named it (tools/retprobe, pack-table). A second pass finds nothing left to do for the
// rows the first already answered.
static void publish(unsigned added) {
	unsigned total = entry_count + added;
	for (unsigned i = entry_count; i < total; i++) {
		by_anchor[i] = i;
		uintptr_t a = (uintptr_t)entries[i].anchor;
		anchor_low = a < anchor_low ? a : anchor_low;
		anchor_high = a > anchor_high ? a : anchor_high;
	}
	qsort(by_anchor, total, sizeof *by_anchor, anchor_order);
	__atomic_store_n(&entry_count, total, __ATOMIC_RELEASE);
	// Registering runs the callback for every image already loaded, and again for each one loaded
	// later: a framework the app dlopens carries its own __got, bound while this was not looking.
	static int registered;
	if (!registered) {
		registered = 1;
		_dyld_register_func_for_add_image(image_added);
		return;
	}
	for (uint32_t i = 0, n = _dyld_image_count(); i < n; i++) {
		const struct mach_header *mh = _dyld_get_image_header(i);
		if (mh) image_added(mh, _dyld_get_image_vmaddr_slide(i));
	}
}

// One line per row that something refers to, and a count for the rest: most rows a pack planned
// from an SDK carries are ones no given app uses, and a line each says nothing about that app.
static void report(unsigned first, unsigned count, const char *missing) {
	unsigned idle = 0, idle_null = 0;
	for (unsigned i = first; i < first + count; i++) {
		if (!slots_found[i]) {
			idle++;
			idle_null += !donor_of[i];
		} else if (!donor_of[i]) {
			fprintf(stderr, "[oslift] %s stays null in %u slot(s): %s\n", entries[i].name,
			        slots_found[i], missing);
		} else {
			fprintf(stderr, "[oslift] %s -> %s in %u slot(s)\n", entries[i].name, donor_name[i],
			        slots_found[i]);
		}
	}
	if (idle) {
		fprintf(stderr, "[oslift] %u of %u row(s) not referred to through a __got slot of any "
		                "image loaded yet (%u of them with nothing to substitute: %s)\n",
		        idle, count, idle_null, missing);
	}
}

// Whether `p` is the anchor of a conformance this binds. mklayer asks on the phone: an anchor is a
// zero word in the pack's stub section, which it would otherwise take for a name the pack only
// stubs and answer itself -- and the layer's word, ahead of the pack's in dyld's search, would be
// the one the app's slot holds, which no anchor ever matches. Swift.UInt128's Hashable table was
// a null one in Goodnotes that way.
int oslift_conformance_anchor(const void *p) {
	for (unsigned i = 0; i < entry_count; i++)
		if (entries[i].anchor == p) return 1;
	return 0;
}

// Called by the table tools/typegen.py generates. Each donor is swift_conformsToProtocol's answer:
// not declared in any SDK header (oslift_shim.h declares it) and present on every OS oslift
// targets, it takes a type's metadata and a protocol descriptor and hands back the witness table
// for the conformance between them, building it from the conformance records of whatever is
// loaded. The stand-in's record is one of those, so this is how its table comes to exist at all --
// swiftc emits no static one for a conformance to a resilient protocol, only the witnesses and a
// descriptor naming them.
void oslift_bind_conformances(const OsliftConformance *table, unsigned count) {
	unsigned first = entry_count;
	count = room_for(count, "conformances");
	for (unsigned i = 0; i < count; i++) {
		entries[first + i].anchor = table[i].anchor;
		entries[first + i].name = table[i].name;
		// Asked here rather than from the image callback: dlsym and the runtime's conformance scan
		// walk the loaded images and take the same locks dyld holds while calling back.
		const void *const *metadata = dlsym(RTLD_DEFAULT, table[i].metadata);
		const void *const *protocol = dlsym(RTLD_DEFAULT, table[i].protocol);
		if (!metadata || !protocol) {
			fprintf(stderr, "[oslift] %s: no %s on this OS\n", table[i].name,
			        metadata ? table[i].protocol : table[i].metadata);
			continue;
		}
		donor_of[first + i] = swift_conformsToProtocol(metadata, protocol);
		donor_name[first + i] = "the table the runtime built from the stand-in's conformance";
	}
	publish(count);
	report(first, count, "the runtime built no witness table from the stand-in's conformance");
}

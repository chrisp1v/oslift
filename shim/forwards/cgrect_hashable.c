// Registers the conformance cgrect_hashable.swift built, as CGRect's.
//
// A protocol conformance descriptor says which protocol, which type, and how to witness it. Swift
// wrote one for OsliftCGRect; this copies it, points the type at CGRect's nominal type descriptor
// and hands the copy to the runtime. Everything else -- the resilient witness list that the
// runtime builds the table from -- is carried over untouched.
//
// The copy has to be rebased. Every pointer in a descriptor is a 32-bit offset from the field that
// holds it, so moving the descriptor changes all of them, and an indirectable one keeps its low
// bit, which says the offset leads to a pointer rather than to the thing itself.
//
// One of them is not rebased but replaced: the generic witness table's private data is the cache
// the runtime writes on the first lookup, so the copy gets a zeroed one of its own, as
// charts_conformances.c gives its descriptor. Copied as it was, that offset leads past the copy
// into another image's read-only pages, and the first CGRect: Hashable query -- opening any
// document -- takes a SIGBUS there.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ConformanceFlags. The type reference kind says how the type field reads; 1 is a pointer to the
// nominal type descriptor, which is what a cross-image reference has to be.
#define TYPE_KIND_SHIFT 3
#define TYPE_KIND_MASK (0x7u << TYPE_KIND_SHIFT)
#define TYPE_KIND_INDIRECT 1u
#define RETROACTIVE (1u << 6)
#define CONDITIONAL_COUNT_SHIFT 8
#define CONDITIONAL_COUNT_MASK (0xFFu << CONDITIONAL_COUNT_SHIFT)
#define HAS_RESILIENT_WITNESSES (1u << 16)
#define HAS_GENERIC_WITNESS_TABLE (1u << 17)
#define PACK_COUNT_SHIFT 24
#define PACK_COUNT_MASK (0xFFu << PACK_COUNT_SHIFT)

#define GENERIC_REQUIREMENT_SIZE 12
#define PACK_SHAPE_SIZE 8
// {uint16 size in words, uint16 private words and the requires-instantiation bit, int32
// instantiator, int32 private data}: the compiled descriptor is 0x40 bytes and its table starts at
// +0x34.
#define GENERIC_WITNESS_TABLE_SIZE 12
#define RESILIENT_WITNESS_SIZE 8
// What swiftc reserves for the cache beside a descriptor (the MK symbol, 0x80 bytes).
#define PRIVATE_WORDS 16

typedef struct {
	int32_t protocol;
	int32_t type_ref;
	int32_t witness_table;
	uint32_t flags;
} Conformance;

extern const Conformance oslift_rect_hashable __asm__(
    "_$s14osliftforwards12OsliftCGRectVSHAAMc");

// libswiftCore's, which the shim links; present on every OS oslift targets.
extern void swift_registerProtocolConformances(const int32_t *begin, const int32_t *end);

static size_t trailing_size(uint32_t flags, const uint8_t *after) {
	size_t n = 0;
	if (flags & RETROACTIVE) {
		n += sizeof(int32_t);
	}
	n += ((flags & CONDITIONAL_COUNT_MASK) >> CONDITIONAL_COUNT_SHIFT) * GENERIC_REQUIREMENT_SIZE;
	n += ((flags & PACK_COUNT_MASK) >> PACK_COUNT_SHIFT) * PACK_SHAPE_SIZE;
	if (flags & HAS_RESILIENT_WITNESSES) {
		uint32_t count;
		memcpy(&count, after + n, sizeof(count));
		n += sizeof(count) + (size_t)count * RESILIENT_WITNESS_SIZE;
	}
	if (flags & HAS_GENERIC_WITNESS_TABLE) {
		n += GENERIC_WITNESS_TABLE_SIZE;
	}
	return n;
}

// A relative offset reaches the same place from its new home. `indirectable` keeps the low bit,
// which is part of the meaning rather than of the offset.
static int rebase(int32_t *field, const int32_t *was, int indirectable) {
	if (!*field) {
		return 1;
	}
	int32_t bit = indirectable ? (*field & 1) : 0;
	intptr_t target = (intptr_t)was + (*field - bit);
	intptr_t delta = target - (intptr_t)field;
	if (delta < INT32_MIN + 8 || delta > INT32_MAX - 8) {
		return 0;
	}
	*field = (int32_t)delta | bit;
	return 1;
}

// Emitted into this image by the extension in cgrect_hashable.swift, because an imported C struct
// has no descriptor of its own to find anywhere else.
extern const char oslift_cgrect_descriptor[] __asm__("_$sSo6CGRectVMn");

__attribute__((constructor)) static void oslift_register_cgrect_hashable(void) {
	const void *nominal = oslift_cgrect_descriptor;

	const Conformance *from = &oslift_rect_hashable;
	size_t trailing = trailing_size(from->flags, (const uint8_t *)(from + 1));
	// The descriptor, then a slot for the type it names, the record that points at it, and the
	// cache its witness table is instantiated through. One block so every offset between them
	// stays within reach of a 32-bit field, and never freed: the runtime keeps referring to it.
	size_t size = sizeof(Conformance) + trailing;
	// In this image's own data rather than on the heap: every pointer in a descriptor is a 32-bit
	// offset, and the heap sits billions of bytes from the image whose witnesses and type
	// descriptor these offsets have to reach.
	static _Alignas(16) uint8_t block[512];
	size_t slot_at = (size + 7) & ~(size_t)7;
	size_t cache_at = (slot_at + sizeof(void *) + sizeof(int32_t) + 15) & ~(size_t)15;
	size_t end = cache_at;
	if (from->flags & HAS_GENERIC_WITNESS_TABLE) {
		end += PRIVATE_WORDS * sizeof(void *);
	}
	if (end > sizeof(block)) {
		fprintf(stderr, "[oslift] CGRect: Hashable not registered: the descriptor is %zu bytes\n",
		        size);
		fflush(stderr);
		return;
	}
	Conformance *copy = (Conformance *)block;
	memcpy(copy, from, size);

	const void **type_slot = (const void **)(block + slot_at);
	*type_slot = nominal;
	int32_t *record = (int32_t *)(type_slot + 1);

	int ok = rebase(&copy->protocol, &from->protocol, 1);
	ok = ok && rebase(&copy->witness_table, &from->witness_table, 0);
	size_t at = 0;
	if (from->flags & RETROACTIVE) {
		at += sizeof(int32_t);
	}
	at += ((from->flags & CONDITIONAL_COUNT_MASK) >> CONDITIONAL_COUNT_SHIFT) *
	      GENERIC_REQUIREMENT_SIZE;
	at += ((from->flags & PACK_COUNT_MASK) >> PACK_COUNT_SHIFT) * PACK_SHAPE_SIZE;
	if (from->flags & HAS_RESILIENT_WITNESSES) {
		uint32_t count;
		memcpy(&count, (const uint8_t *)(from + 1) + at, sizeof(count));
		int32_t *witness = (int32_t *)((uint8_t *)(copy + 1) + at + sizeof(count));
		const int32_t *origin = (const int32_t *)((const uint8_t *)(from + 1) + at +
		                                          sizeof(count));
		for (uint32_t i = 0; i < count && ok; i++) {
			ok = rebase(&witness[i * 2], &origin[i * 2], 1);
			ok = ok && rebase(&witness[i * 2 + 1], &origin[i * 2 + 1], 0);
		}
		at += sizeof(count) + (size_t)count * RESILIENT_WITNESS_SIZE;
	}
	if (from->flags & HAS_GENERIC_WITNESS_TABLE) {
		int32_t *table = (int32_t *)((uint8_t *)(copy + 1) + at + 4);
		const int32_t *was = (const int32_t *)((const uint8_t *)(from + 1) + at + 4);
		ok = ok && rebase(&table[0], &was[0], 0);
		table[1] = (int32_t)((intptr_t)(block + cache_at) - (intptr_t)&table[1]);
	}

	// The type is named rather than copied: the slot holds CGRect's descriptor and the kind says
	// the field leads to a pointer. Left not retroactive on purpose -- the bit brings a trailing
	// module reference with it, and the runtime answers a conformance query by type and protocol.
	intptr_t delta = (intptr_t)type_slot - (intptr_t)&copy->type_ref;
	if (!ok || delta < INT32_MIN || delta > INT32_MAX) {
		fprintf(stderr, "[oslift] CGRect: Hashable not registered: the copy landed out of reach\n");
		fflush(stderr);
		return;
	}
	copy->type_ref = (int32_t)delta;
	copy->flags = (from->flags & ~TYPE_KIND_MASK) | (TYPE_KIND_INDIRECT << TYPE_KIND_SHIFT);

	*record = (int32_t)((intptr_t)copy - (intptr_t)record);
	swift_registerProtocolConformances(record, record + 1);
	fprintf(stderr, "[oslift] registered CGRect: Hashable, which this OS does not have\n");
	fflush(stderr);
}

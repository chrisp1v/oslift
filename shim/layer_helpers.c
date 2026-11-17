// The pack's helpers for a generated layer: what a layer's code calls when an answer needs the
// runtime's metadata rather than a register shuffle. Each takes a plan mklayer wrote for one symbol
// (shim/layer_plan.h) and knows nothing of any type, app or OS version; the layer finds them by
// name through a bind slot, so a layer loaded without the pack falls back on its own stubs.
//
// The runtime entry points are libswiftCore's, linked: the pack is a Swift image, and a probe that
// compiles this file in is one too.
#include "layer_plan.h"

#include <os/log.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const void *metadata; uintptr_t state; } metadata_response;
typedef struct { const char *data; uintptr_t length; } type_name;

extern metadata_response swift_getGenericMetadata(uintptr_t request, const void *const *arguments,
                                                  const void *descriptor);
extern const void *swift_conformsToProtocol(const void *type, const void *protocol);
extern const void *swift_getTypeByMangledNameInContext(const char *name, size_t length,
                                                       const void *context,
                                                       const void *const *arguments);
extern type_name swift_getTypeName(const void *type, int qualified);
extern void *swift_allocObject(const void *type, size_t size, size_t align_mask);
extern void swift_release(void *object);

// A type's value witnesses are the word before its metadata; initializeWithCopy is the third and
// initializeWithTake the fifth, each (dest, src, type) -> dest, and destroy the second,
// (object, type).
typedef void *(*value_witness)(void *dest, void *src, const void *type);
typedef void (*destroy_witness)(void *object, const void *type);
#define VW_DESTROY              1
#define VW_INITIALIZE_WITH_COPY 2
#define VW_INITIALIZE_WITH_TAKE 4

static void *witness_word(const void *type, unsigned which) {
	void *const *table = ((void *const *const *)type)[-1];
	return table[which];
}

static value_witness witness_of(const void *type, unsigned which) {
	return (value_witness)witness_word(type, which);
}

// A struct descriptor's field offset vector offset, in words from the metadata's address point:
// flags, parent, name, access function, fields, field count, then this.
#define STRUCT_FIELD_OFFSET_VECTOR 6

// Calls a thick Swift closure `() -> T` so that it writes its result into `result`: the indirect
// result in x8, the context in x20 -- callee-saved under both conventions, so it is put back.
__attribute__((naked)) static void call_into(void *result, const void *function, void *context) {
	__asm__("stp x29, x30, [sp, #-32]!\n"
	        "mov x29, sp\n"
	        "stp x19, x20, [sp, #16]\n"
	        "mov x8, x0\n"
	        "mov x20, x2\n"
	        "blr x1\n"
	        "ldp x19, x20, [sp, #16]\n"
	        "ldp x29, x30, [sp], #32\n"
	        "ret\n");
}

static uint64_t word_of(const uint64_t *regs, const uint64_t *stack, unsigned word) {
	return word < OSLIFT_PLAN_STACK ? regs[word] : stack[word - OSLIFT_PLAN_STACK];
}

// Builds the value an initialiser would have, field by field, in `result`: the type's metadata
// from its descriptor and the arguments the plan names, each field's offset from that metadata,
// each field taken, copied or produced by its closure in place; then destroys the owned arguments
// no field took. A closure's context is not released: the writer cannot always tell an escaping
// one, which the call would own, from a non-escaping one, which it must not touch, so an escaping
// context leaks rather than risk a double release.
void oslift_construct(const struct oslift_construct_plan *plan, const uint64_t *regs,
                      const uint64_t *stack, void *result) {
	const void *args[OSLIFT_PLAN_SLOTS];
	for (unsigned i = 0; i < plan->nargs; i++)
		args[i] = (const void *)word_of(regs, stack, plan->args[i]);
	const void *type = swift_getGenericMetadata(0, args, plan->descriptor).metadata;
	const uint32_t *descriptor = plan->descriptor;
	const uint32_t *offsets = (const uint32_t *)((const void *const *)type +
	                                             descriptor[STRUCT_FIELD_OFFSET_VECTOR]);
	for (unsigned i = 0; i < plan->nfields; i++) {
		const struct oslift_construct_field *f = &plan->fields[i];
		char *dest = (char *)result + offsets[f->field];
		uint64_t w = word_of(regs, stack, f->word);
		if (f->how == OSLIFT_CONSTRUCT_CALL) {
			call_into(dest, (const void *)w, (void *)word_of(regs, stack, f->word + 1u));
		} else {
			const void *ftype = args[f->type];
			unsigned which = f->how == OSLIFT_CONSTRUCT_TAKE ? VW_INITIALIZE_WITH_TAKE
			                                                 : VW_INITIALIZE_WITH_COPY;
			witness_of(ftype, which)(dest, (void *)w, ftype);
		}
	}
	for (unsigned i = 0; i < plan->ndrops; i++) {
		const struct oslift_construct_drop *d = &plan->drops[i];
		if (d->nregs) {
			// Back into memory, a register a word: the writer only takes a type whose fields each
			// start a word and leave the rest of it padding.
			uint64_t value[2 * OSLIFT_DROP_LOADED_WORDS] = {0};
			for (unsigned k = 0; k < d->nregs; k++)
				value[d->offsets[k] / 8] = word_of(regs, stack, d->word + k);
			((destroy_witness)witness_word(d->metadata, VW_DESTROY))(value, d->metadata);
			continue;
		}
		const void *dtype = (const void *)word_of(regs, stack, d->type);
		((destroy_witness)witness_word(dtype, VW_DESTROY))((void *)word_of(regs, stack, d->word),
		                                                  dtype);
	}
}

// An opaque result type's conformance, when its underlying type is a concrete type of this OS: that
// type's metadata from the opaque type's arguments, and the runtime's witness table for it, which
// instantiates a conditional conformance as a direct lookup would.
const void *oslift_opaque_witness(const void *const *opaque_args,
                                  const struct oslift_witness_plan *plan) {
	const void *args[OSLIFT_PLAN_SLOTS];
	for (unsigned i = 0; i < plan->nargs; i++) args[i] = opaque_args[plan->args[i]];
	const void *type = swift_getGenericMetadata(0, args, plan->descriptor).metadata;
	return type ? swift_conformsToProtocol(type, plan->protocol) : NULL;
}

// ---- a conformance descriptor's trailing records, as the runtime lays them out ----
//
// After the four words of a ProtocolConformanceDescriptor: the retroactive context where the flags
// say so, each conditional requirement (three words), each conditional pack's shape (two), the
// resilient witnesses (a count, then two words each) and then the generic witness table, whose
// second half-word is the private size in words shifted left by one (swift/ABI/Metadata.h,
// MetadataValues.h).
#define CONFORMANCE_FLAGS          3
#define CF_RETROACTIVE             0x40u
#define CF_CONDITIONAL_SHIFT       8
#define CF_RESILIENT_WITNESSES     0x10000u
#define CF_GENERIC_WITNESS_TABLE   0x20000u
#define CF_PACK_SHIFT              24

// The words a conformance's instantiated tables keep before their address point.
static unsigned private_words(const uint32_t *conformance) {
	uint32_t flags = conformance[CONFORMANCE_FLAGS];
	if (!(flags & CF_GENERIC_WITNESS_TABLE)) return 0;
	const uint32_t *p = conformance + 4;
	if (flags & CF_RETROACTIVE) p += 1;
	p += 3 * ((flags >> CF_CONDITIONAL_SHIFT) & 0xff);
	p += 2 * ((flags >> CF_PACK_SHIFT) & 0xff);
	if (flags & CF_RESILIENT_WITNESSES) p += 1 + 2 * p[0];
	return ((const uint16_t *)p)[1] >> 1;
}

// A conformance of a type answered as another, from its witness table's instantiation function
// (shim/layer_plan.h): `table` is the one the runtime just made from the layer's empty pattern for
// `type`, which is already the other type's metadata, so the runtime's lookup of the protocol for
// it finds the other type's conformance and instantiates it, conditions and all. Its requirements
// and the private words before them -- where a conditional conformance keeps the tables its
// conditions were met with, which its witnesses read through the table they are handed -- are
// copied in, so every witness reads what it would in its own table. A lookup that fails leaves the
// table empty; the layer only writes such a conformance where this OS exports the other type's.
void oslift_equivalent_witness(void **table, const void *type, const void *const *arguments,
                               const struct oslift_conformance_plan *plan) {
	(void)arguments;
	void *const *other = (void *const *)swift_conformsToProtocol(type, plan->protocol);
	if (!other) return;
	unsigned requirements = ((const uint32_t *)plan->protocol)[OSLIFT_PROTOCOL_NUM_REQUIREMENTS];
	for (unsigned i = 1; i <= requirements; i++) table[i] = other[i];
	unsigned before = private_words((const uint32_t *)other[0]);
	if (before > plan->private_words) before = plan->private_words;
	for (unsigned i = 1; i <= before; i++) table[-(int)i] = other[-(int)i];
}

// A type answered as another: the other's metadata, resolved once by its mangled name and kept in
// the plan. Returned as a MetadataResponse, complete, as an access function returns it.
metadata_response oslift_equivalent_metadata(struct oslift_equivalent_plan *plan) {
	const void *md = __atomic_load_n(&plan->metadata, __ATOMIC_ACQUIRE);
	if (!md) {
		md = swift_getTypeByMangledNameInContext(plan->name, plan->length, NULL, NULL);
		__atomic_store_n(&plan->metadata, md, __ATOMIC_RELEASE);
	}
	return (metadata_response){ md, 0 };
}

// ---- a value built from a type's metadata ----
//
// What swiftc's own code does to make a value of a type it knows only through its metadata, done
// for a stub's result (shim/layer_plan.h): nil of an Optional through the payload's
// storeEnumTagSinglePayload, an enum's case through destructiveInjectEnumTag, a struct's fields at
// the offsets its metadata gives, each field's type resolved from the type's own field records.
// Nothing here knows a type but the standard library's String and its empty collections, whose
// values are the runtime's own.

// The reporter every stub names itself to (shim/runtime.c).
long oslift_missing(const char *sym);

// The value witness table and, where its flags say so, an enum's three more
// (swift/ABI/ValueWitness.def).
struct value_witnesses {
	void *(*initialize_buffer_with_copy)(void *dest, void *src, const void *type);
	void (*destroy)(void *object, const void *type);
	void *(*initialize_with_copy)(void *dest, void *src, const void *type);
	void *(*assign_with_copy)(void *dest, void *src, const void *type);
	void *(*initialize_with_take)(void *dest, void *src, const void *type);
	void *(*assign_with_take)(void *dest, void *src, const void *type);
	unsigned (*get_enum_tag_single_payload)(const void *value, unsigned empty_cases,
	                                        const void *type);
	void (*store_enum_tag_single_payload)(void *value, unsigned which, unsigned empty_cases,
	                                      const void *type);
	size_t size, stride;
	uint32_t flags, extra_inhabitants;
	unsigned (*get_enum_tag)(const void *value, const void *type);
	void (*destructive_project_enum_data)(void *value, const void *type);
	void (*destructive_inject_enum_tag)(void *value, unsigned tag, const void *type);
};
#define VWF_NON_POD            0x00010000u
#define VWF_HAS_ENUM_WITNESSES 0x00200000u

static const struct value_witnesses *witnesses(const void *type) {
	return ((const struct value_witnesses *const *)type)[-1];
}

// A metadata record's kind (swift/ABI/MetadataKind.def). A class's first word is its isa, which is
// above every kind.
#define MK_STRUCT          0x200u
#define MK_ENUM            0x201u
#define MK_OPTIONAL        0x202u
#define MK_FOREIGN_CLASS   0x203u
#define MK_OPAQUE          0x300u
#define MK_TUPLE           0x301u
#define MK_FUNCTION        0x302u
#define MK_EXISTENTIAL     0x303u
#define MK_METATYPE        0x304u
#define MK_OBJC_WRAPPER    0x305u
#define MK_LAST            0x7ffu

static uintptr_t metadata_kind(const void *type) {
	uintptr_t k = *(const uintptr_t *)type;
	return k > MK_LAST ? 0 : k;
}

// A nominal type descriptor's words: flags, parent, name, access function and field records; then
// a struct's field count and field offset vector offset, an enum's payload cases (in the low 24
// bits) and empty cases, and a class's field count at word 9.
#define TD_ACCESS        3
#define TD_FIELDS        4
#define TD_GENERIC       0x80u
#define TDK_CLASS        16u
#define TDK_STRUCT       17u
#define TDK_ENUM         18u
#define CLASS_NUM_FIELDS 9

// A field descriptor is the type's mangled name, its superclass's, a kind and a record size of 16
// bits each and the record count; then the records, each its flags, the field's mangled type and
// its name. An enum's payload cases come first, in tag order.
struct field_record { uint32_t flags; int32_t type, name; };
#define FIELD_INDIRECT_CASE 1u

// What the runtime answers for the standard library's own: String's metadata, the descriptors of
// the collections, and the empty singletons a typed stub hands back for them as well.
extern const char string_metadata[] __asm__("_$sSSN");
extern const char array_descriptor[] __asm__("_$sSaMn");
extern const char contiguous_array_descriptor[] __asm__("_$ss15ContiguousArrayVMn");
extern const char dictionary_descriptor[] __asm__("_$sSDMn");
extern const char set_descriptor[] __asm__("_$sShMn");
extern char empty_array[] __asm__("__swiftEmptyArrayStorage");
extern char empty_dictionary[] __asm__("__swiftEmptyDictionarySingleton");
extern char empty_set[] __asm__("__swiftEmptySetSingleton");
// Every Swift root class's superclass on an Objective-C platform.
extern char swift_object_class[] __asm__("_OBJC_CLASS_$__TtCs12_SwiftObject");

#define DEFAULT_DEPTH  12
#define DEFAULT_FIELDS 64

static const void *relative_to(const int32_t *field) {
	return *field ? (const char *)field + *field : NULL;
}

// A mangled name's length, its symbolic references -- a byte 1 to 0x17 and four bytes, 0x18 to
// 0x1f and eight -- read over rather than taken for its end; and whether its last two characters,
// outside any reference, are a reference ownership -- weak (Xw), unowned (Xo), unmanaged (Xu) --
// whose storage is not a value of the type the rest of the name resolves to.
static size_t mangled_length(const unsigned char *m, int *owned) {
	size_t n = 0;
	unsigned char last = 0, before = 0;
	while (m[n]) {
		if (m[n] <= 0x1f) {
			n += m[n] <= 0x17 ? 5 : 9;
			last = before = 0;
		} else {
			before = last;
			last = m[n++];
		}
	}
	*owned = before == 'X' && (last == 'w' || last == 'o' || last == 'u');
	return n;
}

// Why no value was built: the innermost reason, with the part it was in put in front at each
// level out.
struct why { char text[256]; };

static int refuse(struct why *w, const char *fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(w->text, sizeof w->text, fmt, ap);
	va_end(ap);
	return OSLIFT_DEFAULT_NONE;
}

static void within(struct why *w, const char *part) {
	char inner[sizeof w->text];
	memcpy(inner, w->text, sizeof inner);
	snprintf(w->text, sizeof w->text, "%s: %s", part ? part : "?", inner);
}

static void name_of(const void *type, char *out, size_t cap) {
	type_name n = swift_getTypeName(type, 1);
	snprintf(out, cap, "%.*s", n.data ? (int)n.length : 1, n.data ? n.data : "?");
}

static int build(char *dest, const void *type, unsigned depth, struct why *w);

// Plain data with nothing in it to build from: its zero bytes, unless zero is one of its extra
// inhabitants -- a pointer that cannot be null -- and so no value of it.
static int build_plain(char *dest, const void *type, struct why *w) {
	const struct value_witnesses *vw = witnesses(type);
	memset(dest, 0, vw->size);
	if (vw->extra_inhabitants &&
	    vw->get_enum_tag_single_payload(dest, vw->extra_inhabitants, type) != 0) {
		char t[160];
		name_of(type, t, sizeof t);
		return refuse(w, "%s: zero is one of its extra inhabitants, not a value", t);
	}
	return OSLIFT_DEFAULT_ZERO;
}

// One part of a struct or a tuple: its type, where it is, and its name for a refusal.
struct part { const void *type; size_t offset; const char *name; };

// Each part in turn; where one has no value, those built before it are destroyed again.
static int build_parts(char *dest, const struct part *parts, unsigned n, unsigned depth,
                       struct why *w) {
	for (unsigned i = 0; i < n; i++) {
		if (build(dest + parts[i].offset, parts[i].type, depth + 1, w)) continue;
		within(w, parts[i].name);
		while (i-- > 0) witnesses(parts[i].type)->destroy(dest + parts[i].offset, parts[i].type);
		return OSLIFT_DEFAULT_NONE;
	}
	return OSLIFT_DEFAULT_FIELDS;
}

// A field's type, from its record, in the context of the type it is a field of: a generic one's
// arguments follow the descriptor word in its metadata. NULL for a reference ownership, which
// *owned then says.
static const void *field_type(const struct field_record *r, const uint32_t *descriptor,
                              const void *type, int *owned) {
	const unsigned char *m = relative_to(&r->type);
	*owned = 0;
	if (!m) return NULL;
	size_t n = mangled_length(m, owned);
	if (*owned) return NULL;
	const void *const *args = descriptor[0] & TD_GENERIC ? (const void *const *)type + 2 : NULL;
	return swift_getTypeByMangledNameInContext((const char *)m, n, descriptor, args);
}

// The field records of a struct's or an enum's descriptor and how many; NULL where this OS carries
// none, or they are not the records this reads.
static const struct field_record *records_of(const uint32_t *descriptor, uint32_t *n) {
	const uint32_t *fd = relative_to((const int32_t *)descriptor + TD_FIELDS);
	if (!fd || (fd[2] >> 16) != sizeof(struct field_record)) return NULL;
	*n = fd[3];
	return (const struct field_record *)(fd + 4);
}

// A struct: String and the collections as the runtime's empty ones, anything else field by field.
static int build_struct(char *dest, const void *type, unsigned depth, struct why *w) {
	const uint32_t *td = ((const void *const *)type)[1];
	if (type == (const void *)string_metadata) {
		((uint64_t *)(void *)dest)[0] = 0;
		((uint64_t *)(void *)dest)[1] = 0xe000000000000000ull;      // empty, no count, no flags
		return OSLIFT_DEFAULT_FIELDS;
	}
	void *empty = td == (const void *)array_descriptor ? empty_array
	            : td == (const void *)contiguous_array_descriptor ? empty_array
	            : td == (const void *)dictionary_descriptor ? empty_dictionary
	            : td == (const void *)set_descriptor ? empty_set : NULL;
	if (empty) {
		*(void **)(void *)dest = empty;
		return OSLIFT_DEFAULT_FIELDS;
	}
	uint32_t n = 0;
	const struct field_record *r = records_of(td, &n);
	if (!r || n != td[5]) {
		if (!(witnesses(type)->flags & VWF_NON_POD)) return build_plain(dest, type, w);
		return refuse(w, "no field records on this OS to build it from");
	}
	if (n > DEFAULT_FIELDS) return refuse(w, "%u fields, more than %u", n, DEFAULT_FIELDS);
	const uint32_t *offsets = (const uint32_t *)((const void *const *)type + td[6]);
	struct part parts[DEFAULT_FIELDS];
	for (uint32_t k = 0; k < n; k++) {
		int owned;
		parts[k] = (struct part){ field_type(&r[k], td, type, &owned), offsets[k],
		                          relative_to(&r[k].name) };
		if (!parts[k].type)
			return refuse(w, "%s: %s", parts[k].name ? parts[k].name : "?",
			              owned ? "a weak, unowned or unmanaged reference"
			                    : "a type this OS's runtime cannot resolve");
	}
	return build_parts(dest, parts, n, depth, w);
}

// An enum: its first case without a payload -- the payload cases' tags come first -- or, every case
// carrying one, the first, its payload built where the case keeps it, at the start, before the tag
// is injected over it. Not its zero bytes, even of plain data: those are the first payload case
// with a payload of zeros, which need not be a value of the payload's type. An enum without cases,
// Never, has no value at all.
static int build_enum(char *dest, const void *type, unsigned depth, struct why *w) {
	const uint32_t *td = ((const void *const *)type)[1];
	const struct value_witnesses *vw = witnesses(type);
	unsigned payloads = td[5] & 0xffffffu, empty = td[6];
	if (!payloads && !empty) return refuse(w, "an enum without cases, of which no value exists");
	if (!(vw->flags & VWF_HAS_ENUM_WITNESSES)) return refuse(w, "an enum with no enum witnesses");
	if (empty) {
		vw->destructive_inject_enum_tag(dest, payloads, type);
		return vw->get_enum_tag(dest, type) == payloads
		       ? OSLIFT_DEFAULT_CASE
		       : refuse(w, "its first case without a payload reads back as another");
	}
	uint32_t n = 0;
	const struct field_record *r = records_of(td, &n);
	if (!payloads || !r || !n) return refuse(w, "no case on this OS to build it from");
	const char *name = relative_to(&r[0].name);
	if (r[0].flags & FIELD_INDIRECT_CASE)
		return refuse(w, "%s: an indirect case", name ? name : "its first case");
	int owned;
	const void *payload = field_type(&r[0], td, type, &owned);
	if (!payload)
		return refuse(w, "%s: a payload this OS's runtime cannot resolve", name ? name : "?");
	if (!build(dest, payload, depth + 1, w)) {
		within(w, name);
		return OSLIFT_DEFAULT_NONE;
	}
	vw->destructive_inject_enum_tag(dest, 0, type);
	return vw->get_enum_tag(dest, type) == 0
	       ? OSLIFT_DEFAULT_CASE : refuse(w, "its first case reads back as another");
}

// A tuple's metadata is its kind, its element count and labels, then each element's type and
// offset.
static int build_tuple(char *dest, const void *type, unsigned depth, struct why *w) {
	const uintptr_t *md = type;
	struct element { const void *type; uintptr_t offset; };
	const struct element *e = (const void *)(md + 3);
	if (md[1] > DEFAULT_FIELDS) return refuse(w, "a tuple of %lu", (unsigned long)md[1]);
	struct part parts[DEFAULT_FIELDS];
	for (uintptr_t k = 0; k < md[1]; k++)
		parts[k] = (struct part){ e[k].type, e[k].offset, "a tuple's element" };
	return build_parts(dest, parts, (unsigned)md[1], depth, w);
}

// A value of `type` in `dest`: nil of an Optional; a metatype's one instance; a struct, an enum or a
// tuple from its parts, down to the plain data with no parts, which is zero where zero is a value
// of it. A reference, a function and an existential have no value that is not some object's, and
// are refused.
static int build(char *dest, const void *type, unsigned depth, struct why *w) {
	if (depth > DEFAULT_DEPTH) return refuse(w, "nested more than %u deep", DEFAULT_DEPTH);
	const struct value_witnesses *vw = witnesses(type);
	uintptr_t kind = metadata_kind(type);
	switch (kind) {
	case MK_OPTIONAL: {
		const void *payload = ((const void *const *)type)[2];
		witnesses(payload)->store_enum_tag_single_payload(dest, 1, 1, payload);
		return OSLIFT_DEFAULT_NIL;
	}
	case MK_METATYPE:
		*(const void **)(void *)dest = ((const void *const *)type)[1];
		return OSLIFT_DEFAULT_FIELDS;
	case MK_STRUCT: return build_struct(dest, type, depth, w);
	case MK_ENUM: return build_enum(dest, type, depth, w);
	case MK_TUPLE: return build_tuple(dest, type, depth, w);
	default: break;
	}
	// The standard library's builtin integers and floats, and anything else of plain data with no
	// parts this can read.
	if (kind && kind != MK_OBJC_WRAPPER && kind != MK_FOREIGN_CLASS && !(vw->flags & VWF_NON_POD))
		return build_plain(dest, type, w);
	char t[160];
	name_of(type, t, sizeof t);
	const char *what = kind == 0 || kind == MK_OBJC_WRAPPER || kind == MK_FOREIGN_CLASS ||
	                   kind == MK_OPAQUE
	                   ? "a reference, which has no value but an object"
	                 : kind == MK_FUNCTION ? "a function"
	                 : kind == MK_EXISTENTIAL ? "an existential, which has no value of its own"
	                 : "a kind of type with no value to build";
	return refuse(w, "%s: %s", t, what);
}

// A class's instance where there is nothing to initialise: no stored properties in the class or
// above it, and Swift's own root class at the top, as a class stand-in is (mklayer_standin.c). It
// is returned owned, as an initialiser or a getter returns its result.
static int instance_of(const void *type, const uint32_t *descriptor, void **out, struct why *w) {
	const char *md = type;
	uint32_t size = *(const uint32_t *)(const void *)(md + 48);
	uint16_t align = *(const uint16_t *)(const void *)(md + 52);
	if (descriptor[CLASS_NUM_FIELDS] || size != 16)
		return refuse(w, "instances with stored properties, which only an initialiser can set");
	const void *const *cls = type;
	while (cls && cls[1] != (const void *)swift_object_class) cls = cls[1];
	if (!cls) return refuse(w, "a class whose root is not Swift's own");
	*out = swift_allocObject(type, size, align);
	return *out ? OSLIFT_DEFAULT_INSTANCE : refuse(w, "no instance was allocated");
}

// The type a plan's descriptor names, through its access function: a struct, an enum or a class
// that is not generic, since a plan holds no arguments.
static const void *plan_type(const uint32_t *descriptor, struct why *w) {
	if (!descriptor) {
		refuse(w, "no descriptor: its bind did not resolve");
		return NULL;
	}
	unsigned kind = descriptor[0] & 0x1fu;
	if (kind != TDK_STRUCT && kind != TDK_ENUM && kind != TDK_CLASS) {
		refuse(w, "not a struct, an enum or a class");
		return NULL;
	}
	if (descriptor[0] & TD_GENERIC) {
		refuse(w, "generic, and a plan holds no arguments");
		return NULL;
	}
	metadata_response (*access)(uintptr_t) =
	    (metadata_response (*)(uintptr_t))relative_to((const int32_t *)descriptor + TD_ACCESS);
	const void *type = access ? access(0).metadata : NULL;
	if (!type) refuse(w, "no metadata from its access function");
	return type;
}

// The value a plan gives in `result`, or for a class the instance in *instance.
static int build_default(const uint32_t *descriptor, uint32_t flags, void *result,
                         void **instance, struct why *w) {
	*instance = NULL;
	const void *type = plan_type(descriptor, w);
	if (!type) return OSLIFT_DEFAULT_NONE;
	unsigned kind = descriptor[0] & 0x1fu;
	if (flags & OSLIFT_DEFAULT_OPTIONAL) {
		if (kind == TDK_CLASS) return refuse(w, "an Optional of a class, one word, nil in x0");
		witnesses(type)->store_enum_tag_single_payload(result, 1, 1, type);
		return OSLIFT_DEFAULT_NIL;
	}
	if (kind == TDK_CLASS) return instance_of(type, descriptor, instance, w);
	// The padding between the parts as well, which nothing below writes: plain data that comes out
	// as zeros, part by part, is said to be that, and is all zeros whatever the buffer held.
	const struct value_witnesses *vw = witnesses(type);
	memset(result, 0, vw->size);
	int how = build(result, type, 0, w);
	size_t k = 0;
	while (how && !(vw->flags & VWF_NON_POD) && k < vw->size && !((char *)result)[k]) k++;
	return how && !(vw->flags & VWF_NON_POD) && k == vw->size ? OSLIFT_DEFAULT_ZERO : how;
}

// A stub's call (mklayer_stubs.c): the plan, the caller's result buffer -- x8, which a class's
// caller does not read, its instance coming back in x0 -- and the symbol's name, reported first and
// once, as every stub reports. Where the type gets no value, the buffer is left as a plain stub
// leaves it, and that is said once for the plan, with why.
void *oslift_default_value(struct oslift_default_plan *plan, void *result, const char *sym) {
	oslift_missing(sym);
	struct why w = { { 0 } };
	void *instance;
	if (build_default(plan->descriptor, plan->flags, result, &instance, &w)) return instance;
	if (!__atomic_exchange_n(&plan->refused, 1u, __ATOMIC_RELAXED)) {
		os_log_error(OS_LOG_DEFAULT, "[oslift] no value built for %{public}s: %{public}s", sym,
		             w.text);
		fprintf(stderr, "[oslift] no value built for %s: %s\n", sym, w.text);
	}
	return NULL;
}

// ---- the receiver as it is ----

// A method of a value type returning a value of its own type, which this OS lacks (mklayer's
// RET_RECEIVER): the receiver unchanged, copied into the caller's result buffer by the type's own
// witness. `type` is Self's metadata, as swiftc passed it or as the type's accessor gave it.
void *oslift_copy_self(void *result, const void *self, const void *type, const char *sym) {
	oslift_missing(sym);
	if (type) witnesses(type)->initialize_with_copy(result, (void *)self, type);
	return result;
}

// ---- a modify coroutine's value (layer_plan.h's OSLIFT_MODIFY_BUFFER) ----

// How many bytes the value a plan builds takes on this OS, an Optional's tag byte included where its
// payload has no spare bit pattern for nil.
static size_t built_size(const struct oslift_default_plan *plan, const void *type) {
	const struct value_witnesses *vw = witnesses(type);
	return vw->size + ((plan->flags & OSLIFT_DEFAULT_OPTIONAL) && !vw->extra_inhabitants);
}

// A modify stub's call: the value oslift_default_value would build, where the stub yields it -- the
// caller's buffer, or memory of its own past the buffer's size, its address in the buffer's first
// word. The value's bytes are zeroed first, so a type that gets no value here after all holds what
// a value of nil, zero or no references is made of, which the caller's assignment destroys.
void *oslift_default_modify(struct oslift_default_plan *plan, void *buffer, const char *sym) {
	oslift_missing(sym);
	memset(buffer, 0, OSLIFT_MODIFY_BUFFER);
	struct why w = { { 0 } };
	const void *type = plan_type(plan->descriptor, &w);
	void *value = buffer;
	if (type && built_size(plan, type) > OSLIFT_MODIFY_BUFFER) {
		value = calloc(1, built_size(plan, type) + 16);
		if (!value) abort();
		*(void **)buffer = value;
	}
	void *instance;
	if ((!type || !build_default(plan->descriptor, plan->flags, value, &instance, &w)) &&
	    !__atomic_exchange_n(&plan->refused, 1u, __ATOMIC_RELAXED)) {
		os_log_error(OS_LOG_DEFAULT, "[oslift] no value built for %{public}s: %{public}s", sym,
		             w.text);
		fprintf(stderr, "[oslift] no value built for %s: %s\n", sym, w.text);
	}
	return value;
}

// The continuation's: whatever value the caller left where the stub yielded it, destroyed -- nil
// of an Optional is nothing to destroy, which its tag says -- and memory of the stub's own freed.
void oslift_default_destroy(struct oslift_default_plan *plan, void *buffer) {
	struct why w = { { 0 } };
	const void *type = plan_type(plan->descriptor, &w);
	if (!type) return;
	const struct value_witnesses *vw = witnesses(type);
	int own = built_size(plan, type) > OSLIFT_MODIFY_BUFFER;
	void *value = own ? *(void **)buffer : buffer;
	if (!((plan->flags & OSLIFT_DEFAULT_OPTIONAL) && vw->get_enum_tag_single_payload(value, 1, type)))
		vw->destroy(value, type);
	if (own) free(value);
}

// mklayer's question on the phone, before it writes a stub of this kind (mklayer_stubs.c): what the
// stub's call builds for the type here -- built once into a scratch buffer and destroyed again, an
// instance released again -- or OSLIFT_DEFAULT_NONE, with why in `why`.
int oslift_default_check(const void *descriptor, uint32_t flags, char *why, size_t cap) {
	struct why w = { { 0 } };
	const void *type = plan_type(descriptor, &w);
	int how = OSLIFT_DEFAULT_NONE;
	if (type) {
		// An Optional's extra tag is at most four bytes past the payload.
		char *scratch = calloc(1, witnesses(type)->size + 16);
		void *instance = NULL;
		how = scratch ? build_default(descriptor, flags, scratch, &instance, &w)
		              : refuse(&w, "no memory");
		if (instance) swift_release(instance);
		else if (how && how != OSLIFT_DEFAULT_NIL) witnesses(type)->destroy(scratch, type);
		free(scratch);
	}
	snprintf(why, cap, "%s", how ? "" : w.text);
	return how;
}

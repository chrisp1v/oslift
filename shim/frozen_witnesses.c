// Value witnesses for a frozen stand-in: a struct whose stored properties a table describes
// (frozen_layout.h). A stand-in otherwise has the empty tuple's witnesses, size 0, which is right
// for a resilient type -- an app only handles one through its metadata -- and wrong for a frozen
// one, whose layout the app inlines. ChatGPT passes `_ContainerValueWritingModifier<Bool>?` as a
// key path and a Bool and tests nil as the key path being 0, while SwiftUI's generic code copies
// the same value through the stand-in's metadata: 0 bytes of it, nothing retained.
//
// The layout is the one swift_initStructMetadata computes, which is a tuple's: each property at
// the previous end rounded up to its own alignment, the struct as aligned as its most aligned
// property, plain data only if every property is, bitwise-takable likewise, inline in a value
// buffer if it is bitwise-takable and fits three words at word alignment, and stride the size
// rounded to the alignment, at least 1. Its extra inhabitants are those of the first property
// with the most of them -- the runtime keeps the first strictly greater count, and so does IRGen
// for a fixed struct, so an app's static `Optional<Frozen>` stores nil where these witnesses look
// for it. Every witness applies each property's own witnesses at its offset, and the extra
// inhabitant ones go through the runtime's own single-payload code with that property's witnesses
// as the callbacks, which is how IRGen's generic struct witnesses are written too.
//
// A generic stand-in's properties are its generic arguments and names looked up in its own
// context, so the layout is computed when the runtime completes an instantiation:
// oslift_frozen_complete is the pattern's completion function, reached through a trampoline in the
// layer that hands it the table in place of the pattern. A plain one's metadata is a static record
// the app may name directly ($s...VN, which swiftc uses for a frozen type rather than its
// accessor), so it is laid out when the layer's binds are filled, before the app runs:
// oslift_frozen_layout, through BIND_FROZEN_LAYOUT in layer_binds.c.
//
// Nothing here is per OS: only entry points every supported libswiftCore exports (15.0, 16.5 and
// 17.0 checked), none of 17's layout strings or swift_generic_* witnesses. arm64 only, as the pack
// is: in an arm64 process the shared cache's pointer authentication is off, so the runtime calls
// these through plain pointers.
#include "frozen_layout.h"
#include "oslift_shim.h"

#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ValueWitnessFlags.
#define VW_ALIGNMENT_MASK 0x000000ffu
#define VW_NON_POD 0x00010000u
#define VW_NON_INLINE 0x00020000u
#define VW_NON_BITWISE_TAKABLE 0x00100000u
#define VW_INCOMPLETE 0x00400000u
#define VALUE_BUFFER_WORDS 3
// sizeof(HeapObject): a box's value sits after it, rounded up to the value's alignment.
#define HEAP_OBJECT_SIZE 16
// MetadataState and MetadataRequest.
#define STATE_LAYOUT_COMPLETE 0x3f
#define REQUEST_NON_BLOCKING 0x100
// Struct metadata: the descriptor in word 1, the generic arguments from word 2. A struct
// descriptor's NumFields and FieldOffsetVectorOffset are its sixth and seventh words.
#define DESCRIPTOR_NUM_FIELDS 5
#define DESCRIPTOR_FIELD_OFFSET_VECTOR 6
#define MAX_NESTING 16

typedef struct value_witnesses {
	SWIFTCALL void *(*initializeBufferWithCopyOfBuffer)(void *dest, void *src, const void *self);
	SWIFTCALL void (*destroy)(void *object, const void *self);
	SWIFTCALL void *(*initializeWithCopy)(void *dest, void *src, const void *self);
	SWIFTCALL void *(*assignWithCopy)(void *dest, void *src, const void *self);
	SWIFTCALL void *(*initializeWithTake)(void *dest, void *src, const void *self);
	SWIFTCALL void *(*assignWithTake)(void *dest, void *src, const void *self);
	SWIFTCALL unsigned (*getEnumTagSinglePayload)(const void *value, unsigned empty_cases,
	                                              const void *self);
	SWIFTCALL void (*storeEnumTagSinglePayload)(void *value, unsigned which_case,
	                                            unsigned empty_cases, const void *self);
	size_t size;
	size_t stride;
	uint32_t flags;
	uint32_t extra_inhabitants;
} value_witnesses;

typedef SWIFTCALL unsigned (*get_tag_fn)(const void *value, unsigned extra_inhabitants,
                                         const void *payload);
typedef SWIFTCALL void (*store_tag_fn)(void *value, unsigned which_case,
                                       unsigned extra_inhabitants, const void *payload);
SWIFTCALL unsigned swift_getEnumTagSinglePayloadGeneric(const void *value, unsigned empty_cases,
                                                        const void *payload, get_tag_fn get_tag);
SWIFTCALL void swift_storeEnumTagSinglePayloadGeneric(void *value, unsigned which_case,
                                                      unsigned empty_cases, const void *payload,
                                                      store_tag_fn store_tag);
SWIFTCALL MetadataResponse swift_checkMetadataState(size_t request, const void *type);
void *swift_retain(void *object);

// What MetadataCompleter returns: nothing to wait for, or the metadata that has to reach a state
// first.
typedef struct {
	const void *value;
	size_t requirement;
} MetadataDependency;

// One property that is not a struct of its own: plain data copied as bytes, or a type whose
// witnesses do the work.
struct frozen_leaf {
	uint32_t offset;
	uint32_t size;          // plain data: how many bytes
	const void *type;       // NULL for plain data
};

// The metadata's witness pointer points at `vw`; the rest is what the witnesses read through it.
struct frozen_witnesses {
	value_witnesses vw;
	const void *xi_type;    // the property whose extra inhabitants are the struct's
	uint32_t xi_offset;
	uint32_t leaves;
	struct frozen_leaf leaf[];
};

static const value_witnesses *witnesses(const void *type) {
	return ((const value_witnesses *const *)type)[-1];
}

static const struct frozen_witnesses *frozen_of(const void *self) {
	return ((const struct frozen_witnesses *const *)self)[-1];
}

// ---- the witnesses ----

static SWIFTCALL void *frozen_init_copy(void *dest, void *src, const void *self) {
	const struct frozen_witnesses *w = frozen_of(self);
	if (!(w->vw.flags & VW_NON_POD)) return memcpy(dest, src, w->vw.size);
	for (uint32_t i = 0; i < w->leaves; i++) {
		const struct frozen_leaf *l = &w->leaf[i];
		char *d = (char *)dest + l->offset, *s = (char *)src + l->offset;
		if (l->type) witnesses(l->type)->initializeWithCopy(d, s, l->type);
		else memcpy(d, s, l->size);
	}
	return dest;
}

static SWIFTCALL void *frozen_copy_buffer(void *dest, void *src, const void *self) {
	const struct frozen_witnesses *w = frozen_of(self);
	if (!(w->vw.flags & VW_NON_INLINE)) return frozen_init_copy(dest, src, self);
	// Out of line, the buffer holds a box, which a copy shares: the runtime's own
	// initializeBufferWithCopyOfBuffer for such a type retains it and hands back the value after
	// the box's header.
	void *box = *(void **)src;
	swift_retain(box);
	*(void **)dest = box;
	size_t mask = w->vw.flags & VW_ALIGNMENT_MASK;
	return (char *)box + ((HEAP_OBJECT_SIZE + mask) & ~mask);
}

static SWIFTCALL void frozen_destroy(void *object, const void *self) {
	const struct frozen_witnesses *w = frozen_of(self);
	if (!(w->vw.flags & VW_NON_POD)) return;
	for (uint32_t i = 0; i < w->leaves; i++) {
		const struct frozen_leaf *l = &w->leaf[i];
		if (l->type) witnesses(l->type)->destroy((char *)object + l->offset, l->type);
	}
}

static SWIFTCALL void *frozen_assign_copy(void *dest, void *src, const void *self) {
	const struct frozen_witnesses *w = frozen_of(self);
	if (!(w->vw.flags & VW_NON_POD)) return memmove(dest, src, w->vw.size);
	for (uint32_t i = 0; i < w->leaves; i++) {
		const struct frozen_leaf *l = &w->leaf[i];
		char *d = (char *)dest + l->offset, *s = (char *)src + l->offset;
		if (l->type) witnesses(l->type)->assignWithCopy(d, s, l->type);
		else memmove(d, s, l->size);
	}
	return dest;
}

static SWIFTCALL void *frozen_init_take(void *dest, void *src, const void *self) {
	const struct frozen_witnesses *w = frozen_of(self);
	if (!(w->vw.flags & VW_NON_BITWISE_TAKABLE)) return memcpy(dest, src, w->vw.size);
	for (uint32_t i = 0; i < w->leaves; i++) {
		const struct frozen_leaf *l = &w->leaf[i];
		char *d = (char *)dest + l->offset, *s = (char *)src + l->offset;
		if (l->type) witnesses(l->type)->initializeWithTake(d, s, l->type);
		else memcpy(d, s, l->size);
	}
	return dest;
}

static SWIFTCALL void *frozen_assign_take(void *dest, void *src, const void *self) {
	const struct frozen_witnesses *w = frozen_of(self);
	if (!(w->vw.flags & VW_NON_POD)) return memcpy(dest, src, w->vw.size);
	for (uint32_t i = 0; i < w->leaves; i++) {
		const struct frozen_leaf *l = &w->leaf[i];
		char *d = (char *)dest + l->offset, *s = (char *)src + l->offset;
		if (l->type) witnesses(l->type)->assignWithTake(d, s, l->type);
		else memcpy(d, s, l->size);
	}
	return dest;
}

// The extra inhabitant callbacks: `payload` is the struct, and the tag lives in the property that
// provides its extra inhabitants, so that property's own single-payload witnesses read and write
// it, asked about exactly as many empty cases as it has inhabitants to spare.
static SWIFTCALL unsigned frozen_get_xi(const void *value, unsigned extra_inhabitants,
                                        const void *payload) {
	const struct frozen_witnesses *w = frozen_of(payload);
	return witnesses(w->xi_type)->getEnumTagSinglePayload((const char *)value + w->xi_offset,
	                                                      extra_inhabitants, w->xi_type);
}

static SWIFTCALL void frozen_store_xi(void *value, unsigned which_case, unsigned extra_inhabitants,
                                      const void *payload) {
	const struct frozen_witnesses *w = frozen_of(payload);
	witnesses(w->xi_type)->storeEnumTagSinglePayload((char *)value + w->xi_offset, which_case,
	                                                 extra_inhabitants, w->xi_type);
}

static SWIFTCALL unsigned frozen_get_tag(const void *value, unsigned empty_cases,
                                         const void *self) {
	return swift_getEnumTagSinglePayloadGeneric(value, empty_cases, self, frozen_get_xi);
}

static SWIFTCALL void frozen_store_tag(void *value, unsigned which_case, unsigned empty_cases,
                                       const void *self) {
	swift_storeEnumTagSinglePayloadGeneric(value, which_case, empty_cases, self, frozen_store_xi);
}

// ---- an enum without payloads ----
//
// Its value is its case's index in the smallest integer that holds them all, and the values past
// the last case are its extra inhabitants, the first of them first: IRGen's no-payload strategy
// subtracts the case count to read one and adds it to store one, and swiftc's code for
// `ScrollPhase?`, five cases, compares the byte with 5 for nil (and with 6 for the nil of
// `ScrollPhase??`). An enum's metadata needs the three enum witnesses as well, which the runtime
// calls on it -- getEnumTag to switch over one it only has the metadata of.

typedef struct {
	value_witnesses vw;
	SWIFTCALL unsigned (*getEnumTag)(const void *value, const void *self);
	SWIFTCALL void (*destructiveProjectEnumData)(void *value, const void *self);
	SWIFTCALL void (*destructiveInjectEnumTag)(void *value, unsigned tag, const void *self);
	uint32_t cases;
} frozen_enum_witnesses;

#define VW_HAS_ENUM_WITNESSES 0x00200000u

static const frozen_enum_witnesses *enum_of(const void *self) {
	return ((const frozen_enum_witnesses *const *)self)[-1];
}

static uint32_t load_tag(const void *value, size_t size) {
	const unsigned char *p = value;
	return size == 1 ? p[0] : size == 2 ? (uint32_t)(p[0] | p[1] << 8)
	                                    : (uint32_t)(p[0] | p[1] << 8 | p[2] << 16 |
	                                                 (uint32_t)p[3] << 24);
}

static void store_tag(void *value, size_t size, uint32_t tag) {
	unsigned char *p = value;
	for (size_t i = 0; i < size; i++) p[i] = (unsigned char)(tag >> (8 * i));
}

static SWIFTCALL void *enum_copy(void *dest, void *src, const void *self) {
	return memcpy(dest, src, enum_of(self)->vw.size);
}

static SWIFTCALL void enum_destroy(void *object, const void *self) {
	(void)object;
	(void)self;
}

static SWIFTCALL unsigned enum_get_xi(const void *value, unsigned extra_inhabitants,
                                      const void *payload) {
	const frozen_enum_witnesses *w = enum_of(payload);
	uint32_t v = load_tag(value, w->vw.size);
	(void)extra_inhabitants;
	return v >= w->cases ? v - w->cases + 1 : 0;
}

static SWIFTCALL void enum_store_xi(void *value, unsigned which_case, unsigned extra_inhabitants,
                                    const void *payload) {
	const frozen_enum_witnesses *w = enum_of(payload);
	(void)extra_inhabitants;
	store_tag(value, w->vw.size, w->cases + which_case - 1);
}

static SWIFTCALL unsigned enum_get_tag_single(const void *value, unsigned empty_cases,
                                              const void *self) {
	return swift_getEnumTagSinglePayloadGeneric(value, empty_cases, self, enum_get_xi);
}

static SWIFTCALL void enum_store_tag_single(void *value, unsigned which_case, unsigned empty_cases,
                                            const void *self) {
	swift_storeEnumTagSinglePayloadGeneric(value, which_case, empty_cases, self, enum_store_xi);
}

static SWIFTCALL unsigned enum_get_tag(const void *value, const void *self) {
	return load_tag(value, enum_of(self)->vw.size);
}

static SWIFTCALL void enum_project(void *value, const void *self) {
	(void)value;
	(void)self;
}

static SWIFTCALL void enum_inject(void *value, unsigned tag, const void *self) {
	store_tag(value, enum_of(self)->vw.size, tag);
}

static frozen_enum_witnesses *enum_witnesses(const struct frozen_table *t, char *why, size_t cap) {
	uint32_t cases = t->field[0].arg;
	size_t size = cases <= 0x100 ? 1 : cases <= 0x10000 ? 2 : 4;
	uint64_t xi = (1ull << (8 * size)) - cases;
	frozen_enum_witnesses *w = calloc(1, sizeof *w);
	if (!w) {
		snprintf(why, cap, "out of memory");
		return NULL;
	}
	w->vw.initializeBufferWithCopyOfBuffer = enum_copy;
	w->vw.destroy = enum_destroy;
	w->vw.initializeWithCopy = enum_copy;
	w->vw.assignWithCopy = enum_copy;
	w->vw.initializeWithTake = enum_copy;
	w->vw.assignWithTake = enum_copy;
	w->vw.getEnumTagSinglePayload = enum_get_tag_single;
	w->vw.storeEnumTagSinglePayload = enum_store_tag_single;
	w->vw.size = size;
	w->vw.stride = size;
	w->vw.flags = (uint32_t)(size - 1) | VW_HAS_ENUM_WITNESSES;
	w->vw.extra_inhabitants = xi > 0x7fffffff ? 0x7fffffff : (uint32_t)xi;
	w->getEnumTag = enum_get_tag;
	w->destructiveProjectEnumData = enum_project;
	w->destructiveInjectEnumTag = enum_inject;
	w->cases = cases;
	if (t->size != FROZEN_ANY &&
	    (t->size != w->vw.size || t->stride != w->vw.stride || t->align != size ||
	     t->xi != w->vw.extra_inhabitants)) {
		snprintf(why, cap, "%u cases come to %zu bytes with %u extra inhabitants here, %u with "
		         "%u in the SDK", cases, size, w->vw.extra_inhabitants, t->size, t->xi);
		free(w);
		return NULL;
	}
	return w;
}

static int is_enum_table(const struct frozen_table *t) {
	return t->version == FROZEN_TABLE_VERSION && t->records == 1 && t->fields == 1 &&
	       t->field[0].kind == FROZEN_ENUM;
}

// ---- the layout ----

struct frozen_eval {
	const struct frozen_table *table;
	const void *context;            // the stand-in's descriptor, for names with parameters in them
	const void *const *args;        // its generic arguments, or NULL
	uint32_t at;                    // the next record
	struct frozen_witnesses *out;   // NULL on the first pass, which only checks states
	char why[256];
	const void *wait_for;           // a generic argument whose layout is not done yet
};

// What one property, or a struct of them, comes to.
struct frozen_shape {
	size_t size, align_mask;
	int pod, bitwise_takable;
	uint32_t xi;
	int xi_leaf;                    // index into out->leaf, -1 for none
};

// Builtin.NativeObject's or Builtin.UnknownObject's metadata. The runtime defines $sBoN and $sBON
// as whole FullOpaqueMetadata records, witness table first, so unlike a type's N symbol in a
// compiled module they are a word before the metadata pointer: taken as it is, its witness
// pointer would be read from the word before the record.
static const void *builtin_type(int native) {
	static const void *types[2];
	if (!types[native]) {
		const void *const *full = dlsym(RTLD_DEFAULT, native ? "$sBoN" : "$sBON");
		const void *table = dlsym(RTLD_DEFAULT, native ? "$sBoWV" : "$sBOWV");
		if (full && table && full[0] == table) types[native] = full + 1;
	}
	return types[native];
}

static void add_leaf(struct frozen_eval *e, size_t size, const void *type, struct frozen_shape *s) {
	s->xi_leaf = -1;
	if (!e->out) return;
	struct frozen_leaf *l = &e->out->leaf[e->out->leaves];
	l->offset = 0;
	l->size = (uint32_t)size;
	l->type = type;
	if (s->xi) s->xi_leaf = (int)e->out->leaves;
	e->out->leaves++;
}

// A type the runtime cannot find by name -- one of a framework this OS does not have, such as iOS
// 17's Symbols -- by its metadata accessor, `$s<name>Ma`, which is what an app calls for it and
// the layer answers with a stand-in. Laying a property of it out by that stand-in agrees with the
// app, which places the properties after it by the same metadata: SwiftUI's
// _IndefiniteSymbolEffectModifier, left at size 0 for want of SymbolEffectConfiguration, was
// written a byte past its end by the Claude app (its isActive), into the next value. Only a plain
// nominal name -- no generic arguments, no substitutions -- has an accessor of that name taking
// just the request.
static const void *by_accessor(const char *name, size_t length) {
	if (length < 3 || length > 200 || name[0] < '1' || name[0] > '9') {
		return NULL;
	}
	char last = name[length - 1];
	if (last != 'V' && last != 'O' && last != 'C') {
		return NULL;
	}
	for (size_t i = 0; i < length; i++) {
		unsigned char c = (unsigned char)name[i];
		if (c < 0x20 || c == 'y' || c == 'G' || c == '_') {
			return NULL;
		}
	}
	char symbol[256];
	snprintf(symbol, sizeof symbol, "$s%.*sMa", (int)length, name);
	typedef struct { const void *metadata; size_t state; } response;
	typedef SWIFTCALL response (*accessor)(size_t request);
	accessor ma = (accessor)dlsym(RTLD_DEFAULT, symbol);
	if (!ma) {
		return NULL;
	}
	const void *type = ma(0).metadata;
	if (type) {
		fprintf(stderr, "[oslift] frozen: %.*s by its accessor, a stand-in of %zu bytes\n",
		        (int)length, name, ((const size_t *)(((const uintptr_t *)type)[-1] & 0x7FFFFFFFFFull))[8]);
	}
	return type;
}

static int shape_of_type(struct frozen_eval *e, const void *type, struct frozen_shape *s) {
	const value_witnesses *vw = witnesses(type);
	if (!vw || (vw->flags & VW_INCOMPLETE)) {
		snprintf(e->why, sizeof e->why, "a property's metadata at %p has no complete layout", type);
		return 0;
	}
	s->size = vw->size;
	s->align_mask = vw->flags & VW_ALIGNMENT_MASK;
	s->pod = !(vw->flags & VW_NON_POD);
	s->bitwise_takable = !(vw->flags & VW_NON_BITWISE_TAKABLE);
	s->xi = vw->extra_inhabitants;
	add_leaf(e, 0, type, s);
	return 1;
}

static int lay_out(struct frozen_eval *e, uint32_t fields, uint32_t alignment, int depth,
                   uint32_t *offsets, struct frozen_shape *out);

// One property: its shape, and its leaves appended at offset 0, to be moved where it lands.
static int lay_out_field(struct frozen_eval *e, int depth, struct frozen_shape *s) {
	const struct frozen_table *t = e->table;
	if (e->at >= t->records) {
		snprintf(e->why, sizeof e->why, "the table ends inside a property");
		return 0;
	}
	const struct frozen_field *f = &t->field[e->at++];
	switch (f->kind) {
	case FROZEN_PARAM: {
		if (!e->args) {
			snprintf(e->why, sizeof e->why, "a generic argument in a plain stand-in");
			return 0;
		}
		const void *arg = e->args[f->arg];
		// What the compiler's own completion functions ask before laying a field out: an
		// argument still being built is a dependency to hand back, and the runtime calls again.
		MetadataResponse r = swift_checkMetadataState(STATE_LAYOUT_COMPLETE | REQUEST_NON_BLOCKING,
		                                              arg);
		if (r.state > STATE_LAYOUT_COMPLETE) {
			e->wait_for = arg;
			return 0;
		}
		return shape_of_type(e, arg, s);
	}
	case FROZEN_POD:
		if (!f->align || (f->align & (f->align - 1)) || f->align > 256) {
			snprintf(e->why, sizeof e->why, "plain data aligned to %u", f->align);
			return 0;
		}
		s->size = f->size;
		s->align_mask = f->align - 1;
		s->pod = s->bitwise_takable = 1;
		s->xi = 0;
		add_leaf(e, f->size, NULL, s);
		return 1;
	case FROZEN_NATIVE:
	case FROZEN_UNKNOWN: {
		const void *type = builtin_type(f->kind == FROZEN_NATIVE);
		if (!type) {
			snprintf(e->why, sizeof e->why, "this OS has no Builtin reference metadata");
			return 0;
		}
		return shape_of_type(e, type, s);
	}
	case FROZEN_TYPE: {
		const char *name = (const char *)&f->name + f->name;
		const void *type = swift_getTypeByMangledNameInContext(name, f->arg, e->context, e->args);
		if (!type) {
			type = by_accessor(name, f->arg);
		}
		if (!type) {
			// A type of a framework this OS does not have, with no stand-in either: nothing here
			// can make or read its bytes -- a stub that returns one writes none -- and the app
			// places what follows it by the enclosing type's field offsets, which are these. So it
			// is laid out as what it is to this OS: empty, or, where the SDK fixes its layout and
			// the app inlines it at that size, plain data of that size.
			if (f->size != FROZEN_ANY && f->align != FROZEN_ANY && f->align &&
			    !(f->align & (f->align - 1)) && f->align <= 256) {
				s->size = f->size;
				s->align_mask = f->align - 1;
			} else {
				s->size = 0;
				s->align_mask = 0;
			}
			s->pod = s->bitwise_takable = 1;
			s->xi = 0;
			s->xi_leaf = -1;
			if (s->size) add_leaf(e, s->size, NULL, s);
			fprintf(stderr, "[oslift] frozen: this OS has no %.*s; laid out as %zu bytes of nothing\n",
			        (int)f->arg, name, s->size);
			return 1;
		}
		if (!shape_of_type(e, type, s)) return 0;
		// The SDK's fixed layout for it, where it has one: a type this OS has with another layout
		// would be laid out here by this OS's measure and inlined by the app by the SDK's.
		if ((f->size != FROZEN_ANY && f->size != s->size) ||
		    (f->align != FROZEN_ANY && f->align != s->align_mask + 1) ||
		    (f->xi != FROZEN_ANY && f->xi != s->xi)) {
			snprintf(e->why, sizeof e->why, "%.*s is %zu bytes at %zu with %u extra inhabitants "
			         "here and %u at %u with %u in the SDK", (int)f->arg, name, s->size,
			         s->align_mask + 1, s->xi, f->size, f->align, f->xi);
			return 0;
		}
		return 1;
	}
	case FROZEN_STRUCT:
		if (depth >= MAX_NESTING) {
			snprintf(e->why, sizeof e->why, "properties nested past %d levels", MAX_NESTING);
			return 0;
		}
		return lay_out(e, f->arg, f->align, depth + 1, NULL, s);
	default:
		snprintf(e->why, sizeof e->why, "a property of kind %u", f->kind);
		return 0;
	}
}

// `fields` properties from the next record on, laid out as swift_initStructMetadata does, their
// leaves at offsets from the struct's start.
static int lay_out(struct frozen_eval *e, uint32_t fields, uint32_t alignment, int depth,
                   uint32_t *offsets, struct frozen_shape *out) {
	// An empty struct starts as the runtime's getInitialLayoutForValueType: size 0, aligned to 1,
	// plain data, bitwise-takable.
	*out = (struct frozen_shape){ 0, 0, 1, 1, 0, -1 };
	for (uint32_t i = 0; i < fields; i++) {
		uint32_t first = e->out ? e->out->leaves : 0;
		struct frozen_shape s;
		if (!lay_out_field(e, depth, &s)) return 0;
		size_t offset = (out->size + s.align_mask) & ~s.align_mask;
		if (offsets) offsets[i] = (uint32_t)offset;
		if (e->out)
			for (uint32_t k = first; k < e->out->leaves; k++)
				e->out->leaf[k].offset += (uint32_t)offset;
		out->size = offset + s.size;
		if (s.align_mask > out->align_mask) out->align_mask = s.align_mask;
		out->pod &= s.pod;
		out->bitwise_takable &= s.bitwise_takable;
		if (s.xi > out->xi) {
			out->xi = s.xi;
			out->xi_leaf = s.xi_leaf;
		}
	}
	if (alignment > 1 && alignment - 1 > out->align_mask) out->align_mask = alignment - 1;
	return 1;
}

// Lays a table out against one instantiation: a finished witness table, or NULL with the reason
// in e->why or, where an argument is not laid out yet, that argument in e->wait_for.
static struct frozen_witnesses *frozen_compute(struct frozen_eval *e, uint32_t *offsets) {
	const struct frozen_table *t = e->table;
	if (t->version != FROZEN_TABLE_VERSION) {
		snprintf(e->why, sizeof e->why, "a table of version %u, where this reads %u",
		         t->version, FROZEN_TABLE_VERSION);
		return NULL;
	}
	// First without writing anything: an argument that is not laid out yet is found before the
	// table is allocated, so a completion the runtime retries leaks nothing.
	struct frozen_shape s;
	e->at = 0;
	e->out = NULL;
	if (!lay_out(e, t->fields, t->alignment, 0, NULL, &s)) return NULL;
	struct frozen_witnesses *w = calloc(1, sizeof *w + t->records * sizeof w->leaf[0]);
	if (!w) {
		snprintf(e->why, sizeof e->why, "out of memory");
		return NULL;
	}
	e->at = 0;
	e->out = w;
	if (!lay_out(e, t->fields, t->alignment, 0, offsets, &s)) {
		free(w);
		return NULL;
	}
	size_t stride = (s.size + s.align_mask) & ~s.align_mask;
	int inline_ = s.bitwise_takable && s.size <= VALUE_BUFFER_WORDS * sizeof(void *) &&
	              s.align_mask < sizeof(void *);
	w->vw.size = s.size;
	w->vw.stride = stride ? stride : 1;
	w->vw.flags = (uint32_t)s.align_mask | (s.pod ? 0 : VW_NON_POD) |
	              (inline_ ? 0 : VW_NON_INLINE) | (s.bitwise_takable ? 0 : VW_NON_BITWISE_TAKABLE);
	w->vw.extra_inhabitants = s.xi;
	if (s.xi) {
		w->xi_type = w->leaf[s.xi_leaf].type;
		w->xi_offset = w->leaf[s.xi_leaf].offset;
	}
	w->vw.initializeBufferWithCopyOfBuffer = frozen_copy_buffer;
	w->vw.destroy = frozen_destroy;
	w->vw.initializeWithCopy = frozen_init_copy;
	w->vw.assignWithCopy = frozen_assign_copy;
	w->vw.initializeWithTake = frozen_init_take;
	w->vw.assignWithTake = frozen_assign_take;
	w->vw.getEnumTagSinglePayload = frozen_get_tag;
	w->vw.storeEnumTagSinglePayload = frozen_store_tag;
	if (t->size != FROZEN_ANY &&
	    (t->size != w->vw.size || t->stride != w->vw.stride || t->align != s.align_mask + 1 ||
	     t->xi != s.xi)) {
		snprintf(e->why, sizeof e->why, "it comes to %zu/%zu bytes at %zu with %u extra "
		         "inhabitants here, %u/%u at %u with %u in the SDK", w->vw.size, w->vw.stride,
		         s.align_mask + 1, s.xi, t->size, t->stride, t->align, t->xi);
		free(w);
		return NULL;
	}
	return w;
}

// OSLIFT_TRACE_FROZEN=1: each laid-out instantiation's size, inline-ness and leaves, for telling
// which frozen value a fault in these witnesses was copying.
static void trace_layout(void **md, const struct frozen_witnesses *w) {
	static int on = -1;
	if (on < 0) {
		const char *v = getenv("OSLIFT_TRACE_FROZEN");
		on = v && v[0] == '1';
	}
	if (!on) return;
	const int32_t *d = md[1];
	const char *name = d ? (const char *)&d[2] + d[2] : "?";
	fprintf(stderr, "[oslift] frozen %s at %p: %zu bytes, %s, witnesses %p:", name, (void *)md,
	        w->vw.size, (w->vw.flags & VW_NON_INLINE) ? "boxed" : "inline", (const void *)w);
	for (uint32_t i = 0; i < w->leaves; i++) {
		char t[96] = "data";
		if (w->leaf[i].type) {
			TypeNamePair n = swift_getTypeName(w->leaf[i].type, true);
			snprintf(t, sizeof t, "%.*s", (int)(n.length < 80 ? n.length : 80), n.data);
		}
		fprintf(stderr, " +%u %s", w->leaf[i].offset, t);
	}
	fprintf(stderr, "\n");
}

// A type context descriptor's name is a relative pointer in its third word.
static void say_left(const void *descriptor, const char *why) {
	const int32_t *d = descriptor;
	const char *name = d ? (const char *)&d[2] + d[2] : "?";
	fprintf(stderr, "[oslift] frozen stand-in %s left at size 0: %s\n", name, why);
}

// The property offsets go where the descriptor says the field offset vector is, and only if it
// declares as many properties as the table has: an app reaches a generic frozen type's
// properties through those offsets, at the offset vector it computed from the generic signature.
static void write_offsets(void **type, const uint32_t *offsets, uint32_t fields) {
	const uint32_t *descriptor = type[1];
	if (!descriptor || descriptor[DESCRIPTOR_NUM_FIELDS] != fields) return;
	uint32_t *vector = (uint32_t *)(void *)(type + descriptor[DESCRIPTOR_FIELD_OFFSET_VECTOR]);
	memcpy(vector, offsets, fields * sizeof *offsets);
}

// The pattern's completion function, as the layer's trampoline calls it: the metadata the
// runtime has just allocated from the pattern, with the empty tuple's witnesses, and the table in
// place of the pattern. Exported, for the layer to bind its trampoline's slot to by name.
__attribute__((visibility("default")))
SWIFTCALL MetadataDependency oslift_frozen_complete(void *type, void *context,
                                                    const struct frozen_table *table) {
	(void)context;
	void **md = type;
	struct frozen_eval e = { .table = table, .context = md[1],
	                         .args = (const void *const *)(md + 2) };
	if (is_enum_table(table)) {
		frozen_enum_witnesses *w = enum_witnesses(table, e.why, sizeof e.why);
		if (w) md[-1] = w;
		else say_left(md[1], e.why);
		return (MetadataDependency){ NULL, 0 };
	}
	uint32_t offsets[256];
	if (table->fields > sizeof offsets / sizeof *offsets) {
		say_left(md[1], "more properties than a completion lays out");
		return (MetadataDependency){ NULL, 0 };
	}
	struct frozen_witnesses *w = frozen_compute(&e, offsets);
	if (!w) {
		if (e.wait_for) return (MetadataDependency){ e.wait_for, STATE_LAYOUT_COMPLETE };
		// Complete as it is: the empty stand-in it would have been without a table.
		say_left(md[1], e.why);
		return (MetadataDependency){ NULL, 0 };
	}
	write_offsets(md, offsets, table->fields);
	md[-1] = w;
	trace_layout(md, w);
	return (MetadataDependency){ NULL, 0 };
}

// A plain stand-in, laid out once when the layer's binds are filled; 0, with the metadata left as
// it was, where it cannot be. Exported, for layer_binds.c to find in whichever image carries it.
__attribute__((visibility("default")))
int oslift_frozen_layout(void *type, const struct frozen_table *table) {
	void **md = type;
	struct frozen_eval e = { .table = table, .context = NULL, .args = NULL };
	if (is_enum_table(table)) {
		frozen_enum_witnesses *w = enum_witnesses(table, e.why, sizeof e.why);
		if (!w) {
			say_left(md[1], e.why);
			return 0;
		}
		md[-1] = w;
		return 1;
	}
	uint32_t offsets[256];
	if (table->fields > sizeof offsets / sizeof *offsets) {
		say_left(md[1], "more properties than a stand-in lays out");
		return 0;
	}
	struct frozen_witnesses *w = frozen_compute(&e, offsets);
	if (!w) {
		say_left(md[1], e.why);
		return 0;
	}
	write_offsets(md, offsets, table->fields);
	md[-1] = w;
	trace_layout(md, w);
	return 1;
}

// Frozen stand-in witnesses, proven against the runtime's own layout without a layer: metadata is
// built here by hand the way mklayer will write it (docs/ondevice-frozen.md), the field tables
// come out of frozen_layout.h's encoder from rows spelled as frozen-layouts.txt spells them, and
// the code that lays them out is shim/frozen_witnesses.c and shim/layer_binds.c, compiled in.
// Every stand-in is compared with the tuple of the same properties, which the runtime lays out
// itself (swift_getTupleTypeMetadata2/3): size, stride, alignment, flags, extra inhabitants,
// field offsets, retain counts through every witness, and the bytes and tags the extra-inhabitant
// witnesses store, directly and through Optional.
//
//   tryfrozen [frozen-layouts.txt]
//
// With a table it also lays out every row of it on this OS, with Int for each generic argument,
// and checks each against the SDK's fixed layout where the row gives one.
//
// Build (arm64, as the app and the pack are):
//   xcrun -sdk iphoneos clang -arch arm64 -mios-version-min=15.0 -O1 -I shim \
//       shim/ondevice/tryfrozen.c shim/frozen_witnesses.c shim/layer_binds.c \
//       -L$(xcrun -sdk iphoneos --show-sdk-path)/usr/lib/swift -lswiftCore -o build/tryfrozen
#define FROZEN_LAYOUT_ENCODER
#include "frozen_layout.h"
#include "oslift_shim.h"

#include <dlfcn.h>
#include <malloc/malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

// The flags a layout decides: alignment, plain data, inline, bitwise-takable.
#define LAYOUT_FLAGS 0x001300ffu

SWIFTCALL MetadataResponse swift_getGenericMetadata(size_t request, const void *const *args,
                                                    const void *descriptor);
void *swift_allocateGenericValueMetadata(const void *descriptor, const void *const *args,
                                         const void *pattern, size_t extra_data_size);
SWIFTCALL MetadataResponse swift_getTupleTypeMetadata2(size_t request, const void *a,
                                                       const void *b, const char *labels,
                                                       const void *proposed);
SWIFTCALL MetadataResponse swift_getTupleTypeMetadata3(size_t request, const void *a,
                                                       const void *b, const void *c,
                                                       const char *labels, const void *proposed);
void *swift_allocObject(const void *metadata, size_t size, size_t align_mask);
size_t swift_retainCount(void *object);
void *swift_retain(void *object);
void oslift_fill_binds(const void *table);
int oslift_frozen_layout(void *type, const struct frozen_table *table);

#define REL(field, target) ((int32_t)((intptr_t)(target) - (intptr_t)&(field)))

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("  FAIL " __VA_ARGS__); \
                                              printf("\n"); } } while (0)

static const value_witnesses *vw(const void *type) {
	return ((const value_witnesses *const *)type)[-1];
}

static const void *lookup(const char *name) {
	return swift_getTypeByMangledNameInContext(name, strlen(name), NULL, NULL);
}

// ---- hand-built records, as the layer writes them ----

// A module descriptor, then a generic struct descriptor with one key argument and nothing else,
// laid out as mklayer_standin.c's emit_generics() writes it (48 bytes for one parameter).
struct generic_desc {
	uint32_t flags;
	int32_t parent, name, access, fields;
	uint32_t num_fields, field_offset_vector;
	int32_t cache, pattern;
	uint16_t params, requirements, keys, extra;
	uint8_t param[4];
};

struct pattern {
	int32_t instantiate, complete;
	uint32_t flags;
	int32_t witnesses;
};

static struct {
	uint32_t m_flags;
	int32_t m_parent, m_name;
	char m_text[12];
} module = { 0, 0, 4, "osliftprobe" };

static const void *empty_vwt_slot;
void *probe_complete_slot;       // the shared slot the trampolines branch through: BIND_DLSYM

// Two frozen generic stand-ins, each a descriptor, a pattern, a cache, a name and a table. The
// table is what frozen_encode_row makes of the row, which is the bytes mklayer would copy in.
// A requirement follows the parameter bytes when there is one: flags 0x80 (a protocol, with a key
// argument), the parameter's mangled name and the protocol through a slot, as emit_generics()
// writes it.
struct generic_standin {
	struct generic_desc d;
	int32_t req[3];
	struct pattern p;
	uint64_t cache[16];
	char name[24];
};
static struct generic_standin modifier, pair, rigid, adapter, unfilled;
unsigned char probe_table_modifier[512], probe_table_pair[512], probe_table_rigid[512],
              probe_table_adapter[512], probe_table_unfilled[512];
static const char param0_name[] = "x";
static const void *iterator_protocol_slot;

// The completion trampolines, exactly as the layer's: the table into x2 in place of the pattern,
// x0 and x1 straight through, and on to oslift_frozen_complete through the slot -- or, where the
// slot was never filled, back to the runtime with no dependency, which completes the stand-in as
// the empty one it is without a table.
#define TRAMPOLINE(name, table, slot)                               \
	"	.globl _" name "\n"                                            \
	"	.p2align 2\n"                                                  \
	"_" name ":\n"                                                    \
	"	adrp x2, _" table "@PAGE\n"                                    \
	"	add x2, x2, _" table "@PAGEOFF\n"                              \
	"	adrp x16, _" slot "@PAGE\n"                                    \
	"	ldr x16, [x16, _" slot "@PAGEOFF]\n"                           \
	"	cbz x16, 1f\n"                                                 \
	"	br x16\n"                                                      \
	"1:	mov x0, #0\n"                                                  \
	"	mov x1, #0\n"                                                  \
	"	ret\n"
void *probe_unfilled_slot;
__asm__("	.text\n"
        TRAMPOLINE("probe_complete_modifier", "probe_table_modifier", "probe_complete_slot")
        TRAMPOLINE("probe_complete_pair", "probe_table_pair", "probe_complete_slot")
        TRAMPOLINE("probe_complete_rigid", "probe_table_rigid", "probe_complete_slot")
        TRAMPOLINE("probe_complete_adapter", "probe_table_adapter", "probe_complete_slot")
        TRAMPOLINE("probe_complete_unfilled", "probe_table_unfilled", "probe_unfilled_slot"));
extern char probe_complete_modifier[], probe_complete_pair[], probe_complete_rigid[],
            probe_complete_adapter[], probe_complete_unfilled[];

// The instantiation function: a word per key argument, then the field offset vector, 4 bytes a
// property rounded up to a word -- what the layer's trampoline puts in w3.
static void *instantiate(const void *descriptor, const void *const *args, const void *pattern) {
	const struct generic_desc *d = descriptor;
	return swift_allocateGenericValueMetadata(descriptor, args, pattern,
	                                          8u * d->keys + ((4u * d->num_fields + 7) & ~7u));
}

static int encode(const char *row, unsigned char *table, size_t cap) {
	char descriptor[256];
	size_t n = frozen_encode_row(row, table, cap, descriptor, sizeof descriptor);
	if (!n) printf("  encoder refused: %s\n", row);
	return n != 0;
}

static void build_generic(struct generic_standin *s, const char *type_name, const char *row,
                          unsigned char *table, size_t cap, const void *complete,
                          const void *const *protocol_slot) {
	if (!encode(row, table, cap)) exit(1);
	const struct frozen_table *t = (const void *)table;
	strncpy(s->name, type_name, sizeof s->name - 1);
	s->d.flags = 0xd1;                            // Struct | unique | generic
	s->d.parent = REL(s->d.parent, &module);
	s->d.name = REL(s->d.name, s->name);
	s->d.num_fields = t->fields;
	s->d.cache = REL(s->d.cache, s->cache);
	s->d.pattern = REL(s->d.pattern, &s->p);
	s->d.params = 1;
	s->d.keys = 1;
	s->d.param[0] = 0x80;
	if (protocol_slot) {
		s->d.requirements = 1;
		s->d.keys = 2;                            // the argument and its witness table
		s->req[0] = 0x80;
		s->req[1] = REL(s->req[1], param0_name);
		s->req[2] = REL(s->req[2], protocol_slot) | 1;
	}
	s->d.field_offset_vector = 2u + s->d.keys;   // after the key arguments
	s->p.instantiate = REL(s->p.instantiate, (const void *)instantiate);
	s->p.complete = REL(s->p.complete, complete);
	s->p.flags = 0x40000000;
	s->p.witnesses = REL(s->p.witnesses, &empty_vwt_slot) | 1;
}

static const void *instance(struct generic_standin *s, const void *arg) {
	const void *args[1] = { arg };
	return swift_getGenericMetadata(0, args, &s->d).value;
}

static const void *instance_with_table(struct generic_standin *s, const void *arg,
                                       const void *witness_table) {
	const void *args[2] = { arg, witness_table };
	return swift_getGenericMetadata(0, args, &s->d).value;
}

// ---- comparisons against the runtime's tuple ----

static uint32_t tuple_offset(const void *tuple, unsigned i) {
	return (uint32_t)((const uintptr_t *)tuple)[4 + 2 * i];
}

static uint32_t field_offset(const void *type, unsigned fovo, unsigned i) {
	return ((const uint32_t *)((const void *const *)type + fovo))[i];
}

static void compare_layout(const char *what, const void *f, const void *t, unsigned fovo,
                           unsigned fields) {
	const value_witnesses *a = vw(f), *b = vw(t);
	printf("  %-34s size %zu/%zu stride %zu/%zu flags %#x/%#x xi %u/%u\n", what, a->size,
	       b->size, a->stride, b->stride, a->flags & LAYOUT_FLAGS, b->flags & LAYOUT_FLAGS,
	       a->extra_inhabitants, b->extra_inhabitants);
	CHECK(a->size == b->size && a->stride == b->stride &&
	      (a->flags & LAYOUT_FLAGS) == (b->flags & LAYOUT_FLAGS) &&
	      a->extra_inhabitants == b->extra_inhabitants, "%s: layout differs from the tuple's", what);
	for (unsigned i = 0; fovo && i < fields; i++)
		CHECK(field_offset(f, fovo, i) == tuple_offset(t, i), "%s: field %u at %u, tuple's at %u",
		      what, i, field_offset(f, fovo, i), tuple_offset(t, i));
}

// Every (cases, case) a single-payload enum could ask for, stored by both and read back by both:
// the same bytes, the same tag. The buffers start out alike, as two copies of one value.
static void compare_tags(const char *what, const void *f, const void *t,
                         const unsigned char *init) {
	static const unsigned empties[] = { 1, 2, 3, 200, 254, 255, 256, 1000, 70000, 0x7fffffff };
	unsigned checked = 0;
	size_t size = vw(f)->size;
	for (unsigned e = 0; e < sizeof empties / sizeof *empties; e++) {
		unsigned cases[] = { 0, 1, 2, empties[e] - 1, empties[e] };
		for (unsigned c = 0; c < sizeof cases / sizeof *cases; c++) {
			unsigned which = cases[c];
			if (which > empties[e]) continue;
			unsigned char bf[64], bt[64];
			memcpy(bf, init, size);
			memcpy(bt, init, size);
			memset(bf + size, 0x5a, sizeof bf - size);
			memset(bt + size, 0x5a, sizeof bt - size);
			vw(f)->storeEnumTagSinglePayload(bf, which, empties[e], f);
			vw(t)->storeEnumTagSinglePayload(bt, which, empties[e], t);
			unsigned gf = vw(f)->getEnumTagSinglePayload(bf, empties[e], f);
			unsigned gt = vw(t)->getEnumTagSinglePayload(bt, empties[e], t);
			CHECK(!memcmp(bf, bt, sizeof bf), "%s: case %u of %u stored differently", what,
			      which, empties[e]);
			CHECK(gf == which && gt == which, "%s: case %u of %u read back as %u, tuple %u", what,
			      which, empties[e], gf, gt);
			checked++;
		}
	}
	printf("  %-34s %u extra-inhabitant stores and reads, same bytes and tags as the runtime's\n",
	       what, checked);
}

// An enum's witness table goes on past a value's with these three.
typedef struct {
	value_witnesses base;
	SWIFTCALL unsigned (*getEnumTag)(const void *value, const void *self);
	SWIFTCALL void (*destructiveProjectEnumData)(void *value, const void *self);
	SWIFTCALL void (*destructiveInjectEnumTag)(void *value, unsigned tag, const void *self);
} enum_witnesses;
#define HAS_ENUM_WITNESSES 0x00200000u

// Optional of each, through Optional's own enum witnesses, which call these to put nil where the
// payload has room for it and to find it there: the same bytes for nil and for a value as the
// tuple's, and each read back. And Optional of that, through Optional's single-payload witnesses.
static void compare_optional(const char *what, const void *f, const void *t,
                             const unsigned char *value) {
	typedef SWIFTCALL MetadataResponse (*optional_fn)(size_t, const void *);
	optional_fn optional = (optional_fn)dlsym(RTLD_DEFAULT, "$sSqMa");
	const void *of = optional(0, f).value, *ot = optional(0, t).value;
	CHECK(vw(of)->size == vw(ot)->size && vw(of)->extra_inhabitants == vw(ot)->extra_inhabitants,
	      "%s: Optional is %zu bytes with %u extra inhabitants, the tuple's %zu with %u", what,
	      vw(of)->size, vw(of)->extra_inhabitants, vw(ot)->size, vw(ot)->extra_inhabitants);
	if (!(vw(of)->flags & HAS_ENUM_WITNESSES)) {
		printf("  FAIL Optional's witnesses have no enum part\n");
		failures++;
		return;
	}
	const enum_witnesses *ef = (const void *)vw(of), *et = (const void *)vw(ot);
	unsigned char bf[64], bt[64];
	memset(bf, 0xab, sizeof bf);
	memset(bt, 0xab, sizeof bt);
	ef->destructiveInjectEnumTag(bf, 1, of);                // .none
	et->destructiveInjectEnumTag(bt, 1, ot);
	CHECK(!memcmp(bf, bt, sizeof bf), "%s: nil stored differently", what);
	CHECK(ef->getEnumTag(bf, of) == 1 && et->getEnumTag(bt, ot) == 1, "%s: nil not read back",
	      what);
	memcpy(bf, value, vw(f)->size);
	memcpy(bt, value, vw(t)->size);
	ef->destructiveInjectEnumTag(bf, 0, of);                // .some(value)
	et->destructiveInjectEnumTag(bt, 0, ot);
	CHECK(!memcmp(bf, bt, sizeof bf), "%s: a value stored differently", what);
	CHECK(ef->getEnumTag(bf, of) == 0 && et->getEnumTag(bt, ot) == 0,
	      "%s: a value read back as nil", what);
	vw(of)->storeEnumTagSinglePayload(bf, 1, 1, of);       // Optional<Optional<_>>.none
	vw(ot)->storeEnumTagSinglePayload(bt, 1, 1, ot);
	CHECK(!memcmp(bf, bt, sizeof bf) && vw(of)->getEnumTagSinglePayload(bf, 1, of) == 1,
	      "%s: Optional's own nil stored or read differently", what);
	printf("  %-34s Optional %zu bytes, %u extra inhabitants; nil, a value and nil of that "
	       "round-trip\n", what, vw(of)->size, vw(of)->extra_inhabitants);
}

// ---- reference counts ----

// A heap object of a kind the runtime retains and releases like any native one: a box's metadata,
// whose destroy function must never run here, since every test gives back what it takes.
SWIFTCALL static void never_destroyed(__attribute__((swift_context)) void *object) {
	printf("  FAIL object %p released to zero\n", object);
	exit(1);
}

static struct {
	SWIFTCALL void (*destroy)(__attribute__((swift_context)) void *);
	const void *witnesses;
	uintptr_t kind;
	uint32_t capture_offset;
	const void *captures;
} box_metadata = { never_destroyed, NULL, 0x400, 16, NULL };

static void *new_object(void) {
	return swift_allocObject(&box_metadata.kind, 16, 7);
}

// Copy, assign, take and destroy through one type's witnesses, counting what each does to the
// two objects a value holds and the two another value held. Returns the counts after each step.
static void run_witnesses(const void *type, unsigned off0, unsigned off1, void *o[4],
                          size_t counts[8][4]) {
	const value_witnesses *w = vw(type);
	unsigned char a[64] = {0}, b[64] = {0}, c[64] = {0};
	*(void **)(a + off0) = o[0];
	*(void **)(a + off1) = o[1];
	*(void **)(c + off0) = o[2];
	*(void **)(c + off1) = o[3];
	int step = 0;
#define SNAP() for (int k = 0; k < 4; k++) counts[step][k] = swift_retainCount(o[k]); step++
	w->initializeWithCopy(b, a, type);         SNAP();   // b = copy of a: o0, o1 +1
	w->assignWithCopy(c, a, type);             SNAP();   // c = a: o2, o3 -1; o0, o1 +1
	w->destroy(c, type);                       SNAP();   // o0, o1 -1
	w->initializeWithTake(c, b, type);         SNAP();   // moved: nothing changes
	w->assignWithTake(a, c, type);             SNAP();   // a's old o0, o1 -1, c's moved in
	unsigned char buf_a[24], buf_b[24];
	memcpy(buf_a, a, w->size);
	w->initializeBufferWithCopyOfBuffer(buf_b, buf_a, type);  SNAP();   // +1 each, inline
	w->destroy(buf_b, type);                   SNAP();   // -1 each
#undef SNAP
	// `a` still holds o0 and o1, and goes out of scope owning them: the next run starts there.
	(void)step;
}

static void compare_counts(const char *what, const void *f, const void *t, unsigned fovo) {
	// Each object is held by a value (o0, o1 by `a`, o2, o3 by `c`) and once more by the test, so
	// an assignment that releases what `c` held never takes one to zero.
	void *o[4];
	for (int k = 0; k < 4; k++) {
		o[k] = new_object();
		swift_retain(o[k]);
	}
	size_t cf[8][4], ct[8][4];
	unsigned f0 = field_offset(f, fovo, 0), f1 = field_offset(f, fovo, 1);
	run_witnesses(f, f0, f1, o, cf);
	// Every witness gave back what it took only if `a` and the test hold o0 and o1 now, and the
	// test alone o2 and o3, which the assignment released for `c`.
	size_t after_f[4];
	for (int k = 0; k < 4; k++) after_f[k] = swift_retainCount(o[k]);
	CHECK(after_f[2] == 1 && after_f[3] == 1, "%s: the overwritten objects ended at %zu and %zu",
	      what, after_f[2], after_f[3]);
	swift_retain(o[2]);
	swift_retain(o[3]);
	run_witnesses(t, tuple_offset(t, 0), tuple_offset(t, 1), o, ct);
	int same = !memcmp(cf, ct, 7 * sizeof cf[0]);
	CHECK(same, "%s: retain counts differ from the tuple's", what);
	printf("  %-34s retain counts after copy, assign, destroy, take, assign-take, buffer copy, "
	       "destroy:\n", what);
	for (int s = 0; s < 7; s++)
		printf("      %zu %zu %zu %zu   tuple %zu %zu %zu %zu\n", cf[s][0], cf[s][1], cf[s][2],
		       cf[s][3], ct[s][0], ct[s][1], ct[s][2], ct[s][3]);
	CHECK(after_f[0] == 2 && after_f[1] == 2, "%s: the value's objects ended at %zu and %zu", what,
	      after_f[0], after_f[1]);
}

// ---- a String with storage to count ----

struct two_words { uint64_t a, b; };

// A native String's object word is its storage object with the discriminator in the top nibble.
static void *string_storage(struct two_words s) {
	void *p = (void *)(uintptr_t)(s.b & 0x0fffffffffffffffull);
	return malloc_size(p) ? p : NULL;
}

static void compare_string_counts(const void *f, const void *t, unsigned fovo) {
	typedef SWIFTCALL struct two_words (*from_c_fn)(const char *);
	from_c_fn from_c = (from_c_fn)dlsym(RTLD_DEFAULT, "$sSS7cStringSSSPys4Int8VG_tcfC");
	if (!from_c) {
		printf("  String(cString:) is not exported here; String counts not checked\n");
		return;
	}
	struct two_words s = from_c("a string long enough to need its own storage object");
	void *storage = string_storage(s);
	if (!storage || swift_retainCount(storage) != 1) {
		printf("  the String's storage is not a counted heap object here; not checked\n");
		return;
	}
	void *key = new_object();
	size_t seen[2][4];
	const void *types[2] = { f, t };
	for (int k = 0; k < 2; k++) {
		const value_witnesses *w = vw(types[k]);
		unsigned off0 = k ? tuple_offset(t, 0) : field_offset(f, fovo, 0);
		unsigned off1 = k ? tuple_offset(t, 1) : field_offset(f, fovo, 1);
		unsigned char a[64] = {0}, b[64] = {0};
		*(void **)(a + off0) = key;
		memcpy(a + off1, &s, sizeof s);
		w->initializeWithCopy(b, a, types[k]);
		seen[k][0] = swift_retainCount(storage);
		seen[k][1] = swift_retainCount(key);
		w->destroy(b, types[k]);
		seen[k][2] = swift_retainCount(storage);
		seen[k][3] = swift_retainCount(key);
	}
	printf("  %-34s String storage %zu -> %zu, key %zu -> %zu (tuple %zu -> %zu, %zu -> %zu)\n",
	       "Modifier<String> counts", seen[0][0], seen[0][2], seen[0][1], seen[0][3], seen[1][0],
	       seen[1][2], seen[1][1], seen[1][3]);
	CHECK(!memcmp(seen[0], seen[1], sizeof seen[0]) && seen[0][0] == 2 && seen[0][2] == 1,
	      "String storage counts wrong");
}

// ---- a plain stand-in, laid out when the binds are filled ----

struct plain_desc {
	uint32_t flags;
	int32_t parent, name, access, fields;
	uint32_t num_fields, field_offset_vector;
};
struct plain_md {
	const void *witnesses;
	uintptr_t kind;
	const void *descriptor;
	uint32_t offsets[4];
};
static struct plain_desc plain_d, wrong_d, nest_d;
static struct plain_md plain_m, wrong_m, nest_m;
static char plain_name[] = "Plain", wrong_name[] = "WrongExpect", nest_name[] = "Nested";
unsigned char probe_table_plain[512], probe_table_wrong[512], probe_table_nest[512];

// Enums without payloads, each beside one this OS has with as many cases, and ScrollPhase's own
// row, which has no such twin here.
static struct { const char *row, *twin, *what; } enum_rows[] = {
    { "ScrollPhase\t1:1:1:251\t-\te:5", NULL, "ScrollPhase (5 cases)" },
    { "Sign\t1:1:1:254\t-\te:2", "s17FloatingPointSignO", "e:2 vs FloatingPointSign" },
    { "Rounding\t1:1:1:250\t-\te:6", "s25FloatingPointRoundingRuleO",
      "e:6 vs FloatingPointRoundingRule" },
    { "Class\t1:1:1:246\t-\te:10", "s27FloatingPointClassificationO",
      "e:10 vs FloatingPointClassification" },
};
#define N_ENUMS (sizeof enum_rows / sizeof *enum_rows)
static struct plain_desc enum_d[N_ENUMS];
static struct plain_md enum_m[N_ENUMS];
static char enum_name[] = "Enum";
unsigned char probe_table_enum[N_ENUMS][256];

static struct {
	uint32_t count, strings_offset;
	uint32_t b[6 + 2 * N_ENUMS][3];
	char strings[8];
} binds;

// A plain enum's descriptor says how many empty cases it has where a struct's says its fields:
// NumPayloadCasesAndPayloadSizeOffset 0, NumEmptyCases the cases.
static void build_plain(struct plain_desc *d, struct plain_md *m, char *name, const char *row,
                        unsigned char *table, size_t cap) {
	if (!encode(row, table, cap)) exit(1);
	const struct frozen_table *t = (const void *)table;
	int is_enum = t->field[0].kind == FROZEN_ENUM;
	d->flags = is_enum ? 0x52 : 0x51;
	d->parent = REL(d->parent, &module);
	d->name = REL(d->name, name);
	d->num_fields = is_enum ? 0 : t->fields;
	d->field_offset_vector = is_enum ? t->field[0].arg : 2;
	m->kind = is_enum ? 0x201 : 0x200;
}

// What only an enum has: the three enum witnesses, each case stored and read back as the twin
// stores and reads it.
static void compare_enum(const char *what, const void *f, const void *t, unsigned cases) {
	const enum_witnesses *ef = (const void *)vw(f), *et = t ? (const void *)vw(t) : NULL;
	CHECK(vw(f)->flags & HAS_ENUM_WITNESSES, "%s: no enum witnesses", what);
	unsigned ok = 0;
	for (unsigned k = 0; k < cases; k++) {
		unsigned char bf[8] = {0xab}, bt[8] = {0xab};
		ef->destructiveInjectEnumTag(bf, k, f);
		if (et) et->destructiveInjectEnumTag(bt, k, t);
		ok += ef->getEnumTag(bf, f) == k && bf[0] == k && (!et || !memcmp(bf, bt, sizeof bf));
	}
	CHECK(ok == cases, "%s: %u of %u cases injected and read back", what, ok, cases);
	printf("  %-34s %u of %u cases injected and read back%s\n", what, ok, cases,
	       et ? ", the same bytes as this OS's enum" : "");
}

static void add_plain_binds(unsigned *n, const unsigned char *base, struct plain_desc *d,
                            struct plain_md *m, const unsigned char *table) {
	// The descriptor first: the layout reads it for where the offsets go.
	binds.b[*n][0] = (uint32_t)((const unsigned char *)&m->descriptor - base);
	binds.b[*n][1] = 0;                                    // BIND_IMAGE_RELATIVE
	binds.b[*n][2] = (uint32_t)((const unsigned char *)d - base);
	(*n)++;
	binds.b[*n][0] = (uint32_t)((const unsigned char *)&m->witnesses - base);
	binds.b[*n][1] = 5;                                    // BIND_FROZEN_LAYOUT
	binds.b[*n][2] = (uint32_t)(table - base);
	(*n)++;
}

// ---- every row of a table, on this OS ----

static void check_table(const char *path) {
	FILE *f = fopen(path, "r");
	if (!f) {
		printf("no table at %s\n", path);
		failures++;
		return;
	}
	// The runtime finds a type by name only in an image that is loaded, and an app has these
	// loaded where a probe has only libswiftCore.
	static const char *frameworks[] = { "SwiftUI", "Symbols", "AppIntents", "CoreML", "CoreVideo",
	                                    "USDKit", "FoundationModels" };
	for (unsigned i = 0; i < sizeof frameworks / sizeof *frameworks; i++) {
		char p[256];
		snprintf(p, sizeof p, "/System/Library/Frameworks/%s.framework/%s", frameworks[i],
		         frameworks[i]);
		dlopen(p, RTLD_NOW | RTLD_GLOBAL);
	}
	// A context with eight parameters, each bound to Int, for rows whose names have parameters in
	// them; a row's own parameters are what the stand-in would be instantiated with.
	static struct generic_standin ctx;
	ctx.d.flags = 0xd1;
	ctx.d.parent = REL(ctx.d.parent, &module);
	strcpy(ctx.name, "Context");
	ctx.d.name = REL(ctx.d.name, ctx.name);
	ctx.d.cache = REL(ctx.d.cache, ctx.cache);
	ctx.d.pattern = REL(ctx.d.pattern, &ctx.p);
	ctx.d.params = ctx.d.keys = 4;
	memset(ctx.d.param, 0x80, sizeof ctx.d.param);
	const void *intmd = lookup("Si");
	unsigned laid = 0, checked = 0, refused = 0, rows = 0, dependent = 0;
	char line[16384];
	while (fgets(line, sizeof line, f)) {
		if (line[0] == '#' || line[0] == '\n') continue;
		rows++;
		static unsigned char table[16384];
		char descriptor[512];
		if (!frozen_encode_row(line, table, sizeof table, descriptor, sizeof descriptor)) {
			printf("  encoder refused %s", line);
			failures++;
			continue;
		}
		const struct frozen_table *t = (const void *)table;
		// Scratch metadata: the witness word, the kind, the context as its descriptor (which
		// declares no fields, so no offsets are written) and four Int arguments.
		struct { const void *w; uintptr_t kind; const void *d; const void *args[4]; } md =
		    { NULL, 0x200, &ctx.d, { intmd, intmd, intmd, intmd } };
		typedef SWIFTCALL struct { const void *v; size_t r; } (*complete_fn)(void *, void *,
		                                                                      const void *);
		complete_fn complete = (complete_fn)probe_complete_slot;
		complete(&md.kind, NULL, table);
		if (!md.w) {
			// A dependent member resolves through the stand-in's requirement, which this
			// context does not declare; Adapter above is that case with one.
			if (strstr(line, "Qz") || strstr(line, "Qy")) {
				dependent++;
				printf("  needs the stand-in's requirements: %s\n", descriptor);
				continue;
			}
			refused++;
			printf("  FAIL left at size 0 on this OS: %s\n", descriptor);
			failures++;
			continue;
		}
		laid++;
		if (t->size != FROZEN_ANY) checked++;
	}
	fclose(f);
	printf("table %s: %u rows, %u laid out (%u of them against the SDK's fixed layout, all equal), "
	       "%u naming a dependent member, %u left at size 0\n", path, rows, laid, checked,
	       dependent, refused);
}

int main(int argc, char **argv) {
	setvbuf(stdout, NULL, _IONBF, 0);
	empty_vwt_slot = dlsym(RTLD_DEFAULT, "$sytWV");
	probe_complete_slot = dlsym(RTLD_DEFAULT, "oslift_frozen_complete");
	if (!empty_vwt_slot || !probe_complete_slot) {
		printf("missing $sytWV or oslift_frozen_complete\n");
		return 1;
	}

	// What the Mac's table assumes of this runtime: the reductions it writes for types some OS
	// lacks, and the builtin references' witnesses.
	printf("this runtime's answers to the Mac's assumptions:\n");
	struct { const char *name; size_t size, align; unsigned xi; } facts[] = {
	    { "yyc", 16, 8, 0x7fffffff }, { "yXlSg", 8, 8, 0x7ffffffe }, { "SV", 8, 8, 1 },
	    { "SpySiG", 8, 8, 1 }, { "Sb", 1, 1, 254 }, { "SaySiG", 8, 8, 0x7fffffff },
	};
	for (unsigned i = 0; i < sizeof facts / sizeof *facts; i++) {
		const void *t = lookup(facts[i].name);
		CHECK(t, "%s does not resolve", facts[i].name);
		if (!t) continue;
		printf("  %-8s %zu bytes at %u, %u extra inhabitants\n", facts[i].name, vw(t)->size,
		       (vw(t)->flags & 0xff) + 1, vw(t)->extra_inhabitants);
		CHECK(vw(t)->size == facts[i].size && (vw(t)->flags & 0xff) + 1 == facts[i].align &&
		      vw(t)->extra_inhabitants == facts[i].xi, "%s is not what the Mac assumes",
		      facts[i].name);
	}
	const char *wv[] = { "$sBoWV", "$sBOWV", "$sBi128_WV" };
	for (unsigned i = 0; i < 3; i++) {
		const value_witnesses *w = dlsym(RTLD_DEFAULT, wv[i]);
		printf("  %-10s %zu bytes at %u, %u extra inhabitants\n", wv[i], w->size,
		       (w->flags & 0xff) + 1, w->extra_inhabitants);
	}

	// A stand-in shaped like _ContainerValueWritingModifier<Value>: the key path, then the value.
	// The key path's class. "s11AnyKeyPathC" does not resolve by name on 17.0, so its metadata
	// symbol, and failing that a bound key path class: any native class lays out the same.
	const void *anykeypath = lookup("s11AnyKeyPathC");
	if (!anykeypath) anykeypath = dlsym(RTLD_DEFAULT, "$ss11AnyKeyPathCN");
	if (!anykeypath) anykeypath = lookup("s15WritableKeyPathCySiSiG");
	TypeNamePair kpname = anykeypath ? swift_getTypeName(anykeypath, 1) : (TypeNamePair){ "", 0 };
	printf("  the key path class: %.*s\n", (int)kpname.length, kpname.data);
	const void *boolmd = lookup("Sb"), *stringmd = lookup("SS"), *intmd = lookup("Si");
	const void *int8md = lookup("s4Int8V"), *int64md = lookup("s5Int64V");
	if (!anykeypath || !boolmd || !stringmd || !intmd || !int8md || !int64md) {
		printf("  FAIL a runtime type does not resolve: AnyKeyPath %p Bool %p String %p Int %p "
		       "Int8 %p Int64 %p\n", anykeypath, boolmd, stringmd, intmd, int8md, int64md);
		return 1;
	}
	build_generic(&modifier, "Modifier", "Modifier\t-\t-\to g:0", probe_table_modifier,
	              sizeof probe_table_modifier, probe_complete_modifier, NULL);
	printf("\nModifier<Value> { o g:0 }, against (AnyKeyPath, Value):\n");
	struct { const char *what; const void *arg; } args[] = {
	    { "Modifier<Bool>", boolmd }, { "Modifier<String>", stringmd },
	    { "Modifier<AnyKeyPath>", anykeypath },
	};
	for (unsigned i = 0; i < 3; i++) {
		const void *f = instance(&modifier, args[i].arg);
		const void *t = swift_getTupleTypeMetadata2(0, anykeypath, args[i].arg, NULL, NULL).value;
		CHECK(instance(&modifier, args[i].arg) == f, "%s not cached", args[i].what);
		compare_layout(args[i].what, f, t, 3, 2);
		unsigned char value[64];
		memset(value, 0, sizeof value);
		*(void **)value = (void *)0x0000000280001230ull;  // a plausible heap address, never used
		compare_tags(args[i].what, f, t, value);
		compare_optional(args[i].what, f, t, value);
		if (args[i].arg == anykeypath) compare_counts("Modifier<AnyKeyPath> counts", f, t, 3);
		if (args[i].arg == stringmd) compare_string_counts(f, t, 3);
	}

	// A type looked up in the stand-in's own context, Optional<Value>, and plain data after it.
	build_generic(&pair, "Pair", "Pair\t-\t-\tt:xSg t:Si:8:8:0 d:1:1", probe_table_pair,
	              sizeof probe_table_pair, probe_complete_pair, NULL);
	printf("\nPair<Value> { t:xSg t:Si d:1:1 }, against (Value?, Int, Int8):\n");
	typedef SWIFTCALL MetadataResponse (*optional_fn)(size_t, const void *);
	optional_fn optional = (optional_fn)dlsym(RTLD_DEFAULT, "$sSqMa");
	const void *pargs[] = { boolmd, stringmd };
	const char *pnames[] = { "Pair<Bool>", "Pair<String>" };
	for (unsigned i = 0; i < 2; i++) {
		const void *f = instance(&pair, pargs[i]);
		const void *t = swift_getTupleTypeMetadata3(0, optional(0, pargs[i]).value, intmd, int8md,
		                                            NULL, NULL).value;
		compare_layout(pnames[i], f, t, 3, 3);
		unsigned char value[64] = {0};
		compare_tags(pnames[i], f, t, value);
		compare_optional(pnames[i], f, t, value);
	}

	// _RigidArray's shape, as UniqueArray lays it out in place: a pointer to the argument, which
	// provides one extra inhabitant, and two Ints.
	build_generic(&rigid, "Rigid", "Rigid\t-\t-\ts:3 t:SpyxG:8:8:1 d:8:8 d:8:8", probe_table_rigid,
	              sizeof probe_table_rigid, probe_complete_rigid, NULL);
	printf("\nRigid<Element> { s:3 t:SpyxG d:8:8 d:8:8 }, against (UnsafeMutablePointer<Element>, "
	       "Int, Int):\n");
	{
		const void *f = instance(&rigid, boolmd);
		const void *ptr = lookup("SpySbG");
		const void *t = swift_getTupleTypeMetadata3(0, ptr, intmd, intmd, NULL, NULL).value;
		compare_layout("Rigid<Bool>", f, t, 3, 1);
		// A pointer that is not null: null is the one extra inhabitant, so a value of zeros is
		// already nil to both.
		unsigned char value[64] = {0};
		*(void **)value = (void *)0x0000000280001230ull;
		compare_tags("Rigid<Bool>", f, t, value);
		compare_optional("Rigid<Bool>", f, t, value);
	}

	// A dependent member, BorrowingIteratorAdapter's shape: the name resolves only through the
	// stand-in's requirement, Iterator: IteratorProtocol, and the witness table that comes with it.
	iterator_protocol_slot = dlsym(RTLD_DEFAULT, "$sStMp");
	build_generic(&adapter, "Adapter", "Adapter\t-\t-\tg:0 t:7ElementStQzSg", probe_table_adapter,
	              sizeof probe_table_adapter, probe_complete_adapter, &iterator_protocol_slot);
	printf("\nAdapter<Iterator: IteratorProtocol> { g:0 t:7ElementStQzSg }, against (Iterator, "
	       "Iterator.Element?):\n");
	{
		const void *iter = lookup("s16IndexingIteratorVySaySiGG");
		const void *table = iter ? swift_conformsToProtocol(iter, iterator_protocol_slot) : NULL;
		if (!iter || !table) {
			printf("  FAIL IndexingIterator<[Int]> or its IteratorProtocol table is missing\n");
			failures++;
		} else {
			const void *f = instance_with_table(&adapter, iter, table);
			const void *t = swift_getTupleTypeMetadata2(0, iter, optional(0, intmd).value, NULL,
			                                            NULL).value;
			compare_layout("Adapter<IndexingIterator<[Int]>>", f, t, 4, 2);
			unsigned char value[64] = {0};
			*(void **)value = (void *)0x0000000280001230ull;   // the array, not an inhabitant
			compare_tags("Adapter<IndexingIterator<[Int]>>", f, t, value);
			compare_optional("Adapter<IndexingIterator<[Int]>>", f, t, value);
		}
	}

	// A layer whose slot nothing filled -- a shim without these witnesses -- still completes.
	build_generic(&unfilled, "Unfilled", "Unfilled\t-\t-\to g:0", probe_table_unfilled,
	              sizeof probe_table_unfilled, probe_complete_unfilled, NULL);
	{
		const void *f = instance(&unfilled, boolmd);
		printf("\nUnfilled<Bool>, its completion slot left empty: %s, size %zu\n",
		       vw(f) == empty_vwt_slot ? "the empty tuple's witnesses" : "OTHER witnesses",
		       vw(f)->size);
		CHECK(vw(f) == empty_vwt_slot, "an unfilled completion slot did not complete as empty");
	}

	// Plain stand-ins, through the bind kind: the descriptor bind, then the layout bind.
	Dl_info self;
	dladdr((const void *)main, &self);
	const unsigned char *base = self.dli_fbase;
	build_plain(&plain_d, &plain_m, plain_name, "Plain\t17:24:8:2147483647\t-\to d:8:8 t:Sb:1:1:254",
	            probe_table_plain, sizeof probe_table_plain);
	build_plain(&wrong_d, &wrong_m, wrong_name, "Wrong\t18:24:8:2147483647\t-\to d:8:8 t:Sb:1:1:254",
	            probe_table_wrong, sizeof probe_table_wrong);
	build_plain(&nest_d, &nest_m, nest_name, "Nested\t24:24:8:0\t-\td:1:1 s:2 d:1:1 d:8:8",
	            probe_table_nest, sizeof probe_table_nest);
	unsigned n = 0;
	add_plain_binds(&n, base, &plain_d, &plain_m, probe_table_plain);
	add_plain_binds(&n, base, &wrong_d, &wrong_m, probe_table_wrong);
	add_plain_binds(&n, base, &nest_d, &nest_m, probe_table_nest);
	for (unsigned i = 0; i < N_ENUMS; i++) {
		build_plain(&enum_d[i], &enum_m[i], enum_name, enum_rows[i].row, probe_table_enum[i],
		            sizeof probe_table_enum[i]);
		add_plain_binds(&n, base, &enum_d[i], &enum_m[i], probe_table_enum[i]);
	}
	binds.count = n;
	binds.strings_offset = (uint32_t)offsetof(__typeof__(binds), strings);
	printf("\nplain stand-ins, laid out by the bind filler:\n");
	oslift_fill_binds(&binds);
	{
		const void *t = swift_getTupleTypeMetadata3(0, anykeypath, intmd, boolmd, NULL, NULL).value;
		compare_layout("Plain { o d:8:8 t:Sb }", &plain_m.kind, t, 2, 3);
		unsigned char value[64] = {0};
		*(void **)value = (void *)0x0000000280001230ull;
		compare_tags("Plain", &plain_m.kind, t, value);
		compare_optional("Plain", &plain_m.kind, t, value);
		CHECK(wrong_m.witnesses == empty_vwt_slot, "a row whose expectation is wrong was laid out");
		printf("  %-34s left with the empty tuple's witnesses: %s\n", "Wrong (expects 18 bytes)",
		       wrong_m.witnesses == empty_vwt_slot ? "yes" : "NO");
		const void *inner = swift_getTupleTypeMetadata2(0, int8md, int64md, NULL, NULL).value;
		const void *nt = swift_getTupleTypeMetadata2(0, int8md, inner, NULL, NULL).value;
		compare_layout("Nested { d:1:1 s:2 d:1:1 d:8:8 }", &nest_m.kind, nt, 2, 2);
	}

	printf("\nplain enums without payloads, laid out by the bind filler:\n");
	for (unsigned i = 0; i < N_ENUMS; i++) {
		const void *f = &enum_m[i].kind;
		unsigned cases = ((const struct frozen_table *)(const void *)probe_table_enum[i])
		                     ->field[0].arg;
		unsigned char value[64] = {0};
		value[0] = (unsigned char)(cases - 1);                 // the last case
		if (enum_rows[i].twin) {
			const void *t = lookup(enum_rows[i].twin);
			CHECK(t, "%s does not resolve", enum_rows[i].twin);
			if (!t) continue;
			compare_layout(enum_rows[i].what, f, t, 0, 0);
			compare_tags(enum_rows[i].what, f, t, value);
			compare_optional(enum_rows[i].what, f, t, value);
			compare_enum(enum_rows[i].what, f, t, cases);
			continue;
		}
		// ScrollPhase has no twin on this OS: what swiftc emits for it is the reference --
		// `ScrollPhase?` is nil at 5, `ScrollPhase??` at 6, and `.some(nil)` of that at 5.
		const value_witnesses *w = vw(f);
		printf("  %-34s size %zu stride %zu flags %#x xi %u\n", enum_rows[i].what, w->size,
		       w->stride, w->flags, w->extra_inhabitants);
		CHECK(w->size == 1 && w->stride == 1 && (w->flags & LAYOUT_FLAGS) == 0 &&
		      w->extra_inhabitants == 251, "ScrollPhase is not one byte with 251 inhabitants");
		typedef SWIFTCALL MetadataResponse (*optional_fn2)(size_t, const void *);
		optional_fn2 opt = (optional_fn2)dlsym(RTLD_DEFAULT, "$sSqMa");
		const void *o1 = opt(0, f).value, *o2 = opt(0, o1).value;
		const enum_witnesses *e1 = (const void *)vw(o1), *e2 = (const void *)vw(o2);
		unsigned char b[8] = {0};
		e1->destructiveInjectEnumTag(b, 1, o1);
		unsigned nil1 = b[0];
		e2->destructiveInjectEnumTag(b, 1, o2);
		unsigned nil2 = b[0];
		e1->destructiveInjectEnumTag(b, 1, o1);
		e2->destructiveInjectEnumTag(b, 0, o2);
		unsigned some_nil = b[0];
		printf("  %-34s ScrollPhase? nil = %u, ScrollPhase?? nil = %u, .some(nil) = %u; Optional "
		       "%zu byte(s)\n", "", nil1, nil2, some_nil, vw(o2)->size);
		CHECK(nil1 == 5 && nil2 == 6 && some_nil == 5 && vw(o2)->size == 1,
		      "ScrollPhase's optionals are not where swiftc puts them");
		compare_enum(enum_rows[i].what, f, NULL, cases);
	}

	if (argc > 1) {
		printf("\n");
		check_table(argv[1]);
	}
	printf("\n=> %s (%d failure%s)\n", failures ? "FAILED" : "ALL OK", failures,
	       failures == 1 ? "" : "s");
	return failures ? 1 : 0;
}

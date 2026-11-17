// Checks a generated layer kind by kind, because the kinds fail differently: a code stub that is
// really data crashes on call, and a data word that is really code reads as zero and looks fine.
//
//   code      call it; it must hand back a pointer to its own name -- or, for an async entry,
//             trap, which is checked in a child process it is allowed to kill
//   data      read it; it must be a zero word
//   Tu        read it; the relative pointer must land on its entry point and the size must be 256
//   null      dlsym must find nothing -- the whole point is that no symbol exists
//   objc      the same; the class is made at runtime instead
//   reporter  fill the layer's reporter slots and call every code stub again: each must reach
//             oslift_missing with its own name, or oslift_missing_async if it is an async entry
//             that aborts
//   typed     with the report mklayer wrote, a stub it says returns a typed default must hand back
//             that default, slots empty and filled, called from assembly as swiftc calls it --
//             junk in the registers it should not read, v0-v3 whole among them, x8 or for an
//             async entry x0 at a buffer where it writes through the result pointer, an async
//             context in x22 it must resume -- and keep x20 (typed_ok has the list); a modify
//             coroutine must yield its buffer holding the report's value and a continuation that
//             returns, and releases the word the report says through a spy in its slot
//   forwarder with the report, a shuffle or a rotate. Unarmed, its Tu record leads to its abort
//             stub with size 256, the forwarder directly behind it, and called it reaches
//             oslift_missing_async with its own name. Armed by the shipped shim/layer_binds.c,
//             compiled in here, the record leads to the forwarder with the target's context size
//             and the forwarder's slot holds the target's entry; and called with a recording
//             function in that slot, the forwarder hands it the registers the report says it moves.
//             That checks the code against the plan; whether the plan is the convention is
//             tools/fwdprobe's to say.
//   register  with the report, a register form of retain or release. Unarmed it is a code stub,
//             handing back its own name; armed, its slot holds the base function the report names,
//             and called with that slot swapped for a spy and a marker in the register the report
//             gives, it hands the spy the marker in x0.
//   conformance  with the report, a conformance descriptor, armed by the shipped binder: for a type
//             that is not generic, swift_getWitnessTable hands back a table whose first word is the
//             record, swift_conformsToProtocol finds the same table, and its requirements behave
//             -- == of two equal values is true and < false, Hashable's base is the type's own
//             Equatable table and its hash the same for equal values, encode(to:) throws nothing,
//             init(from:) writes zeros and destroys the decoder, a description is empty, allCases
//             is the empty array; a donor's table has every word filled, and one of a protocol
//             the layer writes each base protocol's word the type's own table for it; and each
//             result the report says the table builds through x8, called as swiftc calls a
//             witness, is a value of the type the table itself answers (built_results_ok has the
//             list)
//   variable  with the report, a C variable: one of plain data reads as the zeros it says it has;
//             a string constant's word is zero unarmed, and armed holds a CFString whose
//             characters are its own name
//   class     with the report, a class's metadata accessor, armed: it hands back complete metadata
//             in the layer that swift_getTypeName names, that an instance can be allocated from
//             with the size and alignment it gives, which the Objective-C runtime calls the
//             instance's class and a cast to it keeps, released through its own destroyer, and
//             which can be an Optional's argument
//   enum      with the report, a stand-in enum's descriptor, armed: its witness word -- or a
//             generic one's pattern's -- bound to the empty tuple's and then to the pack's enum
//             table, holding the pack's where the pack is given and has it; then its metadata, a
//             generic one's made with Int for each argument where it has no requirements, has that
//             table: no bytes, stride 1, the enum witnesses, getEnumTag the one case over any bytes,
//             injecting any tag and projecting writing nothing, and an Optional of it one byte, its
//             tag, nil and a value told apart (tools/enumprobe makes and switches over one in Swift)
//   built     with the report, a result the pack's helper builds from its type's metadata: called
//             as swiftc calls it, with a buffer in x8, it is a plain stub until the helper is in its
//             slot, and then the value its report says -- checked against the type's own value
//             witnesses (built_ok has the list)
//   opaque    with the report, an opaque type descriptor answered with self, armed: a type's own
//             resolves by name, as a body type names it, to that type, and its conformance is the
//             one the runtime finds for the type; a View extension's member's with no parameters
//             of its own resolves with Text for Self to Text, and its conformance is Text's
//   member    with the report, a member answered with self, armed: called as swiftc calls it,
//             with a different fake metadata in each of x0-x7 and eight stack words, whose value
//             witnesses are a spy, it has to copy x20 into x8 with the metadata where the report
//             says Self's arrives; a type's member, with its access function's slot swapped for one
//             handing back the fake, has to copy the value in the register the report names, or
//             from the address in x20. The code against the plan; whether the plan is the
//             convention is a Swift probe's to say (tools/opaqueprobe)
//   throws    with the report, a stub that throws, called as swiftc calls a throwing function --
//             x21 zero, junk in x0-x8, a marker in x20, for an async entry a context in x22 to
//             resume. Before its slots are filled it is the stub it would have been: its own name
//             back and x21 still zero, or for an async entry a trap. Filled, it reports its name
//             through oslift_missing and throws: x21, or for an async entry x20 with the context
//             resumed, holds an error the runtime reads as a CancellationError with the conformance
//             swift_getWitnessTable makes, which is released as a catch releases it; x0 is zero and
//             a sync caller's x20 is its own. A Tu record the report says throws leads to its
//             entry, or for an orphan, called through, throws the same with its own name
//             (tools/throwprobe catches it from Swift)
//   inserted  with the report, a forwarder that puts a parameter in. Unarmed it is its stub, its
//             own name back; armed by the shipped binder, its target slot holds the function the
//             report names, and called with x0-x8, x20 and sixteen stack words of markers and its
//             target swapped for a spy, it hands the spy the registers and stack words the report's
//             plan says -- from "at" up one, onto the stack from x7, or closing over the one
//             "first" leaves out -- and in x(at) the address of a value its own type's == finds
//             equal to the one its "literal" makes, which the spy takes as the target would and
//             destroys; the spy's result comes back, and a "released" reference reaches the
//             release slot, a spy too (tools/dropprobe uses what the initialisers make)
//
// The code check runs on a layer written without --zero and with its slots still empty, which is
// the tail's fallback; the reporter check is the path a launch takes once the shim fills them.
// Only the gap's lines are checked, so a run can be handed the records alone
// (tools/recordprobe/run.py does).
//
//   trylayer <dylib> [coverage.json [libs.txt [pack]]] < gap.txt
//
// libs.txt is the app's libraries, as mklayer's --libs: a built result's type is in one, or in the
// pack, which needs the stand-in libraries' search paths to open (OSLIFT_PROBE_ENV=pack). Built with
// the shipped binder, shim/layer_binds.c, and the pack's helpers, shim/layer_helpers.c, against
// libswiftCore; and for a frozen stand-in to have its real size, shim/frozen_witnesses.c.
#include <dlfcn.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

enum kind { K_CODE, K_DATA, K_TU, K_NULL, K_OBJC, K_REPORTER, K_TYPED, K_DEFINED, K_ACCESSOR,
            K_FWD, K_REGFORM, K_CONFORM, K_CLASS, K_CVAR, K_OPAQUE, K_OPAQUE_FN, K_THROW,
            K_ENUM, K_INSERT, K_COUNT };

// shim/layer_binds.c, which ships in the pack and is compiled into this too.
void oslift_fill_binds(const void *table);

static const char *NULL_SUF[] = { "Tq", "Tl", "Tn", NULL };
static const char *DATA_SUF[] = { "QOMQ", "vpMV", "MV", "MQ", "WC", "Mn", "Mp", "Mc", "MD",
                                  "ML", "WP", "Wa", "Tu", "Tb", "Tn", "N", NULL };
static const char *CODE_SUF[] = { "Ts5", "Ma", "Tj", "fC", "fD", "FZ", "vg", "vs", "ig",
                                  "vM", "iM", "is", "vr", "ir", "vw", "vW", "au", "lu", "fc",
                                  "fd", "fi", "fP", "fE", "fe", "Mu", "TW", "TE", "F", "Z", NULL };

// The layer's bind table, as shim/layer_binds.c reads it.
#define BIND_IMAGE_RELATIVE 0u
#define BIND_DLSYM 1u
struct bind { uint32_t slot, kind, arg; };
struct bind_table { uint32_t count, strings_offset; };

static const char *reached_sync, *reached_async;
static long report_sync(const char *sym) { reached_sync = sym; return 0; }
static void report_async(const char *sym) { reached_async = sym; }

// shim/layer_helpers.c, compiled in: the pack's helper a built result's stub calls, which reports
// the stub's name through the pack's oslift_missing -- here this harness's reporter.
void *oslift_default_value(void *plan, void *result, const char *sym);
// shim/frozen_witnesses.c, compiled in: a frozen stand-in's witnesses from its field table.
int oslift_frozen_layout(void *type, const void *table);
long oslift_missing(const char *sym) { return report_sync(sym); }

// The pack, opened on its own where it is given: a built result's type can be one it compiles,
// whose descriptor only its handle answers for.
static void *pack;

static int ends(const char *s, const char *suf) {
	size_t ls = strlen(s), lf = strlen(suf);
	return ls >= lf && !strcmp(s + ls - lf, suf);
}
static int any_ends(const char *s, const char **l) {
	for (; *l; l++) if (ends(s, *l)) return 1;
	return 0;
}
static enum kind classify(const char *s) {
	if (!strncmp(s, "_OBJC_CLASS_$_", 14) || !strncmp(s, "_OBJC_METACLASS_$_", 18)) return K_OBJC;
	if (strncmp(s, "_$s", 3) && strncmp(s, "_$S", 3)) return K_CODE;
	if (any_ends(s, NULL_SUF)) return K_NULL;
	if (ends(s, "Tu")) return K_TU;
	if (any_ends(s, DATA_SUF)) return K_DATA;
	if (any_ends(s, CODE_SUF)) return K_CODE;
	return K_DATA;
}

// Writes the probe's own reporters into the slots the layer names them by, the pack's helper for a
// built result into its own, and every other dlsym slot and every address in the layer as
// shim/layer_binds.c would -- a class stand-in's records among them, whose instance a built result
// is -- a name neither this process nor the pack has leaving its slot as it was, as the filler
// does, where a bind before it names the fallback. Returns how many reporters.
static int fill_reporters(void *h) {
	const struct bind_table *tbl = dlsym(h, "oslift_layer_binds");
	Dl_info info;
	if (!tbl || !dladdr(tbl, &info) || !info.dli_fbase) return 0;
	const struct bind *b = (const void *)(tbl + 1);
	const char *strs = (const char *)tbl + tbl->strings_offset;
	int filled = 0;
	for (uint32_t i = 0; i < tbl->count; i++) {
		void **slot = (void **)(void *)((char *)info.dli_fbase + b[i].slot);
		if (b[i].kind == BIND_IMAGE_RELATIVE) *slot = (char *)info.dli_fbase + b[i].arg;
		// A frozen stand-in laid out as shim/layer_binds.c lays it out: the empty tuple's witnesses
		// first, then its own from its field table (shim/frozen_witnesses.c, compiled in).
		if (b[i].kind == 5u) {                                   // BIND_FROZEN_LAYOUT
			void *empty = dlsym(RTLD_DEFAULT, "$sytWV");
			if (empty) *slot = empty;
			if (empty) oslift_frozen_layout(slot + 1, (char *)info.dli_fbase + b[i].arg);
		}
		if (b[i].kind != BIND_DLSYM) continue;
		const char *name = strs + b[i].arg;
		if (!strcmp(name, "oslift_missing")) { *slot = (void *)report_sync; filled++; }
		else if (!strcmp(name, "oslift_missing_async")) { *slot = (void *)report_async; filled++; }
		else if (!strcmp(name, "oslift_default_value")) *slot = (void *)oslift_default_value;
		else {
			void *found = dlsym(RTLD_DEFAULT, name);
			if (!found && pack) found = dlsym(pack, name);
			if (found) *slot = found;
		}
	}
	return filled;
}

// A field of mklayer's report for `sym` -- a string's contents or a number's digits -- or "" when
// there is no report, no such line or no such field. The report puts one symbol on a line as
// `  "<name>": {"outcome": "<outcome>", ...}`.
static void field_in(FILE *report, const char *sym, const char *key, char *out, size_t cap) {
	out[0] = 0;
	if (!report) return;
	rewind(report);
	char line[16384], want[64];
	size_t n = strlen(sym);
	snprintf(want, sizeof want, "\"%s\": ", key);
	while (fgets(line, sizeof line, report)) {
		const char *q = strchr(line, '"');
		if (!q || strncmp(q + 1, sym, n) || q[1 + n] != '"') continue;
		const char *o = strstr(q + 2 + n, want);
		if (!o) return;
		o += strlen(want);
		if (*o == '"') o++;
		size_t len = strcspn(o, "\",}");
		snprintf(out, cap, "%.*s", (int)(len < cap ? len : cap - 1), o);
		return;
	}
}

static void outcome_in(FILE *report, const char *sym, char *out, size_t cap) {
	field_in(report, sym, "outcome", out, cap);
}

// The check that fits what the report says a symbol became, or trylayer's own reading of the name
// when there is no report. A report is what lets this check a real layer -- one built against the
// pack, with stand-ins -- rather than only the plain one whose kinds the name alone decides.
static enum kind kind_for(FILE *report, const char *sym) {
	char o[64];
	outcome_in(report, sym, o, sizeof o);
	if (!*o) return classify(sym);
	if (!strcmp(o, "pack") || !strcmp(o, "null")) return K_NULL;
	if (!strcmp(o, "objc-nil")) return K_OBJC;
	if (!strcmp(o, "zero-data")) return K_DATA;
	if (!strcmp(o, "asyncptr")) return K_TU;
	if (!strcmp(o, "standin"))
		return ends(sym, "CMa") ? K_CLASS : ends(sym, "Ma") ? K_ACCESSOR
		       : ends(sym, "OMn") ? K_ENUM : K_DEFINED;
	if (!strcmp(o, "shuffle") || !strcmp(o, "rotate")) return K_FWD;
	if (!strcmp(o, "register-form")) return K_REGFORM;
	if (!strcmp(o, "conformance")) return ends(sym, "Mc") ? K_CONFORM : K_DEFINED;
	// What a check of a descriptor or member answered with self needs, the report says where it
	// was written by an mklayer that says it.
	if (!strcmp(o, "opaque-self")) {
		char where[32];
		field_in(report, sym, ends(sym, "QOMQ") ? "protocol" : "metadata", where, sizeof where);
		if (!*where && !ends(sym, "QOMQ")) field_in(report, sym, "type", where, sizeof where);
		return !*where ? K_DEFINED : ends(sym, "QOMQ") ? K_OPAQUE : K_OPAQUE_FN;
	}
	// A C variable's default is data, which the report says by its size or its own name; a Swift
	// function's own name is a stub's, which hands back the string.
	char size[16];
	field_in(report, sym, "variable", size, sizeof size);
	if ((!strcmp(o, "default:own-name") && strncmp(sym, "_$s", 3)) || *size) return K_CVAR;
	if (!strcmp(o, "default:error")) return K_THROW;
	if (!strcmp(o, "insert-parameter")) return K_INSERT;
	if (!strncmp(o, "default:", 8) || !strcmp(o, "stub-report") || !strcmp(o, "stub-abort"))
		return K_CODE;
	// A re-export, a record, or code of its own that is called with arguments this has none of:
	// an alias, a protocol, an opaque result, a conformance's witness table, a memberwise
	// initialiser, a forwarder without an Optional, a type answered as another -- whose access
	// function and conformances tools/tabprobe calls. That it is defined is what can be checked here.
	return K_DEFINED;
}

// ---- records ----

// Two words back from a call: a MetadataResponse, a String, a type's name.
struct two_words { uint64_t a, b; };

// A Swift call from C: x0-x3, self in x20, the indirect result in x8 and the error in x21, which a
// C prototype has no way to give; x0, x1 and the error after.
struct swift_call {
	const void *fn;
	uint64_t x[4];
	const void *self;
	void *result;
	uint64_t error;
	uint64_t r0, r1, error_out;
};

__attribute__((naked)) static void swift_call(struct swift_call *c) {
	__asm__("stp x29, x30, [sp, #-48]!\n"
	        "mov x29, sp\n"
	        "stp x19, x20, [sp, #16]\n"
	        "stp x21, x22, [sp, #32]\n"
	        "mov x19, x0\n"
	        "ldp x0, x1, [x19, #8]\n"
	        "ldp x2, x3, [x19, #24]\n"
	        "ldr x20, [x19, #40]\n"
	        "ldr x8, [x19, #48]\n"
	        "ldr x21, [x19, #56]\n"
	        "ldr x16, [x19]\n"
	        "blr x16\n"
	        "stp x0, x1, [x19, #64]\n"
	        "str x21, [x19, #80]\n"
	        "ldp x21, x22, [sp, #32]\n"
	        "ldp x19, x20, [sp, #16]\n"
	        "ldp x29, x30, [sp], #48\n"
	        "ret\n");
}

static uint64_t call_swift(const void *fn, uint64_t x0, uint64_t x1, uint64_t x2, uint64_t x3,
                           const void *self, void *result, uint64_t *error, uint64_t *r1) {
	struct swift_call c = { fn, { x0, x1, x2, x3 }, self, result, 0, 0, 0, 0 };
	swift_call(&c);
	if (error) *error = c.error_out;
	if (r1) *r1 = c.r1;
	return c.r0;
}

// A relative pointer, and one whose low bit says the target is a slot holding it.
static const void *rel(const int32_t *field) {
	return *field ? (const char *)field + *field : NULL;
}
static const void *rel_indirect(const int32_t *field) {
	int32_t o = *field;
	if (!o) return NULL;
	const char *p = (const char *)field + (o & ~1);
	return (o & 1) ? *(const void *const *)p : p;
}

struct runtime {
	const void *(*get_witness_table)(const void *, const void *, const void *const *);
	const void *(*conforms_to)(const void *, const void *);
	struct two_words (*type_name)(const void *, int);
	void *(*alloc_object)(const void *, size_t, size_t);
	void (*release)(void *);
	const void *(*cast_class)(const void *, const void *);
	const void *(*object_class)(const void *);
	struct two_words (*optional_of)(uintptr_t, const void *);
	const void *equatable, *hashable, *comparable, *encodable, *decodable, *describable,
	           *debug_describable, *identifiable, *case_iterable, *int_type, *empty_array;
};

static int runtime_load(struct runtime *rt) {
	rt->get_witness_table = dlsym(RTLD_DEFAULT, "swift_getWitnessTable");
	rt->conforms_to = dlsym(RTLD_DEFAULT, "swift_conformsToProtocol");
	rt->type_name = dlsym(RTLD_DEFAULT, "swift_getTypeName");
	rt->alloc_object = dlsym(RTLD_DEFAULT, "swift_allocObject");
	rt->release = dlsym(RTLD_DEFAULT, "swift_release");
	rt->cast_class = dlsym(RTLD_DEFAULT, "swift_dynamicCastClass");
	rt->object_class = dlsym(RTLD_DEFAULT, "object_getClass");
	rt->optional_of = dlsym(RTLD_DEFAULT, "$sSqMa");
	rt->equatable = dlsym(RTLD_DEFAULT, "$sSQMp");
	rt->hashable = dlsym(RTLD_DEFAULT, "$sSHMp");
	rt->comparable = dlsym(RTLD_DEFAULT, "$sSLMp");
	rt->encodable = dlsym(RTLD_DEFAULT, "$sSEMp");
	rt->decodable = dlsym(RTLD_DEFAULT, "$sSeMp");
	rt->describable = dlsym(RTLD_DEFAULT, "$ss23CustomStringConvertibleMp");
	rt->debug_describable = dlsym(RTLD_DEFAULT, "$ss28CustomDebugStringConvertibleMp");
	rt->identifiable = dlsym(RTLD_DEFAULT, "$ss12IdentifiableMp");
	rt->case_iterable = dlsym(RTLD_DEFAULT, "$ss12CaseIterableMp");
	rt->int_type = dlsym(RTLD_DEFAULT, "$sSiN");
	rt->empty_array = dlsym(RTLD_DEFAULT, "_swiftEmptyArrayStorage");
	return rt->get_witness_table && rt->conforms_to && rt->type_name && rt->alloc_object &&
	       rt->release && rt->cast_class && rt->object_class && rt->optional_of;
}

// A type's size, from its value witnesses: the word after the eight functions.
static size_t type_size(const void *md) {
	const uint64_t *vwt = ((const uint64_t *const *)md)[-1];
	return (size_t)vwt[8];
}

// ---- the requirements of an option set, a raw value and a mirror ----

// The word a requirement's witness is in, by its descriptor's name: 1 + its index among the
// protocol's requirements, after the generic signature. 0 where the protocol has no such one.
static unsigned req_word(const void *proto, const char *name) {
	const uint32_t *p = proto, *reqs = p + 6 + 3 * p[3], *r = dlsym(RTLD_DEFAULT, name);
	if (!r || r < reqs || r >= reqs + 2 * p[4]) return 0;
	return 1 + (unsigned)((r - reqs) / 2);
}

static const uint64_t *witness_words(const void *md) { return ((const uint64_t *const *)md)[-1]; }

// Whether the Optional of `md` at `buf` holds a value, by md's own getEnumTagSinglePayload.
static int optional_some(const void *md, const void *buf) {
	unsigned (*tag)(const void *, unsigned, const void *) =
	    (unsigned (*)(const void *, unsigned, const void *))witness_words(md)[6];
	return tag(buf, 1, md) == 0;
}

static void fill(unsigned char *b, size_t n, unsigned char v) { memset(b, v, n); }
static int all(const unsigned char *b, size_t n, unsigned char v) {
	for (size_t k = 0; k < n; k++) if (b[k] != v) return 0;
	return 1;
}

// The RawValue a RawRepresentable table says, through the runtime's lookup of its one
// associated type -- the first requirement of that kind, from RawRepresentable's requirement base.
static const void *raw_value_type(const void *raw_rep, const void *md, const void *const *wt) {
	struct two_words (*assoc)(uintptr_t, const void *const *, const void *, const void *,
	                          const void *) = dlsym(RTLD_DEFAULT, "swift_getAssociatedTypeWitness");
	const uint32_t *p = raw_rep, *reqs = p + 6 + 3 * p[3];
	const void *base = dlsym(RTLD_DEFAULT, "$sSYTL");
	for (uint32_t k = 0; assoc && base && k < p[4]; k++)
		if ((reqs[2 * k] & 0xf) == 7)
			return (const void *)(uintptr_t)assoc(0, wt, md, base, reqs + 2 * k).a;
	return NULL;
}

// RawRepresentable: rawValue is the raw value's zeros, the empty String, or -- for an option set
// laid out as its raw value -- self's bytes, nothing written past it; init?(rawValue:) is nil, or
// a value of the raw value's bytes, and takes a String it is handed.
static int raw_behaves(const void *raw_rep, const void *md, const void *const *wt, const char **why) {
	const void *raw = raw_value_type(raw_rep, md, wt);
	unsigned get = req_word(raw_rep, "$sSY8rawValue03RawB0QzvgTq");
	unsigned make = req_word(raw_rep, "$sSY8rawValuexSg03RawB0Qz_tcfCTq");
	*why = "no RawValue, or no rawValue or init(rawValue:) word";
	if (!raw || !get || !make || !wt[get] || !wt[make]) return 0;
	size_t rsize = type_size(raw), size = type_size(md);
	int string = raw == dlsym(RTLD_DEFAULT, "$sSSN");
	unsigned char self[64] = {0}, out[64], arg[64] = {0};
	*why = "a raw value or a value larger than the probe's buffers";
	if (rsize + 1 > sizeof out || size + 2 > sizeof out) return 0;
	fill(out, sizeof out, 0xa5);
	call_swift(wt[get], (uint64_t)md, (uint64_t)wt, 0, 0, self, out, NULL, NULL);
	*why = "rawValue is not the empty String";
	if (string && (((uint64_t *)out)[0] != 0 || ((uint64_t *)out)[1] != 0xe000000000000000ull))
		return 0;
	*why = "rawValue is not zeros, or wrote past the raw value";
	if (!string && (!all(out, rsize, 0) || out[rsize] != 0xa5)) return 0;
	if (string) ((uint64_t *)arg)[1] = 0xe000000000000000ull;
	fill(out, sizeof out, 0xa5);
	call_swift(wt[make], (uint64_t)arg, (uint64_t)md, (uint64_t)wt, 0, md, out, NULL, NULL);
	*why = "init?(rawValue:) made a value of other bytes than its raw value's";
	if (optional_some(md, out) && !all(out, size, 0)) return 0;
	return 1;
}

// OptionSet: init(rawValue:) and rawValue through its RawRepresentable base round-trip a raw value
// of 0x5a bytes where the stand-in is laid out as its raw value, and give zeros where it has no
// bytes; init?(rawValue:) of an option set is never nil.
static int option_set_behaves(const void *option_set, const void *raw_rep, const void *md,
                              const void *const *wt, const char **why) {
	unsigned make = req_word(option_set, "$ss9OptionSetP8rawValuex03RawD0Qz_tcfCTq");
	unsigned base = req_word(option_set, "$ss9OptionSetPSYTb");
	*why = "no init(rawValue:) or RawRepresentable word";
	if (!make || !base || !wt[make] || !wt[base]) return 0;
	const void *const *raw_wt = wt[base];
	const void *raw = raw_value_type(raw_rep, md, raw_wt);
	unsigned get = req_word(raw_rep, "$sSY8rawValue03RawB0QzvgTq");
	unsigned maybe = req_word(raw_rep, "$sSY8rawValuexSg03RawB0Qz_tcfCTq");
	*why = "the base table has no RawValue or rawValue";
	if (!raw || !get || !raw_wt[get] || !maybe) return 0;
	size_t rsize = type_size(raw), size = type_size(md);
	unsigned char in[16], value[16], back[17];
	*why = "a raw value larger than 8 bytes, or a value that is not it";
	if (rsize > 8 || (size && size != rsize)) return 0;
	fill(in, sizeof in, 0x5a);
	fill(value, sizeof value, 0xa5);
	call_swift(wt[make], (uint64_t)in, (uint64_t)md, (uint64_t)wt, 0, md, value, NULL, NULL);
	*why = "init(rawValue:) did not make the raw value's bytes, or wrote past them";
	if (!all(value, size, 0x5a) || value[size] != 0xa5) return 0;
	fill(back, sizeof back, 0xa5);
	call_swift(raw_wt[get], (uint64_t)md, (uint64_t)raw_wt, 0, 0, value, back, NULL, NULL);
	*why = "rawValue of init(rawValue:) is not the raw value it was made from (or zeros)";
	if (!all(back, rsize, size ? 0x5a : 0) || back[rsize] != 0xa5) return 0;
	fill(back, sizeof back, 0xa5);
	call_swift(raw_wt[maybe], (uint64_t)in, (uint64_t)md, (uint64_t)raw_wt, 0, md, back, NULL, NULL);
	*why = "init?(rawValue:) of an option set is nil";
	return optional_some(md, back);
}

// SetAlgebra of an option set, on the bits of every byte: a = 0x05 and b = 0x03 give union 0x07,
// intersection 0x01 and symmetric difference 0x06; contains, insert, remove and update add and take
// out bits as OptionSet's own extension does; init() and the runtime's isEmpty agree. A stand-in
// with no bytes is the empty set, which contains everything and to which nothing is added.
static int set_behaves(const void *set_algebra, const void *md, const void *const *wt,
                       const char **why) {
	static const char *const names[] = {
	    "$ss10SetAlgebraPxycfCTq", "$ss10SetAlgebraP8containsySb7ElementQzFTq",
	    "$ss10SetAlgebraP5unionyxxnFTq", "$ss10SetAlgebraP12intersectionyxxFTq",
	    "$ss10SetAlgebraP19symmetricDifferenceyxxnFTq",
	    "$ss10SetAlgebraP6insertySb8inserted_7ElementQz17memberAfterInserttAFnFTq",
	    "$ss10SetAlgebraP6removey7ElementQzSgAEFTq",
	    "$ss10SetAlgebraP6update4with7ElementQzSgAFn_tFTq", "$ss10SetAlgebraP9formUnionyyxnFTq",
	    "$ss10SetAlgebraP7isEmptySbvgTq" };
	enum { INIT, CONTAINS, UNION, INTERSECTION, XOR, INSERT, REMOVE, UPDATE, FORM_UNION, IS_EMPTY,
	       N };
	const void *fn[N];
	*why = "a SetAlgebra requirement without a word";
	for (unsigned k = 0; k < N; k++) {
		unsigned w = req_word(set_algebra, names[k]);
		if (!w || !(fn[k] = wt[w])) return 0;
	}
	size_t n = type_size(md);
	*why = "an option set of more than 8 bytes";
	if (n > 8) return 0;
	unsigned char a[16], b[16], m[16], out[24];
	uint64_t U = (uint64_t)md, W = (uint64_t)wt;
	fill(out, sizeof out, 0xa5);
	call_swift(fn[INIT], U, W, 0, 0, md, out, NULL, NULL);
	*why = "init() is not zeros, or isEmpty of it is false";
	if (!all(out, n, 0) || out[n] != 0xa5 || !(call_swift(fn[IS_EMPTY], U, W, 0, 0, out, NULL,
	                                                       NULL, NULL) & 1))
		return 0;
	static const struct { unsigned op; unsigned char want; } binary[] = {
	    { UNION, 0x07 }, { INTERSECTION, 0x01 }, { XOR, 0x06 } };
	for (unsigned k = 0; k < 3; k++) {
		fill(a, n, 0x05), fill(b, n, 0x03), fill(out, sizeof out, 0xa5);
		call_swift(fn[binary[k].op], (uint64_t)b, U, W, 0, a, out, NULL, NULL);
		*why = "union, intersection or symmetricDifference is not the bits' or, and, xor";
		if (!all(out, n, binary[k].want) || out[n] != 0xa5 || !all(a, n, 0x05)) return 0;
	}
	fill(a, n, 0x05), fill(m, n, 0x01);
	*why = "contains of bits self has is false";
	if (!(call_swift(fn[CONTAINS], (uint64_t)m, U, W, 0, a, NULL, NULL, NULL) & 1)) return 0;
	fill(m, n, 0x08);
	*why = "contains of a bit self lacks is true";
	if ((call_swift(fn[CONTAINS], (uint64_t)m, U, W, 0, a, NULL, NULL, NULL) & 1) != !n) return 0;
	fill(out, sizeof out, 0xa5);
	uint64_t added = call_swift(fn[INSERT], (uint64_t)out, (uint64_t)m, U, W, a, NULL, NULL, NULL);
	*why = "insert of a new bit did not add it, say so and hand it back";
	if ((added & 1) != !!n || !all(a, n, 0x0d) || !all(out, n, 0x08) || out[n] != 0xa5) return 0;
	added = call_swift(fn[INSERT], (uint64_t)out, (uint64_t)m, U, W, a, NULL, NULL, NULL);
	*why = "insert of a bit self has says it was new";
	if (added & 1) return 0;
	fill(m, n, 0x01), fill(out, sizeof out, 0xa5);
	call_swift(fn[REMOVE], (uint64_t)m, U, W, 0, a, out, NULL, NULL);
	*why = "remove of a bit self has did not hand it back and take it out";
	if (optional_some(md, out) != !!n || !all(out, n, 0x01) || !all(a, n, 0x0c)) return 0;
	fill(m, n, 0x02), fill(out, sizeof out, 0xa5);
	call_swift(fn[REMOVE], (uint64_t)m, U, W, 0, a, out, NULL, NULL);
	*why = "remove of a bit self lacks is not nil";
	if (optional_some(md, out) || !all(a, n, 0x0c)) return 0;
	fill(m, n, 0x05), fill(out, sizeof out, 0xa5);
	call_swift(fn[UPDATE], (uint64_t)m, U, W, 0, a, out, NULL, NULL);
	*why = "update(with:) did not add the member and hand back the bits in common";
	if (optional_some(md, out) != !!n || !all(out, n, 0x04) || !all(a, n, 0x0d)) return 0;
	fill(b, n, 0x30);
	call_swift(fn[FORM_UNION], (uint64_t)b, U, W, 0, a, NULL, NULL, NULL);
	*why = "formUnion did not add the other's bits to self";
	if (!all(a, n, 0x3d)) return 0;
	return 1;
}

// ExpressibleByArrayLiteral of an option set: its elements' bits together. The array is laid out
// as the runtime lays one out -- the header, the count at 16, the elements from 32 a stride apart
// -- with the empty array's own header, which is immortal, so the release the witness owes it
// does nothing.
static int array_literal_behaves(const struct runtime *rt, const void *array_literal,
                                 const void *md, const void *const *wt, const char **why) {
	unsigned make = req_word(array_literal,
	                         "$ss25ExpressibleByArrayLiteralP05arrayD0x0cD7ElementQzd_tcfCTq");
	*why = "no init(arrayLiteral:) word";
	if (!make || !wt[make] || !rt->empty_array) return 0;
	size_t n = type_size(md), stride = (size_t)witness_words(md)[9];
	*why = "an element of more than 8 bytes";
	if (n > 8 || stride > 8) return 0;
	uint64_t storage[4 + 3] = {0};
	memcpy(storage, rt->empty_array, 16);
	storage[2] = 3;
	storage[3] = 3 << 1;
	unsigned char *el = (unsigned char *)&storage[4];
	static const unsigned char bits[3] = { 0x01, 0x02, 0x08 };
	for (unsigned k = 0; k < 3; k++) memset(el + k * stride, bits[k], n);
	unsigned char out[16];
	fill(out, sizeof out, 0xa5);
	call_swift(wt[make], (uint64_t)storage, (uint64_t)md, (uint64_t)wt, 0, md, out, NULL, NULL);
	*why = "init(arrayLiteral:) is not its elements' bits together";
	return all(out, n, 0x0b) && out[n] == 0xa5;
}

// CustomReflectable: customMirror is a mirror of the value's own type, with no display style.
static int mirror_behaves(const void *md, const void *const *wt, const void *reflectable,
                          const char **why) {
	struct two_words (*mirror_type)(uintptr_t) = dlsym(RTLD_DEFAULT, "$ss6MirrorVMa");
	struct two_words (*style_type)(uintptr_t) = dlsym(RTLD_DEFAULT, "$ss6MirrorV12DisplayStyleOMa");
	const void *subject = dlsym(RTLD_DEFAULT, "$ss6MirrorV11subjectTypeypXpvg");
	const void *style = dlsym(RTLD_DEFAULT, "$ss6MirrorV12displayStyleAB07DisplayC0OSgvg");
	unsigned get = req_word(reflectable, "$ss17CustomReflectableP12customMirrors0D0VvgTq");
	*why = "no customMirror word, or Mirror's metadata or getters";
	if (!get || !wt[get] || !mirror_type || !style_type || !subject || !style) return 0;
	const void *mirror_md = (const void *)(uintptr_t)mirror_type(0).a;
	const void *style_md = (const void *)(uintptr_t)style_type(0).a;
	size_t size = type_size(mirror_md);
	unsigned char self[64] = {0}, buf[256], opt[16];
	*why = "a Mirror larger than the probe's buffer";
	if (size > sizeof buf || type_size(md) > sizeof self) return 0;
	call_swift(wt[get], (uint64_t)md, (uint64_t)wt, 0, 0, self, buf, NULL, NULL);
	*why = "the mirror's subjectType is not the value's type";
	if (call_swift(subject, 0, 0, 0, 0, buf, NULL, NULL, NULL) != (uint64_t)md) return 0;
	call_swift(style, 0, 0, 0, 0, buf, opt, NULL, NULL);
	*why = "the mirror has a display style";
	if (optional_some(style_md, opt)) return 0;
	void (*destroy)(void *, const void *) = (void (*)(void *, const void *))witness_words(mirror_md)[1];
	destroy(buf, mirror_md);
	return 1;
}

// Whether the requirements of a table for `md` behave, by the protocol it is for; `why` says
// which did not.
static int requirements_behave(const struct runtime *rt, const void *proto, const void *md,
                               const void *const *wt, const char **why) {
	unsigned char a[256] = {0}, b[256] = {0}, out[256];
	size_t size = type_size(md);
	uint64_t error = 0, r1 = 0;
	if (size > sizeof a) { *why = "a value larger than the probe's buffers"; return 0; }
	static const void *raw_rep, *option_set, *set_algebra, *array_literal, *reflectable;
	if (!raw_rep) {
		raw_rep = dlsym(RTLD_DEFAULT, "$sSYMp");
		option_set = dlsym(RTLD_DEFAULT, "$ss9OptionSetMp");
		set_algebra = dlsym(RTLD_DEFAULT, "$ss10SetAlgebraMp");
		array_literal = dlsym(RTLD_DEFAULT, "$ss25ExpressibleByArrayLiteralMp");
		reflectable = dlsym(RTLD_DEFAULT, "$ss17CustomReflectableMp");
	}
	if (proto == raw_rep) return raw_behaves(raw_rep, md, wt, why);
	if (proto == option_set) return option_set_behaves(option_set, raw_rep, md, wt, why);
	if (proto == set_algebra) return set_behaves(set_algebra, md, wt, why);
	if (proto == array_literal) return array_literal_behaves(rt, array_literal, md, wt, why);
	if (proto == reflectable) return mirror_behaves(md, wt, reflectable, why);
	if (proto == rt->equatable) {
		*why = "== of two equal values is not true";
		if (!(call_swift(wt[1], (uint64_t)a, (uint64_t)b, (uint64_t)md, (uint64_t)wt, md, NULL,
		                 NULL, NULL) & 1)) return 0;
		if (size) {
			b[0] = 1;
			*why = "== of two values with different bytes is true";
			if (call_swift(wt[1], (uint64_t)a, (uint64_t)b, (uint64_t)md, (uint64_t)wt, md, NULL,
			               NULL, NULL) & 1) return 0;
		}
	} else if (proto == rt->hashable) {
		*why = "the base protocol is not the type's own Equatable table";
		if (wt[1] != rt->conforms_to(md, rt->equatable)) return 0;
		*why = "two equal values hash differently";
		uint64_t h1 = call_swift(wt[2], (uint64_t)md, (uint64_t)wt, 0, 0, a, NULL, NULL, NULL);
		uint64_t h2 = call_swift(wt[2], (uint64_t)md, (uint64_t)wt, 0, 0, b, NULL, NULL, NULL);
		if (h1 != h2) return 0;
		*why = "_rawHashValue(seed:) has no default";
		if (!wt[4]) return 0;
		call_swift(wt[4], 7, (uint64_t)md, (uint64_t)wt, 0, a, NULL, NULL, NULL);
	} else if (proto == rt->comparable) {
		*why = "< of two equal values is true, or <= false";
		if (call_swift(wt[2], (uint64_t)a, (uint64_t)b, (uint64_t)md, (uint64_t)wt, md, NULL, NULL,
		               NULL) & 1) return 0;
		if (!(call_swift(wt[3], (uint64_t)a, (uint64_t)b, (uint64_t)md, (uint64_t)wt, md, NULL,
		                 NULL, NULL) & 1)) return 0;
	} else if (proto == rt->encodable) {
		*why = "encode(to:) threw";
		call_swift(wt[1], 0, (uint64_t)md, (uint64_t)wt, 0, a, NULL, &error, NULL);
		if (error) return 0;
	} else if (proto == rt->decodable) {
		// A decoder of Int, inline in the existential: its destroy witness does nothing.
		uint64_t decoder[5] = { 42, 0, 0, (uint64_t)rt->int_type, 0 };
		memset(out, 0xa5, sizeof out);
		*why = "init(from:) threw, or left a byte that is not zero";
		call_swift(wt[1], (uint64_t)decoder, (uint64_t)md, (uint64_t)wt, 0, md, out, &error, NULL);
		if (error) return 0;
		for (size_t k = 0; k < size; k++) if (out[k]) return 0;
		if (size < sizeof out && out[size] != 0xa5) return 0;
	} else if (proto == rt->describable || proto == rt->debug_describable) {
		*why = "the description is not the empty string";
		uint64_t w0 = call_swift(wt[1], (uint64_t)md, (uint64_t)wt, 0, 0, a, NULL, NULL, &r1);
		if (w0 != 0 || r1 != 0xe000000000000000ull) return 0;
	} else if (proto == rt->identifiable) {
		*why = "id did not copy the value";
		memset(out, 0xa5, sizeof out);
		call_swift(wt[3], (uint64_t)md, (uint64_t)wt, 0, 0, a, out, NULL, NULL);
		if (size && memcmp(out, a, size)) return 0;
	} else if (proto == rt->case_iterable) {
		*why = "allCases is not the empty array";
		const void *cases = NULL;
		call_swift(wt[3], (uint64_t)md, (uint64_t)wt, 0, 0, md, &cases, NULL, NULL);
		if (cases != rt->empty_array) return 0;
	} else {
		// A donor's table, or one this probe has no call for: every word a requirement filled --
		// but for a protocol the layer writes, whose methods' words are left empty, the app
		// reaching each through a dispatch thunk that is a stub. Each of its base protocols' words
		// has to be the type's own table for that base, as swift_conformsToProtocol finds it.
		const uint32_t *p = proto, *req = p + 6 + 3 * p[3];
		Dl_info of_proto, of_table;
		int written = dladdr(proto, &of_proto) && dladdr(wt[0], &of_table) &&
		              of_proto.dli_fbase == of_table.dli_fbase;
		for (uint32_t k = 1; k <= p[4]; k++) {
			int base = (req[2 * (k - 1)] & 0xf) == 0;
			*why = "a requirement left empty";
			if (!wt[k] && (!written || base)) return 0;
			if (!written || !base) continue;
			const void *const *table = wt[k];
			*why = "a base protocol's word is not the type's own table for it";
			if (!table[0] || rt->conforms_to(md, rel_indirect((const int32_t *)table[0])) != table)
				return 0;
		}
	}
	return 1;
}

// ---- results a built table writes through x8 ----

// The value witnesses trylayer calls of a built result's type, and an enum's getEnumTag,
// destructiveProjectEnumData and destructiveInjectEnumTag after them, as a struct where
// witness_words gives the words.
struct witnesses {
	void *initialize_buffer_with_copy;
	void (*destroy)(void *object, const void *type);
	void *(*initialize_with_copy)(void *dest, void *src, const void *type);
	void *assign_with_copy, *initialize_with_take, *assign_with_take;
	unsigned (*get_enum_tag_single_payload)(const void *value, unsigned empty, const void *type);
	void (*store_enum_tag_single_payload)(void *value, unsigned which, unsigned empty,
	                                      const void *type);
	uint64_t size, stride;
	uint32_t flags, extra_inhabitants;
	unsigned (*get_enum_tag)(const void *value, const void *type);
	void (*destructive_project_enum_data)(void *value, const void *type);
	void (*destructive_inject_enum_tag)(void *value, unsigned tag, const void *type);
};

static const struct witnesses *built_witnesses(const void *md) {
	return ((const struct witnesses *const *)md)[-1];
}

// A witness called as swiftc calls one whose result is abstract to its caller: x0-x7 as given,
// junk here, the result's buffer in x8, self in x20 and x21 zero, the swifterror register a
// throwing one leaves alone where it does not throw; x20 and x21 as it left them.
struct witness_call { const void *fn; uint64_t x[8]; void *result; uint64_t x20, x21; };

__attribute__((naked)) static void witness_call(struct witness_call *c) {
	__asm__("stp x29, x30, [sp, #-48]!\n"
	        "mov x29, sp\n"
	        "stp x19, x20, [sp, #16]\n"
	        "stp x21, x22, [sp, #32]\n"
	        "mov x19, x0\n"
	        "ldp x0, x1, [x19, #8]\n"
	        "ldp x2, x3, [x19, #24]\n"
	        "ldp x4, x5, [x19, #40]\n"
	        "ldp x6, x7, [x19, #56]\n"
	        "ldr x8, [x19, #72]\n"
	        "ldr x20, [x19, #80]\n"
	        "mov x21, #0\n"
	        "ldr x16, [x19]\n"
	        "blr x16\n"
	        "stp x0, x1, [x19, #8]\n"
	        "stp x20, x21, [x19, #80]\n"
	        "ldp x21, x22, [sp, #32]\n"
	        "ldp x19, x20, [sp, #16]\n"
	        "ldp x29, x30, [sp], #48\n"
	        "ret\n");
}

_Static_assert(offsetof(struct witness_call, result) == 72 &&
               offsetof(struct witness_call, x20) == 80 && offsetof(struct witness_call, x21) == 88,
               "witness_call's offsets");

// The type a table answers its associated type at word `word` with, through the runtime's lookup;
// the requirement base is the protocol's first requirement less one.
static const void *associated_type(const void *proto, const void *md, const void *const *wt,
                                   unsigned word) {
	struct two_words (*assoc)(uintptr_t, const void *const *, const void *, const void *,
	                          const void *) = dlsym(RTLD_DEFAULT, "swift_getAssociatedTypeWitness");
	const uint32_t *p = proto, *reqs = p + 6 + 3 * p[3];
	if (!assoc || !word || word > p[4] || (reqs[2 * (word - 1)] & 0xf) != 7) return NULL;
	return (const void *)(uintptr_t)assoc(0, wt, md, reqs - 2, reqs + 2 * (word - 1)).a;
}

// The name of the associated type a requirement signature's parameter is, where it is Self's own
// -- "<length><name><protocol>Qz", the protocol perhaps a symbolic reference, a byte 1 to 0x17 and
// four or 0x18 to 0x1f and eight -- into `out`; 0 for Self, a member of one, or anything else.
static int own_member_name(const char *m, char *out, size_t cap) {
	size_t n = 0;
	int underscore = 0;
	char *end;
	unsigned long nl = strtoul(m, &end, 10);
	if (!nl || nl >= cap || strnlen(end, nl) < nl) return 0;
	for (const char *c = end + nl; *c;) {
		unsigned char b = (unsigned char)*c;
		underscore |= b == '_';
		c += b > 0x1f ? 1 : b <= 0x17 ? 5 : 9;
	}
	while (m[n]) n += (unsigned char)m[n] > 0x1f ? 1 : (unsigned char)m[n] <= 0x17 ? 5 : 9;
	if (n < 2 || strncmp(m + n - 2, "Qz", 2) || underscore) return 0;
	snprintf(out, cap, "%.*s", (int)nl, end);
	return 1;
}

// Whether every associated type of the table resolves, and every associated conformance of one of
// Self's own associated types is a table of that type for that protocol, as the runtime hands them
// to generic code (swift_getAssociatedTypeWitness, swift_getAssociatedConformanceWitness): the
// k-th conformance requirement of the signature on something other than Self is the k-th
// associated conformance.
static int associated_ok(const void *proto, const void *md, const void *const *wt,
                         const char **why) {
	const void *(*conformance_of)(const void *const *, const void *, const void *, const void *,
	                              const void *) =
	    dlsym(RTLD_DEFAULT, "swift_getAssociatedConformanceWitness");
	const uint32_t *p = proto, *sig = p + 6, *reqs = p + 6 + 3 * p[3];
	const char *names = rel((const int32_t *)(p + 5));
	unsigned nconf = 0;
	for (unsigned j = 0; j < p[4]; j++) {
		unsigned kind = reqs[2 * j] & 0xf;
		*why = "an associated type of the table does not resolve";
		if (kind == 7 && !associated_type(proto, md, wt, j + 1)) return 0;
		if (kind != 8) continue;
		// The signature's next conformance requirement on something other than Self.
		const uint32_t *g = NULL;
		for (unsigned k = 0, seen = 0; k < p[3] && !g; k++) {
			const char *param = rel((const int32_t *)(sig + 3 * k + 1));
			if ((sig[3 * k] & 0x1f) || !param || !strcmp(param, "x")) continue;
			if (seen++ == nconf) g = sig + 3 * k;
		}
		nconf++;
		char name[64];
		if (!g || !names || !conformance_of ||
		    !own_member_name(rel((const int32_t *)(g + 1)), name, sizeof name))
			continue;
		// Its associated type's word, by the order of the names.
		unsigned word = 0, at = 0;
		for (const char *c = names; *c && !word;) {
			size_t l = strcspn(c, " ");
			unsigned seven = 0;
			for (unsigned k = 0; k < p[4]; k++)
				if ((reqs[2 * k] & 0xf) == 7 && seven++ == at) {
					if (l == strlen(name) && !strncmp(c, name, l)) word = k + 1;
					break;
				}
			at++;
			c += l + (c[l] == ' ');
		}
		const void *type = word ? associated_type(proto, md, wt, word) : NULL;
		*why = "an associated conformance of the table is no table of its type for its protocol";
		if (!type) return 0;
		const void *const *t = conformance_of(wt, md, type, reqs - 2, reqs + 2 * j);
		// The requirement's protocol: indirect where the low bit is set, Objective-C's the next.
		int32_t o = (int32_t)g[2];
		const char *q = (const char *)(g + 2) + (o & ~3);
		const void *want = o & 2 ? NULL : o & 1 ? *(const void *const *)q : q;
		if (!t || !t[0] || (want && rel_indirect((const int32_t *)t[0]) != want)) return 0;
	}
	return 1;
}

// Whether each result the report says the table builds (its "built": <word>:<of>:<what> each) is
// one: the witness called with junk in x0-x7 and a buffer of 0xaa in x8 has to keep x20 and leave
// x21 zero, and write a value of the type the table itself answers -- the associated type at word
// <of>, or Self -- that is what the report says:
//
//   string               the empty string, the type being String
//   zero                 the type's size of zero bytes, none an extra inhabitant
//   array, set, dict     the runtime's empty one's word, the type an Array, a Set, a Dictionary
//   nothing              nothing, the type having no size
//   nil                  nil of the type's Optional, by its getEnumTagSinglePayload
//   case, fields         its first case without a payload by getEnumTag; a value, copied with
//                        initializeWithCopy and both destroyed
//
// and nothing past it. built_results counts the results called, for the summary.
static unsigned built_results, read_results, async_results;

// One entry of a report's list of results, "<word>:<of>:<what>", <of> "<base>.<word>" for an
// associated type of a base protocol's table -- Collection's Element, Sequence's: read at *at and
// moved past; 0 at the end.
struct result_entry { unsigned word, base, of; char what[16]; };

static int next_entry(char **at, struct result_entry *e) {
	memset(e, 0, sizeof *e);
	if (!**at) return 0;
	e->word = (unsigned)strtoul(*at, at, 10);
	if (**at == ':') e->of = (unsigned)strtoul(*at + 1, at, 10);
	if (**at == '.') {
		e->base = e->of;
		e->of = (unsigned)strtoul(*at + 1, at, 10);
	}
	if (**at == ':') {
		size_t n = strcspn(*at + 1, " ");
		snprintf(e->what, sizeof e->what, "%.*s",
		         (int)(n < sizeof e->what ? n : sizeof e->what - 1), *at + 1);
		*at += 1 + n;
	}
	while (**at == ' ') (*at)++;
	return 1;
}

// The type an entry's value is of, as the table itself resolves it: Self, an associated type of
// the table, or one of a base protocol's table, which the runtime realised into the base's word.
static const void *entry_type(const void *proto, const void *md, const void *const *wt,
                              const struct result_entry *e) {
	if (!e->base) return e->of ? associated_type(proto, md, wt, e->of) : md;
	const void *const *bt = wt[e->base];
	if (!bt || !bt[0]) return NULL;
	return e->of ? associated_type(rel_indirect((const int32_t *)bt[0]), md, bt, e->of) : md;
}

// Whether `buf`, a buffer of 0xaa a witness wrote a value of `type` into, holds what the report
// says (`what`, built_results_ok has the list), and nothing past it -- or, where `limit` is not
// 0, past `limit` bytes, as a read coroutine's 32. A value a read coroutine yields is borrowed:
// a copy of it is taken and destroyed, and it is not.
static int value_ok(const struct runtime *rt, const char *what, const void *type,
                    unsigned char *buf, size_t cap, size_t limit, int borrowed, const char **why) {
	static const char *const empties[][2] = {
		{ "array", "_swiftEmptyArrayStorage" }, { "set", "_swiftEmptySetSingleton" },
		{ "dict", "_swiftEmptyDictionarySingleton" } };
	static const char *const kinds[] = { "Swift.Array<", "Swift.Set<", "Swift.Dictionary<" };
	const struct witnesses *w = built_witnesses(type);
	size_t size = w->size;
	if (!strcmp(what, "nil")) {
		const void *optional = (const void *)(uintptr_t)rt->optional_of(0, type).a;
		*why = "a built result is not nil of the type's Optional";
		if (!optional || w->get_enum_tag_single_payload(buf, 1, type) != 1) return 0;
		size = built_witnesses(optional)->size;
	} else if (!strcmp(what, "string")) {
		*why = "a built String result is not the empty string";
		if (type != dlsym(RTLD_DEFAULT, "$sSSN") || ((uint64_t *)buf)[0] ||
		    ((uint64_t *)buf)[1] != 0xe000000000000000ull)
			return 0;
	} else if (!strcmp(what, "zero")) {
		*why = "a built result is not zeros, or zero is an extra inhabitant of its type";
		for (size_t k = 0; k < size; k++) if (buf[k]) return 0;
		if (w->extra_inhabitants &&
		    w->get_enum_tag_single_payload(buf, w->extra_inhabitants, type) != 0)
			return 0;
	} else if (!strcmp(what, "nothing")) {
		*why = "a built result of a type with a size, or written to";
		if (size) return 0;
	} else if (!strcmp(what, "case")) {
		const uint32_t *td = ((const void *const *)type)[1];
		unsigned payloads = td[5] & 0xffffffu, first = td[6] ? payloads : 0;
		*why = "a built result is not the enum's first case";
		if (!(w->flags & 0x200000u) || w->get_enum_tag(buf, type) != first) return 0;
	} else if (!strcmp(what, "fields")) {
		unsigned char copy[4096];
		w->initialize_with_copy(copy, buf, type);
		w->destroy(copy, type);
		if (!borrowed) w->destroy(buf, type);
	} else {
		int found = 0;
		for (unsigned k = 0; k < 3; k++) {
			if (strcmp(what, empties[k][0])) continue;
			struct two_words name = rt->type_name(type, 1);
			found = name.a && !strncmp((const char *)(uintptr_t)name.a, kinds[k],
			                           strlen(kinds[k])) &&
			        *(void **)buf == dlsym(RTLD_DEFAULT, empties[k][1]);
			size = 8;
			*why = "a built collection is not the runtime's empty one of the type";
			if (!found) return 0;
		}
		*why = "a built result of a kind trylayer does not know";
		if (!found) return 0;
	}
	*why = "a built result wrote past its value";
	for (size_t k = limit ? limit : size; k < cap; k++) if (buf[k] != 0xaa) return 0;
	return 1;
}

static int built_results_ok(const struct runtime *rt, FILE *report, const char *sym,
                            const void *proto, const void *md, const void *const *wt,
                            const char **why) {
	char list[4096];
	field_in(report, sym, "built", list, sizeof list);
	struct result_entry e;
	for (char *at = list; next_entry(&at, &e);) {
		*why = "a built result the report does not say of what";
		const uint32_t *p = proto;
		if (!e.word || e.word > p[4] || !wt[e.word] || !*e.what) return 0;
		const void *type = entry_type(proto, md, wt, &e);
		*why = "a built result's associated type does not resolve";
		if (!type) return 0;
		unsigned char buf[4096 + 16];
		memset(buf, 0xaa, sizeof buf);
		struct witness_call c = { wt[e.word], { 0 }, buf, 0x2020, 0 };
		for (unsigned k = 0; k < 8; k++) c.x[k] = 0x5eed000000000000ull + k;
		*why = "a built result's type is larger than the probe's buffer";
		if (built_witnesses(type)->size + 16 > 4096) return 0;
		witness_call(&c);
		*why = "a built result's witness did not keep x20, or left x21 set";
		if (c.x20 != 0x2020 || c.x21) return 0;
		if (!value_ok(rt, e.what, type, buf, sizeof buf, 0, 0, why)) return 0;
		built_results++;
	}
	return 1;
}

static const void *built_type(void *h, const char *name, const uint32_t **td);

// The layer the records are in, for a table's words that have to point into it.
static void *layer;

// Whether each result the report says a type's own literal initialiser builds ("literal": each
// <word>:<the type's descriptor>) is a value of that type: the witness called as a built one is,
// with junk in x0-x7 and a buffer of 0xaa in x8, has to keep x20, leave x21 zero and write the
// type's size of bytes and nothing past them, which the type's destroy then takes.
static int literal_results_ok(FILE *report, const char *sym, const void *const *wt,
                              const char **why) {
	char list[4096];
	field_in(report, sym, "literal", list, sizeof list);
	for (char *at = list; *at;) {
		unsigned word = (unsigned)strtoul(at, &at, 10);
		char type[1024] = "";
		if (*at == ':') {
			size_t n = strcspn(at + 1, " ");
			snprintf(type, sizeof type, "%.*s", (int)(n < sizeof type ? n : sizeof type - 1),
			         at + 1);
			at += 1 + n;
		}
		while (*at == ' ') at++;
		const uint32_t *td;
		const void *md = *type ? built_type(layer, type, &td) : NULL;
		*why = "a literal result's type does not resolve";
		if (!word || !md || !wt[word]) return 0;
		const struct witnesses *w = built_witnesses(md);
		unsigned char buf[4096 + 16];
		*why = "a literal result's type is larger than the probe's buffer";
		if (!w->size || w->size + 16 > 4096) return 0;
		memset(buf, 0xaa, sizeof buf);
		struct witness_call c = { wt[word], { 0 }, buf, 0x2020, 0 };
		for (unsigned k = 0; k < 8; k++) c.x[k] = 0x5eed000000000000ull + k;
		witness_call(&c);
		*why = "a literal result's witness did not keep x20, or left x21 set";
		if (c.x20 != 0x2020 || c.x21) return 0;
		size_t k = 0;
		while (k < w->size && buf[k] == 0xaa) k++;
		*why = "a literal result's witness wrote nothing, or past the value";
		if (k == w->size) return 0;
		for (k = w->size; k < sizeof buf; k++) if (buf[k] != 0xaa) return 0;
		w->destroy(buf, md);
		built_results++;
	}
	return 1;
}

// Whether each result the report says is a stub's value ("values": each <word>:<the stub's
// word>) is: the witness called with junk in x0-x7 and a buffer of 0xaa in x8 has to keep x20 and
// leave x21 zero, and give the empty string's two words for "string", and for an empty collection
// the runtime's empty one -- or 0, its slot not yet filled -- in x0. "name" is a static String's
// own label, the immortal String a literal of it is: ASCII, NFC and tail-allocated flags over its
// count, and its bytes -- that many of ASCII, then a NUL -- 32 past x1's address, in the layer.
// The rest end on the plain tail, which hands back the label or oslift_missing's 0: that they come
// back is what is checked.
static int value_results_ok(FILE *report, const char *sym, const void *const *wt,
                            const char **why) {
	static const char *const empties[][2] = {
		{ "empty-array", "_swiftEmptyArrayStorage" },
		{ "empty-dictionary", "_swiftEmptyDictionarySingleton" },
		{ "empty-set", "_swiftEmptySetSingleton" } };
	char list[4096];
	field_in(report, sym, "values", list, sizeof list);
	for (char *at = list; *at;) {
		unsigned word = (unsigned)strtoul(at, &at, 10);
		char what[32] = "";
		if (*at == ':') {
			size_t n = strcspn(at + 1, " ");
			snprintf(what, sizeof what, "%.*s", (int)(n < sizeof what ? n : sizeof what - 1),
			         at + 1);
			at += 1 + n;
		}
		while (*at == ' ') at++;
		*why = "a value result the report does not say of what";
		if (!word || !*what || !wt[word]) return 0;
		unsigned char buf[4096 + 16];
		memset(buf, 0xaa, sizeof buf);
		struct witness_call c = { wt[word], { 0 }, buf, 0x2020, 0 };
		for (unsigned k = 0; k < 8; k++) c.x[k] = 0x5eed000000000000ull + k;
		witness_call(&c);
		*why = "a value result's witness did not keep x20, or left x21 set";
		if (c.x20 != 0x2020 || c.x21) return 0;
		*why = "a String value result is not the empty string";
		if (!strcmp(what, "string") && (c.x[0] || c.x[1] != 0xe000000000000000ull)) return 0;
		if (!strcmp(what, "name")) {
			*why = "a named String result is not an immortal ASCII literal's two words";
			uint64_t count = c.x[0] & 0x0000ffffffffffffull;
			if (c.x[0] >> 48 != 0xd000 || c.x[1] >> 60 != 0x8 || count < 16) return 0;
			const char *bytes = (const char *)(uintptr_t)((c.x[1] & 0x0fffffffffffffffull) + 32);
			Dl_info code, text;
			*why = "a named String result's bytes are not in the witness's layer";
			if (!dladdr(wt[word], &code) || !dladdr(bytes, &text) ||
			    code.dli_fbase != text.dli_fbase) return 0;
			*why = "a named String result's bytes are not its count of ASCII and a NUL";
			for (uint64_t k = 0; k < count; k++)
				if (!bytes[k] || (unsigned char)bytes[k] >= 0x80) return 0;
			if (bytes[count]) return 0;
		}
		for (unsigned k = 0; k < 3; k++) {
			if (strcmp(what, empties[k][0])) continue;
			*why = "an empty collection's value result is not the runtime's empty one";
			if (c.x[0] && c.x[0] != (uint64_t)(uintptr_t)dlsym(RTLD_DEFAULT, empties[k][1]))
				return 0;
		}
		built_results++;
	}
	return 1;
}

static int read_results_ok(const struct runtime *rt, FILE *report, const char *sym,
                           const void *proto, const void *md, const void *const *wt,
                           const char **why);
static int async_results_ok(const struct runtime *rt, FILE *report, const char *sym,
                            const void *proto, const void *md, const void *const *wt,
                            const char **why);

static unsigned thunk_words, layer_conformance_words;

// A table of a protocol the layer writes, beyond its associated types: each word the report says
// is a dispatch thunk ("thunks", <word>:<symbol>) the layer's export of that name or the pack's,
// or a stub of the layer's own where nothing exports it; each base protocol's word ("conformances",
// <word>:<protocol>:0, a requirement of kind 0) the conforming type's own table of that protocol,
// as swift_conformsToProtocol finds it; and each associated conformance of one of Self's own
// associated types (<of> its word) the table of that type for that protocol, through
// swift_getAssociatedConformanceWitness.
static int layer_table_ok(const struct runtime *rt, FILE *report, const char *sym,
                          const void *proto, const void *md, const void *const *wt,
                          const char **why) {
	char list[16384];
	Dl_info self, got;
	if (!dladdr(proto, &self)) { *why = "the protocol is not in an image"; return 0; }
	const uint32_t *p = proto, *reqs = p + 6 + 3 * p[3];
	field_in(report, sym, "thunks", list, sizeof list);
	for (char *at = list; *at;) {
		unsigned word = (unsigned)strtoul(at, &at, 10);
		char name[4096] = "";
		if (*at == ':') {
			size_t n = strcspn(at + 1, " ");
			snprintf(name, sizeof name, "%.*s", (int)(n < sizeof name ? n : sizeof name - 1),
			         at + 1);
			at += 1 + n;
		}
		while (*at == ' ') at++;
		const void *want = layer ? dlsym(layer, name) : NULL;
		if (!want) want = dlsym(RTLD_DEFAULT, name);
		*why = "a dispatch thunk's word is not the thunk, or not in the layer";
		if (!word || word > p[4] || !wt[word]) return 0;
		if (want ? wt[word] != want
		         : !dladdr(wt[word], &got) || got.dli_fbase != self.dli_fbase)
			return 0;
		thunk_words++;
	}
	void *(*assoc_conformance)(const void *const *, const void *, const void *, const void *,
	                           const void *) =
	    dlsym(RTLD_DEFAULT, "swift_getAssociatedConformanceWitness");
	field_in(report, sym, "conformances", list, sizeof list);
	for (char *at = list; *at;) {
		unsigned word = (unsigned)strtoul(at, &at, 10), of = 0;
		char name[1024] = "";
		if (*at == ':') {
			size_t n = strcspn(at + 1, ":");
			snprintf(name, sizeof name, "%.*s", (int)(n < sizeof name ? n : sizeof name - 1),
			         at + 1);
			at += 1 + n;
		}
		if (*at == ':') of = (unsigned)strtoul(at + 1, &at, 10);
		while (*at == ' ') at++;
		*why = "a conformance's word the report gives is no requirement of the table";
		if (!word || word > p[4]) return 0;
		unsigned kind = reqs[2 * (word - 1)] & 0xf;
		const void *want = layer ? dlsym(layer, name) : NULL;
		if (!want) want = dlsym(RTLD_DEFAULT, name);
		if (kind == 0) {
			const void *const *t = wt[word];
			const void *q = t && t[0] ? rel_indirect((const int32_t *)t[0]) : NULL;
			*why = "a base protocol's word is not the type's own table of it";
			if (!q || (want && q != want) || rt->conforms_to(md, q) != t) return 0;
		} else if (kind == 8 && of) {
			const void *type = associated_type(proto, md, wt, of);
			const void *const *t = type && assoc_conformance
			                       ? assoc_conformance(wt, md, type, reqs - 2, reqs + 2 * (word - 1))
			                       : NULL;
			const void *q = t && t[0] ? rel_indirect((const int32_t *)t[0]) : NULL;
			*why = "an associated conformance is not its type's table of the protocol";
			if (!q || (want && q != want) || rt->conforms_to(type, q) != t) return 0;
		} else if (kind != 8) {
			*why = "a conformance's word is neither a base protocol nor an associated conformance";
			return 0;
		}
		layer_conformance_words++;
	}
	return 1;
}

// A conformance descriptor the layer wrote, armed: the table the runtime makes of it, and how its
// requirements behave, the results it builds among them. A generic conforming type has no
// metadata without arguments, and one whose record names another type (a generic equivalent) is
// that type's to check, so for those the record is only read.
static int conformance_ok(const struct runtime *rt, FILE *report, const int32_t *rec,
                          const char *sym, int quiet) {
	const void *proto = rel_indirect(rec);
	unsigned type_kind = ((uint32_t)rec[3] >> 3) & 7;
	const uint32_t *desc = type_kind == 0 ? rel(rec + 1) : NULL;
	const char *why = "no protocol or type";
	if (!proto || !rec[1]) goto bad;
	if (!desc || (desc[0] & 0x80)) return 1;
	struct two_words (*accessor)(uintptr_t) = (struct two_words (*)(uintptr_t))rel((const int32_t *)
	                                                                               desc + 3);
	why = "the conforming type has no metadata accessor";
	if (!accessor) goto bad;
	const void *md = (const void *)(uintptr_t)accessor(0).a;
	const void *const *wt = rt->get_witness_table(rec, md, NULL);
	why = "swift_getWitnessTable gave no table, or one of another conformance";
	if (!wt || wt[0] != rec) goto bad;
	why = "swift_conformsToProtocol finds another table";
	if (rt->conforms_to(md, proto) != wt) goto bad;
	if (requirements_behave(rt, proto, md, wt, &why) && associated_ok(proto, md, wt, &why) &&
	    built_results_ok(rt, report, sym, proto, md, wt, &why) &&
	    literal_results_ok(report, sym, wt, &why) &&
	    value_results_ok(report, sym, wt, &why) &&
	    read_results_ok(rt, report, sym, proto, md, wt, &why) &&
	    async_results_ok(rt, report, sym, proto, md, wt, &why) &&
	    layer_table_ok(rt, report, sym, proto, md, wt, &why))
		return 1;
bad:
	if (!quiet) printf("  conformance %.60s: %s\n", sym, why);
	return 0;
}

// A class stand-in's metadata accessor, armed: complete metadata in the layer, named, allocated
// from, the instance's class, cast to, released, and an Optional's argument.
static int class_ok(const struct runtime *rt, void *p, const char *sym, int quiet) {
	Dl_info self, got;
	const char *why = "the accessor's metadata is not in the layer, or not complete";
	struct two_words r = ((struct two_words (*)(uintptr_t))p)(0);
	const void *md = (const void *)(uintptr_t)r.a;
	if (r.b || !md || !dladdr(p, &self) || !dladdr(md, &got) || got.dli_fbase != self.dli_fbase)
		goto bad;
	struct two_words name = rt->type_name(md, 1);
	why = "swift_getTypeName gives no name";
	if (!name.a || !name.b) goto bad;
	uint32_t size = *(const uint32_t *)((const char *)md + 48);
	uint16_t align = *(const uint16_t *)((const char *)md + 52);
	void *obj = rt->alloc_object(md, size, align);
	why = "the Objective-C runtime does not call an instance's class the metadata";
	if (!obj || rt->object_class(obj) != md) goto bad;
	why = "a cast of an instance to its own class fails";
	if (rt->cast_class(obj, md) != obj) goto bad;
	rt->release(obj);
	struct two_words opt = rt->optional_of(0, md);
	struct two_words oname = opt.a ? rt->type_name((const void *)(uintptr_t)opt.a, 1)
	                               : (struct two_words){ 0, 0 };
	why = "no Optional of it";
	if (!oname.a || strncmp((const char *)(uintptr_t)oname.a, "Swift.Optional<", 15)) goto bad;
	if (!quiet)
		printf("  class %.*s, instance %u bytes, %.*s\n", (int)name.b,
		       (const char *)(uintptr_t)name.a, size, (int)oname.b,
		       (const char *)(uintptr_t)oname.a);
	return 1;
bad:
	if (!quiet) printf("  class accessor %.60s: %s\n", sym, why);
	return 0;
}

// ---- forwarders ----

// A forwarder's unit, as mklayer writes it and shim/layer_binds.c arms it.
struct fwd_unit { int32_t entry; uint32_t context_size; int32_t forwarder; uint32_t reserved;
                  const void *target; };

// The slot code branches through, read off its first two instructions: adrp x16 and ldr x16 of it.
static const void **slot_of(const void *at) {
	const uint32_t *code = at;
	uint32_t a = code[0], l = code[1];
	if ((a & 0x9f00001fu) != 0x90000010u || (l & 0xffc003ffu) != 0xf9400210u) return NULL;
	int64_t imm = (int64_t)((((a >> 5) & 0x7ffffu) << 2) | ((a >> 29) & 3u));
	if (imm & (1 << 20)) imm -= 1 << 21;
	uintptr_t page = ((uintptr_t)code & ~(uintptr_t)0xfff) + (uintptr_t)(imm * 4096);
	return (const void **)(page + ((l >> 10) & 0xfff) * 8);
}

// The unit a forwarder branches through: its target slot is the unit's last word.
static struct fwd_unit *unit_of(const void *forwarder) {
	const void **slot = slot_of(forwarder);
	return slot ? (struct fwd_unit *)((uintptr_t)slot - offsetof(struct fwd_unit, target)) : NULL;
}

static long spied[8];
static void spy(long a0, long a1, long a2, long a3, long a4, long a5, long a6, long a7) {
	spied[0] = a0; spied[1] = a1; spied[2] = a2; spied[3] = a3;
	spied[4] = a4; spied[5] = a5; spied[6] = a6; spied[7] = a7;
}

// Calls the forwarder with x0-x7 = 100-107 and its target swapped for `spy`, and holds what spy
// was handed to the report's plan: a shuffle hands register r what x(r+2) held, from `first` for
// `count` registers; a rotate hands x(first) and x(first+1) what the next one held and x(first+2)
// what x(first) held. Registers below `first` must arrive untouched.
static int moves_ok(const void *forwarder, struct fwd_unit *u, int rotate, int first, int count,
                    const char *sym) {
	const void *was = u->target;
	u->target = (const void *)spy;
	memset(spied, 0, sizeof spied);
	((void (*)(long, long, long, long, long, long, long, long))forwarder)(100, 101, 102, 103,
	                                                                     104, 105, 106, 107);
	u->target = was;
	int ok = first >= 0 && first <= 7;
	for (int r = 0; ok && r < first; r++) ok = spied[r] == 100 + r;
	if (ok && rotate)
		ok = first + 2 <= 7 && spied[first] == 101 + first && spied[first + 1] == 102 + first &&
		     spied[first + 2] == 100 + first;
	for (int r = first; ok && !rotate && r < first + count; r++) ok = r + 2 <= 7 && spied[r] == 102 + r;
	if (!ok)
		printf("  forwarder %.44s moved x0-x7 = 100-107 to %ld %ld %ld %ld %ld %ld %ld %ld\n", sym,
		       spied[0], spied[1], spied[2], spied[3], spied[4], spied[5], spied[6], spied[7]);
	return ok;
}

// ---- register forms ----

static long regform_spied;
static long regform_spy(long x0) {
	regform_spied = x0;
	return x0;
}

// Calls a register form with a marker in register `reg` and its base swapped for a spy, and
// whether the spy was handed the marker in x0. The register is one C cannot pass an argument in, so
// it is set in assembly: the form in x16, the marker in x17, both of which the form overwrites, and
// every other register it may not keep a clobber -- the marked one too, where that is callee-saved.
static int regform_moves(const void *form, const void **slot, int reg) {
	const void *was = *slot;
	*slot = (const void *)regform_spy;
	regform_spied = 0;
	register const void *fn __asm__("x16") = form;
	register long marker __asm__("x17") = 0x5eed;
#define LOW_CLOBBERS "x0", "x1", "x2", "x3", "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", \
                     "x12", "x13", "x14", "x15", "x30", "memory", "cc"
#define CALL_LOW(r) case r: __asm__ volatile("mov x" #r ", x17\n\tblr x16" \
                                             : "+r"(fn), "+r"(marker) : : LOW_CLOBBERS); break;
#define CALL_SAVED(r) case r: __asm__ volatile("mov x" #r ", x17\n\tblr x16" \
                                               : "+r"(fn), "+r"(marker) : : LOW_CLOBBERS, \
                                               "x" #r); break;
	switch (reg) {
	CALL_LOW(0) CALL_LOW(1) CALL_LOW(2) CALL_LOW(3) CALL_LOW(4) CALL_LOW(5) CALL_LOW(6)
	CALL_LOW(7) CALL_LOW(8) CALL_LOW(9) CALL_LOW(10) CALL_LOW(11) CALL_LOW(12) CALL_LOW(13)
	CALL_LOW(14) CALL_LOW(15)
	CALL_SAVED(19) CALL_SAVED(20) CALL_SAVED(21) CALL_SAVED(22) CALL_SAVED(23) CALL_SAVED(24)
	CALL_SAVED(25) CALL_SAVED(26) CALL_SAVED(27) CALL_SAVED(28)
	default: break;
	}
#undef CALL_SAVED
#undef CALL_LOW
#undef LOW_CLOBBERS
	*slot = was;
	return regform_spied == 0x5eed;
}

// Whether an accessor is a generic stand-in's access function, which takes the type's arguments
// this has none of: its descriptor, beside it in the layer, has the generic flag. One whose
// descriptor is not there is not called either, since nothing says what it takes.
static int generic_accessor(void *h, const char *sym) {
	const char *look = sym[0] == '_' ? sym + 1 : sym;
	char mn[8192];
	snprintf(mn, sizeof mn, "%.*sMn", (int)(strlen(look) - 2), look);
	const uint32_t *td = dlsym(h, mn);
	return !td || (td[0] & 0x80);
}

// A stand-in's metadata accessor hands back a MetadataResponse: metadata inside the layer, and
// state 0, complete.
static int accessor_ok(void *p) {
	Dl_info self, got;
	if (!dladdr(p, &self)) return 0;
	struct two_words r = ((struct two_words (*)(void))p)();
	return r.b == 0 && r.a && dladdr((void *)(uintptr_t)r.a, &got) &&
	       got.dli_fbase == self.dli_fbase;
}

// ---- typed defaults, called as swiftc calls them ----

// What a call hands a stub and what comes back: x0-x8, x20, x22 and x21 -- the error, which a
// caller of a throwing function zeroes -- in, the same and d0-d3 out, and whether it came back by
// resuming the context in x22 -- through the context's second word, which trylayer_call points at
// a landing of its own -- rather than by returning; and v0-v3 whole, in and out, two words each,
// for a vector's 16 bytes. The offsets are the assembly's.
struct call { uint64_t x[9], x20, x22; double d[4]; uint64_t resumed, x21, pad, q[8]; };
void trylayer_call(const void *fn, struct call *c);
// A witness that records what it was handed -- x0, x1, x20 and x8 -- and writes 0x2a through x8.
void trylayer_witness_spy(void);
uint64_t trylayer_witness_seen[4];

__asm__(
    ".text\n"
    ".p2align 2\n"
    "_trylayer_call:\n"
    "\tstp x29, x30, [sp, #-64]!\n"
    "\tmov x29, sp\n"
    "\tstp x19, x20, [sp, #16]\n"
    "\tstp x21, x22, [sp, #32]\n"
    "\tstr x0, [sp, #48]\n"
    "\tmov x19, x1\n"
    "\tldp d0, d1, [x19, #88]\n"
    "\tldp d2, d3, [x19, #104]\n"
    "\tldr x9, [x19, #144]\n"
    "\tcbz x9, 4f\n"
    "\tldp q0, q1, [x19, #144]\n"
    "\tldp q2, q3, [x19, #176]\n"
    "4:\tldp x0, x1, [x19]\n"
    "\tldp x2, x3, [x19, #16]\n"
    "\tldp x4, x5, [x19, #32]\n"
    "\tldp x6, x7, [x19, #48]\n"
    "\tldr x8, [x19, #64]\n"
    "\tldp x20, x22, [x19, #72]\n"
    "\tldr x21, [x19, #128]\n"
    "\tcbz x22, 1f\n"
    "\tadr x9, 2f\n"
    "\tstr x9, [x22, #8]\n"
    "1:\tldr x16, [sp, #48]\n"
    "\tblr x16\n"
    "\tmov x9, #0\n"
    "\tb 3f\n"
    "2:\tmov x9, #1\n"
    "3:\tstr x9, [x19, #120]\n"
    "\tstr x21, [x19, #128]\n"
    "\tstp x0, x1, [x19]\n"
    "\tstp x2, x3, [x19, #16]\n"
    "\tstp x4, x5, [x19, #32]\n"
    "\tstp x6, x7, [x19, #48]\n"
    "\tstp x8, x20, [x19, #64]\n"
    "\tstr x22, [x19, #80]\n"
    "\tstp d0, d1, [x19, #88]\n"
    "\tstp d2, d3, [x19, #104]\n"
    "\tstp q0, q1, [x19, #144]\n"
    "\tstp q2, q3, [x19, #176]\n"
    "\tldp x19, x20, [sp, #16]\n"
    "\tldp x21, x22, [sp, #32]\n"
    "\tldp x29, x30, [sp], #64\n"
    "\tret\n"
    "_trylayer_witness_spy:\n"
    "\tadrp x9, _trylayer_witness_seen@PAGE\n"
    "\tadd x9, x9, _trylayer_witness_seen@PAGEOFF\n"
    "\tstp x0, x1, [x9]\n"
    "\tstp x20, x8, [x9, #16]\n"
    "\tmov x10, #0x2a\n"
    "\tstr x10, [x8]\n"
    "\tret\n");

_Static_assert(offsetof(struct call, x20) == 72 && offsetof(struct call, d) == 88 &&
               offsetof(struct call, resumed) == 120 && offsetof(struct call, x21) == 128 &&
               offsetof(struct call, q) == 144,
               "trylayer_call's offsets");

// Whether the report says a stub gives a value of its declared type.
static int typed(FILE *report, const char *sym) {
	char outcome[64];
	outcome_in(report, sym, outcome, sizeof outcome);
	return !strncmp(outcome, "default:", 8);
}

static unsigned number_in(FILE *report, const char *sym, const char *key) {
	char v[32];
	field_in(report, sym, key, v, sizeof v);
	return (unsigned)strtoul(v, NULL, 10);
}

// Whether each read coroutine the report says a table has ("read", as "built") yields what it
// says, called as swiftc calls Collection.subscript.read's witness: x0 a buffer of 32 bytes in one
// of 0xaa, x1 an index's address, x20 self's, Self and the table in x2 and x3, junk in x4-x8.
// It has to keep x20, hand back the buffer in x1, holding a value of the type the table answers
// and nothing written past its 32 bytes, and in x0 a continuation in the layer, which called with
// the buffer and an access that finished returns, x20 kept.
static int read_results_ok(const struct runtime *rt, FILE *report, const char *sym,
                           const void *proto, const void *md, const void *const *wt,
                           const char **why) {
	char list[4096];
	field_in(report, sym, "read", list, sizeof list);
	struct result_entry e;
	Dl_info self, got;
	for (char *at = list; next_entry(&at, &e);) {
		const uint32_t *p = proto;
		*why = "a read coroutine the report does not say of what";
		if (!e.word || e.word > p[4] || !wt[e.word] || !*e.what) return 0;
		const void *type = entry_type(proto, md, wt, &e);
		*why = "a read coroutine's type does not resolve";
		if (!type) return 0;
		unsigned char buf[256], index[64] = { 0 }, value[64] = { 0 };
		memset(buf, 0xaa, sizeof buf);
		struct call c;
		memset(&c, 0, sizeof c);
		c.x[0] = (uint64_t)(uintptr_t)buf;
		c.x[1] = (uint64_t)(uintptr_t)index;
		c.x[2] = (uint64_t)(uintptr_t)md;
		c.x[3] = (uint64_t)(uintptr_t)wt;
		for (unsigned k = 4; k < 9; k++) c.x[k] = 0x5eed000000000000ull + k;
		c.x20 = (uint64_t)(uintptr_t)value;
		trylayer_call(wt[e.word], &c);
		const void *cont = (const void *)(uintptr_t)c.x[0];
		*why = "a read coroutine did not yield its buffer, keep x20 or return a continuation in "
		       "the layer";
		if (c.resumed || c.x[1] != (uint64_t)(uintptr_t)buf || c.x20 != (uint64_t)(uintptr_t)value ||
		    !dladdr(wt[e.word], &self) || !cont || !dladdr(cont, &got) ||
		    got.dli_fbase != self.dli_fbase)
			return 0;
		if (!value_ok(rt, e.what, type, buf, sizeof buf, 32, 1, why)) return 0;
		struct call k;
		memset(&k, 0, sizeof k);
		k.x[0] = (uint64_t)(uintptr_t)buf;
		k.x20 = (uint64_t)(uintptr_t)value;
		trylayer_call(cont, &k);
		*why = "a read coroutine's continuation did not return, or did not keep x20";
		if (k.resumed || k.x20 != (uint64_t)(uintptr_t)value) return 0;
		read_results++;
	}
	return 1;
}

// Whether each async requirement the report says a table answers ("async", as "built") resumes
// with what it says, called as swiftc calls AsyncIteratorProtocol.next()'s witness through its
// async function pointer: the record's entry with x0 a buffer of 0xaa for the result, x22 a
// context of the size the record asks, its second word a landing here, x20 self, Self and the
// table in x1 and x2. It has to come back by resuming the context, x22 the same, x20 zero -- no
// error -- and the value written, nothing past it.
static int async_results_ok(const struct runtime *rt, FILE *report, const char *sym,
                            const void *proto, const void *md, const void *const *wt,
                            const char **why) {
	char list[4096];
	field_in(report, sym, "async", list, sizeof list);
	struct result_entry e;
	for (char *at = list; next_entry(&at, &e);) {
		const uint32_t *p = proto;
		*why = "an async requirement the report does not say of what";
		if (!e.word || e.word > p[4] || !wt[e.word] || !*e.what) return 0;
		const void *type = entry_type(proto, md, wt, &e);
		*why = "an async requirement's type does not resolve";
		if (!type) return 0;
		const int32_t *afp = wt[e.word];
		const void *entry = rel(afp);
		*why = "an async requirement's word is no async function pointer of a context of 16 bytes "
		       "or more";
		if (!entry || (uint32_t)afp[1] < 16 || (uint32_t)afp[1] > 4096) return 0;
		uint64_t *ctx = calloc(1, (uint32_t)afp[1]);
		unsigned char buf[4096 + 16], self[64] = { 0 };
		memset(buf, 0xaa, sizeof buf);
		struct call c;
		memset(&c, 0, sizeof c);
		c.x[0] = (uint64_t)(uintptr_t)buf;
		c.x[1] = (uint64_t)(uintptr_t)md;
		c.x[2] = (uint64_t)(uintptr_t)wt;
		for (unsigned k = 3; k < 9; k++) c.x[k] = 0x5eed000000000000ull + k;
		c.x20 = (uint64_t)(uintptr_t)self;
		c.x22 = (uint64_t)(uintptr_t)ctx;
		trylayer_call(entry, &c);
		int resumed = c.resumed && c.x22 == (uint64_t)(uintptr_t)ctx && !c.x20;
		free(ctx);
		*why = "an async requirement did not resume its caller with x22 its context and no error";
		if (!resumed) return 0;
		if (!value_ok(rt, e.what, type, buf, sizeof buf, 0, 0, why)) return 0;
		async_results++;
	}
	return 1;
}

// ---- a result built from its type's metadata ----

// The type a built result's report names, by its descriptor -- the layer's own for a class
// stand-in, or what this process has loaded -- through its access function; and the descriptor.
static const void *built_type(void *h, const char *name, const uint32_t **td) {
	const char *look = name[0] == '_' ? name + 1 : name;
	*td = dlsym(h, look);
	if (!*td) *td = dlsym(RTLD_DEFAULT, look);
	if (!*td && pack) *td = dlsym(pack, look);
	struct two_words (*access)(uintptr_t) =
	    *td ? (struct two_words (*)(uintptr_t))rel((const int32_t *)*td + 3) : NULL;
	return access ? (const void *)(uintptr_t)access(0).a : NULL;
}

// Whether a built result is what its report says. Before the pack's helper is in its slot the stub
// is a plain one: its own name back and nothing written. With the helper, by the report's "ret":
//
//   instance  x0 an object whose class is the type's metadata, released again; the buffer untouched
//   nil       the Optional's tag nil by its payload's getEnumTagSinglePayload
//   zero      the type's size of zero bytes
//   case      the enum's first case without a payload by getEnumTag, or its first
//   fields    a value: copied with initializeWithCopy and both destroyed, every reference in it
//             retained and released as an app's use of it would
//
// and for each but an instance x0 zero, the value not an extra inhabitant of its type, and the
// buffer past the value's size untouched.
static int built_ok(const struct runtime *rt, void *h, const char *sym, FILE *report,
                    const struct call *c, unsigned char *buf, size_t cap, int armed, int async) {
	char ret[32], type[8192];
	field_in(report, sym, "ret", ret, sizeof ret);
	field_in(report, sym, "type", type, sizeof type);
	if (!armed) {
		for (size_t k = 0; k < cap; k++) if (buf[k] != 0xaa) return 0;
		// The plain stub: its name back, or for an async entry the async tail's 0.
		if (async) return c->x[0] == 0;
		return c->x[0] && !strcmp((const char *)(uintptr_t)c->x[0], sym);
	}
	const uint32_t *td;
	const void *md = built_type(h, type, &td);
	if (!md) return 0;
	const struct witnesses *w = built_witnesses(md);
	if (!strcmp(ret, "instance")) {
		void *obj = (void *)(uintptr_t)c->x[0];
		int ok = obj && rt->object_class(obj) == md;
		for (size_t k = 0; k < cap; k++) ok &= buf[k] == 0xaa;
		if (obj) rt->release(obj);
		return ok;
	}
	size_t size = w->size;
	if (c->x[0] || size + 16 > cap) return 0;
	int built = strcmp(ret, "nil") != 0;
	if (!built) {
		const void *optional = (const void *)(uintptr_t)rt->optional_of(0, md).a;
		size = optional ? built_witnesses(optional)->size : cap;
		if (w->get_enum_tag_single_payload(buf, 1, md) != 1) return 0;
	} else if (w->extra_inhabitants &&
	           w->get_enum_tag_single_payload(buf, w->extra_inhabitants, md) != 0) {
		return 0;
	}
	if (!strcmp(ret, "zero")) {
		for (size_t k = 0; k < size; k++) if (buf[k]) return 0;
	} else if (!strcmp(ret, "case")) {
		unsigned payloads = td[5] & 0xffffffu, first = td[6] ? payloads : 0;
		if (!(w->flags & 0x200000u) || w->get_enum_tag(buf, md) != first) return 0;
	} else if (!strcmp(ret, "fields")) {
		unsigned char copy[4096];
		w->initialize_with_copy(copy, buf, md);
		w->destroy(copy, md);
	} else if (built) {
		return 0;
	}
	for (size_t k = size; k < cap; k++) if (buf[k] != 0xaa) return 0;
	if (built) w->destroy(buf, md);
	return 1;
}

// A release a modify coroutine's continuation hands its bind slot, recorded by the spy put there.
static uint64_t release_seen;
static void release_spy(uint64_t word) { release_seen = word; }

// The slot of the bind named `name` in the layer `h`, or NULL.
static void **bind_slot(void *h, const char *name) {
	const struct bind_table *tbl = dlsym(h, "oslift_layer_binds");
	Dl_info info;
	if (!tbl || !dladdr(tbl, &info) || !info.dli_fbase) return NULL;
	const struct bind *b = (const void *)(tbl + 1);
	const char *strs = (const char *)tbl + tbl->strings_offset;
	for (uint32_t i = 0; i < tbl->count; i++)
		if (b[i].kind == BIND_DLSYM && !strcmp(strs + b[i].arg, name))
			return (void **)(void *)((char *)info.dli_fbase + b[i].slot);
	return NULL;
}

// Whether a modify coroutine yields what its report says, called as swiftc calls one (x0 its
// buffer of 32 bytes, x20 a self it must keep): x1 the buffer back, holding the report's four
// words -- the first, for an empty collection, the singleton once the slots are filled, 0 before --
// and nothing written past it; x0 a continuation inside the layer, which called with the buffer
// returns, and armed, with the report's release slot holding a spy, hands it the word the report
// names: the first for bridge0 and object0, the second for bridge1.
static int modify_ok(void *h, void *p, const char *sym, FILE *report, const struct call *c,
                     unsigned char *buf, size_t cap, const char *outcome, int armed) {
	char v[160], release[16];
	field_in(report, sym, "words", v, sizeof v);
	field_in(report, sym, "release", release, sizeof release);
	uint64_t want[4];
	char *at = v;
	for (unsigned k = 0; k < 4; k++) want[k] = strtoull(at, &at, 16);
	static const char *const empties[][2] = {
		{ "default:empty-array", "_swiftEmptyArrayStorage" },
		{ "default:empty-dictionary", "_swiftEmptyDictionarySingleton" },
		{ "default:empty-set", "_swiftEmptySetSingleton" } };
	for (unsigned k = 0; k < 3; k++)
		if (!strcmp(outcome, empties[k][0]) && armed)
			want[0] = (uint64_t)(uintptr_t)dlsym(RTLD_DEFAULT, empties[k][1]);
	if (c->x[1] != (uint64_t)(uintptr_t)buf || memcmp(buf, want, sizeof want)) return 0;
	for (size_t k = sizeof want; k < cap; k++) if (buf[k] != 0xaa) return 0;
	Dl_info self, got;
	const void *cont = (const void *)(uintptr_t)c->x[0];
	if (!dladdr(p, &self) || !cont || !dladdr(cont, &got) || got.dli_fbase != self.dli_fbase)
		return 0;
	int which = !strcmp(release, "bridge1") ? 1
	          : !strcmp(release, "bridge0") || !strcmp(release, "object0") ? 0 : -1;
	if (which < 0 && strcmp(release, "none")) return 0;
	void **slot = which < 0 ? NULL : bind_slot(h, !strcmp(release, "object0")
	                                              ? "swift_unknownObjectRelease"
	                                              : "swift_bridgeObjectRelease");
	void *was = slot ? *slot : NULL;
	if (which >= 0 && armed) {
		if (!slot) return 0;
		*slot = (void *)release_spy;
	}
	uint64_t mark[4] = { 0x1111, 0x2222, 0x3333, 0x4444 };
	memcpy(buf, mark, sizeof mark);
	release_seen = 0;
	struct call k;
	memset(&k, 0, sizeof k);
	k.x[0] = (uint64_t)(uintptr_t)buf;
	k.x[1] = 0;
	k.x20 = 0x2020;
	trylayer_call(cont, &k);
	if (slot) *slot = was;
	if (k.resumed || k.x20 != 0x2020) return 0;
	return which < 0 || !armed || release_seen == mark[which];
}

// A receiver's copy (default:receiver), called as swiftc calls a method returning Self: x8 a buffer
// of 0xaa, x20 the receiver's address, junk in the formal parameters' registers and, for a generic
// type, a marker for Self's metadata in the register the report's "metadata" names. Unarmed, it
// returns with the buffer as it came. Armed, with the pack's oslift_copy_self slot holding a spy,
// the spy is handed the buffer, the receiver, Self's metadata -- the marker, or what the type's
// "accessor" gives -- and the stub's own name; x20 comes back as it went.
static const void *receiver_seen[4];
static void *receiver_spy(void *result, const void *self, const void *type, const char *sym) {
	oslift_missing(sym);                          // as the pack's helper reports, first
	receiver_seen[0] = result;
	receiver_seen[1] = self;
	receiver_seen[2] = type;
	receiver_seen[3] = sym;
	return result;
}

static int receiver_ok(void *h, void *p, const char *sym, FILE *report, int async, int armed) {
	if (async) return 0;
	unsigned char buf[256], self[64] = { 0 };
	memset(buf, 0xaa, sizeof buf);
	char acc[4096], reg[16];
	field_in(report, sym, "accessor", acc, sizeof acc);
	field_in(report, sym, "metadata", reg, sizeof reg);
	int k = *reg ? atoi(reg) : -1;
	if ((!*acc) == (k < 0) || k > 7) return 0;
	struct call c;
	memset(&c, 0, sizeof c);
	for (unsigned i = 0; i < 9; i++) c.x[i] = 0x5eed000000000000ull + i;
	const uint64_t marker = 0x3d3d3d3d3d00ull;
	if (k >= 0) c.x[k] = marker;
	c.x[8] = (uint64_t)(uintptr_t)buf;
	c.x20 = (uint64_t)(uintptr_t)self;
	void **slot = bind_slot(h, "oslift_copy_self");
	void *was = slot ? *slot : NULL;
	if (armed) {
		if (!slot) return 0;
		*slot = (void *)receiver_spy;
	}
	memset(receiver_seen, 0, sizeof receiver_seen);
	trylayer_call(p, &c);
	if (slot) *slot = was;
	if (c.resumed || c.x20 != (uint64_t)(uintptr_t)self) return 0;
	if (!armed) {
		for (size_t i = 0; i < sizeof buf; i++) if (buf[i] != 0xaa) return 0;
		return !receiver_seen[0];
	}
	const void *want = (const void *)(uintptr_t)marker;
	if (*acc) {
		// This OS's accessor, or the pack's for a type it defines, as the binder finds either.
		void *a = dlsym(RTLD_DEFAULT, acc + 1);
		if (!a && pack) a = dlsym(pack, acc + 1);
		struct { const void *md; uintptr_t state; } (*access)(uintptr_t) = a;
		want = access ? access(0).md : NULL;
	}
	return want && receiver_seen[0] == buf && receiver_seen[1] == self && receiver_seen[2] == want &&
	       receiver_seen[3] && !strcmp(receiver_seen[3], sym);
}

// Whether a modify coroutine of a type built from its metadata did what its report says, called as
// swiftc calls one with a buffer of 0xaa in x0: the buffer yielded and a continuation in the layer;
// before the pack's slots are filled, the buffer as it came, after, the first 32 bytes holding the
// value "built" says -- nil of an Optional by the type's own witnesses -- and nothing past them.
// Then the continuation, handed the buffer, has to come back with x20 as it was: it destroys what
// the buffer holds.
static int built_modify_ok(void *h, void *p, const char *sym, FILE *report, const struct call *c,
                           unsigned char *buf, size_t cap, int armed) {
	Dl_info self, got;
	const void *cont = (const void *)(uintptr_t)c->x[0];
	// The value in the buffer, or past its size in memory of the stub's own, whose address the
	// buffer's first word keeps.
	unsigned char *value = (unsigned char *)(uintptr_t)c->x[1];
	if ((value != buf && (!armed || value != *(unsigned char **)(void *)buf)) || !dladdr(p, &self) ||
	    !cont || !dladdr(cont, &got) || got.dli_fbase != self.dli_fbase)
		return 0;
	if (!armed) {
		for (size_t k = 0; k < cap; k++) if (buf[k] != 0xaa) return 0;
	} else {
		char type[8192], built[32];
		field_in(report, sym, "type", type, sizeof type);
		field_in(report, sym, "built", built, sizeof built);
		const uint32_t *td;
		const void *md = built_type(h, type, &td);
		if (!md) return 0;
		for (size_t k = 32; k < cap; k++) if (buf[k] != 0xaa) return 0;
		if (!strcmp(built, "nil") && built_witnesses(md)->get_enum_tag_single_payload(value, 1, md) != 1)
			return 0;
	}
	struct call k;
	memset(&k, 0, sizeof k);
	k.x[0] = (uint64_t)(uintptr_t)buf;
	k.x20 = 0x2020;
	trylayer_call(cont, &k);
	return !k.resumed && k.x20 == 0x2020;
}

// Whether a stub answered with its type's own init() did what its report says, called as swiftc
// calls it with a buffer of 0xaa in x8: before its slot is filled the plain stub, its name back and
// nothing written; after, a value of the type written there -- some of its bytes changed and none
// past its size -- which the type's own destroy takes back, x20 the marker again.
static int init_ok(void *h, const char *sym, FILE *report, const struct call *c,
                   unsigned char *buf, size_t cap, int armed) {
	if (!armed) {
		for (size_t k = 0; k < cap; k++) if (buf[k] != 0xaa) return 0;
		return c->x[0] && !strcmp((const char *)(uintptr_t)c->x[0], sym);
	}
	char type[8192];
	field_in(report, sym, "type", type, sizeof type);
	const uint32_t *td;
	const void *md = built_type(h, type, &td);
	if (!md) return 0;
	const struct witnesses *w = built_witnesses(md);
	size_t size = w->size, k = 0;
	if (!size || size >= cap) return 0;
	while (k < size && buf[k] == 0xaa) k++;
	if (k == size) return 0;
	for (k = size; k < cap; k++) if (buf[k] != 0xaa) return 0;
	w->destroy(buf, md);
	return c->x20 == 0x2020;
}

// Whether a typed stub gives what its report says, called with junk in every register it should
// not read: x0-x8 and v0-v3 before, x20 a marker it has to keep. An async one must resume the
// context in x22 with x20 zero; a synchronous one must return. Then the value, by the outcome and
// the report's "ret":
//
//   float, string, empty-*   d0-d3 zero, the empty string's two words, the runtime's singleton
//   default:self             x0 the object it was handed in x20 -- the marker
//   zero-pair, nil-tagged    x0 = x1 = 0; x0 = 0, x1 = 1
//   nil-byte, nil-pair       w0 = 2; x0 = x1 = 0, x2 = 1
//   words                    x0-x2 the three words the report gives
//   regs                     x0-x3 the four words the report gives, v0-v3 zero whole
//   scalars                  x0-x3 and v0-v3 zero, the vectors whole
//   bytes                    through x8, or x0 for an async entry, into a buffer of 0xaa: that
//                            many zero bytes, the tag where it goes, the rest untouched
//   witness                  a table whose slot at that offset is trylayer_witness_spy, which must
//                            be handed K in x0 and x20, the table in x1 and the buffer in x8, and
//                            whose 0x2a must be in the buffer; x20 the marker again after
//   modify                   x0 a buffer of 0xaa, and what modify_ok says
//   init                     a buffer of 0xaa in x8, and what init_ok says
//   default:metadata         a buffer of 0xaa in x8, or for an async entry x0, and what built_ok
//                            says
//
// and a stub that ends on the plain tail -- zero, standin, bytes, witness -- hands back its own
// name until the reporter slots are filled (`armed`), and oslift_missing's 0 after; an async one
// 0 either way.
static int typed_ok(void *h, void *p, const char *sym, FILE *report, int async, int armed) {
	char outcome[64], ret[32];
	outcome_in(report, sym, outcome, sizeof outcome);
	field_in(report, sym, "ret", ret, sizeof ret);
	unsigned char buf[4096 + 16];
	memset(buf, 0xaa, sizeof buf);
	uint64_t ctx[4] = { 0 }, table[512] = { 0 };
	static uint64_t key_type[2];
	struct call c;
	memset(&c, 0, sizeof c);
	for (unsigned k = 0; k < 9; k++) c.x[k] = 0x5eed000000000000ull + k;
	for (unsigned k = 0; k < 4; k++) c.d[k] = 1.5 + k;
	for (unsigned k = 0; k < 8; k++) c.q[k] = 0x5eedf00d00000000ull + k;
	c.x20 = 0x2020;
	if (async) c.x22 = (uint64_t)(uintptr_t)ctx;
	if (!strcmp(ret, "modify")) {
		if (async) return 0;
		c.x[0] = (uint64_t)(uintptr_t)buf;
		trylayer_call(p, &c);
		char built[32];
		field_in(report, sym, "built", built, sizeof built);
		if (*built)
			return !c.resumed && c.x20 == 0x2020 &&
			       built_modify_ok(h, p, sym, report, &c, buf, 64, armed);
		return !c.resumed && c.x20 == 0x2020 &&
		       modify_ok(h, p, sym, report, &c, buf, 64, outcome, armed);
	}
	if (!strcmp(ret, "receiver")) return receiver_ok(h, p, sym, report, async, armed);
	if (!strcmp(ret, "init")) {
		if (async) return 0;
		c.x[8] = (uint64_t)(uintptr_t)buf;
		trylayer_call(p, &c);
		return !c.resumed && init_ok(h, sym, report, &c, buf, sizeof buf, armed);
	}
	unsigned bytes = 0, tag = 0, tag_at = 0, witness = 0;
	if (!strcmp(ret, "bytes")) {
		bytes = number_in(report, sym, "bytes");
		tag = number_in(report, sym, "tag");
		tag_at = number_in(report, sym, "tag_at");
		if (bytes > 512 || tag_at >= 512) return 0;
		c.x[async ? 0 : 8] = (uint64_t)(uintptr_t)buf;
	} else if (!strcmp(ret, "witness")) {
		witness = number_in(report, sym, "witness");
		if (!witness || witness % 8 || witness / 8 >= 512 || async) return 0;
		table[witness / 8] = (uint64_t)(uintptr_t)trylayer_witness_spy;
		memset(trylayer_witness_seen, 0, sizeof trylayer_witness_seen);
		c.x[0] = c.x[1] = (uint64_t)(uintptr_t)key_type;
		c.x[2] = (uint64_t)(uintptr_t)table;
		c.x[8] = (uint64_t)(uintptr_t)buf;
	}
	int built = !strcmp(outcome, "default:metadata");
	struct runtime rt;
	if (built) {
		if (!runtime_load(&rt)) return 0;
		c.x[async ? 0 : 8] = (uint64_t)(uintptr_t)buf;
	}
	trylayer_call(p, &c);
	if (async ? !c.resumed || c.x20 != 0 : c.resumed) return 0;
	if (!async && c.x20 != 0x2020) return 0;
	if (built) return built_ok(&rt, h, sym, report, &c, buf, sizeof buf, armed, async);

	if (!strcmp(outcome, "default:float"))
		return c.d[0] == 0 && c.d[1] == 0 && c.d[2] == 0 && c.d[3] == 0;
	if (!strcmp(outcome, "default:self")) return c.x[0] == 0x2020;
	if (!strcmp(outcome, "default:equal")) return (uint32_t)c.x[0] == 1;
	if (!strcmp(outcome, "default:text")) {
		// The empty array's slot is filled with the reporters', so until then x3 is 0.
		void *want = armed ? dlsym(RTLD_DEFAULT, "_swiftEmptyArrayStorage") : NULL;
		return c.x[0] == 0 && c.x[1] == 0xe000000000000000ull && (uint8_t)c.x[2] == 0 &&
		       (want || !armed) && c.x[3] == (uint64_t)(uintptr_t)want;
	}
	if (!strcmp(outcome, "default:string"))
		return c.x[0] == 0 && c.x[1] == 0xe000000000000000ull;
	// Its own name, the immortal String a literal of it is: the ASCII, NFC and tail-allocated
	// flags over its count, and the name's bytes and a NUL 32 past x1's address.
	if (!strcmp(outcome, "default:name")) {
		size_t n = strlen(sym);
		const char *bytes = (const char *)(uintptr_t)((c.x[1] & 0x0fffffffffffffffull) + 32);
		return c.x[0] == (0xd000000000000000ull | n) && c.x[1] >> 60 == 0x8 &&
		       !memcmp(bytes, sym, n + 1);
	}
	// An imported string type's own name: a constant CFString in the layer, its flags clang's for
	// 8-bit characters and its length the name's; armed, of the constant-string class and holding
	// the name's characters.
	if (!strcmp(outcome, "default:own-name")) {
		const uint64_t *cf = (const uint64_t *)(uintptr_t)c.x[0];
		Dl_info in, self;
		size_t n = strlen(sym);
		if (!cf || !dladdr(cf, &in) || !dladdr(p, &self) || in.dli_fbase != self.dli_fbase ||
		    cf[1] != 0x7c8 || cf[3] != n)
			return 0;
		return !armed ||
		       (cf[0] == (uint64_t)(uintptr_t)dlsym(RTLD_DEFAULT, "__CFConstantStringClassReference") &&
		        cf[2] && !memcmp((const char *)(uintptr_t)cf[2], sym, n));
	}
	static const char *const empties[][2] = {
		{ "default:empty-array", "_swiftEmptyArrayStorage" },
		{ "default:empty-dictionary", "_swiftEmptyDictionarySingleton" },
		{ "default:empty-set", "_swiftEmptySetSingleton" } };
	// The singletons' slots are filled with the reporters', so until then the stub hands back 0.
	for (unsigned k = 0; k < 3; k++)
		if (!strcmp(outcome, empties[k][0])) {
			void *want = armed ? dlsym(RTLD_DEFAULT, empties[k][1]) : NULL;
			return (want || !armed) && c.x[0] == (uint64_t)(uintptr_t)want;
		}
	if (!strcmp(ret, "zero-pair")) return c.x[0] == 0 && c.x[1] == 0;
	if (!strcmp(ret, "nil-tagged")) return c.x[0] == 0 && c.x[1] == 1;
	if (!strcmp(ret, "nil-byte")) return (uint32_t)c.x[0] == 2;
	if (!strcmp(ret, "nil-pair")) return c.x[0] == 0 && c.x[1] == 0 && c.x[2] == 1;
	int vectors_zero = 1;
	for (unsigned k = 0; k < 8; k++) vectors_zero &= c.q[k] == 0;
	if (!strcmp(ret, "words") || !strcmp(ret, "regs")) {
		char v[160];
		field_in(report, sym, "words", v, sizeof v);
		char *at = v;
		unsigned words = !strcmp(ret, "regs") ? 4 : 3;
		for (unsigned k = 0; k < words; k++)
			if (c.x[k] != strtoull(at, &at, 16)) return 0;
		return words == 3 || vectors_zero;
	}
	if (!strcmp(ret, "scalars"))
		return !c.x[0] && !c.x[1] && !c.x[2] && !c.x[3] && vectors_zero;
	if (!strcmp(ret, "bytes")) {
		for (unsigned i = 0; i < sizeof buf; i++) {
			unsigned want = tag && i == tag_at ? tag : i < bytes ? 0 : 0xaa;
			if (buf[i] != want) return 0;
		}
	} else if (!strcmp(ret, "witness")) {
		uint64_t k = (uint64_t)(uintptr_t)key_type;
		if (trylayer_witness_seen[0] != k ||
		    trylayer_witness_seen[1] != (uint64_t)(uintptr_t)table ||
		    trylayer_witness_seen[2] != k ||
		    trylayer_witness_seen[3] != (uint64_t)(uintptr_t)buf || buf[0] != 0x2a)
			return 0;
	}
	// The plain tail's x0, which is all a stub of zero or no storage gives back.
	if (async) return c.x[0] == 0;
	return armed ? c.x[0] == 0 : c.x[0] && !strcmp((const char *)(uintptr_t)c.x[0], sym);
}

// Whether calling `fn` traps. In a child, since a trap is the right answer and would end this.
// Whether a C string constant's word, armed, holds a CFString whose characters are `name`.
// CoreFoundation is SwiftUI's, which main() loads first, so it is asked through dlsym rather than
// linked.
static int cvar_string_ok(const void *var, const char *name) {
	typedef unsigned long (*type_id_fn)(const void *);
	typedef unsigned long (*string_type_id_fn)(void);
	typedef unsigned char (*get_cstring_fn)(const void *, char *, long, uint32_t);
	type_id_fn type_id = (type_id_fn)dlsym(RTLD_DEFAULT, "CFGetTypeID");
	string_type_id_fn string_type_id = (string_type_id_fn)dlsym(RTLD_DEFAULT, "CFStringGetTypeID");
	get_cstring_fn get_cstring = (get_cstring_fn)dlsym(RTLD_DEFAULT, "CFStringGetCString");
	const void *string = var ? *(const void *const *)var : NULL;
	char got[512];
	return string && type_id && string_type_id && get_cstring &&
	       type_id(string) == string_type_id() &&
	       get_cstring(string, got, sizeof got, 0x08000100u /* kCFStringEncodingUTF8 */) &&
	       !strcmp(got, name);
}

// ---- stand-in enums ----

// What the layer binds an enum stand-in's witness word to after the empty tuple's (mklayer.h's
// ENUM_VWT_NAME), and the bind that lays a frozen one out instead.
#define ENUM_WITNESSES "oslift_standin_enum_witnesses"
#define BIND_FROZEN_LAYOUT 5u
#define HAS_ENUM_WITNESSES 0x00200000u

// The names the layer's dlsym binds write into `word`, in the filler's order; how many, and
// whether a frozen layout is bound there too.
static unsigned word_binds(void *h, const void *word, const char **names, unsigned max,
                           int *frozen) {
	const struct bind_table *tbl = dlsym(h, "oslift_layer_binds");
	Dl_info info;
	unsigned n = 0;
	*frozen = 0;
	if (!tbl || !dladdr(tbl, &info)) return 0;
	const struct bind *b = (const void *)(tbl + 1);
	const char *strs = (const char *)tbl + tbl->strings_offset;
	uint64_t at = (uint64_t)((const char *)word - (const char *)info.dli_fbase);
	for (uint32_t i = 0; i < tbl->count; i++) {
		if (b[i].slot != at) continue;
		if (b[i].kind == BIND_FROZEN_LAYOUT) *frozen = 1;
		if (b[i].kind == BIND_DLSYM && n < max) names[n++] = strs + b[i].arg;
	}
	return n;
}

// Whether a stand-in enum's value witnesses are what an app's code needs of them -- `table`, the
// pack's: no bytes, stride 1, no extra inhabitants, the enum witnesses; getEnumTag the one case
// over any bytes, destructiveInjectEnumTag of any tag and destructiveProjectEnumData writing
// nothing, a copy writing nothing; and an Optional of it one byte, its own tag, which the stand-in's
// single-payload witnesses store and read back and the Optional's getEnumTag reads the same.
static int enum_witnesses_behave(const struct runtime *rt, const void *md, const void *table,
                                 const char **why) {
	const struct witnesses *w = built_witnesses(md);
	*why = "the metadata is not an enum's, or its witnesses are not the pack's table";
	if (*(const uint64_t *)md != 0x201 || (const void *)w != table) return 0;
	*why = "not no bytes, stride 1, aligned to 1, no extra inhabitants, with enum witnesses";
	if (w->size || w->stride != 1 || (w->flags & 0xff) || w->extra_inhabitants ||
	    !(w->flags & HAS_ENUM_WITNESSES))
		return 0;
	unsigned char buf[16], copy[16];
	fill(buf, sizeof buf, 0xaa);
	fill(copy, sizeof copy, 0x55);
	*why = "getEnumTag is not the one case over bytes it has none of";
	if (w->get_enum_tag(buf, md) != 0) return 0;
	for (unsigned tag = 0; tag < 8; tag += 3) w->destructive_inject_enum_tag(buf, tag, md);
	w->destructive_project_enum_data(buf, md);
	*why = "injecting a tag or projecting wrote something, or the tag is not the one case after";
	if (!all(buf, sizeof buf, 0xaa) || w->get_enum_tag(buf, md) != 0) return 0;
	*why = "a copy wrote something";
	if (w->initialize_with_copy(copy, buf, md) != copy || !all(copy, sizeof copy, 0x55)) return 0;
	w->destroy(buf, md);
	const void *optional = (const void *)(uintptr_t)rt->optional_of(0, md).a;
	const struct witnesses *ow = optional ? built_witnesses(optional) : NULL;
	*why = "an Optional of it is not one byte";
	if (!ow || ow->size != 1) return 0;
	*why = "nil of an Optional of it is not its tag byte 1, or a value its byte 0";
	w->store_enum_tag_single_payload(buf, 1, 1, md);
	if (buf[0] != 1 || !all(buf + 1, sizeof buf - 1, 0xaa) ||
	    w->get_enum_tag_single_payload(buf, 1, md) != 1 || ow->get_enum_tag(buf, optional) != 1)
		return 0;
	w->store_enum_tag_single_payload(buf, 0, 1, md);
	if (buf[0] != 0 || w->get_enum_tag_single_payload(buf, 1, md) != 0 ||
	    ow->get_enum_tag(buf, optional) != 0)
		return 0;
	return 1;
}

// What the enums checked came to, for the summary line: plain ones and generic ones made with Int,
// whose witnesses were called; generic ones whose pattern was read; frozen ones, laid out instead.
struct enum_tally { unsigned shown, plain, made, read, frozen; };

// A stand-in enum's descriptor, armed. Its witness word -- the metadata's, or for a generic one
// its pattern's -- is bound to the empty tuple's and then to the pack's enum table, and holds the
// table where the pack has one and the empty tuple's where it does not; with the table, its
// witnesses behave (enum_witnesses_behave). A generic one is instantiated with Int for each
// argument where it has no requirements and no pack; otherwise its pattern is only read. A frozen
// one's table is laid out by the pack's frozen_witnesses.c, which shim/ondevice/tryfrozen.c
// checks: that a layout is bound is all that is checked here.
static int enum_ok(const struct runtime *rt, const uint32_t *td, void *h, const char *sym,
                   const void *table, int quiet, struct enum_tally *t) {
	const char *why = "not an enum's descriptor, or no access function";
	struct two_words (*access)(uintptr_t, const void *, const void *, const void *) =
	    (struct two_words (*)(uintptr_t, const void *, const void *, const void *))
	    rel((const int32_t *)td + 3);
	if ((td[0] & 0x1f) != 18 || !access) goto bad;
	int generic = (td[0] & 0x80) != 0;
	const int32_t *pattern = generic ? rel((const int32_t *)td + 8) : NULL;
	const void *md = NULL, *const *word;
	if (generic) {
		why = "a generic enum without a pattern whose witnesses are loaded from a word";
		if (!pattern || !(pattern[3] & 1)) goto bad;
		word = (const void *const *)(const void *)((const char *)&pattern[3] + (pattern[3] & ~1));
	} else {
		md = (const void *)(uintptr_t)access(0, NULL, NULL, NULL).a;
		why = "no metadata";
		if (!md) goto bad;
		word = (const void *const *)md - 1;
	}
	const char *names[4];
	int frozen;
	unsigned n = word_binds(h, word, names, 4, &frozen);
	if (frozen) { t->frozen++; return 1; }
	why = "its witness word is not bound to the empty tuple's and then the pack's enum table";
	if (n != 2 || strcmp(names[0], "$sytWV") || strcmp(names[1], ENUM_WITNESSES)) goto bad;
	why = "its witness word holds neither the pack's enum table nor, without one, the empty tuple's";
	if (*word != (table ? table : dlsym(RTLD_DEFAULT, "$sytWV"))) goto bad;
	if (!table) return 1;
	if (generic) {
		// The completion function a frozen one has, and requirements, are not this check's.
		const uint16_t *head = (const uint16_t *)((const char *)td + 36);
		if (pattern[1] || head[1] || head[3] || !head[2] || head[2] > 3) { t->read++; return 1; }
		const void *i = dlsym(RTLD_DEFAULT, "$sSiN");
		md = (const void *)(uintptr_t)access(0, i, i, i).a;
		why = "no metadata instantiated with Int";
		if (!md) goto bad;
	}
	if (!enum_witnesses_behave(rt, md, table, &why)) goto bad;
	if (generic) t->made++;
	else t->plain++;
	if (!quiet && !t->shown++) {
		struct two_words name = rt->type_name(md, 1);
		printf("  enum %.*s: 0 bytes, stride 1, case 0 whatever is injected, an Optional's byte "
		       "its tag\n", (int)name.b, (const char *)(uintptr_t)name.a);
	}
	return 1;
bad:
	if (!quiet) printf("  enum %.60s: %s\n", sym, why);
	return 0;
}

// ---- opaque results answered with self ----

// Fake metadata, each a word whose value witnesses are fake_vwt, whose initializeWithCopy is a spy
// recording what it was handed. x0-x7 hold the first eight, the stack words of a call the next
// eight, and the last is what a type's access function is made to hand back; which one the spy
// sees says where a member read its metadata from.
#define FAKES 17
static uint64_t fake_vwt[10];
static uint64_t fakes[FAKES][2];
static void *copied_dest;
static const void *copied_src, *copied_md;
static uint64_t copied_word;

static const void *fake(unsigned k) {
	return &fakes[k][1];
}

static void *copy_spy(void *dest, const void *src, const void *md) {
	copied_dest = dest;
	copied_src = src;
	copied_md = md;
	copied_word = src ? *(const uint64_t *)src : 0;
	return dest;
}

static struct two_words fake_access(uintptr_t request) {
	(void)request;
	return (struct two_words){ (uint64_t)(uintptr_t)fake(FAKES - 1), 0 };
}

// A member called as swiftc calls one: x0-x7, the result buffer in x8, self in x20 and eight
// words on the stack, as the member finds them when it is entered.
struct member_call {
	const void *fn;
	uint64_t x[8];
	uint64_t x8, x20;
	uint64_t stack[8];
	uint64_t r0;
};

__attribute__((naked)) static void member_call(struct member_call *c) {
	__asm__("stp x29, x30, [sp, #-32]!\n"
	        "mov x29, sp\n"
	        "stp x19, x20, [sp, #16]\n"
	        "mov x19, x0\n"
	        "sub sp, sp, #64\n"
	        "ldp x9, x10, [x19, #88]\n"
	        "stp x9, x10, [sp]\n"
	        "ldp x9, x10, [x19, #104]\n"
	        "stp x9, x10, [sp, #16]\n"
	        "ldp x9, x10, [x19, #120]\n"
	        "stp x9, x10, [sp, #32]\n"
	        "ldp x9, x10, [x19, #136]\n"
	        "stp x9, x10, [sp, #48]\n"
	        "ldp x0, x1, [x19, #8]\n"
	        "ldp x2, x3, [x19, #24]\n"
	        "ldp x4, x5, [x19, #40]\n"
	        "ldp x6, x7, [x19, #56]\n"
	        "ldr x8, [x19, #72]\n"
	        "ldr x20, [x19, #80]\n"
	        "ldr x16, [x19]\n"
	        "blr x16\n"
	        "str x0, [x19, #152]\n"
	        "add sp, sp, #64\n"
	        "ldp x19, x20, [sp, #16]\n"
	        "ldp x29, x30, [sp], #32\n"
	        "ret\n");
}

// A member answered with self, armed: whether it copies into x8, with the metadata the report
// says, self from x20 or the value or address the report names.
static int member_ok(void *p, FILE *report, const char *sym, int quiet) {
	char metadata[32], value[32], address[32];
	field_in(report, sym, "metadata", metadata, sizeof metadata);
	field_in(report, sym, "value", value, sizeof value);
	field_in(report, sym, "address", address, sizeof address);
	for (unsigned k = 0; k < FAKES; k++) fakes[k][0] = (uint64_t)(uintptr_t)fake_vwt;
	fake_vwt[2] = (uint64_t)(uintptr_t)copy_spy;
	uint64_t result[4] = {0}, self_word = 0x5e1f5e1fu;
	struct member_call c = { .fn = p, .x8 = (uint64_t)(uintptr_t)result,
	                         .x20 = (uint64_t)(uintptr_t)&self_word };
	for (unsigned r = 0; r < 8; r++) {
		c.x[r] = (uint64_t)(uintptr_t)fake(r);
		c.stack[r] = (uint64_t)(uintptr_t)fake(8 + r);
	}
	const void *want_md = fake(FAKES - 1);
	const void **slot = NULL, *was = NULL;
	if (*metadata) {
		if (metadata[0] == 'x') want_md = fake((unsigned)atoi(metadata + 1));
		else if (!strncmp(metadata, "sp+", 3)) want_md = fake(8 + (unsigned)atoi(metadata + 3) / 8);
		else want_md = NULL;
	} else {
		// A type's: its access function's slot is the one its fifth instruction loads.
		slot = slot_of((const char *)p + 16);
		if (!slot) {
			if (!quiet) printf("  member %.44s loads no access function's slot\n", sym);
			return 0;
		}
		was = *slot;
		*slot = (const void *)fake_access;
		// Its one value, in the register the report names, is a marker the copy has to read.
		if (*value) c.x[atoi(value + 1)] = 0x7a1e0000u + (uint64_t)atoi(value + 1);
	}
	copied_dest = NULL;
	copied_src = copied_md = NULL;
	copied_word = 0;
	if (want_md) member_call(&c);
	if (slot) *slot = was;
	int ok = want_md && copied_dest == result && copied_md == want_md &&
	         c.r0 == (uint64_t)(uintptr_t)result;
	if (*metadata || *address) ok = ok && copied_src == &self_word;
	else ok = ok && *value && copied_word == 0x7a1e0000u + (uint64_t)atoi(value + 1);
	if (!ok && !quiet)
		printf("  member %.44s copied %p from %p (%#llx) with %p, want %p from %s with %p\n", sym,
		       copied_dest, copied_src, (unsigned long long)copied_word, copied_md,
		       (void *)result, *metadata || *address ? "x20" : value, want_md);
	return ok;
}

typedef __attribute__((swiftcall)) const void *(*by_name_fn)(const char *, size_t, const void *,
                                                             const void *const *);
typedef __attribute__((swiftcall)) const void *(*opaque_conformance_fn)(const void *const *,
                                                                        const void *, unsigned);
static const void *name_slot;
static char opaque_name[64];

// Whether this checks a descriptor answered with self: a type's own whose member declares no
// parameters, or a View extension's member's that declares none, for which Text is a Self there
// is always. Any other is counted as defined.
static int opaque_checkable(FILE *report, const char *sym) {
	char params[16], type[512], proto[512];
	field_in(report, sym, "params", params, sizeof params);
	field_in(report, sym, "type", type, sizeof type);
	field_in(report, sym, "protocol", proto, sizeof proto);
	return atoi(params) == 0 && (*type || !strcmp(proto, "$s7SwiftUI4ViewMp"));
}

// A descriptor answered with self, armed: by name, with the arguments a body type gives it, the
// type it says; and its conformance the runtime's own for that type.
static int opaque_desc_ok(const struct runtime *rt, const void *desc, FILE *report,
                          const char *sym, int quiet) {
	by_name_fn by_name = (by_name_fn)dlsym(RTLD_DEFAULT, "swift_getTypeByMangledNameInContext");
	opaque_conformance_fn conformance =
	    (opaque_conformance_fn)dlsym(RTLD_DEFAULT, "swift_getOpaqueTypeConformance");
	char type[512], proto[512], ma[600];
	field_in(report, sym, "type", type, sizeof type);
	field_in(report, sym, "protocol", proto, sizeof proto);
	const void *p = dlsym(RTLD_DEFAULT, proto), *want = NULL, *key[2] = { NULL, NULL };
	const char *args = *type ? "y_Qo_" : "y7SwiftUI4TextV_Qo_";
	if (*type) {
		snprintf(ma, sizeof ma, "$s%sMa", type);
		void *access = dlsym(RTLD_DEFAULT, ma);
		if (access) want = (const void *)(uintptr_t)((struct two_words (*)(uintptr_t))access)(0).a;
	} else if (by_name) {
		want = by_name("7SwiftUI4TextV", 14, NULL, NULL);
		key[0] = want;
		key[1] = want && p ? rt->conforms_to(want, p) : NULL;
	}
	const void *want_wt = want && p ? rt->conforms_to(want, p) : NULL;
	name_slot = desc;
	opaque_name[0] = 0x02;
	int32_t rel = (int32_t)((intptr_t)&name_slot - (intptr_t)(opaque_name + 1));
	memcpy(opaque_name + 1, &rel, 4);
	size_t n = strlen(args);
	memcpy(opaque_name + 5, args, n);
	const void *md = by_name && want ? by_name(opaque_name, 5 + n, NULL, NULL) : NULL;
	const void *wt = md && conformance ? conformance(*type ? NULL : key, desc, 1) : NULL;
	int ok = want && want_wt && md == want && wt == want_wt;
	if (!ok && !quiet)
		printf("  opaque %.44s resolves to %p (want %p), its conformance %p (want %p)\n", sym,
		       md, want, wt, want_wt);
	return ok;
}

static int traps(void *fn) {
	fflush(stdout);
	pid_t pid = fork();
	if (pid == 0) { ((void (*)(void))fn)(); _exit(0); }
	int status = 0;
	if (pid < 0 || waitpid(pid, &status, 0) != pid) return 0;
	return WIFSIGNALED(status) && WTERMSIG(status) == SIGTRAP;
}

// An async entry is a code symbol whose Tu record is in the gap too, the same pairing mklayer makes.
static int is_async_entry(const char *sym, char **lines, unsigned nlines) {
	size_t n = strlen(sym);
	for (unsigned i = 0; i < nlines; i++)
		if (strlen(lines[i]) == n + 2 && !strncmp(lines[i], sym, n) && ends(lines[i], "Tu"))
			return 1;
	return 0;
}

// ---- stubs that throw ----

// Whether an error a stub threw is a CancellationError, as the runtime reads the box a catch is
// handed -- its type CancellationError's metadata, its conformance the table swift_getWitnessTable
// makes for it -- releasing it after, as the catch does.
static int cancellation_error(uint64_t box) {
	struct { const void *value, *type, *conformance; } got = { 0 };
	void *scratch = NULL;
	void (*get_value)(uint64_t, void **, void *) = dlsym(RTLD_DEFAULT, "swift_getErrorValue");
	void (*release)(uint64_t) = dlsym(RTLD_DEFAULT, "swift_errorRelease");
	struct two_words (*access)(uintptr_t) = dlsym(RTLD_DEFAULT, "$sScEMa");
	const void *(*table)(const void *, const void *, const void *) =
	    dlsym(RTLD_DEFAULT, "swift_getWitnessTable");
	const void *conformance = dlsym(RTLD_DEFAULT, "$sScEs5ErrorsMc");
	if (!box || !get_value || !release || !access || !table || !conformance) return 0;
	get_value(box, &scratch, &got);
	const void *md = (const void *)(uintptr_t)access(0).a;
	int ok = got.value && got.type == md && got.conformance == table(conformance, md, NULL);
	release(box);
	return ok;
}

// A stub that throws, called as swiftc calls a throwing function with junk in what it should not
// read. `armed`: its five slots and the reporters filled, it throws, having reported `name`.
// Unarmed it is the stub it would have been -- its own name back and x21 still zero; an async one
// traps, which traps() has checked in a child, so it is not called here.
static int throw_ok(void *p, const char *name, int async, int armed, int quiet) {
	uint64_t ctx[4] = { 0 };
	struct call c;
	memset(&c, 0, sizeof c);
	for (unsigned k = 0; k < 9; k++) c.x[k] = 0x5eed000000000000ull + k;
	for (unsigned k = 0; k < 4; k++) c.d[k] = 1.5 + k;
	c.x20 = 0x2020;
	if (async) c.x22 = (uint64_t)(uintptr_t)ctx;
	reached_sync = reached_async = NULL;
	trylayer_call(p, &c);
	int ok;
	if (!armed) {
		ok = !async && !c.resumed && !c.x21 && c.x20 == 0x2020 && c.x[0] &&
		     !strcmp((const char *)(uintptr_t)c.x[0], name);
	} else {
		uint64_t error = async ? c.x20 : c.x21;
		int how = async ? c.resumed && c.x22 == (uint64_t)(uintptr_t)ctx
		                : !c.resumed && c.x20 == 0x2020 && c.x21 != 0;
		int reported = reached_sync && !strcmp(reached_sync, name) && !reached_async;
		ok = how && reported && !c.x[0] && cancellation_error(error);
	}
	if (!ok && !quiet)
		printf("  %s stub %.44s: resumed %llu x0 %#llx x20 %#llx x21 %#llx, reported %s\n",
		       armed ? "armed" : "unarmed", name, (unsigned long long)c.resumed,
		       (unsigned long long)c.x[0], (unsigned long long)c.x20, (unsigned long long)c.x21,
		       reached_sync ? reached_sync : "-");
	return ok;
}

// ---- forwarders that put a parameter in ----

// What an inserting forwarder is called with -- x0-x8, x20 and sixteen stack words -- and its
// result; and what the spy in its target slot saw of the same. The offsets are the assembly's.
struct insert_call { uint64_t x[9], x20, stack[16], ret; };
struct insert_call trylayer_insert_seen;
void trylayer_insert_call(const void *fn, struct insert_call *c);
void trylayer_insert_spy(void);
uint64_t trylayer_insert_check(void);

__asm__(
    ".text\n"
    ".p2align 2\n"
    "_trylayer_insert_call:\n"
    "\tstp x29, x30, [sp, #-32]!\n"
    "\tmov x29, sp\n"
    "\tstp x19, x20, [sp, #16]\n"
    "\tmov x19, x1\n"
    "\tmov x16, x0\n"
    "\tsub sp, sp, #128\n"
    "\tldp x10, x11, [x19, #80]\n\tstp x10, x11, [sp]\n"
    "\tldp x10, x11, [x19, #96]\n\tstp x10, x11, [sp, #16]\n"
    "\tldp x10, x11, [x19, #112]\n\tstp x10, x11, [sp, #32]\n"
    "\tldp x10, x11, [x19, #128]\n\tstp x10, x11, [sp, #48]\n"
    "\tldp x10, x11, [x19, #144]\n\tstp x10, x11, [sp, #64]\n"
    "\tldp x10, x11, [x19, #160]\n\tstp x10, x11, [sp, #80]\n"
    "\tldp x10, x11, [x19, #176]\n\tstp x10, x11, [sp, #96]\n"
    "\tldp x10, x11, [x19, #192]\n\tstp x10, x11, [sp, #112]\n"
    "\tldp x0, x1, [x19]\n"
    "\tldp x2, x3, [x19, #16]\n"
    "\tldp x4, x5, [x19, #32]\n"
    "\tldp x6, x7, [x19, #48]\n"
    "\tldp x8, x20, [x19, #64]\n"
    "\tblr x16\n"
    "\tstr x0, [x19, #208]\n"
    "\tadd sp, sp, #128\n"
    "\tldp x19, x20, [sp, #16]\n"
    "\tldp x29, x30, [sp], #32\n"
    "\tret\n"
    "_trylayer_insert_spy:\n"
    "\tadrp x9, _trylayer_insert_seen@PAGE\n"
    "\tadd x9, x9, _trylayer_insert_seen@PAGEOFF\n"
    "\tstp x0, x1, [x9]\n"
    "\tstp x2, x3, [x9, #16]\n"
    "\tstp x4, x5, [x9, #32]\n"
    "\tstp x6, x7, [x9, #48]\n"
    "\tstp x8, x20, [x9, #64]\n"
    "\tldp x10, x11, [sp]\n\tstp x10, x11, [x9, #80]\n"
    "\tldp x10, x11, [sp, #16]\n\tstp x10, x11, [x9, #96]\n"
    "\tldp x10, x11, [sp, #32]\n\tstp x10, x11, [x9, #112]\n"
    "\tldp x10, x11, [sp, #48]\n\tstp x10, x11, [x9, #128]\n"
    "\tldp x10, x11, [sp, #64]\n\tstp x10, x11, [x9, #144]\n"
    "\tldp x10, x11, [sp, #80]\n\tstp x10, x11, [x9, #160]\n"
    "\tldp x10, x11, [sp, #96]\n\tstp x10, x11, [x9, #176]\n"
    "\tldp x10, x11, [sp, #112]\n\tstp x10, x11, [x9, #192]\n"
    "\tstp x29, x30, [sp, #-16]!\n"
    "\tmov x29, sp\n"
    "\tbl _trylayer_insert_check\n"
    "\tldp x29, x30, [sp], #16\n"
    "\tret\n");

_Static_assert(offsetof(struct insert_call, x20) == 72 &&
               offsetof(struct insert_call, stack) == 80 &&
               offsetof(struct insert_call, ret) == 208, "trylayer_insert_call's offsets");

// What the spy holds the inserted value to, while it is still the target's to take: its register,
// its type, a value the type's literal made, the type's ==, and whether they were equal.
static struct {
	int at;
	const void *md, *const *eq_wt;
	const void *eq;
	void *ref;
	int equal;
} inserting;
#define INSERT_RESULT 0x7e57ull

uint64_t trylayer_insert_check(void) {
	void *value = (void *)(uintptr_t)trylayer_insert_seen.x[inserting.at];
	inserting.equal = value && call_swift(inserting.eq, (uint64_t)value, (uint64_t)inserting.ref,
	                                      (uint64_t)inserting.md, (uint64_t)inserting.eq_wt,
	                                      inserting.md, NULL, NULL, NULL) & 1;
	// The target owns its arguments: the value is destroyed as it would destroy it.
	if (value) ((void (*)(void *, const void *))witness_words(inserting.md)[1])(value, inserting.md);
	return INSERT_RESULT;
}

static void *insert_released;
static void insert_release_spy(void *object) { insert_released = object; }

// Every slot a layer's bind table names `name` in, up to `cap` of them, into slots; how many. The
// forwarders' release is one of them: the modify coroutines' continuations bind the same name.
static unsigned bound_slots(void *h, const char *name, const void ***slots, unsigned cap) {
	const struct bind_table *tbl = dlsym(h, "oslift_layer_binds");
	Dl_info info;
	unsigned n = 0;
	if (!tbl || !dladdr(tbl, &info) || !info.dli_fbase) return 0;
	const struct bind *b = (const void *)(tbl + 1);
	const char *strs = (const char *)tbl + tbl->strings_offset;
	for (uint32_t i = 0; i < tbl->count && n < cap; i++)
		if (b[i].kind == BIND_DLSYM && !strcmp(strs + b[i].arg, name))
			slots[n++] = (const void **)(void *)((char *)info.dli_fbase + b[i].slot);
	return n;
}

// An armed forwarder that puts a parameter in, called with markers -- x(r) 100 + r, x8 108, x20
// 120, stack word w 200 + w -- and its target swapped for the spy: what reaches the spy is the
// report's plan, the value in x(at) is its type's empty literal, the spy's result comes back, and
// a released reference is the marker of the register it was left out of.
static int insert_ok(void *h, void *p, FILE *report, const char *sym, int quiet) {
	char target[8192], at[16], first[16], released[8], accessor[512], literal[512];
	field_in(report, sym, "target", target, sizeof target);
	field_in(report, sym, "at", at, sizeof at);
	field_in(report, sym, "first", first, sizeof first);
	field_in(report, sym, "released", released, sizeof released);
	field_in(report, sym, "accessor", accessor, sizeof accessor);
	field_in(report, sym, "literal", literal, sizeof literal);
	const char *why = "the report says no register, accessor or literal";
	const void **slot = slot_of(p), **releases[8], *was_releases[8];
	unsigned n_releases = bound_slots(h, "swift_unknownObjectRelease", releases, 8);
	struct two_words (*acc)(uintptr_t) = *accessor ? dlsym(RTLD_DEFAULT, accessor) : NULL;
	const void *lit = *literal ? dlsym(RTLD_DEFAULT, literal) : NULL;
	const void *want = dlsym(RTLD_DEFAULT, target[0] == '_' ? target + 1 : target);
	const void *equatable = dlsym(RTLD_DEFAULT, "$sSQMp");
	const void *(*conforms)(const void *, const void *) =
	    dlsym(RTLD_DEFAULT, "swift_conformsToProtocol");
	int a = *at ? atoi(at) : -1, f = *first ? atoi(first) : -1;
	if (a < 0 || a > 7 || (f >= 0 && (f < a || f > 7)) || !acc || !lit) goto bad;
	why = "the target slot does not hold the function the report names";
	if (!slot || !want || *slot != want) goto bad;
	why = "no release slot for a released reference";
	if (*released && !n_releases) goto bad;
	inserting.at = a;
	inserting.md = (const void *)(uintptr_t)acc(0).a;
	inserting.eq_wt = inserting.md && conforms && equatable ? conforms(inserting.md, equatable)
	                                                         : NULL;
	why = "the inserted type is not Equatable here";
	if (!inserting.eq_wt) goto bad;
	inserting.eq = inserting.eq_wt[1];
	inserting.ref = calloc(1, type_size(inserting.md) + 16);
	call_swift(lit, 0, 0xe000000000000000ull, 0, 0, NULL, inserting.ref, NULL, NULL);
	inserting.equal = 0;

	struct insert_call c;
	memset(&c, 0, sizeof c);
	memset(&trylayer_insert_seen, 0, sizeof trylayer_insert_seen);
	for (unsigned r = 0; r < 9; r++) c.x[r] = 100 + r;
	c.x20 = 120;
	for (unsigned w = 0; w < 16; w++) c.stack[w] = 200 + w;
	const void *was = *slot;
	*slot = (const void *)trylayer_insert_spy;
	for (unsigned k = 0; k < n_releases; k++) {
		was_releases[k] = *releases[k];
		*releases[k] = (const void *)insert_release_spy;
	}
	insert_released = NULL;
	trylayer_insert_call(p, &c);
	*slot = was;
	for (unsigned k = 0; k < n_releases; k++) *releases[k] = was_releases[k];
	((void (*)(void *, const void *))witness_words(inserting.md)[1])(inserting.ref, inserting.md);
	free(inserting.ref);

	const struct insert_call *s = &trylayer_insert_seen;
	why = "the registers are not the plan's";
	for (int r = 0; r < 8; r++) {
		uint64_t from = r < a ? 100u + (unsigned)r
		              : f >= 0 && r > f ? 100u + (unsigned)r : 99u + (unsigned)r;
		if (r != a && s->x[r] != from) goto bad;
	}
	why = "the stack words are not the plan's";
	for (unsigned w = 0; w < 16; w++)
		if (s->stack[w] != (f >= 0 ? 200 + w : w ? 199 + w : 107)) goto bad;
	why = "x8 or x20 did not reach the target as the caller left them";
	if (s->x[8] != 108 || s->x20 != 120) goto bad;
	why = "the inserted value is not its type's empty literal";
	if (!inserting.equal) goto bad;
	why = "the target's result did not come back";
	if (c.ret != INSERT_RESULT) goto bad;
	why = "the reference left out was not released, or something else was";
	if (*released ? insert_released != (void *)(uintptr_t)(100 + f) : insert_released != NULL)
		goto bad;
	return 1;
bad:
	if (!quiet) {
		printf("  inserting forwarder %.44s: %s\n", sym, why);
		printf("     x0-x8 %llu %llu %llu %llu %llu %llu %llu %llu %llu x20 %llu stack %llu %llu %llu\n",
		       (unsigned long long)trylayer_insert_seen.x[0], (unsigned long long)trylayer_insert_seen.x[1],
		       (unsigned long long)trylayer_insert_seen.x[2], (unsigned long long)trylayer_insert_seen.x[3],
		       (unsigned long long)trylayer_insert_seen.x[4], (unsigned long long)trylayer_insert_seen.x[5],
		       (unsigned long long)trylayer_insert_seen.x[6], (unsigned long long)trylayer_insert_seen.x[7],
		       (unsigned long long)trylayer_insert_seen.x[8], (unsigned long long)trylayer_insert_seen.x20,
		       (unsigned long long)trylayer_insert_seen.stack[0],
		       (unsigned long long)trylayer_insert_seen.stack[1],
		       (unsigned long long)trylayer_insert_seen.stack[15]);
	}
	return 0;
}

int main(int argc, char **argv) {
	if (argc < 2 || argc > 5) {
		fprintf(stderr, "usage: trylayer <dylib> [coverage.json [libs.txt [pack]]] < gap\n");
		return 2;
	}
	// A line at a time: a stub that faults ends the process, and what was found before it should
	// not end with it in a buffer.
	setvbuf(stdout, NULL, _IOLBF, 0);
	FILE *report = NULL;
	if (argc >= 3 && !(report = fopen(argv[2], "r"))) { perror(argv[2]); return 2; }
	// The empty-collection singletons a typed stub returns are libswiftCore's; the neutral types
	// whose witness tables a conformance copies are SwiftUI's.
	dlopen("/usr/lib/swift/libswiftCore.dylib", RTLD_NOW | RTLD_GLOBAL);
	dlopen("/System/Library/Frameworks/SwiftUI.framework/SwiftUI", RTLD_NOW | RTLD_GLOBAL);
	// The libraries the app links, as mklayer opened them (--libs): a built result's plan binds the
	// descriptor of a type in one of them, which only an open library answers for.
	FILE *libs = argc >= 4 ? fopen(argv[3], "r") : NULL;
	char lib[4096];
	while (libs && fgets(lib, sizeof lib, libs)) {
		lib[strcspn(lib, "\r\n")] = 0;
		if (*lib) dlopen(lib, RTLD_LAZY | RTLD_GLOBAL);
	}
	if (libs) fclose(libs);
	// Local, so nothing else this checks finds the pack's definitions, and its own binder finds no
	// layer to arm: the layer is opened local as well.
	if (argc == 5 && !(pack = dlopen(argv[4], RTLD_LAZY | RTLD_LOCAL)))
		printf("pack not opened: %s\n", dlerror());
	void *h = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
	if (!h) { printf("dlopen FAILED: %s\n", dlerror()); return 1; }
	layer = h;
	printf("dlopen ok\n");

	char line[8192];
	char **lines = NULL;
	unsigned nlines = 0, cap = 0;
	while (fgets(line, sizeof line, stdin)) {
		char *e = line + strlen(line);
		while (e > line && (e[-1] == '\n' || e[-1] == '\r')) *--e = 0;
		if (!*line) continue;
		if (nlines == cap) {
			cap = cap ? cap * 2 : 1024;
			lines = realloc(lines, cap * sizeof *lines);
			if (!lines) { printf("out of memory\n"); return 1; }
		}
		lines[nlines++] = strdup(line);
	}

	unsigned n[K_COUNT] = {0}, ok[K_COUNT] = {0}, bad = 0;
	char *regform_unarmed = calloc(nlines ? nlines : 1, 1);
	const char *kname[K_COUNT] = { "code", "data", "asyncptr", "null", "objc", "reporter",
	                               "typed", "defined", "accessor", "forwarder", "register",
	                               "conformance", "class", "variable", "opaque", "member",
	                               "throws", "enum", "inserted" };
	char *cvar_unarmed = calloc(nlines ? nlines : 1, 1);
	// A stub that throws, or a Tu record the report says leads to one, that was what it should be
	// before its slots were filled; checked again once they are.
	char *throw_unarmed = calloc(nlines ? nlines : 1, 1);
	// A forwarder that puts a parameter in, that was its stub before its slots were filled.
	char *insert_unarmed = calloc(nlines ? nlines : 1, 1);
	for (unsigned li = 0; li < nlines; li++) {
		const char *sym = lines[li];
		enum kind k = kind_for(report, sym);
		n[k]++;
		const char *look = sym[0] == '_' ? sym + 1 : sym;
		void *p = dlsym(h, look);

		if (k == K_NULL || k == K_OBJC) {
			if (!p) ok[k]++;
			else if (bad++ < 4) printf("  DEFINED but must not be: %.60s\n", sym);
			continue;
		}
		if (!p) { if (bad++ < 4) printf("  missing %s: %.58s\n", kname[k], sym); continue; }

		if (k == K_FWD || k == K_CONFORM || k == K_CLASS || k == K_OPAQUE_FN || k == K_ENUM) {
			continue;                       // once the reporters are in, or armed, below
		} else if (k == K_OPAQUE && !opaque_checkable(report, sym)) {
			// Defined, which is all that can be checked: its arguments are the app's to give.
			n[K_OPAQUE]--;
			n[K_DEFINED]++;
			ok[K_DEFINED]++;
		} else if (k == K_OPAQUE) {
			continue;                       // armed, below
		} else if (k == K_DEFINED) {
			ok[k]++;
		} else if (k == K_ACCESSOR && generic_accessor(h, sym)) {
			// Defined, which is all that can be checked: its arguments are the app's to give.
			n[K_ACCESSOR]--;
			n[K_DEFINED]++;
			ok[K_DEFINED]++;
		} else if (k == K_ACCESSOR) {
			if (accessor_ok(p)) ok[k]++;
			else if (bad++ < 4) printf("  accessor returned no stand-in metadata: %.44s\n", sym);
		} else if (k == K_THROW) {
			// Its fallback, until its slots are filled below: an async entry aborts.
			int async = is_async_entry(sym, lines, nlines);
			if (async ? traps(p) : throw_ok(p, sym, 0, 0, bad >= 4)) throw_unarmed[li] = 1;
			else bad++;
		} else if (k == K_CODE && typed(report, sym)) {
			// Its value, which it gives whether or not anything reports it.
			if (typed_ok(h, p, sym, report, is_async_entry(sym, lines, nlines), 0)) ok[k]++;
			else if (bad++ < 4) printf("  typed, unarmed: %.50s is not what its report says\n", sym);
		} else if (k == K_CODE && is_async_entry(sym, lines, nlines)) {
			if (traps(p)) ok[k]++;
			else if (bad++ < 4) printf("  async entry did not trap: %.44s\n", sym);
		} else if (k == K_INSERT) {
			// Its stub until its slots are filled; counted once it is armed, below.
			const char *got = ((const char *(*)(void))p)();
			if (got && !strcmp(got, sym)) insert_unarmed[li] = 1;
			else if (bad++ < 4) printf("  WRONG name: %.50s -> %s\n", sym, got ? got : "(null)");
		} else if (k == K_REGFORM) {
			// Its stub until its slot is filled; counted once it is armed, below.
			const char *got = ((const char *(*)(void))p)();
			if (got && !strcmp(got, sym)) regform_unarmed[li] = 1;
			else if (bad++ < 4) printf("  WRONG name: %.50s -> %s\n", sym, got ? got : "(null)");
		} else if (k == K_CODE) {
			const char *got = ((const char *(*)(void))p)();
			if (got && !strcmp(got, sym)) ok[k]++;
			else if (bad++ < 4) printf("  WRONG name: %.50s -> %s\n", sym, got ? got : "(null)");
		} else if (k == K_DATA) {
			if (*(const uint64_t *)p == 0) ok[k]++;
			else if (bad++ < 4) printf("  data not zero: %.52s\n", sym);
		} else if (k == K_CVAR) {
			char bytes[16];
			field_in(report, sym, "variable", bytes, sizeof bytes);
			size_t size = *bytes ? strtoul(bytes, NULL, 10) : 8, z = 0;
			while (z < size && !((const unsigned char *)p)[z]) z++;
			// A string's word is zero until it is armed, below; a variable of data is zero for good.
			if (z == size && !*bytes) cvar_unarmed[li] = 1;
			else if (z == size) ok[k]++;
			else if (bad++ < 4) printf("  variable not zero at byte %zu: %.40s\n", z, sym);
		} else {
			const int32_t *rec = p;
			const char *entry = (const char *)p + rec[0];
			Dl_info info;
			int inside = dladdr(entry, &info) != 0;
			if (rec[1] == 256 && rec[0] != 0 && inside) ok[k]++;
			else if (bad++ < 4)
				printf("  bad async record: %.40s off=%d size=%d\n", sym, rec[0], rec[1]);
			// One that leads to a stub that throws: an orphan's own stub aborts until it is armed.
			char throws[8];
			field_in(report, sym, "throws", throws, sizeof throws);
			if (*throws) {
				n[K_THROW]++;
				char entry_sym[8192];
				snprintf(entry_sym, sizeof entry_sym, "%.*s", (int)(strlen(look) - 2), look);
				int orphan = !dlsym(h, entry_sym);
				if (!orphan || (inside && traps((void *)entry))) throw_unarmed[li] = 1;
				else if (bad++ < 4) printf("  orphaned record's stub did not trap: %.44s\n", sym);
			}
		}
	}

	if (n[K_CODE]) {
		int filled = fill_reporters(h);
		if (filled != 2) printf("  reporter slots found: %d of 2\n", filled);
		for (unsigned li = 0; filled == 2 && li < nlines; li++) {
			const char *sym = lines[li];
			if (kind_for(report, sym) != K_CODE) continue;
			void *p = dlsym(h, sym[0] == '_' ? sym + 1 : sym);
			if (!p) continue;
			n[K_REPORTER]++;
			int async = is_async_entry(sym, lines, nlines);
			char outcome[64];
			outcome_in(report, sym, outcome, sizeof outcome);
			int is_typed = typed(report, sym);
			reached_sync = reached_async = NULL;
			// A typed async stub reports as a plain one does, and resumes its caller.
			int aborts = async && !is_typed;
			// A plain one called with junk in every register a result comes back in, which it
			// hands back as zeros: x0-x3 and v0-v3.
			long r = 0;
			int zeroed = 1;
			if (!is_typed && aborts) {
				r = ((long (*)(void))p)();
			} else if (!is_typed) {
				struct call c;
				memset(&c, 0, sizeof c);
				for (unsigned k = 0; k < 9; k++) c.x[k] = 0x5eed000000000000ull + k;
				for (unsigned k = 0; k < 4; k++) c.d[k] = 1.5 + k;
				c.x20 = 0x2020;
				trylayer_call(p, &c);
				r = (long)c.x[0];
				zeroed = !c.resumed && !c.x[1] && !c.x[2] && !c.x[3] && c.d[0] == 0 &&
				         c.d[1] == 0 && c.d[2] == 0 && c.d[3] == 0 && c.x20 == 0x2020;
			}
			int value_ok = is_typed ? typed_ok(h, p, sym, report, async, 1) : 1;
			const char *want = aborts ? reached_async : reached_sync;
			const char *other = aborts ? reached_sync : reached_async;
			if (want && !strcmp(want, sym) && !other && (aborts || (r == 0 && zeroed)))
				ok[K_REPORTER]++;
			else if (bad++ < 4)
				printf("  reporter: %.44s %s -> sync %s, async %s, ret %ld%s\n", sym,
				       async ? "(async)" : "(sync)", reached_sync ? "hit" : "-",
				       reached_async ? "hit" : "-", r, zeroed ? "" : ", result registers not zero");
			if (is_typed) {
				n[K_TYPED]++;
				if (value_ok) ok[K_TYPED]++;
				else if (bad++ < 4) printf("  typed: %.50s did not return its %s\n", sym, outcome);
			}
		}
		if (filled != 2) n[K_REPORTER] = 1;   // counts as one failed check
	}

	if (n[K_THROW]) {
		// The reporters this harness's, and every other slot -- the stubs' accessor, conformance,
		// runtime entry points and initialiser -- filled by name as the shipped binder fills them.
		int filled = fill_reporters(h);
		for (unsigned li = 0; li < nlines; li++) {
			const char *sym = lines[li];
			enum kind k = kind_for(report, sym);
			if (!throw_unarmed[li] || (k != K_THROW && k != K_TU)) continue;
			const char *look = sym[0] == '_' ? sym + 1 : sym;
			void *p = dlsym(h, look);
			int quiet = bad >= 4, good;
			if (k == K_THROW) {
				good = filled == 2 && throw_ok(p, sym, is_async_entry(sym, lines, nlines), 1, quiet);
			} else {
				// A record paired with its entry leads to it, which is checked as itself; an orphan's
				// own stub is called through it.
				const int32_t *rec = p;
				const char *target = (const char *)p + rec[0];
				char entry[8192];
				snprintf(entry, sizeof entry, "%.*s", (int)(strlen(look) - 2), look);
				void *paired = dlsym(h, entry);
				good = paired ? (const void *)target == paired
				              : filled == 2 && throw_ok((void *)target, sym, 1, 1, quiet);
				if (!good && !quiet) printf("  record %.44s leads to %p, not its entry %p\n", sym,
				                            (const void *)target, paired);
			}
			if (good) ok[K_THROW]++;
			else bad++;
		}
	}
	free(throw_unarmed);

	int armed = 0;
	if (n[K_FWD]) {
		// Unarmed first, with this harness's reporters in the slots: the fallback a process gets
		// before the shim runs, or when the target is not what the layer was written against.
		fill_reporters(h);
		char *armable = calloc(nlines, 1);
		for (unsigned li = 0; li < nlines; li++) {
			const char *sym = lines[li];
			if (kind_for(report, sym) != K_FWD) continue;
			void *p = dlsym(h, sym[0] == '_' ? sym + 1 : sym);
			if (!p) continue;
			if (ends(sym, "Tu")) {
				const int32_t *rec = p;
				Dl_info info;
				if (rec[1] == 256 && rec[2] == rec[0] + 12 &&
				    dladdr((const char *)p + rec[0], &info))
					armable[li] = 1;
				else if (bad++ < 4)
					printf("  unarmed record: %.44s entry %d size %d forwarder %d\n", sym,
					       rec[0], rec[1], rec[2]);
				continue;
			}
			reached_sync = reached_async = NULL;
			((void (*)(void))p)();
			if (reached_async && !strcmp(reached_async, sym) && !reached_sync) armable[li] = 1;
			else if (bad++ < 4) printf("  unarmed forwarder did not name itself: %.44s\n", sym);
		}
		// Then armed by the code that ships. The library each target is to be found in is opened
		// first, since a dlsym in this process only sees what is loaded -- the pack, for a
		// rotation into it, needs OSLIFT_PROBE_ENV=pack.
		const struct { uint32_t count, strings_offset; } *tbl = dlsym(h, "oslift_layer_binds");
		if (tbl) {
			const struct bind *b = (const void *)(tbl + 1);
			const char *strs = (const char *)tbl + tbl->strings_offset;
			for (uint32_t i = 0; i < tbl->count; i++) {
				if (b[i].kind != 3) continue;                        // BIND_TU_SIZE
				const char *name = strs + b[i].arg, *lib = name + strlen(name) + 1;
				if (!dlopen(lib, RTLD_NOW | RTLD_GLOBAL))
					printf("  target library will not open here: %s\n", lib);
			}
			oslift_fill_binds(tbl);
			armed = 1;
		}
		for (unsigned li = 0; li < nlines; li++) {
			const char *sym = lines[li];
			if (kind_for(report, sym) != K_FWD) continue;
			void *p = dlsym(h, sym[0] == '_' ? sym + 1 : sym);
			if (!p) continue;
			char outcome[16], target[8192], first[16], count[16], tu[8192];
			outcome_in(report, sym, outcome, sizeof outcome);
			field_in(report, sym, "target", target, sizeof target);
			field_in(report, sym, "first", first, sizeof first);
			field_in(report, sym, "count", count, sizeof count);
			snprintf(tu, sizeof tu, "%sTu", target[0] == '_' ? target + 1 : target);
			const int32_t *want = dlsym(RTLD_DEFAULT, tu);
			const void *want_entry = want ? (const char *)want + want[0] : NULL;
			const void *forwarder = p;
			struct fwd_unit *u;
			if (ends(sym, "Tu")) {
				const int32_t *rec = p;
				u = (struct fwd_unit *)p;
				forwarder = (const char *)p + rec[0];
				if (!want || rec[0] != rec[2] || (uint32_t)rec[1] != (uint32_t)want[1]) {
					if (bad++ < 4)
						printf("  armed record: %.44s entry %d forwarder %d size %d, want %d\n",
						       sym, rec[0], rec[2], rec[1], want ? want[1] : -1);
					continue;
				}
			} else {
				u = unit_of(p);
			}
			if (!u || !want_entry || u->target != want_entry) {
				if (bad++ < 4)
					printf("  armed slot: %.44s holds %p, want %p\n", sym, u ? u->target : NULL,
					       want_entry);
				continue;
			}
			if (unit_of(forwarder) != u) {
				if (bad++ < 4) printf("  the record and its forwarder disagree: %.44s\n", sym);
				continue;
			}
			int rotate = !strcmp(outcome, "rotate");
			if (moves_ok(forwarder, u, rotate, *first ? atoi(first) : -1, atoi(count), sym) &&
			    armable[li])
				ok[K_FWD]++;
		}
		free(armable);
	}

	if (n[K_REGFORM]) {
		// Armed by the code that ships, unless the forwarders' check above already did it.
		const struct bind_table *tbl = dlsym(h, "oslift_layer_binds");
		if (tbl && !armed) oslift_fill_binds(tbl);
		armed = tbl != NULL;
		for (unsigned li = 0; li < nlines; li++) {
			const char *sym = lines[li];
			if (kind_for(report, sym) != K_REGFORM) continue;
			void *p = dlsym(h, sym[0] == '_' ? sym + 1 : sym);
			if (!p) continue;
			char target[64], reg[16];
			field_in(report, sym, "target", target, sizeof target);
			field_in(report, sym, "register", reg, sizeof reg);
			const void **slot = slot_of(p);
			const void *want = dlsym(RTLD_DEFAULT, target);
			if (!slot || !want || *slot != want) {
				if (bad++ < 4)
					printf("  armed slot: %.44s holds %p, want %s at %p\n", sym,
					       slot ? *slot : NULL, target, want);
				continue;
			}
			if (!regform_moves(p, slot, atoi(reg))) {
				if (bad++ < 4)
					printf("  register form %.44s handed its base %#lx, not x%s's marker\n", sym,
					       regform_spied, reg);
				continue;
			}
			if (regform_unarmed[li]) ok[K_REGFORM]++;
		}
	}
	free(regform_unarmed);

	if (n[K_CVAR]) {
		const struct bind_table *tbl = dlsym(h, "oslift_layer_binds");
		if (tbl && !armed) oslift_fill_binds(tbl);
		armed = tbl != NULL;
		for (unsigned li = 0; li < nlines; li++) {
			const char *sym = lines[li];
			if (!cvar_unarmed[li]) continue;
			const void *p = dlsym(h, sym + 1);
			if (cvar_string_ok(p, sym + 1)) ok[K_CVAR]++;
			else if (bad++ < 4) printf("  string constant %.44s does not hold its name\n", sym);
		}
	}
	free(cvar_unarmed);

	if (n[K_INSERT]) {
		// Armed by the code that ships: the target, the value's accessor and literal and the
		// release, by name.
		const struct bind_table *tbl = dlsym(h, "oslift_layer_binds");
		if (tbl && !armed) oslift_fill_binds(tbl);
		armed = tbl != NULL;
		for (unsigned li = 0; li < nlines; li++) {
			const char *sym = lines[li];
			if (!insert_unarmed[li]) continue;
			void *p = dlsym(h, sym[0] == '_' ? sym + 1 : sym);
			if (insert_ok(h, p, report, sym, bad >= 4)) ok[K_INSERT]++;
			else bad++;
		}
	}
	free(insert_unarmed);

	if (n[K_CONFORM] || n[K_CLASS]) {
		// Armed by the code that ships, which also hands the runtime the layer's conformances.
		const struct bind_table *tbl = dlsym(h, "oslift_layer_binds");
		if (tbl && !armed) oslift_fill_binds(tbl);
		struct runtime rt;
		if (!runtime_load(&rt)) {
			printf("  no Swift runtime to check the records against\n");
		} else {
			for (unsigned li = 0; li < nlines; li++) {
				const char *sym = lines[li];
				enum kind k = kind_for(report, sym);
				if (k != K_CONFORM && k != K_CLASS) continue;
				void *p = dlsym(h, sym[0] == '_' ? sym + 1 : sym);
				if (!p) continue;
				int quiet = bad >= 4;
				int good = k == K_CONFORM ? conformance_ok(&rt, report, p, sym, quiet)
				                          : class_ok(&rt, p, sym, quiet);
				if (good) ok[k]++;
				else bad++;
			}
			if (built_results)
				printf("  %u result(s) of built tables called through x8 and held to their type\n",
				       built_results);
			if (read_results || async_results)
				printf("  %u read coroutine(s) and %u async requirement(s) of built tables called "
				       "and held to their type\n", read_results, async_results);
			if (thunk_words || layer_conformance_words)
				printf("  tables of protocols the layer writes: %u dispatch thunk word(s) and %u "
				       "base protocol or associated conformance word(s) held to what they are\n",
				       thunk_words, layer_conformance_words);
		}
	}

	if (n[K_OPAQUE] || n[K_OPAQUE_FN]) {
		// Armed by the code that ships: the protocols, witness tables and access functions are
		// this OS's, bound by name.
		const struct bind_table *tbl = dlsym(h, "oslift_layer_binds");
		if (tbl && !armed) oslift_fill_binds(tbl);
		armed = tbl != NULL;
		struct runtime rt;
		int have_rt = runtime_load(&rt);
		for (unsigned li = 0; li < nlines; li++) {
			const char *sym = lines[li];
			enum kind k = kind_for(report, sym);
			if (k != K_OPAQUE_FN && (k != K_OPAQUE || !opaque_checkable(report, sym))) continue;
			void *p = dlsym(h, sym[0] == '_' ? sym + 1 : sym);
			if (!p) continue;
			int quiet = bad >= 4;
			int good = k == K_OPAQUE_FN ? member_ok(p, report, sym, quiet)
			                            : have_rt && opaque_desc_ok(&rt, p, report, sym, quiet);
			if (good) ok[k]++;
			else bad++;
		}
	}

	// A stand-in enum the app reaches only through its access function has a descriptor the layer
	// added, which the report leaves out: it is found from the accessor's name.
	char *enum_via_accessor = calloc(nlines ? nlines : 1, 1);
	for (unsigned li = 0; report && li < nlines; li++) {
		const char *sym = lines[li], *look = sym[0] == '_' ? sym + 1 : sym;
		char mn[8192], o[64];
		if (kind_for(report, sym) != K_ACCESSOR || !ends(sym, "OMa")) continue;
		snprintf(mn, sizeof mn, "%.*sMn", (int)(strlen(sym) - 2), sym);
		outcome_in(report, mn, o, sizeof o);
		snprintf(mn, sizeof mn, "%.*sMn", (int)(strlen(look) - 2), look);
		if (!*o && dlsym(h, mn)) {
			enum_via_accessor[li] = 1;
			n[K_ENUM]++;
		}
	}
	if (n[K_ENUM]) {
		// Every slot by name as the shipped binder fills them, the enum table from the pack's
		// handle: the pack is open local here, where a process that loads it finds it by name.
		fill_reporters(h);
		const void *table = pack ? dlsym(pack, ENUM_WITNESSES) : NULL;
		if (!table) printf("  no %s in a pack: enum stand-ins checked for the empty tuple's\n",
		                   ENUM_WITNESSES);
		struct runtime rt;
		struct enum_tally tally = {0};
		int have_rt = runtime_load(&rt);
		for (unsigned li = 0; li < nlines; li++) {
			const char *sym = lines[li], *look = sym[0] == '_' ? sym + 1 : sym;
			char mn[8192];
			if (enum_via_accessor[li])
				snprintf(mn, sizeof mn, "%.*sMn", (int)(strlen(look) - 2), look);
			else if (kind_for(report, sym) == K_ENUM)
				snprintf(mn, sizeof mn, "%s", look);
			else
				continue;
			const uint32_t *td = dlsym(h, mn);
			if (!td) continue;
			if (have_rt && enum_ok(&rt, td, h, sym, table, bad >= 4, &tally)) ok[K_ENUM]++;
			else bad++;
		}
		printf("  enums: %u plain and %u generic made with Int called, %u generic patterns read, "
		       "%u frozen\n", tally.plain, tally.made, tally.read, tally.frozen);
	}
	free(enum_via_accessor);

	unsigned tot = 0, totok = 0;
	for (int k = 0; k < K_COUNT; k++) {
		if (!n[k]) continue;
		printf("%-9s %4u checked, %4u correct\n", kname[k], n[k], ok[k]);
		tot += n[k]; totok += ok[k];
	}
	printf("=> %u of %u  %s\n", totok, tot, totok == tot ? "ALL OK" : "FAILURES");
	return totok == tot ? 0 : 1;
}

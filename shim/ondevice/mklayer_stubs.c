// What the layer answers with when it has nothing better: tools/mkshim.py's classify() and
// emit_stubs_asm() without a compiler.
//
//   code  a three-instruction stub that puts its own name in x0 and branches to a shared tail,
//         which tail-calls the shim's reporter through a bind slot -- after, for a typed default
//         written through the result pointer or a lookup by key, the instructions that give it
//   data  a zero word; an unknown mangling lands here because inert data beats a bad branch
//   Tu    an async function pointer, which is a *relative* pointer to its entry point and a
//         context size -- a zero word here resolves to the record's own address, so the call
//         would branch into data
//   null  left undefined on purpose: 17.0's instantiateWitnessTable skips a NULL requirement
//         descriptor but calls fatalError on a non-NULL one outside the protocol's array, so a
//         zero word at a real address is worse than no symbol at all
//   objc  a class, which is made at runtime with objc_allocateClassPair, not defined here
//
// and the stubs' shared tails, the reporter slots they load and the empty singletons a typed one
// hands back.
#include "mklayer.h"
#include "mklayer_arm64.h"
#define FROZEN_LAYOUT_ENCODER
#include "../frozen_layout.h"

#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>

int stub_zero_ret;
uint64_t stub_abort_tail, stub_ret_tail, stub_reporter_slots;

// ---- classifying a gap symbol ----

// Longest-first, so FQOMQ matches MQ before F and vpMV before MV.
static const char *NULL_SUF[] = { "Tq", "Tl", "Tn", NULL };
static const char *DATA_SUF[] = { "QOMQ", "vpMV", "MV", "MQ", "WC", "Mn", "Mp", "Mc", "MD",
                                  "ML", "WP", "Wa", "Tu", "Tb", "Tn", "N", NULL };
// Every kind of function and accessor, which a call branches to. Each one missing here was a
// zero word in __DATA, a call to it a fault with nothing reported, and counted as no hazard:
// 26,000 of the 27.0 SDK's gap -- 13,935 modify accessors, 6,099 non-allocating initialisers
// (fc, which a subclass's init calls), method lookup functions, initial-value expressions,
// deinits, subscript setters and modifies, read accessors, addressors and protocol witnesses.
static const char *CODE_SUF[] = { "Ts5", "Ma", "Tj", "fC", "fD", "FZ", "vg", "vs", "ig",
                                  "vM", "iM", "is", "vr", "ir", "vw", "vW", "au", "lu", "fc",
                                  "fd", "fi", "fP", "fE", "fe", "Mu", "TW", "TE", "F", "Z", NULL };

const struct kind *stub_classify(const char *s) {
	if (!strncmp(s, "_OBJC_CLASS_$_", 14) || !strncmp(s, "_OBJC_METACLASS_$_", 18)) return K_OBJC;
	if (strncmp(s, "_$s", 3) && strncmp(s, "_$S", 3)) return K_CODE;
	if (any_ends(s, NULL_SUF)) return K_NULL;
	if (ends(s, "Tu")) return K_TU;
	if (any_ends(s, DATA_SUF)) return K_DATA;
	if (any_ends(s, CODE_SUF)) return K_CODE;
	return K_DATA;
}

// ---- what a stub returns ----

// Where an operator's name ends in a demangled text, at its " infix", " prefix" or " postfix",
// and where the '.' before it starts; both NULL for a text that names no operator. An operator's
// name is its own characters, "<" and ">" among them -- `static Int128.< infix(Int128, Int128) ->
// Bool`, `MLTensor..>= infix` for the operator `.>=` -- and not brackets. The '.' before it is the
// first one after which the context's brackets are all closed: a context can end on a generic
// clause's '>' (`ValueState< where A: Swift.Equatable>.== infix`), and an operator can begin
// with a '.'.
static const char *operator_name(const char *d, const char **start) {
	static const char *const fixity[] = { " infix", " prefix", " postfix", NULL };
	for (unsigned k = 0; fixity[k]; k++) {
		const char *f = strstr(d, fixity[k]), *p = f;
		if (!f || (f[strlen(fixity[k])] != '(' && f[strlen(fixity[k])] != '<')) continue;
		while (p > d && strchr("/=-+!*%<>&|^~?.", p[-1])) p--;
		int depth = 0;
		for (const char *q = d; q < f; q++) {
			if (q >= p && *q == '.' && !depth) {
				*start = q;
				return f;
			}
			if (*q == '(' || *q == '[' || *q == '<') depth++;
			else if (*q == ')' || *q == ']' || (*q == '>' && q > d && q[-1] != '-')) depth--;
		}
	}
	*start = NULL;
	return NULL;
}

// What follows the first arrow outside brackets; the '>' of an arrow is not a closing bracket, nor
// is an operator's name.
static const char *after_arrow(const char *d) {
	int depth = 0;
	const char *op_start, *op_end = operator_name(d, &op_start);
	for (const char *p = d; *p; p++) {
		if (op_end && p == op_start) p = op_end;
		if (*p == '(' || *p == '[' || *p == '<') depth++;
		else if (*p == ')' || *p == ']' || (*p == '>' && (p == d || p[-1] != '-'))) depth--;
		else if (!depth && !strncmp(p, " -> ", 4)) return p + 4;
	}
	return NULL;
}

// The result type in a demangled function or accessor, as the demangler prints them:
// "M.T.f(x: Swift.Int) throws -> Swift.Double", "M.T.p.getter : CoreGraphics.CGFloat" or
// "M.T.subscript.getter : (Swift.Int) -> Swift.String". The first arrow outside brackets is the
// function's own: a closure parameter's arrows are inside the parameter list, and a closure
// result's come after the function's, so a function returning `() -> ()` returns a closure and
// not `()`. A setter, an observer and a deallocating deinit give nothing back.
static const char *result_of(const char *d) {
	static const char *const nothing[] = { ".setter : ", ".didset : ", ".willset : ", NULL };
	for (unsigned k = 0; nothing[k]; k++)
		if (strstr(d, nothing[k])) return "()";
	if (ends(d, ".__deallocating_deinit")) return "()";
	const char *g = strstr(d, ".subscript.getter : ");
	if (g) return after_arrow(g + 20);
	g = strstr(d, ".getter : ");
	if (g) return g + 10;
	return after_arrow(d);
}

// A use of a type spells the extension it is declared in, "(extension in UIKit):__C.UIView.X",
// which its descriptor's name does not.
static const char *without_extension(const char *t) {
	if (strncmp(t, "(extension in ", 14)) return t;
	const char *close = strstr(t, "):");
	return close ? close + 2 : t;
}

// Whether a type's text names a class -- an Objective-C class this OS has or the gap names, a
// Swift class whose descriptor this OS has -- or is AnyObject. An Optional of one is a single
// pointer, nil 0: swiftc returns `C?` and `AnyObject?` as x0 = 0.
static int names_class(const char *t, size_t n) {
	char name[512], sym[600];
	const char *b = without_extension(t);
	n -= (size_t)(b - t);
	if (n >= sizeof name) return 0;
	snprintf(name, sizeof name, "%.*s", (int)n, b);
	if (!strcmp(name, "Swift.AnyObject")) return 1;
	if (!strncmp(name, "__C.", 4)) {
		if (strchr(name + 4, '.') || strchr(name + 4, '<')) return 0;
		// No leading underscore: dlsym adds one.
		snprintf(sym, sizeof sym, "OBJC_CLASS_$_%s", name + 4);
		if (os_sym(sym)) return 1;
		snprintf(sym, sizeof sym, "_OBJC_CLASS_$_%s", name + 4);
		return find_sym(sym) >= 0;
	}
	// A generic class is one pointer whatever its arguments.
	name[strcspn(name, "<")] = 0;
	char *desc = match_descriptor(name, 0);
	const uint32_t *td = desc ? os_sym(desc) : NULL;
	free(desc);
	return td && (td[0] & 0x1f) == 16;
}

int stub_names_class(const char *t, size_t n) {
	return names_class(t, n);
}

// Whether a type's text is an Array, a Dictionary or a Set. Each is one reference, so its Optional
// is too, nil 0: swiftc returns `[Int]?`, `[String : Any]?` and `Set<String>?` as x0 = 0.
static int names_collection(const char *t, size_t n) {
	static const char *const generic[] = { "Swift.Array<", "Swift.Dictionary<", "Swift.Set<",
	                                       NULL };
	if (n >= 2 && t[0] == '[' && t[n - 1] == ']') {
		int depth = 0;
		for (size_t i = 0; i < n; i++) {
			if (t[i] == '(' || t[i] == '[' || t[i] == '<') depth++;
			else if (t[i] == ')' || t[i] == ']' || (t[i] == '>' && i && t[i - 1] != '-')) depth--;
			// The first bracket closes at the end, or this is not one bracketed type.
			if (!depth) return i == n - 1;
		}
		return 0;
	}
	for (unsigned k = 0; generic[k]; k++)
		if (!strncmp(t, generic[k], strlen(generic[k])) && t[n - 1] == '>') return 1;
	return 0;
}

// Whether a bracketed type "[...]" is a dictionary: a " : " directly inside the outer brackets.
static int is_dictionary(const char *t) {
	int depth = 0;
	for (const char *p = t; *p; p++) {
		if (*p == '(' || *p == '[' || *p == '<') depth++;
		else if (*p == ')' || *p == ']' || (*p == '>' && p[-1] != '-')) depth--;
		else if (depth == 1 && !strncmp(p, " : ", 3)) return 1;
	}
	return 0;
}

// Whether a type is an Optional of an enum of this OS with two cases and no payloads: one byte
// whose third value is the Optional's nil, as for Bool? (HorizontalEdge?).
static int two_case_enum_optional(const char *t, size_t tl) {
	if (tl < 2 || t[tl - 1] != '?') return 0;
	char name[256];
	snprintf(name, sizeof name, "%.*s", (int)(tl - 1), t);
	char *desc = match_descriptor(name, 0);
	const uint32_t *td = desc ? os_sym(desc) : NULL;
	free(desc);
	return td && (td[0] & 0x1f) == 18 && !(td[0] & 0x80) && (td[5] & 0xffffff) == 0 && td[6] == 2;
}

// Optionals whose nil is a few words that are not all zero, each as swiftc returns it (-O, a 17.0
// target): the tag is the bit past a payload with no spare values, or the payload's spare bits.
static const struct { const char *type; uint64_t words[3]; } nil_words[] = {
	{ "Swift.UInt8?", { 0x100 } },
	{ "Swift.Int8?", { 0x100 } },
	{ "Swift.UInt16?", { 0x10000 } },
	{ "Swift.Int16?", { 0x10000 } },
	{ "Swift.UInt32?", { 1ull << 32 } },
	{ "Swift.Int32?", { 1ull << 32 } },
	{ "Swift.Float?", { 1ull << 32 } },                 // in x0, as an integer
	{ "Swift.Unicode.Scalar?", { 1ull << 32 } },
	{ "__C.NSDecimal?", { 0, 0, 1ull << 32 } },         // Decimal's 20 bytes, then the tag
	{ "Foundation.Data?", { 0, 0xf000000000000000ull } },
};

// ---- a result's layout, from its text ----
//
// What swiftc's native convention does with a type whose zero, or whose Optional's nil, a stub can
// give, measured with `swiftc -emit-ir` and `-S` against the 27.0 SDK at an iOS 17.0 target
// (docs/ondevice-records.md). A value is lowered to its scalars in memory order -- integer and
// pointer data merged where it shares an eight-byte unit, floating-point and vector data kept
// apart -- and comes back in x0-x3 and v0-v3 where that is at most four registers, through x8
// otherwise: clang's swiftcall rule, which Swift's own types follow. A C aggregate is clang's to
// lower from its declaration, so the ones here say which way they come back, as measured --
// simd_float3x3, three vectors, comes back through x8 and simd_float3x4 in v0-v2. A zero given in
// registers is all of x0-x3 and v0-v3 zero, so which scalar went where does not matter.
//
// An Optional's payload is lowered as integers whatever it holds. Of a type with no spare values,
// nil is the payload's zero bytes and a tag byte of 1 right after them, in the registers those
// bytes fall in where they fit four -- CGPoint? is x0 = x1 = 0, w2 = 1, CMTime? x3 = 1,
// (Float, Float, Float)? x1 = 1 << 32 -- and through x8 where they do not: CGRect? is 32 zero bytes
// and a 1. Of a pointer or a closure, whose zero is their one spare value, it is that zero.
#define MAX_SCALARS 16

// The most a stub writes through a result pointer: a few stores, never a loop.
#define MAX_ZERO_BYTES 256u

enum spare { SPARE_NONE, SPARE_NULL, SPARE_OTHER };
enum whole { WHOLE_NO, WHOLE_REGS, WHOLE_X8 };

struct layout {
	uint32_t size, align;
	enum spare spare;       // NONE: every bit pattern a value; NULL: zero is its one spare value,
	                        // a pointer's, and nil of its Optional; OTHER: spare values elsewhere
	int nonnull;            // holds a pointer or a closure, whose zero is no value of it
	enum whole whole;       // a C aggregate or a closure: returned in registers or through x8, as
	                        // measured, and not laid out inside another here
	unsigned n;             // its scalars, in memory order
	struct { uint32_t at, size; int fp; } s[MAX_SCALARS];
};

enum leaf_kind { L_INT, L_FP, L_BOOL, L_PTR };

// The scalars by name: Duration is two Int64s and .zero all zero bits, SwiftUI's Angle a Double.
static const struct leaf { const char *type; uint8_t size, align, kind; } leaves[] = {
	{ "Swift.Int", 8, 8, L_INT }, { "Swift.UInt", 8, 8, L_INT }, { "Swift.Int64", 8, 8, L_INT },
	{ "Swift.UInt64", 8, 8, L_INT }, { "Swift.Int32", 4, 4, L_INT }, { "Swift.UInt32", 4, 4, L_INT },
	{ "Swift.Int16", 2, 2, L_INT }, { "Swift.UInt16", 2, 2, L_INT }, { "Swift.Int8", 1, 1, L_INT },
	{ "Swift.UInt8", 1, 1, L_INT }, { "Swift.Int128", 16, 16, L_INT },
	{ "Swift.UInt128", 16, 16, L_INT }, { "Swift.Duration", 16, 8, L_INT },
	{ "Swift.Double", 8, 8, L_FP }, { "Swift.Float", 4, 4, L_FP }, { "Swift.Float16", 2, 2, L_FP },
	{ "CoreGraphics.CGFloat", 8, 8, L_FP }, { "SwiftUI.Angle", 8, 8, L_FP },
	{ "Swift.Bool", 1, 1, L_BOOL },
	{ "Swift.OpaquePointer", 8, 8, L_PTR }, { "Swift.UnsafeRawPointer", 8, 8, L_PTR },
	{ "Swift.UnsafeMutableRawPointer", 8, 8, L_PTR }, { "Swift.AnyObject", 8, 8, L_PTR },
};

// The C aggregates whose zero is a value and which way each comes back, measured; and
// ProposedViewSize, two CGFloat? -- {i64, i8, i64, i8}, whose Optional takes a tag of its own --
// whose zero is .zero.
static const struct aggregate { const char *type; uint32_t size, align; enum whole whole; }
    aggregates[] = {
	{ "__C.CMTime", 24, 8, WHOLE_REGS }, { "__C.CMTimeRange", 48, 8, WHOLE_X8 },
	{ "__C.CMTimeMapping", 96, 8, WHOLE_X8 }, { "__C.CGRect", 32, 8, WHOLE_REGS },
	{ "__C.CGPoint", 16, 8, WHOLE_REGS }, { "__C.CGSize", 16, 8, WHOLE_REGS },
	{ "__C.CGVector", 16, 8, WHOLE_REGS }, { "__C.CGAffineTransform", 48, 8, WHOLE_X8 },
	{ "__C.CATransform3D", 128, 8, WHOLE_X8 }, { "__C._NSRange", 16, 8, WHOLE_REGS },
	{ "__C.UIEdgeInsets", 32, 8, WHOLE_REGS }, { "__C.NSDirectionalEdgeInsets", 32, 8, WHOLE_REGS },
	{ "__C.UIOffset", 16, 8, WHOLE_REGS }, { "__C.SPPoint3D", 32, 16, WHOLE_REGS },
	{ "__C.SPVector3D", 32, 16, WHOLE_REGS }, { "__C.SPSize3D", 32, 16, WHOLE_REGS },
	{ "__C.SPRect3D", 64, 16, WHOLE_X8 }, { "__C.SPRay3D", 64, 16, WHOLE_X8 },
	{ "__C.SPPose3D", 64, 16, WHOLE_X8 }, { "__C.SPRotation3D", 32, 16, WHOLE_REGS },
	{ "__C.SPScaledPose3D", 80, 16, WHOLE_X8 }, { "__C.SPAffineTransform3D", 128, 16, WHOLE_X8 },
	{ "__C.SPProjectiveTransform3D", 128, 16, WHOLE_X8 },
	{ "__C.SPSphericalCoordinates3D", 32, 8, WHOLE_REGS },
	{ "__C.SPRotationAxis3D", 32, 16, WHOLE_REGS }, { "__C.SPAngle", 8, 8, WHOLE_REGS },
	{ "__C.MTLTextureSwizzleChannels", 4, 1, WHOLE_REGS }, { "__C.MTLSize", 24, 8, WHOLE_REGS },
	{ "__C.MTLOrigin", 24, 8, WHOLE_REGS }, { "__C.MTLRegion", 48, 8, WHOLE_X8 },
	{ "__C.MTLClearColor", 32, 8, WHOLE_REGS }, { "__C.audit_token_t", 32, 4, WHOLE_REGS },
	{ "__C.simd_quatf", 16, 16, WHOLE_REGS }, { "__C.simd_quatd", 32, 16, WHOLE_REGS },
	{ "__C.simd_float2x2", 16, 8, WHOLE_REGS }, { "__C.simd_float3x3", 48, 16, WHOLE_X8 },
	{ "__C.simd_float4x4", 64, 16, WHOLE_REGS }, { "__C.simd_float4x3", 64, 16, WHOLE_X8 },
	{ "__C.simd_float3x4", 48, 16, WHOLE_REGS }, { "__C.simd_double4x4", 128, 16, WHOLE_X8 },
	{ "SwiftUI.ProposedViewSize", 25, 8, WHOLE_REGS },
};

static int add_scalar(struct layout *l, uint32_t at, uint32_t size, int fp) {
	if (l->n == MAX_SCALARS) return 0;
	l->s[l->n].at = at;
	l->s[l->n].size = size;
	l->s[l->n].fp = fp;
	l->n++;
	return 1;
}

// Whether `t` (n bytes) is exactly `word`.
static int text_is(const char *t, size_t n, const char *word) {
	return strlen(word) == n && !strncmp(t, word, n);
}

// The end of the bracketed group starting at t[0], within n, or 0.
static size_t group_end(const char *t, size_t n) {
	int depth = 0;
	for (size_t i = 0; i < n; i++) {
		if (t[i] == '(' || t[i] == '[' || t[i] == '<') depth++;
		else if (t[i] == ')' || t[i] == ']' || (t[i] == '>' && i && t[i - 1] != '-')) depth--;
		if (!depth) return i + 1;
	}
	return 0;
}

// Whether t (n bytes) holds an arrow outside brackets, as a function type does.
static int function_type(const char *t, size_t n) {
	int depth = 0;
	for (size_t i = 0; i + 4 <= n; i++) {
		if (t[i] == '(' || t[i] == '[' || t[i] == '<') depth++;
		else if (t[i] == ')' || t[i] == ']' || (t[i] == '>' && i && t[i - 1] != '-')) depth--;
		else if (!depth && !strncmp(t + i, " -> ", 4)) return 1;
	}
	return 0;
}

// Whether `word` occurs in t (n bytes).
static int text_has(const char *t, size_t n, const char *word) {
	size_t w = strlen(word);
	for (size_t i = 0; i + w <= n; i++)
		if (!strncmp(t + i, word, w)) return 1;
	return 0;
}

// A SIMD vector of the standard library's, Swift.SIMD<k><Swift.X>: its storage is k elements, or
// four for SIMD3, and comes back in v0-v3 up to 64 bytes and through x8 past that; four bytes of
// integers come back in w0, and SIMD2<Float16> in h0 and h1.
static int simd_layout(const char *t, size_t n, struct layout *l) {
	if (n < 12 || strncmp(t, "Swift.SIMD", 10) || t[n - 1] != '>') return 0;
	char *e;
	unsigned long k = strtoul(t + 10, &e, 10);
	if (*e != '<' || (k != 2 && k != 3 && k != 4 && k != 8 && k != 16 && k != 32 && k != 64))
		return 0;
	const char *x = e + 1;
	size_t xn = (size_t)(t + n - 1 - x);
	const struct leaf *f = NULL;
	for (unsigned i = 0; i < sizeof leaves / sizeof *leaves && !f; i++)
		if (text_is(x, xn, leaves[i].type)) f = &leaves[i];
	// Its scalars are the standard library's integers and floating-point types of up to 8 bytes.
	if (!f || (f->kind != L_INT && f->kind != L_FP) || f->size > 8 || strncmp(f->type, "Swift.", 6))
		return 0;
	uint32_t size = (uint32_t)(k == 3 ? 4 : k) * f->size;
	memset(l, 0, sizeof *l);
	l->size = size;
	l->align = size < 16 ? size : 16;
	if (size > 64) {
		l->whole = WHOLE_X8;
		return 1;
	}
	if (size == 4 && f->kind == L_INT) return add_scalar(l, 0, 4, 0);
	if (size == 4) return add_scalar(l, 0, 2, 1) && add_scalar(l, 2, 2, 1);
	for (uint32_t at = 0; at < size; at += 16)
		if (!add_scalar(l, at, size - at < 16 ? size - at : 16, 1)) return 0;
	return 1;
}

static int layout_of(const char *t, size_t n, struct layout *l, unsigned depth);

// An element laid out after what `l` holds, at its own alignment: a tuple's, a Range's bounds.
static int layout_append(struct layout *l, const struct layout *e) {
	if (e->whole || !e->align) return 0;
	uint32_t at = (l->size + e->align - 1) / e->align * e->align;
	for (unsigned i = 0; i < e->n; i++)
		if (!add_scalar(l, at + e->s[i].at, e->s[i].size, e->s[i].fp)) return 0;
	l->size = at + e->size;
	if (e->align > l->align) l->align = e->align;
	if (e->spare != SPARE_NONE) l->spare = SPARE_OTHER;
	l->nonnull |= e->nonnull;
	return 1;
}

// A type's layout from its text: the scalars and aggregates above and what is made of them -- a
// SIMD vector, a pointer, a Range or ClosedRange of a scalar, a tuple of them, labels dropped --
// and a closure in brackets, as an Optional spells one: its function and its context, the function
// never null. Of a closure only its Optional is answered, nil all zero in x0 and x1, which covers
// the one word of a C function or a block as well.
static int layout_of(const char *t, size_t n, struct layout *l, unsigned depth) {
	memset(l, 0, sizeof *l);
	if (depth > 4 || !n) return 0;
	for (unsigned i = 0; i < sizeof leaves / sizeof *leaves; i++) {
		const struct leaf *f = &leaves[i];
		if (!text_is(t, n, f->type)) continue;
		l->size = f->size;
		l->align = f->align;
		l->spare = f->kind == L_BOOL ? SPARE_OTHER : f->kind == L_PTR ? SPARE_NULL : SPARE_NONE;
		l->nonnull = f->kind == L_PTR;
		return add_scalar(l, 0, f->size, f->kind == L_FP);
	}
	for (unsigned i = 0; i < sizeof aggregates / sizeof *aggregates; i++) {
		const struct aggregate *a = &aggregates[i];
		if (!text_is(t, n, a->type)) continue;
		l->size = a->size;
		l->align = a->align;
		l->whole = a->whole;
		return 1;
	}
	static const char *const pointers[] = {
		"Swift.UnsafePointer<", "Swift.UnsafeMutablePointer<", "Swift.Unmanaged<",
		"Swift.AutoreleasingUnsafeMutablePointer<", NULL };
	for (unsigned k = 0; pointers[k]; k++) {
		size_t p = strlen(pointers[k]);
		if (n <= p || strncmp(t, pointers[k], p) || group_end(t + p - 1, n - p + 1) != n - p + 1)
			continue;
		l->size = l->align = 8;
		l->spare = SPARE_NULL;
		l->nonnull = 1;
		return add_scalar(l, 0, 8, 0);
	}
	if (simd_layout(t, n, l)) return 1;
	static const char *const ranges[] = { "Swift.Range<", "Swift.ClosedRange<", NULL };
	for (unsigned k = 0; ranges[k]; k++) {
		size_t p = strlen(ranges[k]);
		if (n <= p + 1 || strncmp(t, ranges[k], p) || group_end(t + p - 1, n - p + 1) != n - p + 1)
			continue;
		struct layout bound;
		if (!layout_of(t + p, n - p - 1, &bound, depth + 1) || bound.n != 1 || bound.whole ||
		    bound.nonnull)
			return 0;
		memset(l, 0, sizeof *l);
		return layout_append(l, &bound) && layout_append(l, &bound);
	}
	if (n < 3 || t[0] != '(' || group_end(t, n) != n) return 0;
	// The elements inside the brackets, ", " between them, each perhaps "label: ".
	const char *el[MAX_SCALARS];
	size_t en[MAX_SCALARS], count = 0;
	for (size_t i = 1; i < n - 1;) {
		size_t j = i;
		int d = 0;
		for (; j < n - 1; j++) {
			if (t[j] == '(' || t[j] == '[' || t[j] == '<') d++;
			else if (t[j] == ')' || t[j] == ']' || (t[j] == '>' && t[j - 1] != '-')) d--;
			else if (!d && !strncmp(t + j, ", ", 2)) break;
		}
		if (count == MAX_SCALARS) return 0;
		el[count] = t + i;
		en[count] = j - i;
		const char *colon = memchr(el[count], ':', en[count]);
		size_t ln = colon ? (size_t)(colon - el[count]) : 0;
		int label = ln > 0 && ln + 1 < en[count] && colon[1] == ' ';
		for (size_t c = 0; c < ln && label; c++) {
			char ch = el[count][c];
			label = ch == '_' || (ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'Z') ||
			        (ch >= 'a' && ch <= 'z');
		}
		if (label) {
			el[count] += ln + 2;
			en[count] -= ln + 2;
		}
		count++;
		i = j + 2;
	}
	if (count == 1 && function_type(el[0], en[0])) {
		if (text_has(el[0], en[0], "@convention(thin)")) return 0;
		l->size = 16;
		l->align = 8;
		l->spare = SPARE_NULL;
		l->nonnull = 1;
		l->whole = WHOLE_REGS;
		return 1;
	}
	for (size_t k = 0; k < count; k++) {
		struct layout e;
		if (!layout_of(el[k], en[k], &e, depth + 1) || !layout_append(l, &e)) return 0;
	}
	return l->n > 0;
}

// How many registers a layout takes, as clang's swiftcall lowering counts them: integer scalars
// that share an eight-byte unit merged and counted a unit at a time, each floating-point or vector
// scalar one.
static unsigned registers(const struct layout *l) {
	unsigned count = 0;
	for (unsigned i = 0; i < l->n;) {
		if (l->s[i].fp) {
			count++;
			i++;
			continue;
		}
		uint32_t begin = l->s[i].at, end = begin + l->s[i].size;
		for (i++; i < l->n && !l->s[i].fp && (end - 1) / 8 == l->s[i].at / 8; i++)
			end = l->s[i].at + l->s[i].size;
		count += (end - 1) / 8 - begin / 8 + 1;
	}
	return count;
}

// The class a result of a type layout_of reads gets: its zero in registers or through x8, or nil
// of its Optional, by the rules above -- a zero only where it is a value, which a pointer's is not.
// ret_bytes is the size of the value given, the Optional's included, and ret_tag and ret_tag_at
// its tag where it is written through x8.
static enum ret layout_class(struct sym *s, const char *t, size_t tl) {
	int optional = tl > 1 && t[tl - 1] == '?';
	struct layout l;
	if (!layout_of(t, tl - (size_t)optional, &l, 0)) return RET_UNKNOWN;
	s->ret_tag = s->ret_tag_at = 0;
	if (!optional) {
		if (l.nonnull) return RET_UNKNOWN;
		s->ret_bytes = l.size;
		if (l.whole == WHOLE_REGS || (!l.whole && registers(&l) <= 4)) return RET_ZERO_SCALARS;
		return l.size <= MAX_ZERO_BYTES ? RET_ZERO_BYTES : RET_UNKNOWN;
	}
	if (l.spare == SPARE_NULL) {
		s->ret_bytes = l.size;
		return l.size == 8 ? RET_ZERO : l.size == 16 ? RET_ZERO_PAIR : RET_UNKNOWN;
	}
	if (l.spare != SPARE_NONE) return RET_UNKNOWN;
	s->ret_bytes = l.size + 1;
	if (l.size < 32) {
		memset(s->ret_words, 0, sizeof s->ret_words);
		s->ret_words[l.size / 8] = 1ull << 8 * (l.size % 8);
		return l.size < 24 ? RET_WORDS : RET_REGS;
	}
	if (l.size + 1 > MAX_ZERO_BYTES) return RET_UNKNOWN;
	s->ret_bytes = l.size;
	s->ret_tag_at = l.size;
	s->ret_tag = 1;
	return RET_ZERO_BYTES;
}

// What a stub returning a value of the type `t` gives back, from its text alone; what the
// stand-ins and the pack decide comes later (stub_plan_standin_returns, stub_plan_built_returns).
static enum ret type_class(struct sym *s, const char *t) {
	enum ret r = RET_UNKNOWN;
	static const char *const zero[] = {
		"()", "Swift.Bool", "Swift.Int", "Swift.UInt", "Swift.Int8", "Swift.Int16", "Swift.Int32",
		"Swift.Int64", "Swift.UInt8", "Swift.UInt16", "Swift.UInt32", "Swift.UInt64",
		"Swift.OpaquePointer", "Swift.UnsafeRawPointer", "Swift.UnsafeMutableRawPointer", NULL };
	static const char *const floats[] = {
		"Swift.Double", "Swift.Float", "Swift.Float16", "CoreGraphics.CGFloat", "__C.CGPoint",
		"__C.CGSize", "__C.CGVector", "__C.CGRect", "SwiftUI.EdgeInsets", "__C.UIEdgeInsets",
		"__C.NSDirectionalEdgeInsets", NULL };
	static const char *const zero_pair[] = {
		"Swift.Int128", "Swift.UInt128", "Swift.String?", "Swift.Character?", NULL };
	static const char *const nil_tagged[] = {
		"Swift.Int?", "Swift.UInt?", "Swift.Int64?", "Swift.UInt64?", "Swift.Double?",
		"CoreGraphics.CGFloat?", NULL };
	static const char *const nil_pair[] = { "Swift.Int128?", "Swift.UInt128?", NULL };
	size_t tl = t ? strlen(t) : 0;
	if (!t) {
		r = RET_UNKNOWN;
	} else if (!strcmp(t, "Swift.String")) {
		r = RET_STRING;
	} else if (!strcmp(t, "SwiftUI.Text")) {
		// Frozen in four registers, which a stub that sets only x0 leaves as junk: the Claude app's
		// Text(_:format:) of a TimeDataSource came back holding the stub's own name, and SwiftUI
		// retained it as the string's storage.
		r = RET_TEXT;
	} else if (t[0] == '[' && t[tl - 1] == ']') {
		r = is_dictionary(t) ? RET_EMPTY_DICT : RET_EMPTY_ARRAY;
	} else if (!strncmp(t, "Swift.Array<", 12)) {
		r = RET_EMPTY_ARRAY;
	} else if (!strncmp(t, "Swift.Dictionary<", 17)) {
		r = RET_EMPTY_DICT;
	} else if (!strncmp(t, "Swift.Set<", 10)) {
		r = RET_EMPTY_SET;
	} else if ((!strncmp(t, "Swift.UnsafePointer<", 20) ||
	            !strncmp(t, "Swift.UnsafeMutablePointer<", 27)) && t[tl - 1] == '>') {
		r = RET_ZERO;
	} else if (!strncmp(t, "some", 4) || (t[0] >= 'A' && t[0] <= 'Z' &&
	           (t[1] == 0 || t[1] == '.' || (t[1] >= '0' && t[1] <= '9')))) {
		// A generic parameter ("A", "A1", "A.Element") or an opaque type: returned indirectly.
		r = RET_INDIRECT;
	} else {
		for (unsigned k = 0; zero[k] && r == RET_UNKNOWN; k++)
			if (!strcmp(t, zero[k])) r = RET_ZERO;
		for (unsigned k = 0; floats[k] && r == RET_UNKNOWN; k++)
			if (!strcmp(t, floats[k])) r = RET_FLOAT;
		for (unsigned k = 0; zero_pair[k] && r == RET_UNKNOWN; k++)
			if (!strcmp(t, zero_pair[k])) r = RET_ZERO_PAIR;
		for (unsigned k = 0; nil_tagged[k] && r == RET_UNKNOWN; k++)
			if (!strcmp(t, nil_tagged[k])) r = RET_NIL_TAGGED;
		for (unsigned k = 0; nil_pair[k] && r == RET_UNKNOWN; k++)
			if (!strcmp(t, nil_pair[k])) r = RET_NIL_PAIR;
		for (unsigned k = 0; k < sizeof nil_words / sizeof *nil_words && r == RET_UNKNOWN; k++)
			if (!strcmp(t, nil_words[k].type)) {
				r = RET_WORDS;
				memset(s->ret_words, 0, sizeof s->ret_words);
				memcpy(s->ret_words, nil_words[k].words, sizeof nil_words[k].words);
			}
		// Decimal's three words, its zero all zero bits.
		if (r == RET_UNKNOWN && !strcmp(t, "__C.NSDecimal")) {
			r = RET_ZERO_SCALARS;
			s->ret_bytes = 20;
		}
		if (r == RET_UNKNOWN && (!strcmp(t, "Swift.Bool?") || two_case_enum_optional(t, tl)))
			r = RET_NIL_BYTE;
		if (r == RET_UNKNOWN && tl > 1 && t[tl - 1] == '?' &&
		    (names_class(t, tl - 1) || names_collection(t, tl - 1)))
			r = RET_ZERO;
		// Data(), the empty one: its representation's empty case, which swiftc returns as x0 = 0,
		// x1 = 0xc000000000000000. Data is frozen, so every OS reads those bits the same.
		if (r == RET_UNKNOWN && !strcmp(t, "Foundation.Data")) {
			r = RET_WORDS;
			memset(s->ret_words, 0, sizeof s->ret_words);
			s->ret_words[1] = 0xc000000000000000ull;
		}
		if (r == RET_UNKNOWN) r = layout_class(s, without_extension(t), strlen(without_extension(t)));
	}
	return r;
}

static enum ret return_class(struct sym *s, int have_demangler) {
	const char *sym = s->name;
	if (ends(sym, "Ma")) return RET_METADATA;
	if (strncmp(sym, "_$s", 3) || !have_demangler) return RET_NONE;
	// It initialises the object it is handed, swiftself, and returns it (swiftc's IR: `ptr
	// returned swiftself`). Not a new one: an instance the pack built would be the stand-in's own
	// class, too small for the subclass whose fields its caller goes on to set.
	if (ends(sym, "fc")) return RET_SELF;
	// A class's destroying deinit, which a subclass's deinit calls with self in x20 once its own
	// fields are destroyed: it hands back the object, whose remaining fields the subclass releases
	// at their offsets from what it returns and which it then deallocates (swiftc's IR: `ptr
	// @...Cfd(ptr swiftself)`). A stand-in has no fields of its own to destroy, so self as it came.
	if (ends(sym, "Cfd")) return RET_SELF;
	char *d = demangle_one(sym + 1);
	if (!d) return RET_UNKNOWN;
	// A struct's or an enum's deinit (fD) consumes the value and returns nothing; its text is a
	// class's deinit's (fd), which returns the object. A read coroutine (vr, ir) yields its value
	// after a continuation and an addressor (au, lu) returns a pointer to it, though the text
	// names the property's type: no value of that type in registers answers either.
	const char *t = ends(d, ".deinit") && ends(sym, "fD") ? "()" : result_of(d);
	enum ret r = type_class(s, t);
	if (typed_ret(r) && (strstr(d, ".read : ") || strstr(d, "Addressor : "))) r = RET_UNKNOWN;
	free(d);
	return r;
}

// ---- planning ----

// A Tu record needs its entry point, and the entry point cannot simply return: an async call
// leaves no return address behind. Paired with the entry's stub when both are in the gap;
// stub_plan_returns says whether that stub resumes its caller or aborts.
//
// When the entry is not a stub here, something else answers it -- the pack, with a stub that
// has no Tu of its own -- and a caller never reaches it, because a Swift caller goes through the
// Tu record. Such a record points at an abort stub of its own, which names it: a zero word's
// relative pointer resolves to the record itself, so the call would branch into data, as three of
// Goodnotes' did.
void stub_plan_async(void) {
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_TU) continue;
		char entry[8192];
		snprintf(entry, sizeof entry, "%.*s", (int)(strlen(syms[i].name) - 2), syms[i].name);
		int j = find_sym(entry);
		if (j >= 0 && syms[j].kind == K_CODE) {
			syms[j].async_entry = 1; syms[i].entry = (unsigned)j; stats.n_async++;
		} else {
			syms[i].orphan = 1; stats.n_orphan++;
		}
	}
}

// ---- a lookup by key type ----

// The protocol P of a key lookup, "<A where A: P>(A.Type) -> A.Value" with the parameter labelled
// or not -- a subscript getter, a function, a method -- copied into `proto`; 0 for anything else.
// A is then the only generic parameter, so K's metadata and its witness table for P are the two
// arguments after the metatype: swiftc passes the result's address in x8, the metatype in x0, K
// in x1, the table in x2, and a method's self in x20, which a lookup by key never reads.
static int key_lookup(const char *d, char *proto, size_t cap) {
	static const char head[] = "<A where A: ";
	const char *g = strstr(d, head);
	if (!g) return 0;
	const char *p = g + sizeof head - 1, *e = p;
	while (*e == '.' || *e == '_' || (*e >= '0' && *e <= '9') || (*e >= 'A' && *e <= 'Z') ||
	       (*e >= 'a' && *e <= 'z'))
		e++;
	if (e == p || strncmp(e, ">(", 2) || (size_t)(e - p) >= cap) return 0;
	const char *a = e + 2, *l = a;
	while (*l == '_' || (*l >= '0' && *l <= '9') || (*l >= 'A' && *l <= 'Z') ||
	       (*l >= 'a' && *l <= 'z'))
		l++;
	if (l > a && !strncmp(l, ": ", 2)) a = l + 2;
	if (strcmp(a, "A.Type) -> A.Value")) return 0;
	memcpy(proto, p, (size_t)(e - p));
	proto[e - p] = 0;
	return 1;
}

// Where P's static defaultValue getter is in a witness table for P, in bytes, or 0 where P has
// none. The runtime builds the table from P's descriptor: the conformance's word, then one per
// requirement in the order the descriptor lists them -- this layer's own for a protocol it
// synthesises (mklayer_proto.c), whose requirement symbols are sorted, and this OS's otherwise,
// whose requirements dladdr names.
static uint32_t default_value_witness(const char *proto) {
	char want[640], desc_text[600];
	snprintf(want, sizeof want, "method descriptor for static %s.defaultValue.getter : A.Value",
	         proto);
	snprintf(desc_text, sizeof desc_text, "protocol descriptor for %s", proto);
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_PROTO) continue;
		char *d = demangle_sym(syms[i].name);
		int same = d && !strcmp(d, desc_text);
		free(d);
		if (!same) continue;
		for (unsigned k = 0; k < syms[i].nreqs; k++) {
			char *r = demangle_sym(syms[syms[i].reqs[k]].name);
			int hit = r && !strcmp(r, want);
			free(r);
			if (hit) return 8 * (1 + k);
		}
		return 0;
	}
	char *desc = match_descriptor(proto, 1);
	const uint32_t *pd = desc ? os_sym(desc) : NULL;
	free(desc);
	for (uint32_t k = 0; pd && k < pd[4]; k++) {
		const void *req = (const char *)pd + 24 + 8 * k;
		Dl_info info;
		if (!dladdr(req, &info) || info.dli_saddr != req || !info.dli_sname) continue;
		char *r = demangle_sym(info.dli_sname);
		int hit = r && !strcmp(r, want);
		free(r);
		if (hit) return 8 * (1 + k);
	}
	return 0;
}

// What a plain stub returns. Read from this OS's demangler, so a stub for a function that
// returns a Double gives 0.0 rather than whatever d0 held, and one that returns a String gives
// the empty string rather than a zero word with a garbage count beside it.
//
// An async stub gives the same values. Its caller is resumed rather than returned to -- the
// resume function is the second word of the context the caller made for the call, x22 -- and
// its results go where a synchronous return puts them, with x20 zero for "did not throw",
// typed throws included, as swiftc emits for an async function that returns at once. Only a
// result this cannot give leaves an async stub aborting: an iOS 18 Spotlight call that returns
// nothing aborted ChatGPT at launch, where the answer was to do nothing.
//
// A lookup by a key type whose protocol requires `static var defaultValue: Value` returns what
// that requirement does for the key: ContainerValues' subscript, which ChatGPT reads in every
// chat for the values its @Entry declarations put there, handed back uninitialised memory. K's
// witness is called with what swiftc passes it -- the result's address in x8, K in x0 and in
// x20, its self, and the table in x1 -- by the stub, which keeps x20 for its own caller.
// ---- a modify coroutine ----
//
// A modify accessor (vM, iM, a static one's vMZ, a requirement's dispatch thunk vMTj) is a
// yield-once coroutine. swiftc's caller, measured, hands it a buffer of 32 bytes in x0, self in x20
// and a requirement's Self and table after the buffer; it gets back a continuation in x0 and the
// address of the value in x1, reads and writes the value there, and calls the continuation with
// the buffer in x0 and w1 = 0, or 1 where its access unwinds. The answer yields the caller's own
// buffer, holding a value of the property's type -- the one a getter of it gives -- and its
// continuation releases what the caller left there: a String's or a collection's storage, an
// Optional class reference. Plain data needs nothing. So only a value that fits the buffer and
// whose storage one word holds: Data's and a resilient type's are refused, the second because the
// caller lays it out at its metadata's size, which can be past the buffer. One not answered here
// is a plain stub with a hazard, its continuation the name the stub hands back.
#define MODIFY_BUFFER 32

static int is_modify(const struct sym *s) {
	static const char *const suf[] = { "vM", "iM", "vMZ", "iMZ", "vMTj", "iMTj", NULL };
	return (s->kind == K_CODE || s->kind == K_DATA) && !strncmp(s->name, "_$s", 3) &&
	       any_ends(s->name, (const char **)suf);
}

// The property's type in a modify accessor's text, "M.T.p.modify : T", or a subscript's after its
// own arrow, "M.T.subscript.modify : (Swift.Int) -> T"; NULL in any other text.
static const char *modify_type(const char *d) {
	const char *m = strstr(d, ".modify : ");
	if (!m) return NULL;
	return strstr(d, ".subscript.modify : ") == m - 10 ? after_arrow(m + 10) : m + 10;
}

// What the buffer holds and the continuation releases for a property of type `t`, whose getter
// would return the class `r`; 0 for a type this cannot hold there.
static int modify_plan(struct sym *s, const char *t, enum ret r) {
	size_t tl = strlen(t);
	int optional = tl > 1 && t[tl - 1] == '?';
	uint64_t w[4] = { 0 };
	enum release release = RELEASE_NONE;
	switch (r) {
	case RET_ZERO:
		if (optional && names_collection(t, tl - 1)) release = RELEASE_BRIDGE_0;
		else if (optional && names_class(t, tl - 1)) release = RELEASE_OBJECT_0;
		break;
	case RET_FLOAT:
	case RET_STANDIN:
		break;
	case RET_STRING:
		w[1] = 0xe000000000000000ull;
		release = RELEASE_BRIDGE_1;
		break;
	case RET_EMPTY_ARRAY:
	case RET_EMPTY_DICT:
	case RET_EMPTY_SET:
		release = RELEASE_BRIDGE_0;
		break;
	case RET_ZERO_PAIR:
		// String? and Character? nil, an Optional closure's nil, or Int128's zero.
		if (!strcmp(t, "Swift.String?") || !strcmp(t, "Swift.Character?") || optional)
			release = RELEASE_BRIDGE_1;
		break;
	case RET_NIL_TAGGED: w[1] = 1; break;
	case RET_NIL_BYTE: w[0] = 2; break;
	case RET_NIL_PAIR: w[2] = 1; break;
	case RET_WORDS:
	case RET_REGS:
		if (!strncmp(t, "Foundation.Data", 15)) return 0;
		memcpy(w, s->ret_words, sizeof w);
		break;
	case RET_ZERO_SCALARS:
		if (s->ret_bytes > MODIFY_BUFFER) return 0;
		break;
	case RET_ZERO_BYTES:
		if (s->ret_bytes > MODIFY_BUFFER || (s->ret_tag && s->ret_tag_at >= MODIFY_BUFFER)) return 0;
		if (s->ret_tag) w[s->ret_tag_at / 8] = (uint64_t)s->ret_tag << 8 * (s->ret_tag_at % 8);
		break;
	default:
		return 0;
	}
	// Each word one movz.
	for (unsigned k = 0; k < 4; k++) {
		unsigned hw = 0;
		while (hw < 3 && w[k] >> (16 * hw) > 0xffff) hw++;
		if (w[k] & ~(0xffffull << (16 * hw))) return 0;
	}
	memcpy(s->ret_words, w, sizeof w);
	s->ret_inner = r;
	s->ret_release = release;
	s->ret = RET_MODIFY;
	s->kind = K_CODE;
	return 1;
}

void stub_plan_returns(void) {
	int have_demangler = load_demangler();
	for (unsigned i = 0; i < nsyms; i++) {
		if (have_demangler && is_modify(&syms[i])) {
			// A getter's class for the property's type, and the coroutine that yields it. One this
			// cannot hold stays as stub_classify made it: a zero word, or a stub with the hazard its
			// own text reads as -- never a value in registers, which is no coroutine's answer.
			int was_code = syms[i].kind == K_CODE;
			char *d = demangle_sym(syms[i].name);
			const char *t = d ? modify_type(d) : NULL;
			if (t) t = without_extension(t);
			enum ret r = t ? type_class(&syms[i], t) : RET_UNKNOWN;
			if (!t || !modify_plan(&syms[i], t, r)) {
				enum ret as_text = was_code ? return_class(&syms[i], have_demangler) : RET_NONE;
				syms[i].ret = typed_ret(as_text) ? RET_UNKNOWN : as_text;
			}
			free(d);
			if (syms[i].ret == RET_MODIFY) stats.n_typed++;
			continue;
		}
		if (syms[i].kind != K_CODE) continue;
		syms[i].ret = return_class(&syms[i], have_demangler);
		if (syms[i].ret == RET_INDIRECT && !syms[i].async_entry) {
			char *d = demangle_sym(syms[i].name);
			char proto[512];
			uint32_t at = d && key_lookup(d, proto, sizeof proto)
			            ? default_value_witness(proto) : 0;
			if (at) {
				syms[i].ret = RET_KEY_DEFAULT;
				syms[i].ret_witness = at;
			}
			free(d);
		}
		if (!typed_ret(syms[i].ret)) continue;
		stats.n_typed++;
		stats.n_async_typed += syms[i].async_entry;
	}
}

// ---- results the stand-ins and the pack decide ----

// The stand-in this layer writes for a type's text -- "M.T" a plain or class one, "M.G<...>" a
// generic one -- or NULL.
static const struct sym *standin_of_text(const char *t) {
	size_t n = strlen(t), tl = strcspn(t, "<");
	int j = standin_named(t, tl);
	if (j < 0) j = class_standin_named(t, tl);
	if (j < 0) return NULL;
	// A generic one's arguments are spelled out, a plain one's are none.
	return (syms[j].kind == K_STANDIN_GENERIC) == (tl < n) ? &syms[j] : NULL;
}

// Whether a stand-in has the empty tuple's witnesses -- size zero, no extra inhabitants -- which
// it does unless it is laid out from a frozen row or is another type of this OS's under its name
// (mklayer_equiv.c).
static int empty_standin(const struct sym *s) {
	return (s->kind == K_STANDIN || s->kind == K_STANDIN_GENERIC) && !s->frozen && !s->equivalent;
}

// Whether the app reads a stand-in's metadata symbol, which it does only for a type it compiled
// as frozen. One whose row the SDK's table could not give is empty here all the same, and the app
// returns it, or its Optional, in registers, with nothing in x8 to write through.
static int app_compiled_frozen(const struct sym *s) {
	char direct[4096];
	snprintf(direct, sizeof direct, "%.*sN", (int)(strlen(s->name) - 2), s->name);
	return find_sym(direct) >= 0;
}

// What a frozen stand-in's table lets a stub give. An enum without payloads is its case number,
// which swiftc returns in w0: its first case is RET_ZERO. A struct of plain data with no extra
// inhabitants, nested structs included, has a value for every bit pattern, zero among them. It
// comes back in registers when each property is one scalar and there are at most four, integer
// or floating-point -- the table does not say which, so both are zeroed -- and through the result
// pointer when its data needs more than four words, the most swiftc returns in registers. Between
// the two, integers merged into one register and floats that are not cannot be told apart, and a
// reference or a type looked up by name has no zero to give: those stay unknown.
static enum ret frozen_ret(const struct frozen_table *t, uint32_t *bytes) {
	if (t->records == 1 && t->field[0].kind == FROZEN_ENUM) return RET_ZERO;
	uint32_t scalars = 0, data = 0;
	for (uint32_t k = 0; k < t->records; k++) {
		const struct frozen_field *f = &t->field[k];
		if (f->kind == FROZEN_STRUCT) continue;
		if (f->kind != FROZEN_POD || f->size != f->align || f->size > 8) return RET_UNKNOWN;
		scalars++;
		data += f->size;
	}
	if (scalars <= 4) return RET_ZERO_SCALARS;
	if (data > 32 && t->size != FROZEN_ANY && t->size <= MAX_ZERO_BYTES) {
		*bytes = t->size;
		return RET_ZERO_BYTES;
	}
	return RET_UNKNOWN;
}

// The frozen table of a type the SDK freezes and this OS lacks, by its text, into `buf`; NULL where
// frozen-layouts.txt has no row for it or the row does not encode. The app lays such a type out as
// the SDK does whether or not its own code names the type's descriptor -- ChatGPT calls
// String.UTF8View.span and has no Span descriptor in its gap -- so the row is found by what its
// descriptor demangles to rather than by a stand-in. Each row is demangled once.
static const struct frozen_table *frozen_named(const char *t, unsigned char *buf, size_t cap) {
	static const char pfx[] = "nominal type descriptor for ";
	static char **texts;
	unsigned rows = standin_frozen_rows();
	if (!texts && rows) {
		texts = calloc(rows, sizeof *texts);
		for (unsigned i = 0; i < rows; i++) {
			const char *line, *sym = standin_frozen_row(i, &line);
			char *d = demangle_sym(sym);
			if (d && !strncmp(d, pfx, sizeof pfx - 1))
				texts[i] = strdup(without_extension(d + sizeof pfx - 1));
			free(d);
		}
	}
	size_t tl = strcspn(t, "<");
	for (unsigned i = 0; texts && i < rows; i++) {
		if (!texts[i] || strlen(texts[i]) != tl || strncmp(texts[i], t, tl)) continue;
		const char *line;
		char descriptor[1024];
		standin_frozen_row(i, &line);
		return frozen_encode_row(line, buf, cap, descriptor, sizeof descriptor) ? (const void *)buf
		                                                                         : NULL;
	}
	return NULL;
}

// The pack's descriptors the gap names, by the type's text: a type the pack compiles is reached
// through them, not through this OS.
struct pack_type { const char *text; const char *sym; };
static struct pack_type *pack_types;
static unsigned n_pack_types;

static void read_pack_types(void) {
	static const char pfx[] = "nominal type descriptor for ";
	for (unsigned i = 0; pack_handle && i < nsyms; i++) {
		if (syms[i].kind != K_SKIP || !ends(syms[i].name, "Mn")) continue;
		char *d = demangle_sym(syms[i].name);
		if (d && !strncmp(d, pfx, sizeof pfx - 1)) {
			pack_types = realloc(pack_types, (n_pack_types + 1) * sizeof *pack_types);
			pack_types[n_pack_types++] = (struct pack_type){
			    strdup(without_extension(d + sizeof pfx - 1)), syms[i].name };
		}
		free(d);
	}
}

// Whether a type's text names a struct whose descriptor -- the pack's for a type it compiles,
// else this OS's -- declares no stored properties. Such a value is no bytes, so there is nothing
// to write whether it is returned in registers or through x8: GlassButtonStyle and the task
// modifiers the pack compiles for their conformances are that.
static int no_storage(const char *t) {
	char base[512];
	if (strcspn(t, "<") >= sizeof base) return 0;
	snprintf(base, sizeof base, "%.*s", (int)strcspn(t, "<"), t);
	const uint32_t *td = NULL;
	for (unsigned k = 0; k < n_pack_types && !td; k++)
		if (!strcmp(pack_types[k].text, base)) td = dlsym(pack_handle, pack_types[k].sym + 1);
	if (!td) {
		char *desc = match_descriptor(base, 0);
		td = desc ? os_sym(desc) : NULL;
		free(desc);
	}
	// A struct descriptor: kind 17, then NumFields after the five common words.
	return td && (td[0] & 0x1f) == 17 && td[5] == 0;
}

// The result class a stub has once the stand-ins and the pack are known, for a result `t` that
// return_class could not give.
//
// A stand-in this layer writes has no storage -- the empty tuple's value witnesses -- so a value
// of it is written by writing nothing: TabRole.search, TabPlacement.sidebarOnly,
// SidebarAdaptableTabViewStyle() are that, and a value of the type is all they promise. So is a
// struct the pack compiles or this OS has that declares no stored properties. An Optional of such
// a stand-in is the Optional's own tag byte alone, since a type of no bytes and no extra
// inhabitants leaves it none to borrow, and it comes back through the result pointer, nil 1, as
// swiftc returns `E?` for a resilient empty E. A frozen stand-in is as its table says
// (frozen_ret), and nil of an Optional of a stand-in class, or of a frozen enum's two cases, is
// what return_class gives the same types of this OS.
//
// The SDK's frozen row decides before a stand-in that is empty because it could not take the row:
// the app laid the type out from the SDK either way.
static enum ret standin_ret(const char *t, struct sym *stub) {
	size_t tl = strlen(t);
	unsigned char buf[4096];
	if (tl > 1 && t[tl - 1] == '?') {
		char inner[512];
		if (tl >= sizeof inner) return RET_UNKNOWN;
		snprintf(inner, sizeof inner, "%.*s", (int)(tl - 1), t);
		const struct sym *s = standin_of_text(inner);
		if (s && s->kind == K_STANDIN_CLASS) return RET_ZERO;
		const struct frozen_table *f = s && s->frozen ? (const void *)s->frozen
		                                               : frozen_named(inner, buf, sizeof buf);
		if (f)
			return f->records == 1 && f->field[0].kind == FROZEN_ENUM && f->field[0].arg == 2
			       ? RET_NIL_BYTE : RET_UNKNOWN;
		if (!s || !empty_standin(s) || app_compiled_frozen(s)) return RET_UNKNOWN;
		stub->ret_bytes = 0;
		stub->ret_tag_at = 0;
		stub->ret_tag = 1;
		return RET_ZERO_BYTES;
	}
	const struct sym *s = standin_of_text(t);
	if (s && s->kind == K_STANDIN_CLASS) return RET_UNKNOWN;
	const struct frozen_table *f = s && s->frozen ? (const void *)s->frozen
	                                               : frozen_named(t, buf, sizeof buf);
	if (f) return frozen_ret(f, &stub->ret_bytes);
	if (s) return empty_standin(s) ? RET_STANDIN : RET_UNKNOWN;
	return no_storage(t) ? RET_STANDIN : RET_UNKNOWN;
}

// Whether the stub is `static T.== infix(T, T) -> Swift.Bool` of a stand-in T with no storage.
// Such a type has one value, so any two are equal: false, the Bool's zero, had a stand-in enum's
// case unequal to itself (ActivityStyle.standard == .standard), where its Equatable table, which
// compares no bytes, says equal.
static int equal_of_empty(const struct sym *stub) {
	char *d = demangle_sym(stub->name);
	static const char pfx[] = "static ", op[] = ".== infix(", tail[] = ") -> Swift.Bool";
	int yes = 0;
	const char *at = d && !strncmp(d, pfx, sizeof pfx - 1) ? strstr(d, op) : NULL;
	if (at && ends(d, tail)) {
		const char *type = d + sizeof pfx - 1;
		size_t tl = (size_t)(at - type);
		char want[1100];
		if (2 * tl + sizeof op + sizeof tail < sizeof want) {
			snprintf(want, sizeof want, "%.*s%s%.*s, %.*s%s", (int)tl, type, op, (int)tl, type,
			         (int)tl, type, tail);
			char name[512];
			snprintf(name, sizeof name, "%.*s", (int)(tl < sizeof name ? tl : sizeof name - 1),
			         type);
			const struct sym *s = !strcmp(d + sizeof pfx - 1, want) ? standin_of_text(name) : NULL;
			yes = s && s->kind != K_STANDIN_CLASS && !s->frozen && empty_standin(s) &&
			      !app_compiled_frozen(s);
		}
	}
	free(d);
	return yes;
}

// A stub whose result is one of this layer's stand-ins, or a type the pack compiles, gets its
// class here, after the stand-ins are planned, which is after the other return classes.
void stub_plan_standin_returns(void) {
	read_pack_types();
	for (unsigned i = 0; i < nsyms; i++) {
		if (is_modify(&syms[i]) && syms[i].ret != RET_MODIFY) {
			// A modify coroutine of a stand-in's type, or an Optional of one.
			char *d = demangle_sym(syms[i].name);
			const char *t = d ? modify_type(d) : NULL;
			if (t) t = without_extension(t);
			enum ret r = t ? standin_ret(t, &syms[i]) : RET_UNKNOWN;
			if (r != RET_UNKNOWN && modify_plan(&syms[i], t, r)) stats.n_typed++;
			free(d);
			continue;
		}
		if (syms[i].kind == K_CODE && syms[i].ret == RET_ZERO && equal_of_empty(&syms[i])) {
			syms[i].ret = RET_TRUE;
			continue;
		}
		if (syms[i].kind != K_CODE || typed_ret(syms[i].ret) || syms[i].ret == RET_METADATA ||
		    syms[i].ret == RET_NONE)
			continue;
		char *d = demangle_sym(syms[i].name);
		const char *t = d ? result_of(d) : NULL;
		enum ret r = t ? standin_ret(without_extension(t), &syms[i]) : RET_UNKNOWN;
		if (r != RET_UNKNOWN) {
			syms[i].ret = r;
			stats.n_typed++;
			stats.n_async_typed += syms[i].async_entry;
			stats.n_standin_ret += r == RET_STANDIN;
		}
		free(d);
	}
}

// ---- results built from the type's metadata ----

// The structs and enums the app reaches through their metadata accessors, by the demangler's text
// for each: a type whose size the app does not know -- one the SDK keeps resilient, or a frozen one
// holding such a type -- which swiftc can only return through x8. swiftc calls a type's accessor
// (Ma) for exactly such a type and refers to the metadata itself (N) for one it lays out; the four
// apps' imports and the SDK's interfaces agree on every type the apps name either way
// (docs/ondevice-records.md). So the app's own imports decide, as they do for app_compiled_frozen:
// no descriptor says whether the SDK freezes a type. Where the app names neither, --frozen-types
// does: the SDK's @frozen types, by name.
struct accessor { char *text, *stem; };
static struct accessor *accessors;
static unsigned n_accessors;
// The metadata (N) the app imports of structs and enums, by name less the N, each value the map
// itself: the types the app lays out (laid_out_ret).
static struct strmap direct;
// The SDK's @frozen structs and enums by name (--frozen-types), each value the map itself. An app
// lays one out as the SDK does whether or not it ever reads its metadata -- Claude compares
// ScrollPosition.edge, an Edge?, and imports nothing of Edge -- so a type the imports say nothing
// about is laid out where this says it is frozen. It only adds: a type it does not name may be one
// no interface declares -- SwiftUI's DeviceHinge, reached through inlined code -- which an app that
// imports its metadata lays out all the same (app_compiled_frozen).
static struct strmap frozen_types;

int stub_read_frozen_types(const char *path) {
	FILE *f = fopen(path, "r");
	if (!f) return 0;
	char line[4096];
	int fresh;
	while (fgets(line, sizeof line, f)) {
		size_t n = strcspn(line, "\r\n");
		if (line[0] == '#' || !n) continue;
		*strmap_slot(&frozen_types, line, n, &fresh) = &frozen_types;
	}
	fclose(f);
	return 1;
}

static int by_text(const void *a, const void *b) {
	return strcmp(((const struct accessor *)a)->text, ((const struct accessor *)b)->text);
}

// Each struct's or enum's accessor the app imports, less those whose metadata it imports as well,
// as text and the accessor's name less its "Ma", sorted by text.
static void read_accessors(const char *importsfile) {
	FILE *f = importsfile ? fopen(importsfile, "r") : NULL;
	if (!f) return;
	static const char pfx[] = "type metadata accessor for ";
	char **stems = NULL, line[8192];
	unsigned n = 0, cap = 0;
	int fresh;
	while (fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		size_t len = strlen(line);
		if (strncmp(line, "_$s", 3) || len < 6) continue;
		if (ends(line, "VMa") || ends(line, "OMa")) {
			if (n == cap) stems = realloc(stems, (cap = cap ? cap * 2 : 256) * sizeof *stems);
			stems[n++] = strndup(line, len - 2);
		} else if (ends(line, "VN") || ends(line, "ON")) {
			*strmap_slot(&direct, line, len - 1, &fresh) = &direct;
		}
	}
	fclose(f);
	accessors = malloc((n ? n : 1) * sizeof *accessors);
	for (unsigned k = 0; k < n; k++) {
		// A type whose metadata the app refers to as well is one it lays out somewhere.
		if (direct.slots && *strmap_slot(&direct, stems[k], strlen(stems[k]), &fresh)) {
			free(stems[k]);
			continue;
		}
		char ma[8192];
		snprintf(ma, sizeof ma, "%sMa", stems[k]);
		char *d = demangle_sym(ma);
		if (d && !strncmp(d, pfx, sizeof pfx - 1))
			accessors[n_accessors++] = (struct accessor){
			    strdup(without_extension(d + sizeof pfx - 1)), stems[k] };
		else
			free(stems[k]);
		free(d);
	}
	free(stems);
	qsort(accessors, n_accessors, sizeof *accessors, by_text);
}

// The accessor's name less its "Ma" for a type's text, or NULL where the app does not reach the
// type through it.
static const char *accessor_stem(const char *t) {
	struct accessor key = { (char *)t, NULL };
	const struct accessor *a = n_accessors ? bsearch(&key, accessors, n_accessors,
	                                                  sizeof *accessors, by_text) : NULL;
	return a ? a->stem : NULL;
}

// Read once, before the forwarders that count a parameter of such a type as the address it is
// passed by (mklayer_drop.c), and kept for the built results.
void stub_read_imports(const char *importsfile) {
	static int read;
	if (!read++) read_accessors(importsfile);
}

// Whether the app passes a value of the type t[0, n) by address because it does not know its size:
// a struct or enum it reaches through its accessor, or an Optional of one. swiftc passes such a
// value indirectly, as it returns one through x8.
int stub_by_address(const char *t, size_t n) {
	char text[512];
	if (n && t[n - 1] == '?') n--;
	if (!n || n >= sizeof text) return 0;
	snprintf(text, sizeof text, "%.*s", (int)n, t);
	return accessor_stem(text) != NULL;
}

typedef int (*default_check_fn)(const void *descriptor, uint32_t flags, char *why, size_t cap);

// What a result the app takes through x8 gets: the pack's helper is asked here, on this OS, what it
// builds for the type -- the same code the stub's call runs -- so a type it builds nothing for stays
// a hazard, and the build log says why. The type's descriptor is this OS's, or the pack's for a
// type the pack compiles; a stand-in struct or enum the layer writes is the stand-ins' rules' to
// answer (standin_ret), and has no metadata yet to ask about. A class stand-in has: an instance
// with no stored properties, which comes back in x0 however its class is laid out.
static enum ret built_ret(const char *t, struct sym *stub, default_check_fn check) {
	size_t tl = strlen(t);
	int optional = tl > 1 && t[tl - 1] == '?';
	char inner[512];
	if (tl >= sizeof inner) return RET_UNKNOWN;
	snprintf(inner, sizeof inner, "%.*s", (int)(tl - (size_t)optional), t);
	int j = optional ? -1 : class_standin_named(inner, strlen(inner));
	if (j >= 0) {
		// A generic one is its descriptor alone, with no metadata to make an instance of. One of
		// an Objective-C class is called through objc_msgSend, which an instance of a Swift class
		// with no methods answers with an unrecognised selector and nil answers with zeros.
		if (syms[j].params || !strncmp(inner, "__C.", 4)) return RET_UNKNOWN;
		stub->ret_how = OSLIFT_DEFAULT_INSTANCE;
		stub->ret_flags = 0;
		stub->ret_type = NULL;
		stub->ret_standin = (unsigned)j;
		return RET_BUILT;
	}
	const char *stem = accessor_stem(inner);
	if (!stem) return RET_UNKNOWN;
	char desc[8192];
	snprintf(desc, sizeof desc, "%sMn", stem);
	int g = find_sym(desc);
	if (g >= 0 && syms[g].kind != K_SKIP) return RET_UNKNOWN;
	const void *td = dlsym(g >= 0 ? pack_handle : RTLD_DEFAULT, desc + 1);
	if (!td) return RET_UNKNOWN;
	char why[256];
	uint32_t flags = optional ? OSLIFT_DEFAULT_OPTIONAL : 0;
	int how = check(td, flags, why, sizeof why);
	if (!how) {
		fprintf(stderr, "   no value built from the metadata of %s: %s\n      %s\n", t, stub->name,
		        why);
		return RET_UNKNOWN;
	}
	stub->ret_how = (uint32_t)how;
	stub->ret_flags = flags;
	stub->ret_type = strdup(desc);
	return RET_BUILT;
}

// ---- a type of this OS's that the app lays out ----
//
// A struct or an enum this OS has that the app compiled the layout of -- it imports the type's
// metadata (N), which swiftc refers to only for a type whose size it knows, and not its accessor;
// or it is a type imported from C, which is plain C layout whatever the app -- comes back in
// registers where it fits, and this OS's value witnesses for it say what a value of it is. They
// are asked here, in mklayer's own process:
//
//   an Optional of it   where the type has spare values, nil is the bits its own
//                       storeEnumTagSinglePayload writes -- an enum's case count, a reference's
//                       zero -- one word of at most eight bytes, in x0; where it has none, nil is
//                       by the rule for a payload with no spare values above: its zero bytes and a
//                       tag of 1 after them, in x0-x3 under 32 bytes and through x8 from 32
//   the type itself     plain data of at most eight bytes whose zero is not a spare value is zero,
//                       which is at most four registers however it is made -- an enum without
//                       payloads its first case, an option set empty, an imported C enum 0
//
// Only a type whose metadata takes no arguments; a C type only where a loaded image has its
// descriptor, which the runtime finds by its mangled name -- as a struct, a typedef, a class or a
// protocol, the last three, a CF type's, an Objective-C class's or protocol's reference, only as
// an Optional, nil by its witnesses: CGColorRef?, MTLTexture?.
typedef const void *(*by_name_fn)(const char *, size_t, const void *, const void *const *);

#define MK_STRUCT 0x200u
#define MK_ENUM 0x201u
#define MK_FOREIGN_CLASS 0x203u
#define MK_EXISTENTIAL 0x303u
#define MK_OBJC_WRAPPER 0x305u
#define VWF_NON_POD 0x00010000u

static const void *find_laid_out_type(const char *t) {
	if (!strncmp(t, "__C.", 4)) {
		const char *c = t + 4;
		by_name_fn by_name = (by_name_fn)dlsym(RTLD_DEFAULT, "swift_getTypeByMangledNameInContext");
		if (!by_name || !*c || strpbrk(c, ".<>?()[] :")) return NULL;
		// A struct or an enum, a typedef (a CF type's among them), a class, a protocol.
		static const char *const kinds[] = { "V", "a", "C", "_p", NULL };
		for (const char *const *k = kinds; *k; k++) {
			char m[600];
			int n = snprintf(m, sizeof m, "So%zu%s%s", strlen(c), c, *k);
			const void *md = n > 0 && (size_t)n < sizeof m ? by_name(m, (size_t)n, NULL, NULL) : NULL;
			if (md) return md;
		}
		return NULL;
	}
	char *desc = match_descriptor(t, 0);
	const uint32_t *td = desc ? os_sym(desc) : NULL;
	int fresh, laid = 0;
	if (td && direct.slots) {
		// "$s7SwiftUI10VisibilityOMn": the app's import is "_$s7SwiftUI10VisibilityON".
		char n[8192];
		snprintf(n, sizeof n, "_%.*s", (int)(strlen(desc) - 2), desc);
		laid = *strmap_slot(&direct, n, strlen(n), &fresh) != NULL;
	}
	if (td && !laid && frozen_types.slots)
		laid = *strmap_slot(&frozen_types, t, strlen(t), &fresh) != NULL;
	free(desc);
	if (!laid || ((td[0] & 0x1f) != 17 && (td[0] & 0x1f) != 18) || (td[0] & 0x80)) return NULL;
	struct { const void *metadata; uintptr_t state; } (*access)(uintptr_t) =
	    td[3] ? (void *)((const char *)(td + 3) + (int32_t)td[3]) : NULL;
	return access ? access(0).metadata : NULL;
}

// Each answer kept by the type's text: a name the runtime does not find is a search of every type
// record of every loaded image, and the whole gap asks about the same few hundred types again and
// again.
static const void *laid_out_type(const char *t) {
	static struct strmap kept;
	static char none;
	int fresh;
	void **slot = strmap_slot(&kept, t, strlen(t), &fresh);
	if (fresh) {
		const void *md = find_laid_out_type(t);
		*slot = md ? (void *)md : &none;
	}
	return *slot == &none ? NULL : *slot;
}

static int one_movz(uint64_t w) {
	unsigned hw = 0;
	while (hw < 3 && w >> (16 * hw) > 0xffff) hw++;
	return !(w & ~(0xffffull << (16 * hw)));
}

// The class, as above; *plain says whether the type is plain data, whose value a modify coroutine
// can hold in its caller's buffer with nothing to release.
static enum ret laid_out_ret(const char *t, struct sym *stub, int *plain) {
	size_t tl = strlen(t);
	int optional = tl > 1 && t[tl - 1] == '?';
	char inner[512];
	*plain = 0;
	if (tl >= sizeof inner) return RET_UNKNOWN;
	snprintf(inner, sizeof inner, "%.*s", (int)(tl - (size_t)optional), t);
	const void *md = laid_out_type(inner);
	uintptr_t kind = md ? *(const uintptr_t *)md : 0;
	// A C type's reference -- a CF type, an Objective-C class or protocol -- only as an Optional,
	// whose nil its witnesses write: one of no value but an object.
	int reference = kind == MK_FOREIGN_CLASS || kind == MK_OBJC_WRAPPER || kind == MK_EXISTENTIAL ||
	                kind > 0x7ffu;
	if (kind != MK_STRUCT && kind != MK_ENUM && !(optional && reference)) return RET_UNKNOWN;
	const uint64_t *vw = ((const uint64_t *const *)md)[-1];
	uint64_t size = vw[8];
	uint32_t flags = (uint32_t)vw[10], spare = (uint32_t)(vw[10] >> 32);
	*plain = !(flags & VWF_NON_POD);
	unsigned (*get_tag)(const void *, unsigned, const void *) =
	    (unsigned (*)(const void *, unsigned, const void *))vw[6];
	void (*store_tag)(void *, unsigned, unsigned, const void *) =
	    (void (*)(void *, unsigned, unsigned, const void *))vw[7];
	stub->ret_tag = stub->ret_tag_at = 0;
	uint64_t word[4] = { 0 };
	if (!optional) {
		if ((flags & VWF_NON_POD) || size > 8 || (spare && get_tag(word, spare, md) != 0))
			return RET_UNKNOWN;
		// An enum with payloads: its zero bytes are its first payload case's, which need not be a
		// value of that payload.
		const uint32_t *td = ((const void *const *)md)[1];
		if (kind == MK_ENUM && (td[5] & 0xffffff)) return RET_UNKNOWN;
		stub->ret_bytes = (uint32_t)size;
		return RET_ZERO_SCALARS;
	}
	if (spare) {
		if (size > 8) return RET_UNKNOWN;
		store_tag(word, 1, 1, md);
		if (!one_movz(word[0])) return RET_UNKNOWN;
		stub->ret_bytes = (uint32_t)size;
		if (!word[0]) return RET_ZERO;
		memcpy(stub->ret_words, word, sizeof word);
		return RET_WORDS;
	}
	stub->ret_bytes = (uint32_t)size + 1;
	if (size < 32) {
		word[size / 8] = 1ull << 8 * (size % 8);
		memcpy(stub->ret_words, word, sizeof word);
		return size < 24 ? RET_WORDS : RET_REGS;
	}
	if (size + 1 > MAX_ZERO_BYTES) return RET_UNKNOWN;
	stub->ret_bytes = (uint32_t)size;
	stub->ret_tag_at = (uint32_t)size;
	stub->ret_tag = 1;
	return RET_ZERO_BYTES;
}

// ---- a resilient type's own init() ----
//
// A struct this OS has that the app reaches through its accessor, and that the helper builds no
// value of -- a field is a reference -- is often one with an initialiser of no arguments that is
// its empty or default value: AttributedString(), IndexSet(), PKDrawing(), Logger(). Where this OS
// exports that init(), the stub tail-calls it with the caller's x8, which it writes T() into as
// it would for the app: the type's own value, made by the type. Its symbol is the accessor's stem
// and the substitution for the type, which depends on how deep the type is nested, so each is
// tried and the one whose text is "T.init() -> T" taken. Not for an async entry, whose result
// buffer is x0 and which would have to come back to resume.
static enum ret init_ret(const char *t, struct sym *stub) {
	size_t tl = strlen(t);
	if (stub->async_entry || !tl || t[tl - 1] == '?') return RET_UNKNOWN;
	const char *stem = accessor_stem(t);
	if (!stem || strlen(stem) > 4000 || tl > 1000) return RET_UNKNOWN;
	char desc[4096], name[4096], want[2048];
	snprintf(desc, sizeof desc, "%sMn", stem);
	const uint32_t *td = os_sym(desc + 1);
	if (!td || (td[0] & 0x1f) != 17 || (td[0] & 0x80)) return RET_UNKNOWN;
	snprintf(want, sizeof want, "%s.init() -> %s", t, t);
	for (char c = 'A'; c <= 'P'; c++) {
		snprintf(name, sizeof name, "%sA%cycfC", stem, c);
		if (!os_sym(name + 1)) continue;
		char *d = demangle_sym(name);
		int same = d && !strcmp(d, want);
		free(d);
		if (!same) continue;
		stub->ret_init = strdup(name);
		stub->ret_type = strdup(desc);
		return RET_INIT;
	}
	return RET_UNKNOWN;
}

// ---- a type's own literal ----
//
// Where there is no init(), a type that is written as a literal is that literal's value of it:
// DisplayRepresentation and TypeDisplayRepresentation, which App Intents and widgets read, are
// "" -- what an entity with nothing to show shows -- LocalizedStringResource, IntentDialog and the
// identifiers MusicKit spells as strings likewise, a number 0, a flag false, an Optional-like type
// nil. The stub puts the literal in the argument registers and tail-calls the type's
// init(<kind>Literal:) with the caller's x8, as for init(): the type's value, made by the type.
// Only an initialiser of the type's own image: 17.0's URL(stringLiteral:) is a retroactive one in
// a private framework, and an app's URL is no business of NotesShared's. Searched for the same way
// as init()'s, by the type's substitution, and taken where its text is the literal's.
static const struct literal_init {
	const char *label, *code, *argument;
	uint8_t kind;
} LITERAL_INITS[] = {
	{ "nilLiteral", "yt", NULL, LIT_NIL },
	{ "stringLiteral", "SS", "Swift.String", LIT_STRING },
	{ "integerLiteral", "Si", "Swift.Int", LIT_INT },
	{ "booleanLiteral", "Sb", "Swift.Bool", LIT_BOOL },
	{ "floatLiteral", "Sd", "Swift.Double", LIT_DOUBLE },
};

// The image an address is in, by its header.
static const void *image_of(const void *p) {
	Dl_info info;
	return p && dladdr(p, &info) ? info.dli_fbase : NULL;
}

// The literal initialiser of the type `t` (its text, as the app's imports name its accessor):
// the symbol, the type's descriptor and which literal, into the out parameters; 0 where it has
// none of its own image. Also what a conformance's witness builds a concrete result with
// (mklayer_conform.c).
int stub_literal_init(const char *t, char **init, char **desc_out, uint8_t *literal) {
	size_t tl = strlen(t);
	if (!tl || t[tl - 1] == '?') return 0;
	const char *stem = accessor_stem(t);
	if (!stem || strlen(stem) > 4000 || tl > 1000) return 0;
	char desc[4096], name[4096], want[2048];
	snprintf(desc, sizeof desc, "%sMn", stem);
	const uint32_t *td = os_sym(desc + 1);
	unsigned kind = td ? td[0] & 0x1f : 0;
	if (!td || (kind != 17 && kind != 18) || (td[0] & 0x80)) return 0;
	const void *home = image_of(td);
	for (unsigned k = 0; k < sizeof LITERAL_INITS / sizeof *LITERAL_INITS; k++) {
		const struct literal_init *l = &LITERAL_INITS[k];
		if (l->argument)
			snprintf(want, sizeof want, "%s.init(%s: %s) -> %s", t, l->label, l->argument, t);
		else
			snprintf(want, sizeof want, "%s.init(%s: ()) -> %s", t, l->label, t);
		for (char c = 'A'; c <= 'P'; c++) {
			snprintf(name, sizeof name, "%s%zu%sA%c%s_tcfC", stem, strlen(l->label), l->label, c,
			         l->code);
			const void *fn = os_sym(name + 1);
			if (!fn || image_of(fn) != home) continue;
			char *d = demangle_sym(name);
			int same = d && !strcmp(d, want);
			free(d);
			if (!same) continue;
			*init = strdup(name);
			*desc_out = strdup(desc);
			*literal = l->kind;
			return 1;
		}
	}
	return 0;
}

static enum ret literal_ret(const char *t, struct sym *stub) {
	char *init, *desc;
	uint8_t literal;
	if (stub->async_entry || !stub_literal_init(t, &init, &desc, &literal)) return RET_UNKNOWN;
	stub->ret_init = init;
	stub->ret_type = desc;
	stub->ret_literal = literal;
	return RET_INIT;
}

// Whether an Optional return_class gave w0 = 2 is of an enum the app reaches through its accessor.
// That is how a frozen two-case enum's Optional comes back; this one comes back through x8.
static int resilient_enum_optional(const char *t) {
	size_t tl = strlen(t);
	char inner[512];
	if (tl < 2 || tl >= sizeof inner || !strcmp(t, "Swift.Bool?")) return 0;
	snprintf(inner, sizeof inner, "%.*s", (int)(tl - 1), t);
	return accessor_stem(inner) != NULL;
}

// ---- an imported string type's own name ----
//
// NSNotificationName, NSAttributedStringKey and the rest of the string types an Objective-C header
// declares are imported as a struct holding one NSString. A null one is no value of it: observing
// a null notification name observes every notification, and a null key throws in a dictionary. The
// stub gives a constant CFString of its own name instead, as the SDK's C string constants get
// (mklayer_cvar.c): a name nothing posts or reads, which bridges, compares and keys a dictionary as
// a string. Read off this OS's own metadata for the type, found by its name: a struct of one word,
// not plain data, whose one field record names NSString.
static int string_newtype(const char *t) {
	if (strncmp(t, "__C.", 4)) return 0;
	const void *md = laid_out_type(t);
	if (!md || *(const uintptr_t *)md != MK_STRUCT) return 0;
	const uint64_t *vw = ((const uint64_t *const *)md)[-1];
	if (vw[8] != 8 || !((uint32_t)vw[10] & VWF_NON_POD)) return 0;
	const uint32_t *td = ((const void *const *)md)[1];
	const int32_t *fd = td ? relative(td + 4) : NULL;
	if (!fd || td[5] != 1 || (uint32_t)fd[3] != 1) return 0;
	const char *ft = relative(fd + 5);
	return ft && !strcmp(ft, "So8NSStringC");
}

// Whether a member's text names a protocol's extension as its context -- AttributedStringKey's
// nsAttributedStringKey: one stub then answers for every type that conforms, and a name of its own
// would be one name for all of them, as "" was.
static int of_protocol(const char *d) {
	const char *t = !strncmp(d, "static ", 7) ? d + 7 : d;
	if (!strncmp(t, "(extension in ", 14)) {
		const char *c = strchr(t, ':');
		if (!c) return 0;
		t = c + 1;
	}
	// The context ends at the dot before the member: "M.P.name.getter : T" or "M.P.f(...) -> T".
	size_t end = strcspn(t, "(: ");
	const char *member = NULL;
	for (const char *p = t; p < t + end; p++) if (*p == '.') member = p;
	if (member && !strncmp(member, ".getter", 7)) {
		const char *q = member;
		while (q > t && q[-1] != '.') q--;
		member = q > t ? q - 1 : NULL;
	}
	if (!member || member == t) return 0;
	// A protocol is a module and a name: its descriptor this OS's, or one the gap names.
	const char *dot = memchr(t, '.', (size_t)(member - t));
	if (!dot || memchr(dot + 1, '.', (size_t)(member - dot - 1))) return 0;
	size_t ml = (size_t)(dot - t), nl = (size_t)(member - dot - 1);
	char sym[600];
	if (ml == 5 && !strncmp(t, "Swift", 5))
		snprintf(sym, sizeof sym, "_$ss%zu%.*sMp", nl, (int)nl, dot + 1);
	else
		snprintf(sym, sizeof sym, "_$s%zu%.*s%zu%.*sMp", ml, (int)ml, t, nl, (int)nl, dot + 1);
	return os_sym(sym + 1) || find_sym(sym) >= 0;
}

// The stub: the CFString in x9 for RET_WORDS' tail to hand back in x0 once it has reported the
// name, which the string's characters are as well.
#define OWN_NAME_WORDS 5
#define CFSTRING_ASCII 0x7c8u
#define CFSTRING_CLASS "__CFConstantStringClassReference"

// ---- the receiver as it is ----
//
// A method of a value type returning a value of its own type -- a format style's notation(_:), a
// modifier of ModifiedContent<A, AccessibilityAttachmentModifier> -- hands back a changed copy of
// its receiver. Where this OS lacks the method, the copy unchanged is the answer: what the method
// would change is lost, and the value is the app's own. swiftc passes such a receiver by address in
// x20 and takes the result through x8 wherever the type is generic or resilient, and Self's
// metadata in the register after the formal parameters where it is generic (-emit-ir:
// S<V>.m(Int) -> S<V> takes x8, x0, Self, x20; an extension's under a same-type constraint
// likewise; a generic method's own arguments come after Self's). A resilient type that is not
// generic has its metadata from its accessor. Not a frozen type that is not generic, which the app
// holds in registers, nor a class, whose copy would be the same object, nor a stand-in, which has
// nothing to copy (default:standin), nor a method that throws, is async or is static.

// t[0, n) without "(extension in M):", generic arguments and where clauses: "SwiftUI.ModifiedContent<
// where B == X>" and "SwiftUI.ModifiedContent<A, X>" are both "SwiftUI.ModifiedContent".
static void base_path(const char *t, size_t n, char *out, size_t cap) {
	size_t o = 0;
	int depth = 0;
	for (size_t i = 0; i < n && o + 1 < cap; i++) {
		if (!depth && !strncmp(t + i, "(extension in ", 14)) {
			const char *c = memchr(t + i, ':', n - i);
			if (!c) break;
			i = (size_t)(c - t);
		} else if (t[i] == '<') {
			depth++;
		} else if (t[i] == '>' && depth && !(i && t[i - 1] == '-')) {
			depth--;
		} else if (!depth) {
			out[o++] = t[i];
		}
	}
	out[o] = 0;
}

// Whether each generic argument `r` spells is its context's own parameter in its place -- A, B, ...
// -- or what a same-type constraint in the context `c` binds that parameter to ("B == X").
static int self_arguments(const char *r, const char *c, size_t cn) {
	unsigned k = 0;
	int depth = 0;
	for (const char *p = r; *p; p++) {
		if (*p == '-' && p[1] == '>') return 0;
		if (*p == '<') { depth++; if (depth > 1) return 0; continue; }
		if (*p == '>') { depth--; continue; }
		if (depth != 1) continue;
		size_t n = strcspn(p, ",>");
		if (k >= 26) return 0;
		char letter[2] = { (char)('A' + k), 0 };
		int ok = n == 1 && *p == letter[0];
		if (!ok) {
			char bound[512];
			snprintf(bound, sizeof bound, "%s == %.*s", letter, (int)n, p);
			ok = n < 480 && memmem(c, cn, bound, strlen(bound)) != NULL;
		}
		if (!ok) return 0;
		k++;
		p += n - 1;
		if (p[1] == ',') { p++; while (p[1] == ' ') p++; }
	}
	return depth == 0;
}

static int receiver_plan(struct sym *s, const char *d) {
	size_t open, close;
	const char *result;
	if (s->async_entry || !strncmp(d, "static ", 7) || strstr(d, " throws") || strstr(d, " async") ||
	    !match_signature(d, &open, &close, &result))
		return 0;
	// The member's name starts after the last dot before its own generic parameters, if any.
	size_t e = open;
	if (e && d[e - 1] == '>') {
		int depth = 0;
		do {
			e--;
			if (d[e] == '>' && !(e && d[e - 1] == '-')) depth++;
			else if (d[e] == '<') depth--;
		} while (e && depth);
	}
	size_t name_end = e;
	while (e && d[e - 1] != '.') e--;
	if (!e || !strncmp(d + e, "init", 4) || !strncmp(d + e, "__allocating_init", 17) ||
	    !strncmp(d + e, "subscript", 9) || name_end == e)
		return 0;
	char ctx[1024], ret[1024];
	base_path(d, e - 1, ctx, sizeof ctx);
	base_path(result, strlen(result), ret, sizeof ret);
	if (!*ctx || strcmp(ctx, ret) || !self_arguments(result, d, e - 1)) return 0;
	char *desc = match_descriptor(ctx, 0);
	const uint32_t *td = desc ? os_sym(desc) : NULL;
	char named[1100];
	snprintf(named, sizeof named, "_%s", desc ? desc : "");
	int g = desc ? find_sym(named) : -1;
	int ok = td && ((td[0] & 0x1f) == 17 || (td[0] & 0x1f) == 18) && (g < 0 || syms[g].kind == K_SKIP);
	int generic = ok && (td[0] & 0x80);
	int fresh;
	if (ok && !generic) {
		// Its metadata from its accessor, where it is passed by address: not a frozen type.
		ok = !strchr(result, '<') &&
		     !(frozen_types.slots && *strmap_slot(&frozen_types, ctx, strlen(ctx), &fresh));
		char acc[1100];
		snprintf(acc, sizeof acc, "_%.*sMa", (int)(strlen(desc) - 2), desc);
		if (ok && os_sym(acc + 1)) {
			s->ret_accessor = strdup(acc);
			s->ret_self_md = -1;
		} else {
			ok = 0;
		}
	} else if (generic) {
		int k = drop_params_registers(d, open, close);
		ok = k >= 0 && k <= 7;
		s->ret_accessor = NULL;
		s->ret_self_md = k;
	}
	free(desc);
	return ok;
}

// A modify coroutine of a struct or enum that is not generic, which this OS, the pack or the layer
// has a descriptor of, or an Optional of one: the stub yields the value the pack builds for it --
// in the caller's buffer where it fits there, else in memory of its own whose address the buffer
// keeps -- and its continuation destroys what the caller left there (layer_plan.h). Unlike a
// result's, a value's place in a buffer does not depend on whether the app lays the type out or
// reaches it through its metadata, so either does. A stand-in's has no metadata here to ask about
// and is built at the call; any other's is built once here first (oslift_default_check). Not a
// class's, whose reference is no value to build.
static int built_modify_plan(struct sym *s, const char *t, default_check_fn check) {
	size_t tl = strlen(t);
	int optional = tl > 1 && t[tl - 1] == '?';
	char inner[512];
	if (s->async_entry || !dlsym(pack_handle, "oslift_default_modify") || tl >= sizeof inner)
		return 0;
	snprintf(inner, sizeof inner, "%.*s", (int)(tl - (size_t)optional), t);
	uint32_t flags = optional ? OSLIFT_DEFAULT_OPTIONAL : 0;
	int j = standin_named(inner, strlen(inner));
	if (j >= 0) {
		if (syms[j].kind != K_STANDIN || (syms[j].nominal != 'V' && syms[j].nominal != 'O'))
			return 0;
		s->ret_type = NULL;
		s->ret_standin = (unsigned)j;
		s->ret_how = optional ? OSLIFT_DEFAULT_NIL : OSLIFT_DEFAULT_ZERO;
	} else {
		char *d = class_standin_named(inner, strlen(inner)) < 0 ? match_descriptor(inner, 0) : NULL;
		char desc[1100];
		snprintf(desc, sizeof desc, "_%s", d ? d : "");
		int g = d ? find_sym(desc) : -1;
		const uint32_t *td = !d ? NULL : g >= 0 && syms[g].kind != K_SKIP ? NULL
		                   : dlsym(g >= 0 ? pack_handle : RTLD_DEFAULT, d);
		char why[256] = "";
		int how = td && ((td[0] & 0x1f) == 17 || (td[0] & 0x1f) == 18) && !(td[0] & 0x80)
		          ? check(td, flags, why, sizeof why) : 0;
		if (!how) {
			if (*why) fprintf(stderr, "   no value built for %s's modify: %s\n      %s\n", t,
			                  s->name, why);
			free(d);
			return 0;
		}
		free(d);
		s->ret_type = strdup(desc);
		s->ret_how = (uint32_t)how;
	}
	s->ret_flags = flags;
	s->ret_inner = RET_BUILT;
	s->ret_release = RELEASE_NONE;
	s->ret = RET_MODIFY;
	s->kind = K_CODE;
	return 1;
}

// The results nothing before answered that the pack's helper can build from the type's metadata,
// and the Optionals of a resilient two-case enum return_class answered as a frozen one's. An async
// entry's is built too, into the buffer it is handed in x0, and resumes its caller; a modify
// coroutine's is not, a resilient value having no size the caller's buffer is known to hold.
void stub_plan_built_returns(const char *importsfile) {
	default_check_fn check = pack_handle ? (default_check_fn)dlsym(pack_handle,
	                                                               "oslift_default_check") : NULL;
	if (!check) return;
	stub_read_imports(importsfile);
	for (unsigned i = 0; i < nsyms; i++) {
		struct sym *s = &syms[i];
		int plain;
		if (is_modify(s) && s->ret != RET_MODIFY) {
			// A modify coroutine of a type the app lays out, plain data: its value in the buffer.
			// Else of one it reaches through its metadata, which fits the buffer here: the value
			// the pack builds, in the buffer.
			char *d = demangle_sym(s->name);
			const char *t = d ? modify_type(d) : NULL;
			if (t) t = without_extension(t);
			enum ret r = t ? laid_out_ret(t, s, &plain) : RET_UNKNOWN;
			if (r != RET_UNKNOWN && plain && modify_plan(s, t, r)) stats.n_typed++;
			else if (t && built_modify_plan(s, t, check)) stats.n_typed++;
			free(d);
			continue;
		}
		if (s->kind != K_CODE || is_modify(s) || (s->ret != RET_UNKNOWN && s->ret != RET_NIL_BYTE))
			continue;
		char *d = demangle_sym(s->name);
		const char *t = d ? result_of(d) : NULL;
		if (t) t = without_extension(t);
		if (t && s->ret == RET_NIL_BYTE && !resilient_enum_optional(t)) t = NULL;
		if (t && s->ret == RET_UNKNOWN && !s->async_entry && string_newtype(t) &&
		    !of_protocol(d)) {
			s->ret = RET_OWN_NAME;
			stats.n_typed++;
		} else if (t && s->ret == RET_UNKNOWN && receiver_plan(s, d)) {
			s->ret = RET_RECEIVER;
			stats.n_typed++;
		} else if (t) {
			enum ret was = s->ret, laid;
			if (built_ret(t, s, check) == RET_BUILT) {
				s->ret = RET_BUILT;
				stats.n_built++;
				stats.n_typed += was == RET_UNKNOWN;
				stats.n_async_typed += was == RET_UNKNOWN && s->async_entry;
			} else if (was == RET_UNKNOWN && ((laid = laid_out_ret(t, s, &plain)) != RET_UNKNOWN ||
			                                  (laid = init_ret(t, s)) != RET_UNKNOWN ||
			                                  (laid = literal_ret(t, s)) != RET_UNKNOWN)) {
				s->ret = laid;
				stats.n_typed++;
				stats.n_async_typed += (unsigned)s->async_entry;
			} else if (was == RET_NIL_BYTE) {
				// w0 = 2 is no value of a resilient enum's Optional: the caller reads x8's buffer.
				s->ret = RET_UNKNOWN;
				stats.n_typed--;
				stats.n_async_typed -= (unsigned)s->async_entry;
			}
		}
		free(d);
	}
}

// ---- the kinds ----

static int orphaned(const struct sym *s) { return s->orphan; }

// A static String property's stub gives its own name, as the String a literal of it is, where it
// would give "" (stub_named_string_code): a static String is an identifier more often than not --
// a persistentIdentifier, an entity's or a key's name, an error's domain -- and two that were ""
// would be one. Its name is ASCII and long enough not to be a small string.
static int string_named(const struct sym *s) {
	return s->kind == K_CODE && s->ret == RET_STRING && !s->async_entry && ends(s->name, "SSvgZ");
}

// The report's word for a typed value of the class `r`; NULL for one that is not typed. Data's
// empty value is the one RET_WORDS that is not an Optional's nil.
static const char *value_word(const struct sym *s, enum ret r) {
	switch (r) {
	case RET_ZERO:         return "default:zero";
	case RET_FLOAT:        return "default:float";
	case RET_STRING:       return string_named(s) ? "default:name" : "default:string";
	case RET_EMPTY_ARRAY:  return "default:empty-array";
	case RET_EMPTY_DICT:   return "default:empty-dictionary";
	case RET_EMPTY_SET:    return "default:empty-set";
	case RET_ZERO_PAIR:
	case RET_ZERO_SCALARS: return "default:zero";
	case RET_SELF:         return "default:self";
	case RET_TRUE:         return "default:equal";
	case RET_TEXT:         return "default:text";
	case RET_WORDS:
		if (s->ret_words[1] == 0xc000000000000000ull) return "default:empty";
		return "default:nil";
	case RET_NIL_TAGGED:
	case RET_NIL_BYTE:
	case RET_NIL_PAIR:
	case RET_REGS:         return "default:nil";
	case RET_STANDIN:      return "default:standin";
	case RET_ZERO_BYTES:   return s->ret_tag ? "default:nil" : "default:zero";
	case RET_KEY_DEFAULT:  return "default:defaultValue";
	case RET_BUILT:        return "default:metadata";
	case RET_INIT:         return s->ret_literal ? "default:literal" : "default:init";
	case RET_RECEIVER:     return "default:receiver";
	case RET_OWN_NAME:     return "default:own-name";
	case RET_MODIFY:       return value_word(s, s->ret_inner);
	default:               return NULL;
	}
}

static const char *code_outcome(const struct sym *s, const char **hazard) {
	*hazard = NULL;
	if (s->async_entry && !typed_ret(s->ret)) { *hazard = "async"; return "stub-abort"; }
	const char *word = value_word(s, s->ret);
	if (word) return word;
	if (s->ret == RET_INDIRECT) *hazard = "indirect-result";
	else if (s->ret == RET_METADATA) *hazard = "null-metadata";
	else if (s->ret == RET_UNKNOWN) *hazard = "result-unknown";
	return "stub-report";
}

// Where the outcome's word covers more than one shape of value, the report says which, so
// trylayer can hold the stub to it: "ret" names the registers a tail sets, or a write through the
// result pointer with its bytes and tag, or a key lookup with its witness's offset, or what the
// pack's helper builds and the descriptor of the type it builds it for.
static void code_report(FILE *f, const struct sym *s) {
	static const char *const built[] = {
		[OSLIFT_DEFAULT_NIL] = "nil", [OSLIFT_DEFAULT_ZERO] = "zero",
		[OSLIFT_DEFAULT_CASE] = "case", [OSLIFT_DEFAULT_FIELDS] = "fields",
		[OSLIFT_DEFAULT_INSTANCE] = "instance" };
	if (s->ret == RET_RECEIVER) {
		if (s->ret_accessor) {
			fprintf(f, ", \"ret\": \"receiver\", \"accessor\": ");
			put_json_string(f, s->ret_accessor);
		} else {
			fprintf(f, ", \"ret\": \"receiver\", \"metadata\": %d", s->ret_self_md);
		}
		return;
	}
	if (s->ret == RET_MODIFY && s->ret_inner == RET_BUILT) {
		fprintf(f, ", \"ret\": \"modify\", \"built\": \"%s\", \"type\": ", built[s->ret_how]);
		put_json_string(f, s->ret_type ? s->ret_type : syms[s->ret_standin].name);
		return;
	}
	if (s->ret == RET_BUILT) {
		fprintf(f, ", \"ret\": \"%s\", \"type\": ", built[s->ret_how]);
		put_json_string(f, s->ret_type ? s->ret_type : syms[s->ret_standin].name);
		return;
	}
	if (s->ret == RET_INIT) {
		static const char *const literal[] = { [LIT_STRING] = "string", [LIT_NIL] = "nil",
		                                       [LIT_INT] = "integer", [LIT_BOOL] = "boolean",
		                                       [LIT_DOUBLE] = "float" };
		fprintf(f, ", \"ret\": \"init\", \"type\": ");
		put_json_string(f, s->ret_type);
		fprintf(f, ", \"init\": ");
		put_json_string(f, s->ret_init);
		if (s->ret_literal) fprintf(f, ", \"literal\": \"%s\"", literal[s->ret_literal]);
		return;
	}
	static const char *const shape[RET_UNKNOWN + 1] = {
		[RET_ZERO_PAIR] = "zero-pair", [RET_NIL_TAGGED] = "nil-tagged",
		[RET_NIL_BYTE] = "nil-byte", [RET_NIL_PAIR] = "nil-pair", [RET_ZERO_SCALARS] = "scalars" };
	static const char *const release[N_RELEASES] = {
		[RELEASE_NONE] = "none", [RELEASE_BRIDGE_0] = "bridge0", [RELEASE_BRIDGE_1] = "bridge1",
		[RELEASE_OBJECT_0] = "object0" };
	if (shape[s->ret]) fprintf(f, ", \"ret\": \"%s\"", shape[s->ret]);
	else if (s->ret == RET_WORDS)
		fprintf(f, ", \"ret\": \"words\", \"words\": \"%#llx %#llx %#llx\"",
		        (unsigned long long)s->ret_words[0], (unsigned long long)s->ret_words[1],
		        (unsigned long long)s->ret_words[2]);
	else if (s->ret == RET_REGS || s->ret == RET_MODIFY) {
		fprintf(f, ", \"ret\": \"%s\", \"words\": \"%#llx %#llx %#llx %#llx\"",
		        s->ret == RET_REGS ? "regs" : "modify",
		        (unsigned long long)s->ret_words[0], (unsigned long long)s->ret_words[1],
		        (unsigned long long)s->ret_words[2], (unsigned long long)s->ret_words[3]);
		if (s->ret == RET_MODIFY) fprintf(f, ", \"release\": \"%s\"", release[s->ret_release]);
	}
	else if (s->ret == RET_ZERO_BYTES)
		fprintf(f, ", \"ret\": \"bytes\", \"bytes\": %u, \"tag\": %u, \"tag_at\": %u", s->ret_bytes,
		        s->ret_tag, s->ret_tag_at);
	else if (s->ret == RET_KEY_DEFAULT)
		fprintf(f, ", \"ret\": \"witness\", \"witness\": %u", s->ret_witness);
}

// A record whose stub throws (mklayer_throw.c) is no hazard, its entry's or its own as an orphan.
static const char *tu_outcome(const struct sym *s, const char **hazard) {
	*hazard = NULL;
	if (!s->throws && (s->orphan || !typed_ret(syms[s->entry].ret))) *hazard = "async";
	return "asyncptr";
}

static void tu_report(FILE *f, const struct sym *s) {
	if (s->throws) fputs(", \"throws\": 1", f);
}

// A conformance descriptor answered with a zero word is a null witness table on first use, not an
// inert stub (main() counts them apart and says why).
static const char *data_outcome(const struct sym *s, const char **hazard) {
	*hazard = ends(s->name, "Mc") ? "null-witness-table" : NULL;
	return "zero-data";
}

static const char *null_outcome(const struct sym *s, const char **hazard) {
	(void)s; *hazard = NULL; return "null";
}
static const char *objc_outcome(const struct sym *s, const char **hazard) {
	(void)s; *hazard = NULL; return "objc-nil";
}
static const char *skip_outcome(const struct sym *s, const char **hazard) {
	(void)s; *hazard = NULL; return "pack";
}

const struct kind kind_code = { "code", EXPORT_ADDR, IN_TEXT, always_names_itself, 0, code_outcome,
                                code_report };
const struct kind kind_data = { "data", EXPORT_ADDR, IN_DATA, NULL, 0, data_outcome, NULL };
const struct kind kind_tu = { "async pointer", EXPORT_ADDR, IN_CONST, orphaned, 0, tu_outcome,
                              tu_report };
const struct kind kind_null = { "null", EXPORT_NONE, IN_NONE, NULL, 0, null_outcome, NULL };
const struct kind kind_objc = { "objc", EXPORT_NONE, IN_NONE, NULL, 0, objc_outcome, NULL };
// The pack answers it, or --skip-standins handed it to whatever is behind this layer.
const struct kind kind_skip = { "pack", EXPORT_NONE, IN_NONE, NULL, 0, skip_outcome, NULL };

// ---- __TEXT: stubs and tails ----

// Every stub that names itself -- a code symbol's, an orphaned Tu record's, a forwarder's -- ends
// on one of these, so they are there when any is.
static unsigned named_stubs(void) {
	unsigned n = 0;
	for (unsigned i = 0; i < nsyms; i++)
		n += syms[i].kind->names_itself && syms[i].kind->names_itself(&syms[i]);
	return n;
}

static uint64_t ret_at, async_ret_at, missing_at, empty_at, built_at, release_at;
// The plain tail's instructions before the async one's (emit_tails).
#define PLAIN_TAIL_WORDS 16
static uint64_t typed_tail[RET_UNKNOWN + 1], async_tail[RET_UNKNOWN + 1];
static uint64_t modify_tail[N_RELEASES], modify_cont[N_RELEASES];
static int uses_empty, uses_release;

// The tail a stub's class ends on: its own where a tail sets the result, the plain one -- x0 = 0
// for an async stub -- where the result is written by the stub or is nothing at all.
static enum ret tail_class(enum ret r) {
	return r == RET_STANDIN || r == RET_ZERO_BYTES || r == RET_KEY_DEFAULT || r == RET_BUILT ||
	       r == RET_INIT
	       ? RET_ZERO : r;
}

// The stores that write `bytes` zero bytes and then the byte `tag` at `tag_at` through register
// `p`, into `out` when it is not NULL; how many there are. Each store is at an offset its own size
// divides, so the scaled forms reach it: 16 bytes a pair, then 8, 4, 2 and 1.
static unsigned zero_bytes(unsigned p, uint32_t bytes, uint32_t tag_at, uint32_t tag,
                           uint32_t *out) {
	unsigned n = 0;
	uint32_t off = 0;
#define STORE(word) do { if (out) out[n] = (word); n++; } while (0)
	for (; bytes - off >= 16; off += 16)
		STORE(0xa9007c00u | (off / 8) << 15 | p << 5 | 31u);    // stp xzr, xzr, [p, #off]
	if (bytes - off >= 8) { STORE(0xf9000000u | (off / 8) << 10 | p << 5 | 31u); off += 8; }
	if (bytes - off >= 4) { STORE(0xb9000000u | (off / 4) << 10 | p << 5 | 31u); off += 4; }
	if (bytes - off >= 2) { STORE(0x79000000u | (off / 2) << 10 | p << 5 | 31u); off += 2; }
	if (bytes - off >= 1) { STORE(0x39000000u | off << 10 | p << 5 | 31u); off += 1; }
	if (tag) {
		STORE(movz_w(9, tag & 0xff));
		STORE(0x39000000u | tag_at << 10 | p << 5 | 9u);         // strb w9, [p, #tag_at]
	}
#undef STORE
	return n;
}

// A key lookup's stub calls K's defaultValue witness as swiftc calls a static requirement: the
// result's address left in x8, K in x0 and in x20 as self, the table in x1. x20 is callee-saved,
// and the lookup's caller may have its own self there, so the stub keeps it across the call in a
// frame of its own, and only then names itself to the plain tail, which reports and returns.
#define KEY_DEFAULT_WORDS 13

static void key_default(const struct sym *s, int64_t pc, uint32_t out[KEY_DEFAULT_WORDS]) {
	uint32_t ins[KEY_DEFAULT_WORDS] = {
	    0xa9be7bfdu,                                  // stp x29, x30, [sp, #-32]!
	    0x910003fdu,                                  // mov x29, sp
	    0xf9000bf4u,                                  // str x20, [sp, #16]
	    ldr_x(16, 2, s->ret_witness),                 // K's defaultValue getter
	    mov_x(20, 1),
	    mov_x(0, 1),
	    mov_x(1, 2),
	    0xd63f0200u,                                  // blr x16
	    0xf9400bf4u,                                  // ldr x20, [sp, #16]
	    0xa8c27bfdu,                                  // ldp x29, x30, [sp], #32
	    adrp(0, pc + 40, (int64_t)s->name_at),
	    add_imm(0, 0, (unsigned)(s->name_at & 0xfff)),
	    b_to(pc + 48, (int64_t)ret_at) };
	memcpy(out, ins, sizeof ins);
}

// A built result's stub hands the pack's oslift_default_value its plan, the caller's result
// pointer and its own name, and tail-calls it: the helper reports the name as the plain tail would,
// builds the value through x8 and returns x0 -- a class's instance, or 0 -- to the caller itself.
// Its slot is empty without the pack, and then the stub is the plain one, after the branch.
//
// An async entry's is handed its result buffer in x0, as swiftc passes an async function's
// indirect result, and calls the helper in a frame of its own; then resumes its caller through the
// context in x22, which the helper keeps, with x20 zero for "did not throw" and x0 the instance or
// 0. Its plain stub ends on the async tail of RET_ZERO, which resumes as well.
#define BUILT_WORDS 12
#define BUILT_ASYNC_WORDS 18

static void built_stub(const struct sym *s, int64_t pc, uint32_t out[BUILT_ASYNC_WORDS]) {
	uint32_t ins[BUILT_WORDS] = {
	    adrp(16, pc, (int64_t)built_at),
	    ldr_x(16, 16, (unsigned)(built_at & 0xfff)),
	    0xb4000000u | (7u << 5) | 16u,                // cbz x16, the plain stub
	    adrp(0, pc + 12, (int64_t)s->ret_plan_at),
	    add_imm(0, 0, (unsigned)(s->ret_plan_at & 0xfff)),
	    mov_x(1, 8),                                  // the result buffer
	    adrp(2, pc + 24, (int64_t)s->name_at),
	    add_imm(2, 2, (unsigned)(s->name_at & 0xfff)),
	    br_x(16),                                     // oslift_default_value(plan, x8, name)
	    adrp(0, pc + 36, (int64_t)s->name_at),
	    add_imm(0, 0, (unsigned)(s->name_at & 0xfff)),
	    b_to(pc + 44, (int64_t)ret_at) };
	if (!s->async_entry) {
		memcpy(out, ins, sizeof ins);
		return;
	}
	uint64_t plain = async_tail[RET_ZERO] ? async_tail[RET_ZERO] : async_ret_at;
	uint32_t async[BUILT_ASYNC_WORDS] = {
	    adrp(16, pc, (int64_t)built_at),
	    ldr_x(16, 16, (unsigned)(built_at & 0xfff)),
	    0xb4000000u | (13u << 5) | 16u,               // cbz x16, the plain stub
	    0xa9bf7bfdu,                                  // stp x29, x30, [sp, #-16]!
	    0x910003fdu,                                  // mov x29, sp
	    mov_x(1, 0),                                  // the result buffer
	    adrp(0, pc + 24, (int64_t)s->ret_plan_at),
	    add_imm(0, 0, (unsigned)(s->ret_plan_at & 0xfff)),
	    adrp(2, pc + 32, (int64_t)s->name_at),
	    add_imm(2, 2, (unsigned)(s->name_at & 0xfff)),
	    blr_x(16),                                    // oslift_default_value(plan, x0, name)
	    0xa8c17bfdu,                                  // ldp x29, x30, [sp], #16
	    0xd2800014u,                                  // movz x20, #0: did not throw
	    ldr_x(16, 22, 8),                             // the caller's resume function
	    br_x(16),
	    adrp(0, pc + 60, (int64_t)s->name_at),
	    add_imm(0, 0, (unsigned)(s->name_at & 0xfff)),
	    b_to(pc + 68, (int64_t)plain) };
	memcpy(out, async, sizeof async);
}

// A resilient type's init() stub: with the init in its slot it keeps x8 across the reporter, in a
// frame of its own, then tail-calls the init, which writes T() through x8 and returns to the
// caller; with the slot empty it is the plain stub, after the branch.
#define INIT_WORDS 22

static void init_stub(const struct sym *s, int64_t pc, uint32_t out[INIT_WORDS]) {
	uint64_t slot = s->ret_plan_at;
	uint32_t ins[INIT_WORDS] = {
	    adrp(16, pc, (int64_t)slot),
	    ldr_x(16, 16, (unsigned)(slot & 0xfff)),
	    0xb4000000u | (17u << 5) | 16u,               // cbz x16, the plain stub
	    0xa9be7bfdu,                                  // stp x29, x30, [sp, #-32]!
	    0x910003fdu,                                  // mov x29, sp
	    str_x(8, 31, 16),                             // str x8, [sp, #16]: the result buffer
	    adrp(0, pc + 24, (int64_t)s->name_at),
	    add_imm(0, 0, (unsigned)(s->name_at & 0xfff)),
	    adrp(16, pc + 32, (int64_t)missing_at),
	    ldr_x(16, 16, (unsigned)(missing_at & 0xfff)),
	    0xb4000000u | (2u << 5) | 16u,                // cbz x16, past the blr
	    0xd63f0200u,                                  // blr x16: oslift_missing(name)
	    ldr_x(8, 31, 16),
	    0xa8c27bfdu,                                  // ldp x29, x30, [sp], #32
	    adrp(16, pc + 56, (int64_t)slot),
	    ldr_x(16, 16, (unsigned)(slot & 0xfff)),
	    0xd503201fu, 0xd503201fu,                     // nop, nop: the literal, below
	    br_x(16),                                     // T.init(), into x8
	    adrp(0, pc + 76, (int64_t)s->name_at),
	    add_imm(0, 0, (unsigned)(s->name_at & 0xfff)),
	    b_to(pc + 84, (int64_t)ret_at) };
	// A literal initialiser's argument, after the reporter has had x0.
	literal_argument(s->ret_literal, ins + 16);
	memcpy(out, ins, sizeof ins);
}

// "" is x0 = 0 and the empty string's discriminator in x1; 0 and false are x0 = 0, 0.0 is d0 = 0,
// nil is no argument.
unsigned literal_argument(uint8_t literal, uint32_t *ins) {
	switch (literal) {
	case LIT_STRING:
		ins[0] = movz_x(0, 0, 0);
		ins[1] = movz_x(1, 0xe000, 3);
		return 2;
	case LIT_INT:
	case LIT_BOOL:
		ins[0] = movz_x(0, 0, 0);
		return 1;
	case LIT_DOUBLE:
		ins[0] = 0x9e6703e0u;                         // fmov d0, xzr
		return 1;
	default:
		return 0;
	}
}

// movz of a value that is one 16-bit chunk on a 16-bit boundary, or zero, into xd.
static uint32_t movz_value(unsigned rd, uint64_t v) {
	unsigned hw = 0;
	while (hw < 3 && v >> (16 * hw) > 0xffff) hw++;
	return movz_x(rd, (unsigned)(v >> (16 * hw) & 0xffff), hw);
}

// A modify coroutine's stub keeps the caller's buffer in x13, puts the value's four words in
// x9-x12 -- the first loaded from the empty singleton's slot for an empty collection -- and its
// name in x0, and ends on the tail of its continuation's kind, which reports the name, writes the
// words into the buffer and returns the continuation and the buffer.
// A built one calls the pack's oslift_default_modify with its plan, the buffer and its name, and
// returns its continuation, the eight instructions after its own, and the buffer: the
// continuation hands the buffer and the plan to oslift_default_destroy. Without the pack, the
// buffer is yielded as it came and the continuation returns.
#define BUILT_MODIFY_WORDS 16
#define BUILT_MODIFY_CONT_WORDS 8

static unsigned modify_words(const struct sym *s) {
	if (s->ret_inner == RET_BUILT) return BUILT_MODIFY_WORDS + BUILT_MODIFY_CONT_WORDS;
	return 8 + (s->ret_inner >= RET_EMPTY_ARRAY && s->ret_inner <= RET_EMPTY_SET);
}

static uint64_t built_modify_at;

static unsigned built_modify_stub(const struct sym *s, int64_t pc, uint32_t *out) {
	uint64_t plan = s->ret_plan_at, cont = (uint64_t)pc + 4 * BUILT_MODIFY_WORDS;
	uint32_t ins[BUILT_MODIFY_WORDS + BUILT_MODIFY_CONT_WORDS] = {
	    0xa9bf7bfdu,                                  // stp x29, x30, [sp, #-16]!
	    0x910003fdu,                                  // mov x29, sp
	    mov_x(1, 0),                                  // the buffer, the helper's second argument
	    adrp(16, pc + 12, (int64_t)built_modify_at),
	    ldr_x(16, 16, (unsigned)(built_modify_at & 0xfff)),
	    0xb4000000u | (7u << 5) | 16u,                // cbz x16, past the call: x1 the buffer
	    adrp(0, pc + 24, (int64_t)plan),
	    add_imm(0, 0, (unsigned)(plan & 0xfff)),
	    adrp(2, pc + 32, (int64_t)s->name_at),
	    add_imm(2, 2, (unsigned)(s->name_at & 0xfff)),
	    0xd63f0200u,                                  // blr x16: oslift_default_modify
	    mov_x(1, 0),                                  // the buffer it returns, the value's address
	    adrp(0, pc + 48, (int64_t)cont),
	    add_imm(0, 0, (unsigned)(cont & 0xfff)),
	    0xa8c17bfdu,                                  // ldp x29, x30, [sp], #16
	    0xd65f03c0u,                                  // ret
	    // The continuation: the buffer in x0, w1 whether the access unwinds, which changes nothing.
	    mov_x(1, 0),
	    adrp(0, pc + 68, (int64_t)plan),
	    add_imm(0, 0, (unsigned)(plan & 0xfff)),
	    adrp(16, pc + 76, (int64_t)built_modify_at + 8),
	    ldr_x(16, 16, (unsigned)((built_modify_at + 8) & 0xfff)),
	    0xb4000000u | (2u << 5) | 16u,                // cbz x16, past the br
	    br_x(16),                                     // oslift_default_destroy(plan, buffer)
	    0xd65f03c0u };                                // ret
	memcpy(out, ins, sizeof ins);
	return BUILT_MODIFY_WORDS + BUILT_MODIFY_CONT_WORDS;
}

// A receiver's copy (receiver_plan): the pack's oslift_copy_self(x8, x20, Self's metadata, the
// name), tail-called -- the metadata the register swiftc passed it in, or for a type that is not
// generic its accessor's, called first with x8 kept in the frame. Without the pack, or the
// accessor, the stub returns with x8's buffer as it came.
#define RECEIVER_WORDS 10
#define RECEIVER_ACCESSOR_WORDS 20

static uint64_t receiver_at;

static unsigned receiver_stub(const struct sym *s, int64_t pc, uint32_t *out) {
	if (s->ret_self_md >= 0) {
		uint32_t ins[RECEIVER_WORDS] = {
		    mov_x(2, (unsigned)s->ret_self_md),       // Self's metadata, before x0 and x1 change
		    mov_x(0, 8),                              // the result's buffer
		    mov_x(1, 20),                             // self, by address
		    adrp(3, pc + 12, (int64_t)s->name_at),
		    add_imm(3, 3, (unsigned)(s->name_at & 0xfff)),
		    adrp(16, pc + 20, (int64_t)receiver_at),
		    ldr_x(16, 16, (unsigned)(receiver_at & 0xfff)),
		    0xb4000000u | (2u << 5) | 16u,            // cbz x16, past the br
		    br_x(16),                                 // oslift_copy_self
		    0xd65f03c0u };                            // ret
		memcpy(out, ins, sizeof ins);
		return RECEIVER_WORDS;
	}
	uint64_t acc = s->ret_plan_at;
	uint32_t ins[RECEIVER_ACCESSOR_WORDS] = {
	    0xa9be7bfdu,                                  // stp x29, x30, [sp, #-32]!
	    0x910003fdu,                                  // mov x29, sp
	    str_x(8, 31, 16),                             // str x8, [sp, #16]
	    adrp(16, pc + 12, (int64_t)acc),
	    ldr_x(16, 16, (unsigned)(acc & 0xfff)),
	    0xb4000000u | (11u << 5) | 16u,               // cbz x16, to the frame's end and ret
	    0xd2800000u,                                  // movz x0, #0: a complete metadata
	    0xd63f0200u,                                  // blr x16: the type's accessor
	    mov_x(2, 0),                                  // its metadata
	    ldr_x(0, 31, 16),                             // the result's buffer
	    mov_x(1, 20),                                 // self, by address, which it kept
	    adrp(3, pc + 44, (int64_t)s->name_at),
	    add_imm(3, 3, (unsigned)(s->name_at & 0xfff)),
	    adrp(16, pc + 52, (int64_t)receiver_at),
	    ldr_x(16, 16, (unsigned)(receiver_at & 0xfff)),
	    0xb5000000u | (3u << 5) | 16u,                // cbnz x16, to the tail call
	    0xa8c27bfdu,                                  // ldp x29, x30, [sp], #32
	    0xd65f03c0u,                                  // ret
	    0xa8c27bfdu,                                  // ldp x29, x30, [sp], #32
	    br_x(16) };                                   // oslift_copy_self
	memcpy(out, ins, sizeof ins);
	return RECEIVER_ACCESSOR_WORDS;
}

static unsigned modify_stub(const struct sym *s, int64_t pc, uint32_t *out) {
	if (s->ret_inner == RET_BUILT) return built_modify_stub(s, pc, out);
	unsigned n = 0;
	out[n++] = mov_x(13, 0);
	if (s->ret_inner >= RET_EMPTY_ARRAY && s->ret_inner <= RET_EMPTY_SET) {
		uint64_t slot = empty_at + 8 * (uint64_t)(s->ret_inner - RET_EMPTY_ARRAY);
		out[n] = adrp(9, pc + 4 * n, (int64_t)slot);
		n++;
		out[n++] = ldr_x(9, 9, (unsigned)(slot & 0xfff));
	} else {
		out[n++] = movz_value(9, s->ret_words[0]);
	}
	for (unsigned k = 1; k < 4; k++) out[n++] = movz_value(9 + k, s->ret_words[k]);
	out[n] = adrp(0, pc + 4 * n, (int64_t)s->name_at);
	n++;
	out[n++] = add_imm(0, 0, (unsigned)(s->name_at & 0xfff));
	out[n] = b_to(pc + 4 * n, (int64_t)modify_tail[s->ret_release]);
	return n + 1;
}

// How many instructions a code stub is: its name into x0 and a branch to its tail, after whatever
// it writes through the result pointer -- x8, or x0 for an async entry, which swiftc passes an
// indirect result in -- or the three or four words it hands its tail in x9-x12, or a key lookup's
// whole call, or a built result's call into the pack, or a modify coroutine's value.
static unsigned stub_words(const struct sym *s) {
	if (s->ret == RET_KEY_DEFAULT) return KEY_DEFAULT_WORDS;
	if (s->ret == RET_BUILT) return s->async_entry ? BUILT_ASYNC_WORDS : BUILT_WORDS;
	if (s->ret == RET_INIT) return INIT_WORDS;
	if (s->ret == RET_RECEIVER) return s->ret_self_md >= 0 ? RECEIVER_WORDS : RECEIVER_ACCESSOR_WORDS;
	if (s->ret == RET_OWN_NAME) return OWN_NAME_WORDS;
	if (s->ret == RET_MODIFY) return modify_words(s);
	if (s->ret == RET_WORDS) return 6;
	if (s->ret == RET_REGS) return 7;
	if (string_named(s)) return NAMED_STRING_WORDS;
	if (s->ret == RET_ZERO_BYTES)
		return 3 + zero_bytes(0, s->ret_bytes, s->ret_tag_at, s->ret_tag, NULL);
	return 3;
}

static unsigned plain_stub(const struct sym *s, int64_t pc, uint64_t name_at, uint32_t *ins);

static uint64_t place_code(uint64_t at) {
	for (unsigned i = 0; i < nsyms; i++)
		if (syms[i].kind == K_CODE) syms[i].addr = reserve(&at, 4, 4 * stub_words(&syms[i]));
	return at;
}

static void emit_code(void) {
	for (unsigned i = 0; i < nsyms; i++) {
		const struct sym *s = &syms[i];
		if (s->kind != K_CODE) continue;
		emit_at(s->addr);
		int64_t pc = (int64_t)s->addr;
		// Room for the longest: MAX_ZERO_BYTES a pair at a time, the narrower stores, a tag.
		uint32_t ins[3 + MAX_ZERO_BYTES / 16 + 4 + 2 + KEY_DEFAULT_WORDS];
		unsigned n = 0;
		if (s->ret == RET_KEY_DEFAULT) {
			key_default(s, pc, ins);
			put(ins, 4 * KEY_DEFAULT_WORDS);
			continue;
		}
		if (s->ret == RET_BUILT) {
			built_stub(s, pc, ins);
			put(ins, 4 * stub_words(s));
			continue;
		}
		if (s->ret == RET_MODIFY) {
			put(ins, 4 * modify_stub(s, pc, ins));
			continue;
		}
		if (s->ret == RET_INIT) {
			init_stub(s, pc, ins);
			put(ins, 4 * INIT_WORDS);
			continue;
		}
		if (string_named(s)) {
			put(ins, 4 * stub_named_string_code(pc, s->name_at, strlen(s->name), ins));
			continue;
		}
		if (s->ret == RET_RECEIVER) {
			put(ins, 4 * receiver_stub(s, pc, ins));
			continue;
		}
		if (s->ret == RET_OWN_NAME) {
			uint64_t cf = s->ret_plan_at;
			ins[0] = adrp(9, pc, (int64_t)cf);
			ins[1] = add_imm(9, 9, (unsigned)(cf & 0xfff));
			ins[2] = adrp(0, pc + 8, (int64_t)s->name_at);
			ins[3] = add_imm(0, 0, (unsigned)(s->name_at & 0xfff));
			ins[4] = b_to(pc + 16, (int64_t)typed_tail[RET_WORDS]);
			put(ins, 4 * OWN_NAME_WORDS);
			continue;
		}
		n = plain_stub(s, pc, s->name_at, ins);
		put(ins, 4 * n);
	}
}

// A stub that writes its value -- zero bytes through x8, or the words its tail hands back -- puts
// `name_at` in x0 and ends on its class's tail; into `ins`, how many instructions.
static unsigned plain_stub(const struct sym *s, int64_t pc, uint64_t name_at, uint32_t *ins) {
	unsigned n = 0;
	if (s->ret == RET_ZERO_BYTES)
		n = zero_bytes(s->async_entry ? 0 : 8, s->ret_bytes, s->ret_tag_at, s->ret_tag, ins);
	for (unsigned k = 0; (s->ret == RET_WORDS && k < 3) || (s->ret == RET_REGS && k < 4); k++)
		ins[n++] = movz_value(9 + k, s->ret_words[k]);
	enum ret r = tail_class(s->ret);
	uint64_t tail = s->async_entry ? (async_tail[r] ? async_tail[r] : async_ret_at)
	                               : typed_tail[r] ? typed_tail[r] : ret_at;
	ins[n] = adrp(0, pc + 4 * n, (int64_t)name_at);
	ins[n + 1] = add_imm(0, 0, (unsigned)(name_at & 0xfff));
	ins[n + 2] = b_to(pc + 4 * (n + 2), (int64_t)tail);
	return n + 3;
}

// ---- the same value from a witness (mklayer_conform.c) ----
//
// A protocol's requirement whose result is a concrete type -- a String, a number, an Array, a
// stand-in's value -- is answered by its witness as a stub of a function with that result is: the
// same instructions, the requirement's label in x0 for the report, the same tail. The tails a
// witness ends on are wanted whether or not a stub of the gap ends on one.
static unsigned char tail_wanted[RET_UNKNOWN + 1];

int stub_value_class(const char *t, struct sym *out) {
	memset(out, 0, sizeof *out);
	enum ret r = type_class(out, t);
	if (r == RET_UNKNOWN) r = standin_ret(t, out);
	switch (r) {
	case RET_ZERO: case RET_FLOAT: case RET_STRING: case RET_EMPTY_ARRAY: case RET_EMPTY_DICT:
	case RET_EMPTY_SET: case RET_ZERO_PAIR: case RET_NIL_TAGGED: case RET_NIL_BYTE:
	case RET_NIL_PAIR: case RET_ZERO_SCALARS: case RET_TEXT: case RET_WORDS: case RET_REGS:
	case RET_STANDIN: case RET_ZERO_BYTES:
		break;
	default:
		return 0;
	}
	out->ret = r;
	tail_wanted[tail_class(r)] = 1;
	return 1;
}

unsigned stub_value_words(const struct sym *s) {
	return stub_words(s);
}

const char *stub_value_word(const struct sym *s) {
	const char *w = value_word(s, s->ret);
	return w ? w + strlen("default:") : "?";
}

unsigned stub_value_code(const struct sym *s, int64_t pc, uint64_t label_at, uint32_t *ins) {
	return plain_stub(s, pc, label_at, ins);
}

// A static String requirement's value is its own label, which is a name more often than not -- an
// AttributedStringKey's, an error's domain -- where two that were all "" would be one: the String a
// literal of the label is, immortal, its count with the ASCII, NFC and tail-allocated flags in x0,
// the bytes' address less 32 with the immortal discriminator in x1. RET_WORDS' tail hands them
// back from x9 and x10 once it has reported the label; its third word, x2, is no part of a String.
// The label is ASCII and at least 16 bytes long -- a shorter one is a small string's to hold -- and
// ends in a NUL, as a literal's bytes do.
int stub_named_string(const char *label) {
	size_t n = strlen(label);
	if (n < 16 || n > 0xffff) return 0;
	for (size_t k = 0; k < n; k++) if ((unsigned char)label[k] >= 0x80) return 0;
	tail_wanted[RET_WORDS] = 1;
	return 1;
}

unsigned stub_named_string_code(int64_t pc, uint64_t label_at, size_t count, uint32_t *ins) {
	ins[0] = adrp(0, pc, (int64_t)label_at);
	ins[1] = add_imm(0, 0, (unsigned)(label_at & 0xfff));
	ins[2] = sub_imm(10, 0, 32);
	ins[3] = 0xb241014au;                                // orr x10, x10, #0x8000000000000000
	ins[4] = movz_x(9, (unsigned)count, 0);
	ins[5] = 0xf2fa0009u;                                // movk x9, #0xd000, lsl #48
	ins[6] = b_to(pc + 24, (int64_t)typed_tail[RET_WORDS]);
	return NAMED_STRING_WORDS;
}

const struct piece stub_code = { "code stubs", IN_TEXT, place_code, emit_code };

// An orphaned Tu's abort stub: the same three instructions, not exported, since the entry's
// name belongs to whatever answers it. One whose function throws branches to the tail that throws
// instead, which falls back on this one's.
static uint64_t place_orphans(uint64_t at) {
	for (unsigned i = 0; i < nsyms; i++)
		if (syms[i].kind == K_TU && syms[i].orphan) syms[i].tramp_addr = reserve(&at, 4, 12);
	return at;
}

static void emit_orphans(void) {
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_TU || !syms[i].orphan) continue;
		emit_at(syms[i].tramp_addr);
		int64_t pc = (int64_t)syms[i].tramp_addr;
		uint64_t tail = syms[i].throws ? throw_async_tail : async_ret_at;
		uint32_t ins[3] = { adrp(0, pc, (int64_t)syms[i].name_at),
		                    add_imm(0, 0, (unsigned)(syms[i].name_at & 0xfff)),
		                    b_to(pc + 8, (int64_t)tail) };
		put(ins, sizeof ins);
	}
}

const struct piece stub_orphans = { "orphaned Tu stubs", IN_TEXT, place_orphans, emit_orphans };

// A stub with no typed value to give branches to one of two shared tails, which hand its name to
// the shim's reporter through a bind slot: oslift_missing for a plain call, which logs once and
// returns 0, after which the tail zeroes every result register, and oslift_missing_async for an
// async entry, which logs and returns to the executor that ran the task's job -- every call
// between async functions being a jump, that is the link register still -- so the task stays
// suspended (shim/runtime.c). With no shim loaded to fill the slot, the plain tail returns and the
// async one traps.
//
// Then one more tail per typed class a stub needs. These call the reporter rather than jump to
// it, so the result registers can be set once it has returned: up to eight instructions of result,
// sixteen in all. And one per typed class an async stub needs, zero included: the same call and
// result, then the caller's resume function rather than a return. Eighteen instructions each.
// RET_WORDS' tail keeps the words its stub put in x9-x11 across the call, in its frame, and
// returns them in x0-x2, padded to the same length; RET_REGS' keeps x9-x12, returns them in x0-x3
// and zeroes v0-v3, the same length exactly.
//
// A modify coroutine's tail, one per kind of continuation, and the continuation come after them:
// the tail keeps the buffer and the words across the reporter, writes the words into the buffer
// and returns the continuation in x0 and the buffer in x1; the continuation releases the word its
// kind says through a bind slot, or only returns.
#define RET_LAST_TAIL RET_REGS
#define MODIFY_TAIL_WORDS 18
#define MODIFY_CONT_WORDS 6
#define TAIL_RESULT_WORDS 8

static int empty_class(enum ret r) {
	return r >= RET_EMPTY_ARRAY && r <= RET_EMPTY_SET;
}

// Whether a tail of class r loads one of the empty singletons' slots.
static int uses_empty_slot(enum ret r) {
	return empty_class(r) || r == RET_TEXT;
}

// The instructions that set a typed class's result, padded with nops; `pc` is where the first
// goes, for an empty singleton's slot to be reached from.
static void tail_result(enum ret r, int64_t pc, uint32_t out[TAIL_RESULT_WORDS]) {
	const uint32_t nop = 0xd503201fu, x0_zero = 0xd2800000u;
	for (unsigned k = 0; k < TAIL_RESULT_WORDS; k++) out[k] = nop;
	if (r == RET_ZERO) {
		out[0] = x0_zero;
	} else if (r == RET_FLOAT) {
		out[0] = 0x6f00e400u;                             // movi v0.2d, #0
		out[1] = 0x6f00e401u;                             // movi v1.2d, #0
		out[2] = 0x6f00e402u;                             // movi v2.2d, #0
		out[3] = 0x6f00e403u;                             // movi v3.2d, #0
	} else if (r == RET_STRING) {
		out[0] = x0_zero;                                 // no count, no flags
		out[1] = 0xd2fc0001u;                             // movz x1, #0xe000, lsl #48: empty
	} else if (empty_class(r)) {
		uint64_t slot = empty_at + 8 * (uint64_t)(r - RET_EMPTY_ARRAY);
		out[0] = adrp(0, pc, (int64_t)slot);
		out[1] = ldr_x(0, 0, (unsigned)(slot & 0xfff));
	} else if (r == RET_ZERO_PAIR) {
		out[0] = x0_zero;
		out[1] = 0xd2800001u;                             // movz x1, #0
	} else if (r == RET_NIL_TAGGED) {
		out[0] = x0_zero;
		out[1] = 0xd2800021u;                             // movz x1, #1: the tag, nil
	} else if (r == RET_NIL_BYTE) {
		out[0] = 0x52800040u;                             // movz w0, #2
	} else if (r == RET_NIL_PAIR) {
		out[0] = x0_zero;
		out[1] = 0xd2800001u;                             // movz x1, #0
		out[2] = 0x52800022u;                             // movz w2, #1: the tag, nil
	} else if (r == RET_ZERO_SCALARS) {
		for (unsigned k = 0; k < 4; k++) {
			out[k] = x0_zero | k;                         // movz xk, #0
			out[4 + k] = 0x6f00e400u | k;                 // movi vk.2d, #0
		}
	} else if (r == RET_SELF) {
		out[0] = mov_x(0, 20);                            // self, kept across the call
	} else if (r == RET_TRUE) {
		out[0] = 0x52800020u;                             // movz w0, #1
	} else if (r == RET_TEXT) {
		out[0] = x0_zero;
		out[1] = 0xd2fc0001u;                             // movz x1, #0xe000, lsl #48: ""
		out[2] = 0x52800002u;                             // movz w2, #0: the verbatim case
		out[3] = adrp(3, pc + 12, (int64_t)empty_at);     // no modifiers: the empty array
		out[4] = ldr_x(3, 3, (unsigned)(empty_at & 0xfff));
	}
}
// RET_WORDS' or RET_REGS' tail, `async` or not, into out[0 .. 8 + TAIL_RESULT_WORDS], or two more
// for async.
static void words_tail(enum ret r, int64_t pc, int async, uint32_t *out) {
	unsigned n = async ? 10 + TAIL_RESULT_WORDS : 8 + TAIL_RESULT_WORDS;
	uint32_t ins[] = {
	    0xa9bd7bfdu,                                  // stp x29, x30, [sp, #-48]!
	    0x910003fdu,                                  // mov x29, sp
	    0xa9012be9u,                                  // stp x9, x10, [sp, #16]
	    0xf90013ebu,                                  // str x11, [sp, #32]
	    adrp(16, pc + 16, (int64_t)missing_at),
	    ldr_x(16, 16, (unsigned)(missing_at & 0xfff)),
	    0xb4000000u | (2u << 5) | 16u,                // cbz x16, past the blr
	    0xd63f0200u,                                  // blr x16: oslift_missing(name)
	    0xa94107e0u,                                  // ldp x0, x1, [sp, #16]
	    0xf94013e2u,                                  // ldr x2, [sp, #32]
	    0xa8c37bfdu };                                // ldp x29, x30, [sp], #48
	if (r == RET_REGS) {
		ins[3] = stp_x(11, 12, 31, 32);               // stp x11, x12, [sp, #32]
		ins[9] = ldp_x(2, 3, 31, 32);                 // ldp x2, x3, [sp, #32]
	}
	unsigned k = sizeof ins / sizeof *ins;
	memcpy(out, ins, sizeof ins);
	for (unsigned v = 0; r == RET_REGS && v < 4; v++)
		out[k++] = 0x6f00e400u | v;                   // movi vv.2d, #0
	if (async) {
		out[k++] = 0xd2800014u;                       // movz x20, #0: did not throw
		out[k++] = ldr_x(16, 22, 8);                  // the caller's resume function
		out[k++] = br_x(16);
	} else {
		out[k++] = 0xd65f03c0u;                       // ret
	}
	while (k < n) out[k++] = 0xd503201fu;             // nop, never reached
}

// A modify coroutine's tail for the continuation of kind `release`, at `pc`.
static void modify_tail_code(enum release release, int64_t pc, uint32_t out[MODIFY_TAIL_WORDS]) {
	uint64_t cont = modify_cont[release];
	uint32_t ins[MODIFY_TAIL_WORDS] = {
	    0xa9bc7bfdu,                                  // stp x29, x30, [sp, #-64]!
	    0x910003fdu,                                  // mov x29, sp
	    stp_x(9, 10, 31, 16),                         // stp x9, x10, [sp, #16]
	    stp_x(11, 12, 31, 32),                        // stp x11, x12, [sp, #32]
	    str_x(13, 31, 48),                            // str x13, [sp, #48]: the buffer
	    adrp(16, pc + 20, (int64_t)missing_at),
	    ldr_x(16, 16, (unsigned)(missing_at & 0xfff)),
	    0xb4000000u | (2u << 5) | 16u,                // cbz x16, past the blr
	    0xd63f0200u,                                  // blr x16: oslift_missing(name)
	    ldr_x(1, 31, 48),                             // the buffer, yielded
	    ldp_x(9, 10, 31, 16),
	    stp_x(9, 10, 1, 0),                           // the value's words into it
	    ldp_x(9, 10, 31, 32),
	    stp_x(9, 10, 1, 16),
	    0xa8c47bfdu,                                  // ldp x29, x30, [sp], #64
	    adrp(0, pc + 60, (int64_t)cont),
	    add_imm(0, 0, (unsigned)(cont & 0xfff)),      // the continuation
	    0xd65f03c0u };                                // ret
	memcpy(out, ins, sizeof ins);
}

// The continuation of kind `release`, called with the buffer in x0: the word that holds the value's
// storage released through its slot -- swift_bridgeObjectRelease, or swift_unknownObjectRelease for
// an object -- whether the access finished or unwound; nothing for plain data.
static unsigned modify_cont_code(enum release release, int64_t pc,
                                 uint32_t out[MODIFY_CONT_WORDS]) {
	if (release == RELEASE_NONE) {
		out[0] = 0xd65f03c0u;                         // ret
		return 1;
	}
	uint64_t slot = release_at + (release == RELEASE_OBJECT_0 ? 8 : 0);
	uint32_t ins[MODIFY_CONT_WORDS] = {
	    ldr_x(0, 0, release == RELEASE_BRIDGE_1 ? 8 : 0),
	    adrp(16, pc + 4, (int64_t)slot),
	    ldr_x(16, 16, (unsigned)(slot & 0xfff)),
	    0xb4000000u | (2u << 5) | 16u,                // cbz x16, past the br
	    br_x(16),
	    0xd65f03c0u };                                // ret
	memcpy(out, ins, sizeof ins);
	return MODIFY_CONT_WORDS;
}

static uint64_t place_tails(uint64_t at) {
	if (named_stubs() || tail_wanted[RET_ZERO]) {
		ret_at = reserve(&at, 4, 4 * PLAIN_TAIL_WORDS + 20);
		async_ret_at = ret_at + 4 * PLAIN_TAIL_WORDS;
		stub_abort_tail = async_ret_at;
		stub_ret_tail = ret_at;
	}
	for (enum ret r = RET_FLOAT; r <= RET_LAST_TAIL; r++) {
		int wanted = tail_wanted[r];
		for (unsigned i = 0; !wanted && i < nsyms; i++)
			wanted = syms[i].kind == K_CODE && !syms[i].async_entry &&
			         (string_named(&syms[i]) || syms[i].ret == RET_OWN_NAME ? r == RET_WORDS
			                                                                 : syms[i].ret == r);
		if (wanted) {
			typed_tail[r] = reserve(&at, 4, 4 * (8 + TAIL_RESULT_WORDS));
			uses_empty |= uses_empty_slot(r);
		}
	}
	for (enum ret r = RET_ZERO; r <= RET_LAST_TAIL; r++) {
		for (unsigned i = 0; i < nsyms; i++)
			if (syms[i].kind == K_CODE && syms[i].async_entry && tail_class(syms[i].ret) == r) {
				async_tail[r] = reserve(&at, 4, 4 * (10 + TAIL_RESULT_WORDS));
				uses_empty |= uses_empty_slot(r);
				break;
			}
	}
	for (enum release k = RELEASE_NONE; k < N_RELEASES; k++)
		for (unsigned i = 0; i < nsyms; i++)
			if (syms[i].kind == K_CODE && syms[i].ret == RET_MODIFY &&
			    syms[i].ret_inner != RET_BUILT && syms[i].ret_release == k) {
				modify_tail[k] = reserve(&at, 4, 4 * MODIFY_TAIL_WORDS);
				modify_cont[k] = reserve(&at, 4, 4 * (k == RELEASE_NONE ? 1 : MODIFY_CONT_WORDS));
				uses_release |= k != RELEASE_NONE;
				break;
			}
	for (unsigned i = 0; i < nsyms; i++)
		if (syms[i].kind == K_CODE && syms[i].ret == RET_MODIFY)
			uses_empty |= empty_class(syms[i].ret_inner);
	return at;
}

static void emit_tails(void) {
	if (ret_at) {
		emit_at(ret_at);
		// cbz is 0xb4000000 | imm19 << 5 | rt, imm19 counted in instructions: 2 skips the blr.
		// The reporter is called rather than jumped to, so every register a result can come back
		// in is zero after it: x0-x3, as swiftc returns up to four words, and v0-v3, as a C
		// function returns a double, a CGPoint or a CGRect and swiftc a struct of floats. A stub
		// whose type this cannot read gives zeros wherever its caller looks, not what the reporter
		// left there.
		uint32_t tail[PLAIN_TAIL_WORDS + 5] = {
		    0xa9bf7bfdu,                                  // stp x29, x30, [sp, #-16]!
		    0x910003fdu,                                  // mov x29, sp
		    adrp(16, (int64_t)ret_at + 8, (int64_t)missing_at),
		    ldr_x(16, 16, (unsigned)(missing_at & 0xfff)),
		    0xb4000000u | (2u << 5) | 16u,                // cbz x16, past the blr
		    0xd63f0200u,                                  // blr x16: oslift_missing(name), 0
		    0xa8c17bfdu,                                  // ldp x29, x30, [sp], #16
		    stub_zero_ret ? 0xd2800000u                   // movz x0, #0
		                  : 0xd503201fu,                  // nop -- x0 the reporter's 0, or the
		                                                  //   name where there is no reporter
		    0xd2800001u,                                  // movz x1, #0
		    0xd2800002u,                                  // movz x2, #0
		    0xd2800003u,                                  // movz x3, #0
		    0x6f00e400u,                                  // movi v0.2d, #0
		    0x6f00e401u,                                  // movi v1.2d, #0
		    0x6f00e402u,                                  // movi v2.2d, #0
		    0x6f00e403u,                                  // movi v3.2d, #0
		    0xd65f03c0u,                                  // ret
		    adrp(16, (int64_t)async_ret_at, (int64_t)(missing_at + 8)),
		    ldr_x(16, 16, (unsigned)((missing_at + 8) & 0xfff)),
		    0xb4000000u | (2u << 5) | 16u,                // cbz x16, past the br
		    br_x(16),                                     // oslift_missing_async(name): reports,
		                                                  //   back to the executor, task suspended
		    0xd4200020u };                                // brk #1
		put(tail, sizeof tail);
	}
	// The typed tails, in the order they were laid out. x0 holds the name on the way in, which is
	// the reporter's argument; the frame is what lets this come back to set the result.
	for (enum ret r = RET_FLOAT; r <= RET_LAST_TAIL; r++) {
		int64_t pc = (int64_t)typed_tail[r];
		if (!pc) continue;
		emit_at(typed_tail[r]);
		if (r == RET_WORDS || r == RET_REGS) {
			uint32_t words[8 + TAIL_RESULT_WORDS];
			words_tail(r, pc, 0, words);
			put(words, sizeof words);
			continue;
		}
		uint32_t ins[8 + TAIL_RESULT_WORDS] = {
		    0xa9bf7bfdu,                                  // stp x29, x30, [sp, #-16]!
		    0x910003fdu,                                  // mov x29, sp
		    adrp(16, pc + 8, (int64_t)missing_at),
		    ldr_x(16, 16, (unsigned)(missing_at & 0xfff)),
		    0xb4000000u | (2u << 5) | 16u,                // cbz x16, past the blr
		    0xd63f0200u,                                  // blr x16: oslift_missing(name)
		    0xa8c17bfdu };                                // ldp x29, x30, [sp], #16
		tail_result(r, pc + 28, ins + 7);                 // the result, then
		ins[7 + TAIL_RESULT_WORDS] = 0xd65f03c0u;         // ret
		put(ins, sizeof ins);
	}
	// The async tails, likewise. The reporter is a C function, which keeps x22 for this to read
	// the resume function out of once it returns; x16 carries it, never a result register.
	for (enum ret r = RET_ZERO; r <= RET_LAST_TAIL; r++) {
		int64_t pc = (int64_t)async_tail[r];
		if (!pc) continue;
		emit_at(async_tail[r]);
		if (r == RET_WORDS || r == RET_REGS) {
			uint32_t words[10 + TAIL_RESULT_WORDS];
			words_tail(r, pc, 1, words);
			put(words, sizeof words);
			continue;
		}
		uint32_t ins[10 + TAIL_RESULT_WORDS] = {
		    0xa9bf7bfdu,                                  // stp x29, x30, [sp, #-16]!
		    0x910003fdu,                                  // mov x29, sp
		    adrp(16, pc + 8, (int64_t)missing_at),
		    ldr_x(16, 16, (unsigned)(missing_at & 0xfff)),
		    0xb4000000u | (2u << 5) | 16u,                // cbz x16, past the blr
		    0xd63f0200u,                                  // blr x16: oslift_missing(name)
		    0xa8c17bfdu };                                // ldp x29, x30, [sp], #16
		tail_result(r, pc + 28, ins + 7);                 // the result, then
		ins[7 + TAIL_RESULT_WORDS] = 0xd2800014u;         // movz x20, #0: did not throw
		ins[8 + TAIL_RESULT_WORDS] = ldr_x(16, 22, 8);    // the caller's resume function
		ins[9 + TAIL_RESULT_WORDS] = br_x(16);
		put(ins, sizeof ins);
	}
	// The modify coroutines' tails and continuations, a pair for each kind of continuation.
	for (enum release k = RELEASE_NONE; k < N_RELEASES; k++) {
		if (!modify_tail[k]) continue;
		uint32_t ins[MODIFY_TAIL_WORDS];
		emit_at(modify_tail[k]);
		modify_tail_code(k, (int64_t)modify_tail[k], ins);
		put(ins, sizeof ins);
		emit_at(modify_cont[k]);
		put(ins, 4 * modify_cont_code(k, (int64_t)modify_cont[k], ins));
	}
}

const struct piece stub_tails = { "stub tails", IN_TEXT, place_tails, emit_tails };

// ---- __TEXT,__const: the Tu records ----

static uint64_t place_tu_records(uint64_t at) {
	for (unsigned i = 0; i < nsyms; i++)
		if (syms[i].kind == K_TU) syms[i].addr = reserve(&at, 4, 8);
	return at;
}

static void emit_tu_records(void) {
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_TU) continue;
		emit_at(syms[i].addr);
		uint64_t target = syms[i].orphan ? syms[i].tramp_addr : 0;
		if (!target) {
			char entry[8192];
			snprintf(entry, sizeof entry, "%.*s", (int)(strlen(syms[i].name) - 2), syms[i].name);
			int j = find_sym(entry);
			if (j >= 0 && (syms[j].kind == K_CODE || syms[j].kind == K_THROW))
				target = syms[j].addr;
		}
		int32_t rec[2] = { (int32_t)((int64_t)target - (int64_t)syms[i].addr),
		                   (int32_t)ASYNC_CONTEXT_SIZE };
		put(rec, sizeof rec);
	}
}

const struct piece stub_tu_records = { "Tu records", IN_CONST, place_tu_records,
                                       emit_tu_records };

// ---- __TEXT,__cstring: the names the stubs hand the reporter ----

static uint64_t place_names(uint64_t at) {
	for (unsigned i = 0; i < nsyms; i++)
		if (syms[i].kind->names_itself && syms[i].kind->names_itself(&syms[i]))
			syms[i].name_at = reserve(&at, 1, strlen(syms[i].name) + 1);
	return at;
}

static void emit_names(void) {
	for (unsigned i = 0; i < nsyms; i++)
		if (syms[i].kind->names_itself && syms[i].kind->names_itself(&syms[i])) {
			emit_at(syms[i].name_at);
			put(syms[i].name, strlen(syms[i].name) + 1);
		}
}

const struct piece stub_names = { "stub names", IN_CSTRING, place_names, emit_names };

// ---- __DATA ----

// One zero word per data symbol.
static uint64_t place_zero_words(uint64_t at) {
	for (unsigned i = 0; i < nsyms; i++)
		if (syms[i].kind == K_DATA) syms[i].addr = reserve(&at, 8, 8);
	return at;
}

static void emit_zero_words(void) {
	for (unsigned i = 0; i < nsyms; i++)
		if (syms[i].kind == K_DATA) { emit_at(syms[i].addr); uint64_t z = 0; put(&z, 8); }
}

const struct piece stub_zero_words = { "zero words", IN_DATA, place_zero_words,
                                       emit_zero_words };

// The two reporter slots the stub tails load: oslift_missing, then oslift_missing_async. And the
// runtime's empty Array, Dictionary and Set singletons, which a typed stub hands back. They are
// immortal, so returning one at +1 owes nobody a retain.
static uint64_t place_slots(uint64_t at) {
	// A witness's tail loads them too, in a layer that may have no stub of its own.
	int witness_tails = 0;
	for (enum ret r = RET_ZERO; r <= RET_LAST_TAIL; r++) witness_tails |= tail_wanted[r];
	if (named_stubs() || witness_tails) {
		missing_at = reserve(&at, 8, 16);
		stub_reporter_slots = missing_at;
		bind_reserve(2, sizeof "oslift_missing" + sizeof "oslift_missing_async");
	}
	if (uses_empty) {
		empty_at = reserve(&at, 8, 24);
		bind_reserve(3, sizeof "_swiftEmptyArrayStorage" + sizeof "_swiftEmptyDictionarySingleton"
		                + sizeof "_swiftEmptySetSingleton");
	}
	if (uses_release) {
		release_at = reserve(&at, 8, 16);
		bind_reserve(2, sizeof "swift_bridgeObjectRelease" + sizeof "swift_unknownObjectRelease");
	}
	return at;
}

static void emit_slots(void) {
	if (missing_at) {
		emit_at(missing_at);
		uint64_t slots[2] = { 0, 0 };
		put(slots, sizeof slots);
		// No leading underscore: dlsym adds one.
		add_bind(missing_at, BIND_DLSYM, bind_str("oslift_missing"));
		add_bind(missing_at + 8, BIND_DLSYM, bind_str("oslift_missing_async"));
	}
	if (uses_empty) {
		emit_at(empty_at);
		uint64_t slots[3] = { 0, 0, 0 };
		put(slots, sizeof slots);
		add_bind(empty_at, BIND_DLSYM, bind_str("_swiftEmptyArrayStorage"));
		add_bind(empty_at + 8, BIND_DLSYM, bind_str("_swiftEmptyDictionarySingleton"));
		add_bind(empty_at + 16, BIND_DLSYM, bind_str("_swiftEmptySetSingleton"));
	}
	// What a modify coroutine's continuation releases the caller's value with: a bridge object's
	// storage, a String's or a collection's, and an object that may be Objective-C's.
	if (uses_release) {
		emit_at(release_at);
		uint64_t slots[2] = { 0, 0 };
		put(slots, sizeof slots);
		add_bind(release_at, BIND_DLSYM, bind_str("swift_bridgeObjectRelease"));
		add_bind(release_at + 8, BIND_DLSYM, bind_str("swift_unknownObjectRelease"));
	}
}

const struct piece stub_slots = { "reporter, empty-singleton and release slots", IN_DATA,
                                  place_slots, emit_slots };

// The pack's oslift_default_value, which a built result's stub calls through, and each such stub's
// plan (shim/layer_plan.h): the descriptor of its type, bound by name -- this OS's, or the pack's
// for a type the pack compiles -- or a class stand-in's at its own address in the layer.
static uint64_t place_built_plans(uint64_t at) {
	unsigned n = 0, n_modify = 0;
	for (unsigned i = 0; i < nsyms; i++) {
		struct sym *s = &syms[i];
		if (s->kind == K_CODE && s->ret == RET_INIT) {
			// The init() a stub tail-calls, bound by name.
			s->ret_plan_at = reserve(&at, 8, 8);
			bind_reserve(1, strlen(s->ret_init));
			continue;
		}
		int modify = s->ret == RET_MODIFY && s->ret_inner == RET_BUILT;
		if (s->kind != K_CODE || (s->ret != RET_BUILT && !modify)) continue;
		s->ret_plan_at = reserve(&at, 8, sizeof(struct oslift_default_plan));
		bind_reserve(1, s->ret_type ? strlen(s->ret_type) : 0);
		n += !modify;
		n_modify += modify;
	}
	if (n) {
		built_at = reserve(&at, 8, 8);
		bind_reserve(1, sizeof "oslift_default_value");
	}
	if (n_modify) {
		built_modify_at = reserve(&at, 8, 16);
		bind_reserve(2, sizeof "oslift_default_modify" + sizeof "oslift_default_destroy");
	}
	// A receiver's copy: an accessor's slot for each whose type is not generic, then the helper's.
	unsigned n_receiver = 0;
	for (unsigned i = 0; i < nsyms; i++) {
		struct sym *s = &syms[i];
		if (s->kind != K_CODE || s->ret != RET_RECEIVER) continue;
		n_receiver++;
		if (!s->ret_accessor) continue;
		s->ret_plan_at = reserve(&at, 8, 8);
		bind_reserve(1, strlen(s->ret_accessor));
	}
	if (n_receiver) {
		receiver_at = reserve(&at, 8, 8);
		bind_reserve(1, sizeof "oslift_copy_self");
	}
	// An imported string type's constant: the class, flags, the characters -- the stub's name --
	// and their count, as clang writes a literal.
	for (unsigned i = 0; i < nsyms; i++) {
		struct sym *s = &syms[i];
		if (s->kind != K_CODE || s->ret != RET_OWN_NAME) continue;
		s->ret_plan_at = reserve(&at, 8, 32);
		bind_reserve(2, sizeof CFSTRING_CLASS);
	}
	return at;
}

static void emit_built_plans(void) {
	for (unsigned i = 0; i < nsyms; i++) {
		const struct sym *s = &syms[i];
		if (s->kind == K_CODE && s->ret == RET_INIT) {
			emit_at(s->ret_plan_at);
			uint64_t slot = 0;
			put(&slot, 8);
			add_bind(s->ret_plan_at, BIND_DLSYM, bind_str(s->ret_init + 1));
			continue;
		}
		if (s->kind != K_CODE || (s->ret != RET_BUILT &&
		                          !(s->ret == RET_MODIFY && s->ret_inner == RET_BUILT)))
			continue;
		emit_at(s->ret_plan_at);
		struct oslift_default_plan plan = { NULL, s->ret_flags, 0 };
		put(&plan, sizeof plan);
		// No leading underscore: dlsym adds one.
		if (s->ret_type)
			add_bind(s->ret_plan_at, BIND_DLSYM, bind_str(s->ret_type + 1));
		else
			add_bind(s->ret_plan_at, BIND_IMAGE_RELATIVE, (uint32_t)syms[s->ret_standin].addr);
	}
	// In the order place_built_plans laid them out.
	if (built_at) {
		emit_at(built_at);
		uint64_t slot = 0;
		put(&slot, 8);
		add_bind(built_at, BIND_DLSYM, bind_str("oslift_default_value"));
	}
	if (built_modify_at) {
		emit_at(built_modify_at);
		uint64_t slots[2] = { 0, 0 };
		put(slots, sizeof slots);
		add_bind(built_modify_at, BIND_DLSYM, bind_str("oslift_default_modify"));
		add_bind(built_modify_at + 8, BIND_DLSYM, bind_str("oslift_default_destroy"));
	}
	for (unsigned i = 0; i < nsyms; i++) {
		const struct sym *s = &syms[i];
		if (s->kind != K_CODE || s->ret != RET_RECEIVER || !s->ret_accessor) continue;
		emit_at(s->ret_plan_at);
		uint64_t slot = 0;
		put(&slot, 8);
		add_bind(s->ret_plan_at, BIND_DLSYM, bind_str(s->ret_accessor + 1));
	}
	if (receiver_at) {
		emit_at(receiver_at);
		uint64_t slot = 0;
		put(&slot, 8);
		add_bind(receiver_at, BIND_DLSYM, bind_str("oslift_copy_self"));
	}
	for (unsigned i = 0; i < nsyms; i++) {
		const struct sym *s = &syms[i];
		if (s->kind != K_CODE || s->ret != RET_OWN_NAME) continue;
		emit_at(s->ret_plan_at);
		uint64_t string[4] = { 0, CFSTRING_ASCII, 0, strlen(s->name) };
		put(string, sizeof string);
		add_bind(s->ret_plan_at, BIND_DLSYM, bind_str(CFSTRING_CLASS));
		add_bind(s->ret_plan_at + 16, BIND_IMAGE_RELATIVE, (uint32_t)s->name_at);
	}
}

const struct piece stub_built_plans = { "built-result plans", IN_DATA, place_built_plans,
                                        emit_built_plans };

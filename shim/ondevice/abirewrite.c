// The phone's port of tools/abi.py: string edits of a mangled name, each checked against the
// Python by shim/ondevice/tryabirewrite.c over a whole app's gap.
#include "abirewrite.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The mangled spelling of an `isolated (any Actor)?` parameter, and its label.
#define ISOLATION_LABEL "9isolation"
#define ISOLATION_TYPE "ScA_pSgYi"

// A constraint the newer declaration added alongside the isolation parameter.
#define ADDED_REQUIREMENT "s8SendableRz"

#define SUFFIX_ASYNC_FUNCTION_POINTER "Tu"
#define SUFFIX_DISPATCH_THUNK "Tj"
#define SUFFIX_METHOD_DESCRIPTOR "Tq"

// A Swift name split as tools/abi.py splits it: the "_$s" or "$s" prefix, the body, and the
// Tu/Tj/Tq suffixes that name a record of the entity rather than the entity.
struct split {
	char prefix[4];
	char *body;
	char suffixes[16];
};

static bool split_name(const char *sym, struct split *s) {
	const char *body;
	if (!strncmp(sym, "_$s", 3)) { strcpy(s->prefix, "_$s"); body = sym + 3; }
	else if (!strncmp(sym, "$s", 2)) { strcpy(s->prefix, "$s"); body = sym + 2; }
	else return false;
	s->body = strdup(body);
	if (!s->body) return false;
	s->suffixes[0] = 0;
	static const char *const known[] = { SUFFIX_ASYNC_FUNCTION_POINTER, SUFFIX_DISPATCH_THUNK,
	                                     SUFFIX_METHOD_DESCRIPTOR };
	for (;;) {
		size_t n = strlen(s->body), i;
		for (i = 0; i < 3; i++)
			if (n >= 2 && !strcmp(s->body + n - 2, known[i])) break;
		if (i == 3 || strlen(s->suffixes) + 2 >= sizeof s->suffixes) return true;
		memmove(s->suffixes + 2, s->suffixes, strlen(s->suffixes) + 1);
		memcpy(s->suffixes, known[i], 2);
		s->body[n - 2] = 0;
	}
}

static bool has_suffix(const struct split *s, const char *suffix) {
	for (size_t i = 0; s->suffixes[i]; i += 2)
		if (!strncmp(s->suffixes + i, suffix, 2)) return true;
	return false;
}

// `str` with the first `what` replaced by `with`, malloc'd; NULL when `what` is not in it.
static char *replace_first(const char *str, const char *what, const char *with) {
	const char *at = strstr(str, what);
	if (!at) return NULL;
	size_t head = (size_t)(at - str), wl = strlen(what), nl = strlen(with);
	char *out = malloc(strlen(str) - wl + nl + 1);
	if (!out) return NULL;
	memcpy(out, str, head);
	memcpy(out + head, with, nl);
	strcpy(out + head + nl, at + wl);
	return out;
}

static char *join(const struct split *s, const char *body) {
	size_t n = strlen(s->prefix) + strlen(body) + strlen(s->suffixes) + 1;
	char *out = malloc(n);
	if (out) {
		strcpy(out, s->prefix);
		strcat(out, body);
		strcat(out, s->suffixes);
	}
	return out;
}

// A typed throws clause mangles the error type before `YK`; untyped throws is a bare `K`. A
// signature can contain several -- a throwing closure parameter carries its own -- and the last
// is the function's. The alternatives are tried in this order at each position, and a match is
// not overlapped by the next, as Python's finditer does with (7FailureQz|q_|x)YK.
static bool last_typed_throws(const char *body, size_t *start, size_t *end) {
	static const char *const errors[] = { "7FailureQz", "q_", "x" };
	bool found = false;
	size_t n = strlen(body);
	for (size_t i = 0; i < n;) {
		size_t matched = 0;
		for (size_t k = 0; k < 3 && !matched; k++) {
			size_t el = strlen(errors[k]);
			if (!strncmp(body + i, errors[k], el) && !strncmp(body + i + el, "YK", 2))
				matched = el + 2;
		}
		if (matched) {
			*start = i;
			*end = i + matched;
			found = true;
			i += matched;
		} else {
			i++;
		}
	}
	return found;
}

bool abirewrite_typed_throws(const char *sym) {
	struct split s;
	if (!split_name(sym, &s)) return false;
	size_t a, b;
	bool typed = last_typed_throws(s.body, &a, &b);
	free(s.body);
	return typed;
}

char *abirewrite_untyped_throws(const char *sym) {
	struct split s;
	if (!split_name(sym, &s)) return NULL;
	char *out = NULL;
	size_t a, b;
	if (last_typed_throws(s.body, &a, &b)) {
		char *untyped = malloc(strlen(s.body) + 2);
		if (untyped) {
			memcpy(untyped, s.body, a);
			untyped[a] = 'K';
			strcpy(untyped + a + 1, s.body + b);
			out = join(&s, untyped);
			free(untyped);
		}
	}
	free(s.body);
	return out;
}

size_t abirewrite_older(const char *sym, char **out, size_t max) {
	struct split s;
	if (!split_name(sym, &s)) return 0;
	size_t n = 0;
	if (!strstr(s.body, ISOLATION_LABEL) || !strstr(s.body, ISOLATION_TYPE)) goto done;

	char *body = replace_first(s.body, ISOLATION_LABEL, "");
	if (!body) goto done;
	// The parameter list is `<types>t` for several parameters and `y` when empty, so removing
	// the only parameter has to collapse the list rather than leave a stray terminator.
	char *dropped = strstr(body, ISOLATION_TYPE "_t") ? replace_first(body, ISOLATION_TYPE "_t", "y")
	                                                   : replace_first(body, ISOLATION_TYPE, "");
	free(body);
	if (!dropped) goto done;

	size_t a, b;
	if (last_typed_throws(dropped, &a, &b)) {
		char *untyped = malloc(strlen(dropped) + 2);
		if (!untyped) { free(dropped); goto done; }
		memcpy(untyped, dropped, a);
		untyped[a] = 'K';
		strcpy(untyped + a + 1, dropped + b);
		free(dropped);
		dropped = untyped;
	}
	if (n < max) out[n++] = join(&s, dropped);
	char *bare = replace_first(dropped, ADDED_REQUIREMENT, "");
	if (bare && n < max) out[n++] = join(&s, bare);
	free(bare);
	free(dropped);
done:
	free(s.body);
	return n;
}

char *abirewrite_method_sibling(const char *sym) {
	struct split s;
	if (!split_name(sym, &s)) return NULL;
	char *out = NULL;
	if (!has_suffix(&s, SUFFIX_DISPATCH_THUNK)) goto done;
	// A standard-library substitution is `S` plus one letter, or `Sc` plus one for the
	// concurrency module; what follows a protocol's is the length-prefixed member name.
	const char *b = s.body;
	size_t proto = 0;
	if (b[0] == 'S' && b[1] == 'c' && ((b[2] | 0x20) >= 'a' && (b[2] | 0x20) <= 'z') &&
	    b[3] >= '0' && b[3] <= '9')
		proto = 3;
	else if (b[0] == 'S' && ((b[1] | 0x20) >= 'a' && (b[1] | 0x20) <= 'z') &&
	         b[2] >= '0' && b[2] <= '9')
		proto = 2;
	if (!proto) goto done;
	// `sE` is the extension marker, which is what turns the requirement into the member.
	char keep[16] = "";
	for (size_t i = 0; s.suffixes[i]; i += 2)
		if (strncmp(s.suffixes + i, SUFFIX_DISPATCH_THUNK, 2)) strncat(keep, s.suffixes + i, 2);
	out = malloc(strlen(s.prefix) + strlen(b) + 2 + strlen(keep) + 1);
	if (out) {
		strcpy(out, s.prefix);
		strncat(out, b, proto);
		strcat(out, "sE");
		strcat(out, b + proto);
		strcat(out, keep);
	}
done:
	free(s.body);
	return out;
}

// @Sendable on a function type is `Yb`, written just before the function-type operator: `X` and
// a kind letter, or `c` for a plain Swift function type. Matched only there, since `Yb` can occur
// inside an identifier. Every one is dropped: the newer SDK marks the closures of a signature
// together.
char *abirewrite_unsendable(const char *sym) {
	size_t n = strlen(sym);
	char *out = malloc(n + 1);
	if (!out) return NULL;
	size_t o = 0;
	bool changed = false;
	for (size_t i = 0; i < n; i++) {
		if (sym[i] == 'Y' && sym[i + 1] == 'b' && (sym[i + 2] == 'X' || sym[i + 2] == 'c')) {
			i++;
			changed = true;
			continue;
		}
		out[o++] = sym[i];
	}
	out[o] = 0;
	if (!changed) { free(out); return NULL; }
	return out;
}

// ---- reading a demangled signature ----
//
// The text is what swift_demangle_getDemangledName prints, which 17.0's libswiftDemangle and the
// 6.4 toolchain's print identically for every isolation: overload measured:
//
//   Swift.withCheckedContinuation<A>(isolation: isolated Swift.Actor?, function: Swift.String,
//       _: (Swift.CheckedContinuation<A, Swift.Never>) -> ()) async -> A
//   (extension in AVFoundation):__C.AVAsynchronousKeyValueLoading.load<A>(
//       _: AVFoundation.AVAsyncProperty<A, A1>, isolation: isolated Swift.Actor?) async throws -> A1

static bool ident_char(char c) {
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

// Whether s[i] closes a bracket: ')', ']' or a '>' that is not the end of an arrow.
static bool closer(const char *s, size_t i) {
	return s[i] == ')' || s[i] == ']' || (s[i] == '>' && !(i && s[i - 1] == '-'));
}

// The index of the bracket that closes the one at s[open], or 0 when nothing does.
static size_t close_of(const char *s, size_t open) {
	int depth = 0;
	for (size_t i = open; s[i]; i++) {
		if (s[i] == '(' || s[i] == '[' || s[i] == '<') depth++;
		else if (closer(s, i) && --depth == 0) return i;
	}
	return 0;
}

// The top-level ", "-separated items of s[from, to), as start/end pairs; how many.
static size_t items(const char *s, size_t from, size_t to, size_t *start, size_t *end, size_t max) {
	size_t n = 0, at = from;
	int depth = 0;
	if (from >= to) return 0;
	for (size_t i = from; i < to; i++) {
		if (s[i] == '(' || s[i] == '[' || s[i] == '<') depth++;
		else if (closer(s, i)) depth--;
		else if (!depth && s[i] == ',' && s[i + 1] == ' ') {
			if (n < max) { start[n] = at; end[n] = i; }
			n++;
			at = i + 2;
		}
	}
	if (n < max) { start[n] = at; end[n] = to; }
	return n + 1;
}

static bool is(const char *t, size_t n, const char *word) {
	return strlen(word) == n && !strncmp(t, word, n);
}

static bool starts(const char *t, size_t n, const char *word) {
	size_t w = strlen(word);
	return n >= w && !strncmp(t, word, w);
}

// "A", "B", "A1": a generic parameter, as the demangler names one.
static bool generic_param(const char *t, size_t n) {
	if (!n || t[0] < 'A' || t[0] > 'Z') return false;
	for (size_t i = 1; i < n; i++)
		if (t[i] < '0' || t[i] > '9') return false;
	return true;
}

// A generic parameter or a member type of one -- "A", "A.Element" -- which a caller only ever
// handles by address.
static bool generic_or_member(const char *t, size_t n) {
	size_t dot = 0;
	while (dot < n && t[dot] != '.') dot++;
	if (!generic_param(t, dot)) return false;
	for (size_t i = dot; i < n; i++)
		if (t[i] != '.' && !ident_char(t[i])) return false;
	return true;
}

// Whether the dotted name `t` (generic arguments allowed) is a class: the text cannot say, but the
// mangling spells the last component length-prefixed and follows it with its kind, C for a class.
static bool names_class(const char *mangled, const char *t, size_t n) {
	size_t end = 0;
	while (end < n && t[end] != '<') end++;
	if (end < n && (t[n - 1] != '>' || close_of(t, end) != n - 1)) return false;
	size_t start = end;
	while (start && t[start - 1] != '.') start--;
	if (!start || start == end) return false;
	for (size_t i = 0; i < end; i++)
		if (t[i] != '.' && !ident_char(t[i])) return false;
	char want[192];
	int w = snprintf(want, sizeof want, "%zu%.*s", end - start, (int)(end - start), t + start);
	if (w <= 0 || (size_t)w >= sizeof want) return false;
	for (const char *m = strstr(mangled, want); m; m = strstr(m + 1, want)) {
		if (m > mangled && m[-1] >= '0' && m[-1] <= '9') continue;    // the tail of a longer length
		if (m[w] == 'C') return true;
	}
	return false;
}

bool (*abirewrite_indirect_type)(const char *t, size_t n);

// The integer registers one parameter of type t[0, n) takes, or -1 with `why` set.
static int param_registers(const char *mangled, const char *t, size_t n, bool *isolated,
                           char *why, size_t whylen) {
	*isolated = false;
	if (starts(t, n, "isolated ")) {
		const char *a = t + 9;
		size_t an = n - 9;
		// `isolated (any Actor)?`: a class-bound existential, so an object and a witness table,
		// and Optional fits in their spare bits.
		if (is(a, an, "Swift.Actor?") || is(a, an, "Swift.Optional<Swift.Actor>") ||
		    is(a, an, "(any Swift.Actor)?")) {
			*isolated = true;
			return 2;
		}
		snprintf(why, whylen, "an isolated parameter that is not an optional actor: %.*s", (int)n, t);
		return -1;
	}
	// Ownership changes who releases, not where the value goes.
	if (starts(t, n, "__owned ")) { t += 8; n -= 8; }
	else if (starts(t, n, "__shared ")) { t += 9; n -= 9; }
	int depth = 0;
	for (size_t i = 0; i < n; i++) {
		if (t[i] == '(' || t[i] == '[' || t[i] == '<') depth++;
		else if (closer(t, i)) depth--;
		else if (!depth && i + 4 <= n && !strncmp(t + i, " -> ", 4)) {
			// A Swift closure is a function pointer and a context. A C or block one is one word,
			// and a thin one has no context, so neither is the two counted here.
			if (memmem(t, n, "@convention", 11)) break;
			return 2;
		}
	}
	if (is(t, n, "Swift.String")) return 2;
	if (is(t, n, "Swift.Int") || is(t, n, "Swift.UInt") || is(t, n, "Swift.Bool")) return 1;
	if (is(t, n, "Swift.Double") || is(t, n, "Swift.Float") || is(t, n, "Swift.Float16") ||
	    is(t, n, "Swift.Float80") || is(t, n, "CoreGraphics.CGFloat")) {
		snprintf(why, whylen, "a floating-point parameter, which goes in a d register: %.*s",
		         (int)n, t);
		return -1;
	}
	if (generic_param(t, n)) return 1;
	if (names_class(mangled, t, n)) return 1;
	// An Optional of an address-only type is address-only too.
	size_t base = n && t[n - 1] == '?' ? n - 1 : n;
	if (abirewrite_indirect_type && abirewrite_indirect_type(t, base)) return 1;
	snprintf(why, whylen, "a parameter type off the allow-list: %.*s", (int)n, t);
	return -1;
}

// 1 when a result of type r comes back through a buffer, 0 when it comes back in registers, -1
// when this cannot say. The registers a direct result returns in are the callee's business; only
// a buffer moves the arguments.
static int result_indirect(const char *mangled, const char *r) {
	size_t n = strlen(r);
	if (is(r, n, "()")) return 0;
	const char *core = r;
	size_t cn = n;
	if (cn && core[cn - 1] == '?') cn--;
	else if (starts(core, cn, "Swift.Optional<") && core[cn - 1] == '>' &&
	         close_of(core, 14) == cn - 1) {
		core += 15;
		cn -= 16;
	}
	// An opaque result -- the demangler prints "some", the protocol being the declaration's -- is
	// returned by address like a generic one: the caller cannot know its size.
	if (generic_or_member(core, cn) || is(core, cn, "some") || starts(core, cn, "some ")) return 1;
	if (is(core, cn, "Swift.Int") || is(core, cn, "Swift.UInt") || is(core, cn, "Swift.Bool") ||
	    is(core, cn, "Swift.String") || names_class(mangled, core, cn))
		return 0;
	return -1;
}

static const char *const MARKERS[] = { "Swift.Sendable", "Swift.Copyable", "Swift.Escapable",
                                       "Swift.BitwiseCopyable", NULL };

// The generic clause g[0, n), without its brackets: the parameters and the witness tables its
// requirements add, counted high -- a superclass or layout requirement is counted as a table it
// does not have -- and the clause written back without the marker requirements, which have none.
static int generic_clause(const char *g, size_t n, char *norm, size_t cap, char *why,
                          size_t whylen) {
	size_t where = n;
	for (size_t i = 0; i + 7 <= n; i++)
		if (!strncmp(g + i, " where ", 7)) { where = i; break; }
	size_t st[32], en[32];
	size_t np = items(g, 0, where, st, en, 32);
	if (np > 32) { snprintf(why, whylen, "more than 32 generic parameters"); return -1; }
	int count = (int)np;
	size_t at = (size_t)snprintf(norm, cap, "%.*s", (int)where, g);
	for (size_t i = 0; i < np; i++)
		if (starts(g + st[i], en[i] - st[i], "each ")) {
			snprintf(why, whylen, "a parameter pack, which is passed as a pack");
			return -1;
		}
	if (where == n) return count;
	size_t nr = items(g, where + 7, n, st, en, 32);
	if (nr > 32) { snprintf(why, whylen, "more than 32 generic requirements"); return -1; }
	bool first = true;
	for (size_t i = 0; i < nr; i++) {
		const char *q = g + st[i];
		size_t qn = en[i] - st[i];
		const char *colon = memmem(q, qn, ": ", 2);
		bool marker = false;
		if (colon && !memmem(q, qn, " == ", 4)) {
			const char *p = colon + 2;
			size_t pn = qn - (size_t)(p - q);
			marker = true;
			for (size_t k = 0; k < pn;) {
				size_t e = k;
				while (e < pn && strncmp(p + e, " & ", 3)) e++;
				bool m = false;
				for (unsigned j = 0; MARKERS[j]; j++) m |= is(p + k, e - k, MARKERS[j]);
				if (!m) { marker = false; count++; }
				k = e + 3;
			}
		}
		if (marker) continue;
		if (at < cap)
			at += (size_t)snprintf(norm + at, cap - at, "%s%.*s", first ? " where " : ", ",
			                       (int)qn, q);
		first = false;
	}
	return count;
}

bool abirewrite_signature(const char *mangled, const char *demangled, struct abi_signature *out) {
	memset(out, 0, sizeof *out);
	out->iso = -1;
	out->iso_index = -1;
	const char *d = demangled;
	if (!strncmp(d, "dispatch thunk of ", 18)) { out->thunk = true; d += 18; }
	size_t name_at = 0;
	if (!strncmp(d, "(extension in ", 14)) {
		size_t close = close_of(d, 0);
		if (!close || d[close + 1] != ':') {
			snprintf(out->why, sizeof out->why, "an extension this cannot read");
			return false;
		}
		snprintf(out->extension, sizeof out->extension, "%.*s", (int)(close - 14), d + 14);
		name_at = close + 2;
	}
	// The parameter list is the first '(' outside every bracket after the name.
	size_t open = 0;
	int depth = 0;
	for (size_t i = name_at; d[i]; i++) {
		if (d[i] == '<' || d[i] == '[') depth++;
		else if (closer(d, i)) depth--;
		else if (d[i] == '(' && !depth) { open = i; break; }
	}
	size_t close = open ? close_of(d, open) : 0;
	if (!close) {
		snprintf(out->why, sizeof out->why, "not a function signature");
		return false;
	}
	size_t name_end = open;
	if (name_end > name_at && d[name_end - 1] == '>') {
		// Back to the '<' that opens the generic clause.
		size_t lt = name_end - 1;
		int level = 0;
		for (;;) {
			if (closer(d, lt)) level++;
			else if (d[lt] == '<' || d[lt] == '(' || d[lt] == '[') level--;
			if (!level || lt == name_at) break;
			lt--;
		}
		if (level || d[lt] != '<') {
			snprintf(out->why, sizeof out->why, "a generic clause this cannot read");
			return false;
		}
		int own = generic_clause(d + lt + 1, name_end - 1 - (lt + 1), out->generics,
		                         sizeof out->generics, out->why, sizeof out->why);
		if (own < 0) return false;
		out->own_generic = own;
		name_end = lt;
	}
	size_t dot = name_end;
	while (dot > name_at && d[dot - 1] != '.') dot--;
	snprintf(out->member, sizeof out->member, "%.*s", (int)(name_end - dot), d + dot);
	if (!out->member[0]) {
		snprintf(out->why, sizeof out->why, "no member name");
		return false;
	}

	const char *fx = d + close + 1;
	out->async = !strncmp(fx, " async", 6);
	if (out->async) fx += 6;
	if (!strncmp(fx, " throws(", 8)) { out->throws = out->typed_throws = true; }
	else if (!strncmp(fx, " throws", 7)) { out->throws = true; fx += 7; }
	else if (!strncmp(fx, " rethrows", 9)) { out->throws = true; fx += 9; }
	if (out->typed_throws) {
		snprintf(out->why, sizeof out->why, "typed throws, whose error buffer is an argument");
		return false;
	}
	const char *result = !strncmp(fx, " -> ", 4) ? fx + 4 : *fx ? NULL : "()";
	if (!result) {
		snprintf(out->why, sizeof out->why, "effects this cannot read: %s", fx);
		return false;
	}
	snprintf(out->result, sizeof out->result, "%s", result);
	out->indirect = result_indirect(mangled, result);
	if (out->indirect < 0) {
		snprintf(out->why, sizeof out->why, "a result type off the allow-list: %s", result);
		return false;
	}

	size_t st[16], en[16];
	size_t np = items(d, open + 1, close, st, en, 16);
	if (np > 16) {
		snprintf(out->why, sizeof out->why, "more than 16 parameters");
		return false;
	}
	int regs = out->indirect;
	size_t at = 0;
	for (size_t i = 0; i < np; i++) {
		const char *p = d + st[i];
		size_t pn = en[i] - st[i];
		size_t label = 0;
		while (label < pn && ident_char(p[label])) label++;
		if (label && label + 1 < pn && p[label] == ':' && p[label + 1] == ' ') {
			p += label + 2;
			pn -= label + 2;
		}
		bool isolated;
		int r = param_registers(mangled, p, pn, &isolated, out->why, sizeof out->why);
		if (r < 0) return false;
		if (isolated) {
			if (out->iso >= 0) {
				snprintf(out->why, sizeof out->why, "two isolated parameters");
				return false;
			}
			out->iso = regs;
			out->iso_index = (int)i;
		} else if (at < sizeof out->params) {
			at += (size_t)snprintf(out->params + at, sizeof out->params - at, "%s%.*s",
			                       at ? "|" : "", (int)pn, p);
		}
		regs += r;
	}
	if (at >= sizeof out->params) {
		snprintf(out->why, sizeof out->why, "a parameter list too long to compare");
		return false;
	}
	out->formal = regs;
	out->nparams = (int)np;
	return true;
}

// The mangling of a type named by `t`, for the few whose mangling follows from the name alone.
static const char *mangling_of(const char *t, size_t n) {
	static const char *const known[][2] = { { "Swift.String", "SS" }, { "Swift.Int", "Si" },
	                                        { "Swift.UInt", "Su" }, { "Swift.Bool", "Sb" } };
	for (size_t i = 0; i < sizeof known / sizeof *known; i++)
		if (is(t, n, known[i][0])) return known[i][1];
	return NULL;
}

char *abirewrite_older_shaped(const char *sym, const struct abi_signature *sig) {
	int n = sig->nparams, k = sig->iso_index;
	bool first = k == 0 && n >= 2, last_of_two = n == 2 && k == 1;
	if (!first && !last_of_two) return NULL;
	struct split s;
	if (!split_name(sym, &s)) return NULL;
	char *out = NULL;
	const char *b = s.body;
	// The label list follows the member's name: one `_` or length-prefixed label per parameter.
	char member[160];
	snprintf(member, sizeof member, "%zu%s", strlen(sig->member), sig->member);
	const char *m = strstr(b, member);
	while (m && m > b && m[-1] >= '0' && m[-1] <= '9') m = strstr(m + 1, member);
	if (!m || n > 16) goto done;
	size_t ls[16], le[16], at = (size_t)(m - b) + strlen(member);
	for (int i = 0; i < n; i++) {
		ls[i] = at;
		if (b[at] == '_') {
			at++;
		} else if (b[at] >= '1' && b[at] <= '9') {
			char *end;
			unsigned long len = strtoul(b + at, &end, 10);
			at = (size_t)(end - b) + len;
			if (at > strlen(b)) goto done;
		} else {
			goto done;
		}
		le[i] = at;
	}
	if (le[k] - ls[k] != strlen(ISOLATION_LABEL) || strncmp(b + ls[k], ISOLATION_LABEL, le[k] - ls[k]))
		goto done;
	// The labels without it. All of them empty is spelled `y`, the empty list, rather than a `_`
	// each.
	char labels[512] = "";
	size_t ll = 0;
	bool all_empty = true;
	for (int i = 0; i < n; i++) {
		if (i == k) continue;
		if (le[i] - ls[i] + ll + 1 > sizeof labels) goto done;
		memcpy(labels + ll, b + ls[i], le[i] - ls[i]);
		ll += le[i] - ls[i];
		all_empty &= le[i] - ls[i] == 1;
	}
	labels[ll] = 0;
	if (all_empty) strcpy(labels, "y");

	const char *iso = strstr(b + at, ISOLATION_TYPE);
	if (!iso) goto done;
	size_t ip = (size_t)(iso - b), il = strlen(ISOLATION_TYPE), cut_from, cut_to;
	char put[64];
	if (first) {
		// `ScA_pSgYi_` and then the first element left, which takes the list marker over. With one
		// element left the list is no longer a tuple and loses its closing `t`.
		size_t pn = strcspn(sig->params, "|");
		const char *x1 = mangling_of(sig->params, pn);
		size_t after = ip + il + 1;
		if (!x1 || b[ip + il] != '_' || strncmp(b + after, x1, strlen(x1))) goto done;
		cut_from = ip;
		cut_to = after + strlen(x1);
		if (n == 2) {
			if (b[cut_to] != 't') goto done;
			cut_to++;
			snprintf(put, sizeof put, "%s", x1);
		} else {
			snprintf(put, sizeof put, "%s_", x1);
		}
	} else {
		// `_ScA_pSgYit`: the marker in front of it, it and the tuple's end go together.
		if (!ip || b[ip - 1] != '_' || b[ip + il] != 't') goto done;
		cut_from = ip - 1;
		cut_to = ip + il + 1;
		put[0] = 0;
	}
	if (cut_from < le[n - 1]) goto done;
	size_t total = strlen(b) + strlen(labels) + strlen(put) + 1;
	char *body = malloc(total);
	if (!body) goto done;
	snprintf(body, total, "%.*s%s%.*s%s%s", (int)ls[0], b, labels, (int)(cut_from - le[n - 1]),
	         b + le[n - 1], put, b + cut_to);
	out = join(&s, body);
	free(body);
done:
	free(s.body);
	return out;
}

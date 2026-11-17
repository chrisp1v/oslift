// Memberwise construction: an initialiser of a type this OS has, which this OS does not export, and
// whose parameters are the type's stored fields -- built field by field from the type's own
// reflection metadata.
//
// iOS 18 made Tab public with `init(value:content:label:)` for any label; 17.0's SwiftUI has the
// same Tab -- `struct Tab<A, B, C> { var value: A; var content: B; var tabItem: C }`, its field
// descriptor says -- with initialisers for a Label<Text, Image> label alone. What the newer
// initialiser does is store what it is handed, so the layer does that: each parameter is matched to
// the one field of its type, a value of type T or a closure `() -> T`; an Optional parameter no
// field takes is dropped (Tab's `role:`). Nothing here knows Tab: the fields, their types and their
// offsets are read off this OS's descriptor and the metadata the runtime instantiates.
//
// The code is a thunk that saves the call's registers and hands them, the caller's stack arguments
// and the result buffer to the pack's oslift_construct with this symbol's plan (shim/layer_plan.h).
// Without the pack its slot is empty and the thunk is the symbol's stub.
//
//   memberwise  built by the pack's helper from the fields; "type" is the descriptor it reads
#include "mklayer.h"
#include "mklayer_arm64.h"
#include "../layer_plan.h"

#include <ctype.h>
#include <dlfcn.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

struct construct {
	unsigned sym;
	char *descriptor;                       // the OS type's descriptor symbol, for its bind
	char *drop_metadata[OSLIFT_PLAN_SLOTS]; // each loaded drop's metadata symbol, for its bind
	struct oslift_construct_plan plan;
	uint64_t plan_at;
};
static struct construct *constructs;
static unsigned n_constructs;
static uint64_t helper_slot;

// ---- reading the text ----

// A generic parameter of depth 0, as the demangler names one, "A" to "Z": its index, or -1.
static int depth0_param(const char *t, size_t n) {
	return n == 1 && t[0] >= 'A' && t[0] <= 'Z' ? t[0] - 'A' : -1;
}

// A field's type in the descriptor's mangling, when it is one of the type's own parameters --
// `x`, `q_`, `q0_` -- its index, or -1.
static int field_param(const char *m) {
	if (!strcmp(m, "x")) return 0;
	if (m[0] != 'q') return -1;
	if (!strcmp(m, "q_")) return 1;
	char *end;
	long k = strtol(m + 1, &end, 10);
	return end != m + 1 && !strcmp(end, "_") && k >= 0 && k < 30 ? (int)k + 2 : -1;
}

// Whether a type, by its text, is a stand-in this layer writes with no storage: resilient to the
// app, so passed by address, and with nothing to destroy. Not a frozen one (frozen-layouts.txt):
// the app lays that out itself, passes it in registers where it fits, and it has fields. Also what
// abirewrite.c asks once the stand-ins are planned.
bool standin_type(const char *t, size_t n) {
	size_t base = 0;
	while (base < n && t[base] != '<') base++;
	int j = standin_named(t, base);
	return j >= 0 && !syms[j].frozen;
}

// ---- the generic signature ----

// A generic parameter's name as the demangler prints it -- A to Z at depth 0, A1 to Z1 at depth 1
// -- as depth * 26 + index, or -1.
static int param_name(const char *t, size_t n) {
	if (n < 1 || t[0] < 'A' || t[0] > 'Z') return -1;
	if (n == 1) return t[0] - 'A';
	if (n == 2 && t[1] == '1') return 26 + (t[0] - 'A');
	return -1;
}

// The parameters whose metadata a function is passed, in order: the type's, then the member's
// own, less each one a same-type requirement fixes -- to a concrete type, to another's member, or
// to an earlier parameter -- which the caller does not pass. `key[n]` is the rank of parameter n
// among them, -1 for one not passed. `ntype` is the type's parameter count; the member's own are
// the names before " where" in the clause that ends just before its parameter list.
static int key_params(const char *d, size_t open, unsigned ntype, int key[52]) {
	unsigned nown = 0;
	if (open && d[open - 1] == '>') {
		size_t from = match_open(d, open - 1);
		if (from == (size_t)-1) return 0;
		const char *w = strstr(d + from, " where ");
		size_t to = w && (size_t)(w - d) < open ? (size_t)(w - d) : open - 1;
		size_t st[26], en[26];
		int n = match_split(d, from + 1, to, st, en, 26);
		if (n < 0) return 0;
		nown = (unsigned)n;
	}
	if (ntype > 26) return 0;
	int fixed[52] = {0};
	for (const char *p = strstr(d, " == "); p && (size_t)(p - d) < open; p = strstr(p + 4, " == ")) {
		const char *l = p;
		while (l > d && (isalnum((unsigned char)l[-1]) || l[-1] == '.' || l[-1] == '_')) l--;
		const char *r = p + 4;
		size_t rn = 0;
		for (int depth = 0; r[rn] && !(depth == 0 && (r[rn] == ',' || r[rn] == '>')); rn++)
			depth += r[rn] == '<' ? 1 : r[rn] == '>' ? -1 : 0;
		int lp = param_name(l, (size_t)(p - l)), rp = param_name(r, rn);
		if (lp >= 0 && rp >= 0) fixed[lp > rp ? lp : rp] = 1;
		else if (lp >= 0) fixed[lp] = 1;
		else if (rp >= 0) fixed[rp] = 1;
	}
	int rank = 0;
	for (unsigned n = 0; n < 52; n++) {
		int present = n < 26 ? n < ntype : n - 26 < nown;
		key[n] = present && !fixed[n] ? rank++ : -1;
	}
	return 1;
}

// ---- a loadable argument ----

// A mangled name's length, its symbolic references -- a byte 1 to 0x17 and four bytes, 0x18 to
// 0x1f and eight -- read over rather than taken for its end.
static size_t mangled_length(const unsigned char *m) {
	size_t n = 0;
	while (m[n]) n += m[n] <= 0x17 ? 5 : m[n] <= 0x1f ? 9 : 1;
	return n;
}

// The registers a field of a loadable struct is passed in, by its mangled type, or 0 for one
// this cannot say: a String is two words; an integer, a Bool and an Array, a Dictionary or a Set,
// each a single reference, are one.
static unsigned field_registers(const unsigned char *m) {
	static const char *const ONE[] = { "Sb", "Si", "Su", NULL };
	if (!strcmp((const char *)m, "SS")) return 2;
	for (const char *const *o = ONE; *o; o++)
		if (!strcmp((const char *)m, *o)) return 1;
	size_t n = mangled_length(m);
	if (n > 3 && m[n - 1] == 'G' &&
	    (!memcmp(m, "Say", 3) || !memcmp(m, "SDy", 3) || !memcmp(m, "Shy", 3)))
		return 1;
	return 0;
}

struct loaded {
	unsigned nregs;
	uint8_t offsets[OSLIFT_DROP_LOADED_WORDS];
	char *metadata;             // the type's metadata symbol
};

// A value of a concrete struct of this OS as a function receives it, a register per word of its
// fields, read off the type's own field records and its metadata's field offsets: every field
// one this can count, each starting a word and with the rest of its last word padding, so register
// k is the word at offsets[k]; at most four registers, past which Swift passes the value by
// address, and at most 64 bytes. 0 for anything else.
static int loaded_value(const char *t, size_t n, struct loaded *lv) {
	char text[256];
	if (n >= sizeof text) return 0;
	snprintf(text, sizeof text, "%.*s", (int)n, t);
	char *m = match_mangle_type(text);
	if (!m) return 0;
	char sym[512];
	snprintf(sym, sizeof sym, "$s%sMn", m);
	const uint32_t *td = os_sym(sym);
	snprintf(sym, sizeof sym, "$s%sN", m);
	free(m);
	const uint64_t *md = os_sym(sym);
	if (!td || !md || (td[0] & 0x1f) != 17 || (td[0] & 0x80) || md[0] != 0x200) return 0;
	const uint64_t *vwt = (const uint64_t *)md[-1];
	uint64_t size = vwt[8];
	const int32_t *fd = relative(td + 4);
	unsigned nfields = td[5];
	if (!fd || !size || size > 64 || (uint32_t)fd[3] != nfields) return 0;
	const uint32_t *offsets = (const uint32_t *)(md + td[6]);
	unsigned regs = 0;
	const int32_t *r = fd + 4;
	for (unsigned f = 0; f < nfields; f++, r += 3) {
		const unsigned char *ftype = relative(r + 1);
		unsigned k = ftype ? field_registers(ftype) : 0;
		uint32_t at = offsets[f], next = f + 1 < nfields ? offsets[f + 1] : (uint32_t)size;
		if (!k || at % 8 || next < at + 8 * (k - 1) + 1 || regs + k > OSLIFT_DROP_LOADED_WORDS)
			return 0;
		for (unsigned j = 0; j < k; j++) lv->offsets[regs++] = (uint8_t)(at + 8 * j);
	}
	lv->nregs = regs;
	lv->metadata = strdup(sym);
	return regs > 0;
}

// ---- the plan ----

// Fills `c` for the initialiser `name`, or says why not. The rules, each a refusal otherwise:
//   - an allocating initialiser (fC) or a static factory (FZ), neither throwing nor async, of a
//     generic struct this OS has -- or of a type a generic equivalence says is one, applied to its
//     arguments (TabSection<Text, B, EmptyView, D> is Group<B>);
//   - every key argument of the struct is a parameter's metadata (no requirements of its own), and
//     the result is the struct applied to the function's own key parameters, whose metadata comes
//     right after the formal parameters, so the plan's arguments are those words;
//   - every field's type is one of the struct's parameters, and exactly one parameter supplies it:
//     a value of that type (taken from an initialiser, which owns its arguments; copied from a
//     factory, which borrows them) or a closure `() -> T` called into the field;
//   - a parameter no field takes is an Optional of a stand-in, which has nothing to destroy; or,
//     where the type is another by an equivalence, anything that type keeps no field for: a
//     closure, which is not called, a value of a generic parameter, destroyed if owned, or a
//     loadable value of a concrete struct, rebuilt from its registers and destroyed if owned.
static int plan_one(const char *name, struct construct *c, char *why, size_t whylen) {
	int init = ends(name, "fC");
	if (!init && !ends(name, "FZ")) return 0;
	char *d = demangle_sym(name);
	char *built = NULL;
	int ok = 0;
	if (!d) { snprintf(why, whylen, "this OS's demangler cannot read it"); return 0; }
	// The result: after the last top-level arrow.
	const char *arrow = NULL;
	int depth = 0;
	for (const char *p = d; *p; p++) {
		if (*p == '(' || *p == '[' || *p == '<') depth++;
		else if (*p == ')' || *p == ']' || (*p == '>' && p > d && p[-1] != '-')) depth--;
		else if (!depth && !strncmp(p, " -> ", 4)) arrow = p;
	}
	if (!arrow || arrow == d || arrow[-1] != ')') {
		snprintf(why, whylen, "not a function with a result");
		goto out;
	}
	size_t close = (size_t)(arrow - d) - 1, open = match_open(d, close);
	const char *result = arrow + 4;
	if (open == (size_t)-1 || strstr(d, " throws") || strstr(d, " async")) {
		snprintf(why, whylen, "a parameter list this cannot read, or effects");
		goto out;
	}
	// The type the result is built as: itself, or what a generic equivalence makes it.
	size_t newer_args[26], newer_end[26];
	size_t nlt = strcspn(result, "<");
	int ntype = result[nlt] ? match_split(result, nlt + 1, strlen(result) - 1, newer_args,
	                                      newer_end, 26) : 0;
	int via_equiv = 0;
	if (match_generic_of_text(result, nlt)) {
		built = match_transform(result, &via_equiv);
		result = built;
	}
	size_t rlt = strcspn(result, "<");
	if (!result[rlt] || result[strlen(result) - 1] != '>' || ntype <= 0) {
		snprintf(why, whylen, "a result that is not a generic type applied to its parameters");
		goto out;
	}
	char tname[512];
	snprintf(tname, sizeof tname, "%.*s", (int)rlt, result);
	if (standin_type(tname, strlen(tname))) {
		snprintf(why, whylen, "a stand-in, which has no fields to build");
		goto out;
	}
	char *desc = match_descriptor(tname, 0);
	const uint32_t *td = desc ? os_sym(desc) : NULL;
	if (!td || (td[0] & 0x1f) != 17 || !(td[0] & 0x80)) {
		snprintf(why, whylen, "no generic struct %s on this OS", tname);
		free(desc);
		goto out;
	}
	c->descriptor = desc;
	const uint16_t *gh = (const uint16_t *)(td + 9);
	unsigned nparams = gh[0];
	if (gh[1] || gh[2] != nparams || nparams > OSLIFT_PLAN_SLOTS) {
		snprintf(why, whylen, "%s takes key arguments besides its parameters' metadata", tname);
		goto out;
	}
	int key[52];
	if (!key_params(d, open, (unsigned)ntype, key)) {
		snprintf(why, whylen, "a generic signature this cannot read");
		goto out;
	}
	size_t ast[OSLIFT_PLAN_SLOTS], aen[OSLIFT_PLAN_SLOTS];
	size_t rl = strlen(result);
	int nargs = match_split(result, rlt + 1, rl - 1, ast, aen, OSLIFT_PLAN_SLOTS);
	if (nargs != (int)nparams) {
		snprintf(why, whylen, "its result does not name each of %s's parameters", tname);
		goto out;
	}
	int arg_param[OSLIFT_PLAN_SLOTS];
	for (int k = 0; k < nargs; k++) {
		arg_param[k] = depth0_param(result + ast[k], aen[k] - ast[k]);
		if (arg_param[k] < 0 || arg_param[k] >= ntype || key[arg_param[k]] < 0) {
			snprintf(why, whylen, "its result's argument %d is not a parameter it is passed", k);
			goto out;
		}
	}

	// The parameters: where each starts, and what it is. A value's generic parameter, at either
	// depth, is `pname`; one at depth 0 is also `ptype`, the only kind a field can have.
	size_t pst[16], pen[16];
	int np = match_split(d, open + 1, close, pst, pen, 16);
	if (np < 0) { snprintf(why, whylen, "more than 16 parameters"); goto out; }
	enum { P_VALUE, P_CLOSURE, P_DROP, P_LOADED } kind[16];
	struct loaded lv[16];
	int ptype[16], pname[16], pword[16], used[16] = {0};
	int words = 0;
	for (int i = 0; i < np; i++) {
		const char *p = d + pst[i];
		size_t pn = pen[i] - pst[i];
		const char *colon = memchr(p, ':', pn);
		if (colon && colon[1] == ' ') { pn -= (size_t)(colon + 2 - p); p = colon + 2; }
		pword[i] = words;
		ptype[i] = -1;
		if ((pname[i] = param_name(p, pn)) >= 0 && key[pname[i]] >= 0) {
			kind[i] = P_VALUE;
			ptype[i] = pname[i] < 26 ? pname[i] : -1;
			words += 1;
		} else if (pn > 6 && !strncmp(p, "() -> ", 6) &&
		           (ptype[i] = depth0_param(p + 6, pn - 6)) >= 0) {
			kind[i] = P_CLOSURE;
			words += 2;
		} else if (pn > 1 && p[pn - 1] == '?' && standin_type(p, pn - 1)) {
			kind[i] = P_DROP;
			words += 1;
		} else if (via_equiv && words + 4 <= 8 && loaded_value(p, pn, &lv[i])) {
			// Only where the value could be dropped, and only while the four registers it may take
			// are left: one that does not fit is split onto the stack, which this does not follow.
			kind[i] = P_LOADED;
			words += (int)lv[i].nregs;
		} else {
			snprintf(why, whylen, "a parameter this cannot place: %.*s", (int)pn, p);
			goto out;
		}
	}

	// The fields, from this OS's field descriptor.
	const int32_t *fd = relative(td + 4);
	unsigned nfields = td[5];
	if (!fd || nfields > OSLIFT_PLAN_SLOTS || (uint32_t)fd[3] != nfields) {
		snprintf(why, whylen, "%s has no field records to read, or too many", tname);
		goto out;
	}
	struct oslift_construct_plan *plan = &c->plan;
	memset(plan, 0, sizeof *plan);
	plan->nargs = (uint8_t)nparams;
	plan->nfields = (uint8_t)nfields;
	for (int k = 0; k < nargs; k++) plan->args[k] = (uint8_t)(words + key[arg_param[k]]);
	const int32_t *r = fd + 4;
	for (unsigned f = 0; f < nfields; f++, r += 3) {
		const char *ftype = relative(r + 1);
		int tp = ftype ? field_param(ftype) : -1;
		if (tp < 0 || tp >= nargs) {
			snprintf(why, whylen, "field %u's type is not one of %s's parameters", f, tname);
			goto out;
		}
		// The initialiser's parameter the field's type is in the result, and the one parameter
		// that supplies a value of it.
		int want = arg_param[tp], from = -1;
		for (int i = 0; i < np; i++) {
			if (kind[i] == P_DROP || ptype[i] != want) continue;
			if (from >= 0) {
				snprintf(why, whylen, "two parameters supply field %u", f);
				goto out;
			}
			from = i;
		}
		if (from < 0 || used[from]) {
			snprintf(why, whylen, "nothing, or something already used, supplies field %u", f);
			goto out;
		}
		used[from] = 1;
		struct oslift_construct_field *pf = &plan->fields[f];
		pf->how = kind[from] == P_CLOSURE ? OSLIFT_CONSTRUCT_CALL
		        : init ? OSLIFT_CONSTRUCT_TAKE : OSLIFT_CONSTRUCT_COPY;
		pf->word = (uint8_t)pword[from];
		pf->field = (uint8_t)f;
		pf->type = (uint8_t)tp;
	}
	for (int i = 0; i < np; i++) {
		if (used[i] || kind[i] == P_DROP) continue;
		if (!via_equiv) {
			snprintf(why, whylen, "parameter %d supplies no field", i);
			goto out;
		}
		if ((kind[i] == P_LOADED || kind[i] == P_VALUE) && init &&
		    plan->ndrops == OSLIFT_PLAN_SLOTS) {
			snprintf(why, whylen, "more arguments to destroy than a plan holds");
			goto out;
		}
		if (kind[i] == P_LOADED && init) {
			struct oslift_construct_drop *dr = &plan->drops[plan->ndrops];
			dr->word = (uint8_t)pword[i];
			dr->nregs = (uint8_t)lv[i].nregs;
			memcpy(dr->offsets, lv[i].offsets, sizeof dr->offsets);
			c->drop_metadata[plan->ndrops++] = lv[i].metadata;
			lv[i].metadata = NULL;
		}
		if (kind[i] == P_VALUE && init) {
			struct oslift_construct_drop *dr = &plan->drops[plan->ndrops++];
			dr->word = (uint8_t)pword[i];
			dr->type = (uint8_t)(words + key[pname[i]]);
		}
	}
	ok = 1;
out:
	free(built);
	free(d);
	return ok;
}

// Initialisers a type of this OS can be built from field by field, where nothing before claimed
// them.
void construct_plan(void) {
	constructs = calloc(nsyms ? nsyms : 1, sizeof *constructs);
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_CODE || syms[i].async_entry) continue;
		char why[256] = "";
		struct construct *c = &constructs[n_constructs];
		memset(c, 0, sizeof *c);
		if (!plan_one(syms[i].name, c, why, sizeof why)) {
			if (why[0] && (ends(syms[i].name, "fC") || ends(syms[i].name, "FZ")) &&
			    c->descriptor)
				fprintf(stderr, "   not built memberwise: %s\n      %s\n", syms[i].name, why);
			free(c->descriptor);
			continue;
		}
		c->sym = i;
		syms[i].kind = K_CONSTRUCT;
		syms[i].entry = n_constructs++;
		stats.n_construct++;
		fprintf(stderr, "   memberwise, %u field(s) of %s: %s\n", c->plan.nfields, c->descriptor,
		        syms[i].name);
	}
}

// ---- the kind ----

static const char *construct_outcome(const struct sym *s, const char **hazard) {
	(void)s;
	*hazard = NULL;
	return "memberwise";
}

static void construct_report(FILE *f, const struct sym *s) {
	fputs(", \"type\": ", f);
	put_json_string(f, constructs[s->entry].descriptor);
}

// Its name is its stub's, which it falls back on without the pack.
const struct kind kind_construct = { "memberwise initialiser", EXPORT_ADDR, IN_TEXT,
                                     always_names_itself, 0, construct_outcome, construct_report };

// ---- __TEXT: the thunks ----

#define THUNK_WORDS 17

// The stub, three instructions naming the symbol, then the thunk.
static uint64_t place_code(uint64_t at) {
	for (unsigned k = 0; k < n_constructs; k++) {
		struct sym *s = &syms[constructs[k].sym];
		s->tramp_addr = reserve(&at, 4, 12 + 4 * THUNK_WORDS);
		s->addr = s->tramp_addr + 12;
	}
	return at;
}

// stp/ldp of a register pair, 64-bit: signed offset, pre-index and post-index, imm7 in words.
static uint32_t stp_off(unsigned t1, unsigned t2, unsigned n, int off) {
	return 0xa9000000u | ((uint32_t)(off / 8) & 0x7f) << 15 | t2 << 10 | n << 5 | t1;
}

// The helper is called, not branched to, so the frame holding x0-x7 outlives it: oslift_construct
// reads them through x1. The caller's stack arguments are above the frame, where sp was at entry.
static void emit_code(void) {
	for (unsigned k = 0; k < n_constructs; k++) {
		const struct sym *s = &syms[constructs[k].sym];
		emit_at(s->tramp_addr);
		int64_t stub = (int64_t)s->tramp_addr, pc = (int64_t)s->addr;
		uint64_t plan = constructs[k].plan_at;
		uint32_t ins[3 + THUNK_WORDS];
		unsigned n = 0;
		ins[n++] = adrp(0, stub, (int64_t)s->name_at);
		ins[n++] = add_imm(0, 0, (unsigned)(s->name_at & 0xfff));
		ins[n++] = b_to(stub + 8, (int64_t)stub_ret_tail);
		ins[n++] = adrp(16, pc, (int64_t)helper_slot);
		ins[n++] = ldr_x(16, 16, (unsigned)(helper_slot & 0xfff));
		// cbz x16 back to the stub, while the pack has not filled the slot.
		ins[n++] = 0xb4000000u | (((uint32_t)((stub - (pc + 8)) >> 2) & 0x7ffff) << 5) | 16u;
		ins[n++] = 0xa9ba7bfdu;                           // stp x29, x30, [sp, #-96]!
		ins[n++] = 0x910003fdu;                           // mov x29, sp
		ins[n++] = stp_off(0, 1, 31, 16);
		ins[n++] = stp_off(2, 3, 31, 32);
		ins[n++] = stp_off(4, 5, 31, 48);
		ins[n++] = stp_off(6, 7, 31, 64);
		ins[n++] = adrp(0, pc + 4 * 9, (int64_t)plan);
		ins[n++] = add_imm(0, 0, (unsigned)(plan & 0xfff));
		ins[n++] = add_imm(1, 31, 16);                    // add x1, sp, #16: x0-x7
		ins[n++] = add_imm(2, 29, 96);                    // add x2, x29, #96: the stack arguments
		ins[n++] = mov_x(3, 8);                           // the result buffer
		ins[n++] = 0xd63f0200u;                           // blr x16
		ins[n++] = 0xa8c67bfdu;                           // ldp x29, x30, [sp], #96
		ins[n++] = 0xd65f03c0u;                           // ret
		put(ins, n * sizeof *ins);
	}
}

const struct piece construct_code = { "memberwise initialisers", IN_TEXT, place_code, emit_code };

// ---- __DATA: the helper's slot and the plans ----

static uint64_t place_plans(uint64_t at) {
	if (!n_constructs) return at;
	helper_slot = reserve(&at, 8, 8);
	bind_reserve(1, sizeof "oslift_construct");
	for (unsigned k = 0; k < n_constructs; k++) {
		constructs[k].plan_at = reserve(&at, 8, sizeof(struct oslift_construct_plan));
		bind_reserve(1, strlen(constructs[k].descriptor) + 1);
		for (unsigned d = 0; d < constructs[k].plan.ndrops; d++)
			if (constructs[k].drop_metadata[d])
				bind_reserve(1, strlen(constructs[k].drop_metadata[d]) + 1);
	}
	return at;
}

// Each plan as shim/layer_plan.h lays it out, its descriptor word and each loaded drop's metadata
// word zero until the binds fill them.
static void emit_plans(void) {
	if (!n_constructs) return;
	emit_at(helper_slot);
	uint64_t zero = 0;
	put(&zero, 8);
	add_bind(helper_slot, BIND_DLSYM, bind_str("oslift_construct"));
	for (unsigned k = 0; k < n_constructs; k++) {
		emit_at(constructs[k].plan_at);
		struct oslift_construct_plan p = constructs[k].plan;
		p.descriptor = NULL;
		put(&p, sizeof p);
		add_bind(constructs[k].plan_at, BIND_DLSYM, bind_str(constructs[k].descriptor));
		for (unsigned d = 0; d < p.ndrops; d++) {
			if (!constructs[k].drop_metadata[d]) continue;
			uint64_t word = constructs[k].plan_at + offsetof(struct oslift_construct_plan, drops) +
			                d * sizeof(struct oslift_construct_drop) +
			                offsetof(struct oslift_construct_drop, metadata);
			add_bind(word, BIND_DLSYM, bind_str(constructs[k].drop_metadata[d]));
		}
	}
}

const struct piece construct_plans = { "memberwise plans", IN_DATA, place_plans, emit_plans };

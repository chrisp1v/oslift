// Opaque results answered with `self`, or with the concrete type an older sibling returns.
//
// A protocol extension member that returns `some` of its own protocol -- View.gesture(_:),
// View.hoverEffect(_:isEnabled:) -- names its result through an opaque type descriptor, and a
// view's body type holding one is resolved through it: a zero word in its place fails the body, as
// it failed ChatGPT's login and conversation screens. So the descriptor is written here, in the
// shape swiftc gives one: an extension context for the protocol, an anonymous context with the
// member's generic signature, and the opaque type itself, `Self` its underlying type and a
// two-instruction accessor its conformance. The member, where the app imports it, copies self
// into the result. The pack still compiles the stand-ins whose body asks this OS for something --
// popover's and popoverCore's, from the SDK's own fallback branches (tools/fallbacks.py) -- and
// what the pack answers is left to it; this answers the rest.
//
// Which members return their own protocol only the SDK says, so that comes from tools/mkshim.py's
// table (--opaque-self), with what the compiler knew that the mangling does not say: where the
// member's Self metadata arrives, which its parameter types decide -- a Glass or a Double moves it,
// and past eight registers it is on the stack. The rest is read here.
//
// Only Self's requirement is written. The member's own may name a protocol this OS lacks, and
// they come after Self's in every argument list, so leaving them out moves nothing a caller or
// the accessor reads. Self's protocol itself may be one this OS lacks --
// MatchedTransitionSourceConfiguration, ControlWidgetConfiguration -- and then it is the layer's
// own descriptor (proto_written), the one its conformances of stand-ins name too.
//
// A protocol the SDK renamed is this OS's under its older name: TabContent's extension members are
// SelectableTabs' on 17.0, and their descriptors name SelectableTabs, found through the renames
// (mklayer_match.c).
//
// A member of a type this OS has, returning `some P` of a protocol the type conforms to --
// Image.widgetAccentedRenderingMode(_:) -> some View -- is a row of the table too, marked
// `concrete`: its descriptor is written as swiftc writes one for `{ self }` there, the type its
// underlying type and the type's own witness table for P, this OS's export, its conformance; and
// the member copies self with the type's value witnesses. Where self arrives the table says, as the
// SDK's declaration lowers it: a type resilient to the app is passed by address in x20, one it can
// load by value, which the member takes only when it is one register. The type's metadata comes
// from its access function, called from the member, rather than from an argument.
//
// And a member whose older sibling this OS exports with a concrete result -- 18's
// `TabContent.badge(_:) -> some TabContent` is 17.0's
// `SelectableTabs.badge(_:) -> _BadgedTabs<Self>` -- is that sibling: the member is an alias, the
// calling convention being the same for an opaque result and a generic one, both returned through
// x8, and the descriptor is written with the concrete type as its underlying type. Its conformance
// is the runtime's to look up: the pack's oslift_opaque_witness instantiates the type from the
// opaque type's arguments and asks swift_conformsToProtocol, which handles the conditional
// conformance a wrapper like _BadgedTabs has.
//
//   opaque-self      the descriptor, or the member that copies self into its result -- a
//                    protocol extension's or a type's own
//   opaque-concrete  the descriptor, or the member aliased to its older sibling
#include "mklayer.h"
#include "mklayer_arm64.h"
#include "abirewrite.h"
#include "../layer_plan.h"

#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>

struct opaque_proto {
	char *mangled;          // the protocol as a mangled context, "7SwiftUI4ViewP"
	char *context;          // the same, renamed to this OS's name where the SDK renamed it
	char *descriptor;       // its descriptor's symbol, "$s7SwiftUI4ViewMp"
	int layer_proto;        // the K_PROTO this layer writes it as, or -1 when the OS has it
	uint64_t ext_at, slot_at, name_at;
};

// What an opaque type descriptor's underlying type is.
enum opaque_how {
	OPAQUE_SELF,            // Self, of a protocol's extension
	OPAQUE_SIBLING,         // the concrete type an older sibling of this OS returns
	OPAQUE_TYPE,            // the type a member is of, itself
};

// How a member answered with self finds what it copies.
enum self_from {
	SELF_METADATA,          // a protocol extension's: self in x20, Self's metadata at reg or sp
	SELF_VALUE,             // a type's, loadable: self's one value in reg, its metadata from ma
	SELF_ADDRESS,           // a type's, resilient: self's address in x20, its metadata from ma
};

struct member {
	unsigned fn;
	enum self_from from;
	int reg;                // the register, or -1 for the stack at sp + sp
	unsigned sp;
	const char *type;       // a type's: its mangling, "7SwiftUI5ImageV"
	char *ma;               //   its metadata access function, "$s7SwiftUI5ImageVMa"
	uint64_t ma_slot_at;    //   the slot the bind fills with it
};

struct opaque {
	unsigned desc;          // the QOMQ symbol
	int fn;                 // the member, where the app imports it, or -1
	unsigned n;             // the member's own generic parameters
	unsigned proto;         // its protocol's index in opaque_protos
	enum opaque_how how;
	struct member member;   // where fn >= 0
	char *underlying;       // OPAQUE_SIBLING, OPAQUE_TYPE: the type, mangled
	char *under_desc;       // OPAQUE_SIBLING: its nominal type descriptor, for the witness plan's
	struct oslift_witness_plan plan;                                  // bind
	char *witness_table;    // OPAQUE_TYPE: the type's witness table for the protocol, this OS's
	uint64_t anon_at, wt_fn_at, param_at, wt_ref_at, under_at, plan_at, wt_slot_at;
};

// A member the app calls without importing its result's descriptor: the member alone.
struct lone_member {
	struct member member;
};

static struct opaque_proto opaque_protos[64];
static unsigned n_opaque_protos;
// The pack's oslift_opaque_witness, which every older sibling's accessor reaches.
static uint64_t witness_helper_slot;
// More generic parameters on one member than any SDK declares; a row past it is left alone.
#define OPAQUE_MAX_PARAMS 32
static struct opaque *opaques;
static unsigned n_opaques;
static struct lone_member *lone;
static unsigned n_lone;
// The `x` every requirement and underlying type is about.
static uint64_t opaque_x_at;
// A K_OPAQUE_FN's entry: its descriptor's index in opaques, or this bit and its index in lone.
#define LONE_ENTRY 0x80000000u

struct opaque_row {
	char *sym;
	unsigned n;
	char *self;             // where the member's Self metadata arrives, "x2" or "sp+16", or NULL;
	                        //   for a type's member where self itself does, "x1" or "x20"
	int concrete;           // a member of a type, not of a protocol's extension
};
static struct opaque_row *opaque_rows;
static unsigned n_opaque_rows;

static int cmp_row(const void *a, const void *b) {
	return strcmp(((const struct opaque_row *)a)->sym, ((const struct opaque_row *)b)->sym);
}

// tools/mkshim.py's table: a descriptor's symbol, its member's generic parameter count and where the
// member's Self metadata arrives, or `-` where the Mac could not place it, tab-separated; and for a
// member of a type, a fourth column, `concrete`, the third then saying where self arrives.
int opaque_read_table(const char *path) {
	FILE *f = fopen(path, "r");
	if (!f) return 0;
	char line[8192];
	unsigned cap = 0;
	while (fgets(line, sizeof line, f)) {
		char *tab = strchr(line, '\t');
		if (!tab) continue;
		*tab = 0;
		if (n_opaque_rows == cap) {
			cap = cap ? cap * 2 : 256;
			opaque_rows = realloc(opaque_rows, cap * sizeof *opaque_rows);
		}
		struct opaque_row *r = &opaque_rows[n_opaque_rows++];
		char *self, *kind;
		r->sym = strdup(line);
		r->n = (unsigned)strtoul(tab + 1, &self, 10);
		self += strspn(self, "\t");
		kind = self + strcspn(self, "\t\r\n");
		r->concrete = *kind == '\t' && !strncmp(kind + 1, "concrete", 8);
		*kind = 0;
		r->self = *self && strcmp(self, "-") ? strdup(self) : NULL;
	}
	fclose(f);
	qsort(opaque_rows, n_opaque_rows, sizeof *opaque_rows, cmp_row);
	return 1;
}

static const struct opaque_row *opaque_row_of(const char *sym) {
	struct opaque_row key = { .sym = (char *)sym };
	return n_opaque_rows ? bsearch(&key, opaque_rows, n_opaque_rows, sizeof *opaque_rows, cmp_row)
	                     : NULL;
}

// Where the identifier at p ends, read as the demangler reads one: a length and that many
// characters, or `0` and then word substitutions -- lowercase letters, an uppercase one for the
// last, a further `0` ending the identifier there -- around length-prefixed parts. NULL where p
// does not start one. `_Translation_SwiftUI` after `SwiftUI` is `013_Translation_aB0`.
static const char *identifier_end(const char *p) {
	if (*p < '0' || *p > '9') return NULL;
	int words = *p == '0';
	if (words && *++p == '0') return NULL;            // punycode, which no module name needs
	do {
		while (words && ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z'))) {
			if (*p >= 'A' && *p <= 'Z') words = 0;
			p++;
		}
		if (*p == '0') return p + 1;
		if (*p < '1' || *p > '9') return NULL;
		char *end;
		unsigned long n = strtoul(p, &end, 10);
		if (strnlen(end, n) < n) return NULL;
		p = end + n;
	} while (words);
	return p;
}

// The protocol whose extension a member is in, as a mangled context: `$s7SwiftUI4ViewPAAE...` is
// View's extension in its own module, `...P15ImagePlaygroundE...` one written in another, and
// `...P013_Translation_aB0E...` one in a module whose name repeats words of the protocol's. Every
// identifier before the marker is skipped as a whole, so a P inside one is not taken for it.
static int extension_protocol(const char *sym, char *mangled, size_t cap) {
	const char *body = strstr(sym, "$s");
	if (!body) return 0;
	body += 2;
	for (const char *p = body; *p;) {
		const char *end = identifier_end(p);
		if (end) {
			p = end;
			continue;
		}
		if (*p == 'P') {
			const char *q = p + 1, *module = identifier_end(q);
			if ((q[0] == 'A' && q[1] == 'A' && q[2] == 'E') || (module && *module == 'E'))
				return snprintf(mangled, cap, "%.*sP", (int)(p - body), body) < (int)cap;
		}
		p++;                                   // a substitution or an operator
	}
	return 0;
}

// The type a member of a type is in, as a mangling, into `out`: the module, then each type it is
// nested in and the type itself, an identifier and V, C or O each -- `7SwiftUI5ImageV` for
// `$s7SwiftUI5ImageV9WidgetKitE27widgetAccented...` and for a member declared with the type. What
// comes after the last of them is the member's name, or the module an extension was written in.
// 0 for a type spelled any other way, through a substitution or the standard library's names.
static int type_context(const char *sym, char *out, size_t cap) {
	const char *body = strstr(sym, "$s");
	if (!body) return 0;
	body += 2;
	const char *p = identifier_end(body), *end = NULL;
	while (p) {
		const char *q = identifier_end(p);
		if (!q || (*q != 'V' && *q != 'C' && *q != 'O')) break;
		end = q + 1;
		p = end;
	}
	return end && snprintf(out, cap, "%.*s", (int)(end - body), body) < (int)cap;
}

// The opaque_protos entry for `mangled`, added on first use; -1 when neither this OS nor this
// layer has the protocol's descriptor for the requirement to name.
static int opaque_proto_of(const char *mangled) {
	for (unsigned k = 0; k < n_opaque_protos; k++)
		if (!strcmp(opaque_protos[k].mangled, mangled)) return (int)k;
	if (n_opaque_protos == sizeof opaque_protos / sizeof *opaque_protos) {
		fprintf(stderr, "   more than %zu protocols answered with self; %s is not\n",
		        sizeof opaque_protos / sizeof *opaque_protos, mangled);
		return -1;
	}
	char desc[600], under[608], renamed[512];
	snprintf(desc, sizeof desc, "$s%.*sMp", (int)(strlen(mangled) - 1), mangled);
	snprintf(under, sizeof under, "_%s", desc);
	int layer = find_sym(under);
	if (layer >= 0 && syms[layer].kind != K_PROTO) layer = -1;
	const char *context = mangled;
	if (layer < 0 && !os_sym(desc)) {
		// The protocol under the name this OS has, where the SDK renamed it: its module and its
		// one identifier, the latter renamed.
		char *module, *ident;
		unsigned long ml = strtoul(mangled, &module, 10), il = 0;
		const char *to = NULL;
		if (ml && strnlen(module, ml) == ml) {
			il = strtoul(module + ml, &ident, 10);
			if (il && strnlen(ident, il) == il && !strcmp(ident + il, "P"))
				to = match_rename(ident, il);
		}
		if (to) {
			snprintf(renamed, sizeof renamed, "%lu%.*s%zu%sP", ml, (int)ml, module, strlen(to), to);
			snprintf(desc, sizeof desc, "$s%.*sMp", (int)(strlen(renamed) - 1), renamed);
			if (!os_sym(desc)) return -1;
			context = renamed;
		} else {
			// A protocol this OS lacks under any name -- MatchedTransitionSourceConfiguration --
			// is the layer's own descriptor, the one a stand-in's conformance to it names too, or
			// the requirement would have nothing to point at. Without requirements where the app
			// imports none: a requirement Self's table is read for is reached through the table
			// the app passes, never through the descriptor.
			char *text = demangle_sym(desc);
			layer = text ? proto_written(text, under) : -1;
			free(text);
			if (layer < 0) return -1;
		}
	}
	struct opaque_proto *p = &opaque_protos[n_opaque_protos];
	// Keyed by the app's spelling, written with this OS's.
	p->mangled = strdup(mangled);
	p->context = strdup(context);
	p->descriptor = strdup(desc);
	p->layer_proto = layer;
	return (int)n_opaque_protos++;
}

// The register a member's Self metadata arrives in: the first after its formal parameters, as
// swiftc lowers a protocol extension method -- the result buffer in x8 and self in x20 take none
// of them. -1 when the signature is one abirewrite.c will not count.
static int self_register(const char *fn) {
	char *dn = demangle_sym(fn);
	struct abi_signature *sig = calloc(1, sizeof *sig);
	int r = -1;
	if (dn && sig && abirewrite_signature(fn, dn, sig) && !sig->async && !sig->thunk &&
	    sig->iso < 0 && sig->indirect == 1 && sig->formal - 1 <= 7)
		r = sig->formal - 1;
	free(dn);
	free(sig);
	return r;
}

// Where the table says a member's Self metadata arrives: "x2", a register, or "sp+16", the stack
// as the member is entered, the Mac having read it off the member's lowered signature. 0 when it
// says nothing this can load from.
static int self_location(const char *at, int *reg, unsigned *sp) {
	char *end;
	if (at[0] == 'x') {
		unsigned long r = strtoul(at + 1, &end, 10);
		if (end == at + 1 || *end || r > 7) return 0;
		*reg = (int)r;
		*sp = 0;
		return 1;
	}
	if (!strncmp(at, "sp+", 3)) {
		unsigned long off = strtoul(at + 3, &end, 10);
		if (end == at + 3 || *end || off % 8 || off > 8 * 4095) return 0;
		*reg = -1;
		*sp = (unsigned)off;
		return 1;
	}
	return 0;
}

// The mangling of the opaque type's own parameter: index 0 at the depth past the member's
// signature -- depth 1, qd__, for a member declaring no generic parameters of its own, and depth
// 2, qd0__, for one declaring any number, as swiftc spells it (17.0's alert<A, B> has qd0__). In
// `qd` the first index is the depth less one, so qd1__ would be depth 3. A type's member has no
// Self: its own parameters are depth 0, and the opaque type's is the first past them, `qd__`, or
// `x` where it declares none and is the only one.
static void opaque_param(const struct opaque *o, char *out, size_t cap) {
	if (o->how == OPAQUE_TYPE) snprintf(out, cap, "%s", o->n ? "qd__" : "x");
	else snprintf(out, cap, "%s", o->n ? "qd0__" : "qd__");
}

// A requirement's protocol: the OS's through its bind slot, an indirect reference, or this
// layer's own descriptor directly.
static int32_t opaque_proto_ref(const struct opaque_proto *p, uint64_t field) {
	if (p->layer_proto >= 0)
		return (int32_t)((int64_t)syms[p->layer_proto].addr - (int64_t)field);
	return (int32_t)(((int64_t)p->slot_at - (int64_t)field) | 1);
}

// The opaque type's argument a generic parameter of the member's text is: Self ("A") first, then
// the member's own, which the demangler names at depth 1 ("A1", "B1"); -1 for anything else.
static int opaque_arg(const char *t, size_t n) {
	if (n == 1 && t[0] == 'A') return 0;
	if (n == 2 && t[0] >= 'A' && t[0] <= 'Z' && t[1] == '1') return 1 + (t[0] - 'A');
	return -1;
}

// An opaque result an older sibling of this OS answers with a concrete type: a protocol extension
// member whose text, renamed to this OS's names, is an export's up to the result, where the
// export's result is a generic struct of this OS applied to the member's parameters. Exactly one
// such export, or none is taken.
static void plan_concrete(unsigned i) {
	char mangled[512], fn[8192], prefix[512];
	size_t ln = strlen(syms[i].name) - 4;
	snprintf(fn, sizeof fn, "%.*s", (int)ln, syms[i].name);
	// A property's older sibling would be a getter whose result type is in its name; none is
	// measured, so only functions.
	if (ends(fn, "vp") || !extension_protocol(syms[i].name, mangled, sizeof mangled)) return;
	char *d = demangle_sym(fn);
	char *t = d ? match_transform(d, NULL) : NULL;
	size_t tl = t ? strlen(t) : 0;
	const struct export_list *list = NULL;
	if (tl > 8 && !strcmp(t + tl - 8, " -> some") && match_context_prefix(fn, prefix, sizeof prefix))
		list = match_exports(prefix);
	int found = -1, matches = 0;
	for (unsigned k = 0; list && k < list->n; k++) {
		const char *ct = list->texts[k];
		if (!ct || strncmp(ct, t, tl - 4) || !ct[tl - 4] || !strncmp(ct + tl - 4, "some", 4))
			continue;
		found = (int)k;
		matches++;
	}
	char *under = NULL, *udesc = NULL;
	struct oslift_witness_plan plan = {0};
	if (matches == 1) {
		const char *result = list->texts[found] + tl - 4;
		size_t lt = strcspn(result, "<"), rl = strlen(result);
		char base[512];
		snprintf(base, sizeof base, "%.*s", (int)lt, result);
		under = match_mangle_type(result);
		udesc = result[lt] && result[rl - 1] == '>' ? match_descriptor(base, 0) : NULL;
		const uint32_t *td = udesc ? os_sym(udesc) : NULL;
		const uint16_t *gh = td && (td[0] & 0x1f) == 17 && (td[0] & 0x80)
		                   ? (const uint16_t *)(td + 9) : NULL;
		// Its key arguments are its parameters, each one of the member's.
		int ok = under && gh && !gh[1] && gh[2] == gh[0] && gh[0] <= OSLIFT_PLAN_SLOTS;
		size_t a = lt + 1;
		int depth = 0;
		unsigned nargs = 0;
		for (size_t c = lt + 1; ok && c < rl; c++) {
			if (result[c] == '<') depth++;
			else if (result[c] == '>' && result[c - 1] != '-' && c != rl - 1) depth--;
			if (c == rl - 1 || (!depth && result[c] == ',' && result[c + 1] == ' ')) {
				int arg = opaque_arg(result + a, c - a);
				if (arg < 0 || nargs == OSLIFT_PLAN_SLOTS) ok = 0;
				else plan.args[nargs++] = (uint8_t)arg;
				a = c + 2;
			}
		}
		if (!ok || nargs != gh[0]) {
			fprintf(stderr, "   older sibling's result is not one this can name: %s\n      %s\n",
			        fn, result);
			free(under);
			free(udesc);
			under = udesc = NULL;
		}
		plan.nargs = (uint8_t)nargs;
	}
	// The protocol is registered only now: an entry is an extension context and a slot in the
	// layer whether or not a descriptor names it.
	int proto = under ? opaque_proto_of(mangled) : -1;
	if (under && proto < 0) {
		free(under);
		free(udesc);
		under = NULL;
	}
	if (under) {
		struct opaque *o = &opaques[n_opaques];
		o->desc = i;
		o->n = 0;
		o->proto = (unsigned)proto;
		o->fn = -1;
		o->how = OPAQUE_SIBLING;
		o->underlying = under;
		o->under_desc = udesc;
		o->plan = plan;
		syms[i].kind = K_OPAQUE;
		syms[i].entry = n_opaques++;
		stats.n_opaques++;
		stats.n_opaque_concrete++;
		// The member, where the app imports it, is the sibling itself.
		int j = find_sym(fn);
		if (j >= 0 && syms[j].kind == K_CODE && !syms[j].async_entry) {
			unsigned ord = lib_ordinal(list->library);
			if (ord) {
				syms[j].kind = K_ALIAS;
				syms[j].target = strdup(list->names[found]);
				syms[j].ordinal = ord;
				syms[j].edited = 1;
				syms[j].alias_via = ALIAS_VIA_CONCRETE;
				stats.n_alias++;
			}
		}
		fprintf(stderr, "   opaque result answered by its older sibling: %s\n      -> %s\n", fn,
		        list->names[found]);
	}
	free(d);
	free(t);
}

// Where the member at j gets its Self metadata, from its row or counted here; 0 when it is not in
// the gap as a plain stub or neither can say.
static int member_self(int j, int getter, const struct opaque_row *row, struct member *m) {
	if (j < 0 || syms[j].kind != K_CODE || syms[j].async_entry) return 0;
	*m = (struct member){ .fn = (unsigned)j, .from = SELF_METADATA };
	if (row->self) return self_location(row->self, &m->reg, &m->sp);
	m->reg = getter ? 0 : self_register(syms[j].name);
	if (m->reg < 0)
		fprintf(stderr, "   opaque member left a stub: the table does not say where its Self "
		        "metadata arrives and its parameters are not ones this counts: %s\n",
		        syms[j].name);
	return m->reg >= 0;
}

// What a type's member answered with self needs of this OS: the type, which its mangling names and
// this OS has a descriptor for that is not generic; the one protocol its result conforms to, which
// opaque-protocols.txt names and this OS has; the type's own witness table for it, which this OS
// exports; and its metadata access function. The witness table is found among the type's exports
// by the demangler's name for it -- "protocol witness table for SwiftUI.Image : SwiftUI.View in
// SwiftUI" -- since its mangling abbreviates what repeats. NULL with *why set where any is wanting.
struct type_self {
	char type[512];
	char proto[512];        // the protocol as a mangled context, "7SwiftUI4ViewP"
	char *witness_table;
};

static int type_self_of(const char *sym, struct type_self *t, const char **why) {
	char mn[600], *tt = NULL, *pt = NULL;
	unsigned np = 0;
	const char *const *ps = donor_result_protocols(sym, &np);
	t->witness_table = NULL;
	if (!type_context(sym, t->type, sizeof t->type)) {
		*why = "its type is not spelled in the mangling as a module and a nominal type";
		return 0;
	}
	snprintf(mn, sizeof mn, "$s%sMn", t->type);
	const uint32_t *td = os_sym(mn);
	if (!td) {
		*why = "this OS has no such type";
		return 0;
	}
	if (td[0] & 0x80) {
		*why = "its type is generic, which the table takes no member of";
		return 0;
	}
	if (!ps || np != 1 || strncmp(ps[0], "$s", 2) || !ends(ps[0], "Mp")) {
		*why = "opaque-protocols.txt names no one protocol its result conforms to";
		return 0;
	}
	if (!os_sym(ps[0])) {
		*why = "this OS has no protocol its result conforms to";
		return 0;
	}
	snprintf(t->proto, sizeof t->proto, "%.*sP", (int)(strlen(ps[0]) - 4), ps[0] + 2);
	tt = demangle_sym(mn);
	pt = demangle_sym(ps[0]);
	static const char tpfx[] = "nominal type descriptor for ", ppfx[] = "protocol descriptor for ";
	char prefix[600], want[1200];
	snprintf(prefix, sizeof prefix, "_$s%s", t->type);
	const struct export_list *list = match_exports(prefix);
	if (tt && pt && !strncmp(tt, tpfx, sizeof tpfx - 1) && !strncmp(pt, ppfx, sizeof ppfx - 1)) {
		snprintf(want, sizeof want, "protocol witness table for %s : %s in ", tt + sizeof tpfx - 1,
		         pt + sizeof ppfx - 1);
		for (unsigned k = 0; list && k < list->n && !t->witness_table; k++)
			if (ends(list->names[k], "WP") && list->texts[k] &&
			    !strncmp(list->texts[k], want, strlen(want)) &&
			    os_sym(list->names[k] + 1))
				t->witness_table = strdup(list->names[k] + 1);
	}
	free(tt);
	free(pt);
	if (!t->witness_table) *why = "this OS exports no witness table of its type for that protocol";
	return t->witness_table != NULL;
}

// Where a type's member finds self, from its row: "x20", its address, or "x0".."x7", its one value;
// and its type's metadata access function. 0 with *why set where the member cannot be written.
static int member_type_self(int j, const struct opaque_row *row, const char *type,
                            struct member *m, const char **why) {
	char ma[600], *end;
	if (j < 0 || syms[j].kind != K_CODE) return 0;
	if (syms[j].async_entry) {
		*why = "it is an async function";
		return 0;
	}
	*m = (struct member){ .fn = (unsigned)j, .type = type };
	snprintf(ma, sizeof ma, "$s%sMa", type);
	if (!row->self) {
		*why = "the table does not say where self arrives";
		return 0;
	}
	unsigned long r = row->self[0] == 'x' ? strtoul(row->self + 1, &end, 10) : 99;
	if (row->self[0] != 'x' || end == row->self + 1 || *end || (r > 7 && r != 20)) {
		*why = "self arrives where this does not copy it from";
		return 0;
	}
	if (!os_sym(ma)) {
		*why = "this OS exports no metadata access function for its type";
		return 0;
	}
	m->from = r == 20 ? SELF_ADDRESS : SELF_VALUE;
	m->reg = (int)r;
	m->ma = strdup(ma);
	return 1;
}

// A row for a member of a type: its descriptor with the type as its underlying type, and the
// member where the app imports it. Each refusal says why in the log.
static void plan_type_row(unsigned i, const struct opaque_row *row) {
	struct type_self t = {0};
	const char *why = NULL;
	int proto = -1;
	if (row->n > OPAQUE_MAX_PARAMS) why = "it declares more generic parameters than this writes";
	else if (type_self_of(syms[i].name, &t, &why) && (proto = opaque_proto_of(t.proto)) < 0)
		why = "its protocol has no descriptor here to name";
	if (why) {
		fprintf(stderr, "   opaque result of a type's member not answered with self: %s\n"
		        "      %s\n", syms[i].name, why);
		free(t.witness_table);
		return;
	}
	struct opaque *o = &opaques[n_opaques];
	*o = (struct opaque){ .desc = i, .fn = -1, .n = row->n, .proto = (unsigned)proto,
	                      .how = OPAQUE_TYPE, .underlying = strdup(t.type),
	                      .witness_table = t.witness_table };
	syms[i].kind = K_OPAQUE;
	syms[i].entry = n_opaques++;
	stats.n_opaques++;
	stats.n_opaque_typed++;
	char fn[8192];
	snprintf(fn, sizeof fn, "%.*s", (int)(strlen(syms[i].name) - 4), syms[i].name);
	int j = find_sym(fn);
	if (j < 0) return;
	if (!member_type_self(j, row, o->underlying, &o->member, &why)) {
		if (why)
			fprintf(stderr, "   opaque member of a type left a stub: %s\n      %s\n", fn, why);
		return;
	}
	syms[j].kind = K_OPAQUE_FN;
	syms[j].entry = (unsigned)(o - opaques);
	o->fn = j;
	stats.n_opaque_fn++;
}

// Opaque results answered with self, where the table says the member returns its own
// protocol and the requirement has a descriptor to name, or is a member of a type answered with
// the type's own self. The member is taken with it when it is in the gap as a plain stub and
// where self and its metadata are is known -- from the table, or for a protocol's extension
// counted here; otherwise the descriptor alone is written, which is what a type name holding it
// needs.
void opaque_plan(void) {
	opaques = calloc(nsyms ? nsyms : 1, sizeof *opaques);
	lone = calloc(nsyms ? nsyms : 1, sizeof *lone);
	// An older sibling's concrete result first: it is what the member does on this OS, where self
	// is only a type that satisfies the signature -- TabContent.badge answered with self would
	// draw no badge.
	for (unsigned i = 0; i < nsyms; i++)
		if (syms[i].kind == K_DATA && ends(syms[i].name, "QOMQ")) plan_concrete(i);
	for (unsigned i = 0; n_opaque_rows && i < nsyms; i++) {
		if (syms[i].kind != K_DATA || !ends(syms[i].name, "QOMQ")) continue;
		const struct opaque_row *row = opaque_row_of(syms[i].name);
		if (!row) continue;
		if (row->concrete) {
			plan_type_row(i, row);
			continue;
		}
		char mangled[512];
		if (row->n > OPAQUE_MAX_PARAMS || !extension_protocol(syms[i].name, mangled, sizeof mangled))
			continue;
		int proto = opaque_proto_of(mangled);
		if (proto < 0) {
			fprintf(stderr, "   opaque result not answered with self: no descriptor here for "
			        "the protocol %s it is of: %s\n", mangled, syms[i].name);
			continue;
		}
		struct opaque *o = &opaques[n_opaques];
		o->desc = i;
		o->n = row->n;
		o->proto = (unsigned)proto;
		o->fn = -1;
		o->how = OPAQUE_SELF;
		syms[i].kind = K_OPAQUE;
		syms[i].entry = n_opaques++;
		stats.n_opaques++;
		// A property's opaque type is named for the property (vp); what the app calls is its
		// getter (vg), which takes no formal parameters.
		char fn[8192];
		size_t ln = strlen(syms[i].name) - 4;
		snprintf(fn, sizeof fn, "%.*s", (int)ln, syms[i].name);
		int getter = ends(fn, "vp");
		if (getter) fn[ln - 1] = 'g';
		int j = find_sym(fn);
		if (!member_self(j, getter, row, &o->member)) continue;
		syms[j].kind = K_OPAQUE_FN;
		syms[j].entry = (unsigned)(o - opaques);
		o->fn = j;
		stats.n_opaque_fn++;
	}
	// A member whose result the app never names in a type imports no descriptor -- every popover
	// overload ChatGPT calls -- and is written all the same, its code reading nothing of one.
	for (unsigned j = 0; n_opaque_rows && j < nsyms; j++) {
		if (syms[j].kind != K_CODE) continue;
		char desc[8192];
		size_t ln = strlen(syms[j].name);
		snprintf(desc, sizeof desc, "%sQOMQ", syms[j].name);
		int getter = ends(syms[j].name, "vg");
		if (getter) desc[ln - 1] = 'p';
		const struct opaque_row *row = opaque_row_of(desc);
		if (!row) continue;
		struct lone_member *l = &lone[n_lone];
		if (row->concrete) {
			struct type_self t = {0};
			const char *why = "it is not a plain stub here";
			int ok = type_self_of(desc, &t, &why) &&
			         member_type_self((int)j, row, t.type, &l->member, &why);
			if (ok) l->member.type = strdup(t.type);
			free(t.witness_table);
			if (!ok) {
				fprintf(stderr, "   opaque member of a type left a stub: %s\n      %s\n",
				        syms[j].name, why);
				continue;
			}
		} else if (!member_self((int)j, getter, row, &l->member)) {
			continue;
		}
		syms[j].kind = K_OPAQUE_FN;
		syms[j].entry = LONE_ENTRY | n_lone++;
		stats.n_opaque_fn++;
	}
}

// ---- the kinds ----

static const struct member *member_of(const struct sym *s) {
	if (s->entry & LONE_ENTRY) return &lone[s->entry & ~LONE_ENTRY].member;
	return &opaques[s->entry].member;
}

static const char *opaque_outcome(const struct sym *s, const char **hazard) {
	*hazard = NULL;
	return s->kind == K_OPAQUE && opaques[s->entry].how == OPAQUE_SIBLING ? "opaque-concrete"
	                                                                     : "opaque-self";
}

// What a check of the layer needs to call a member or resolve a descriptor as an app does: where
// a member finds Self's metadata, or self's value or address and its type; a descriptor's
// protocol, how many parameters its member declares, and the type underlying it where it is not
// Self.
static void opaque_report(FILE *f, const struct sym *s) {
	if (s->kind == K_OPAQUE) {
		const struct opaque *o = &opaques[s->entry];
		fprintf(f, ", \"params\": %u, \"protocol\": ", o->n);
		put_json_string(f, opaque_protos[o->proto].descriptor);
		if (o->how == OPAQUE_TYPE) {
			fputs(", \"type\": ", f);
			put_json_string(f, o->underlying);
		}
		return;
	}
	const struct member *m = member_of(s);
	char at[32];
	if (m->reg >= 0) snprintf(at, sizeof at, "x%d", m->reg);
	else snprintf(at, sizeof at, "sp+%u", m->sp);
	static const char *const key[] = { "metadata", "value", "address" };
	fprintf(f, ", \"%s\": \"%s\"", key[m->from], at);
	if (m->from != SELF_METADATA) {
		fputs(", \"type\": ", f);
		put_json_string(f, m->type);
	}
}

const struct kind kind_opaque = { "opaque type descriptor", EXPORT_ADDR, IN_DATA, NULL, 1,
                                  opaque_outcome, opaque_report };
const struct kind kind_opaque_fn = { "opaque member", EXPORT_ADDR, IN_TEXT, NULL, 0,
                                     opaque_outcome, opaque_report };

// ---- __TEXT: the members and the conformance accessors ----

// A member that copies a protocol extension's self is six instructions, one that copies a type's
// sixteen.
static uint64_t member_size(const struct member *m) {
	return m->from == SELF_METADATA ? 24 : 64;
}

// An opaque member's body, copying self into the result, and the accessor its descriptor names
// for Self's conformance -- two instructions, or for an older sibling's type the eight that hand
// the opaque type's arguments and the plan to the pack's helper, or for a type's own self the three
// that load its witness table. The members the app imports without a descriptor come after.
static uint64_t place_code(uint64_t at) {
	static const uint64_t accessor[] = { [OPAQUE_SELF] = 8, [OPAQUE_SIBLING] = 32,
	                                     [OPAQUE_TYPE] = 12 };
	for (unsigned k = 0; k < n_opaques; k++) {
		if (opaques[k].fn >= 0)
			syms[opaques[k].fn].addr = reserve(&at, 4, member_size(&opaques[k].member));
		opaques[k].wt_fn_at = reserve(&at, 4, accessor[opaques[k].how]);
	}
	for (unsigned k = 0; k < n_lone; k++)
		syms[lone[k].member.fn].addr = reserve(&at, 4, member_size(&lone[k].member));
	return at;
}

// An opaque member returns self. A protocol extension's: Self's initializeWithCopy, the third
// value witness, from self (x20) into the result (x8), as swiftc compiles `{ self }`. Self's
// metadata is read and moved to x2 before x0 and x1 are written, since it can arrive in either;
// from the stack it is loaded straight into x2, nothing having moved sp.
//
// A type's: the same witness of the type's metadata, which its access function gives, so the
// result buffer and self are kept in a frame across that call -- self's one value stored there and
// copied from its slot, or its address, in x20, copied from.
static void put_member(const struct member *m) {
	if (m->from == SELF_METADATA) {
		unsigned r = m->reg >= 0 ? (unsigned)m->reg : 2;
		uint32_t ins[6] = {
		    0xf85f8000u | (r << 5) | 9u,                  // ldur x9, [xr, #-8]
		    mov_x(2, r),
		    mov_x(0, 8),
		    mov_x(1, 20),
		    ldr_x(16, 9, 16),
		    br_x(16) };
		if (m->reg < 0) {
			ins[0] = ldr_x(2, 31, m->sp);                 // ldr x2, [sp, #sp]
			ins[1] = 0xf85f8000u | (2u << 5) | 9u;        // ldur x9, [x2, #-8]
		}
		put(ins, sizeof ins);
		return;
	}
	int64_t pc = (int64_t)syms[m->fn].addr;
	uint64_t slot = m->ma_slot_at;
	uint32_t ins[16] = {
	    0xa9be7bfdu,                                      // stp x29, x30, [sp, #-32]!
	    0x910003fdu,                                      // mov x29, sp
	    str_x(8, 31, 16),                                 // the result buffer
	    str_x((unsigned)m->reg, 31, 24),                  // self, or its address
	    adrp(16, pc + 16, (int64_t)slot),
	    ldr_x(16, 16, (unsigned)(slot & 0xfff)),
	    movz_x(0, 0, 0),                                  // a complete metadata, blocking
	    blr_x(16),
	    ldur_x(9, 0, -8),                                 // its value witnesses
	    mov_x(2, 0),
	    ldr_x(0, 31, 16),
	    m->from == SELF_VALUE ? add_imm(1, 31, 24) : ldr_x(1, 31, 24),
	    ldr_x(16, 9, 16),                                 // initializeWithCopy
	    blr_x(16),
	    0xa8c27bfdu,                                      // ldp x29, x30, [sp], #32
	    0xd65f03c0u };                                    // ret
	put(ins, sizeof ins);
}

// Then the conformance accessor: Self's witness table is the key argument after the member's
// generic parameters, Self's own requirement being first. A type's is its own, a constant.
static void emit_code(void) {
	for (unsigned k = 0; k < n_opaques; k++) {
		const struct opaque *o = &opaques[k];
		if (o->fn >= 0) {
			emit_at(syms[o->fn].addr);
			put_member(&o->member);
		}
		emit_at(o->wt_fn_at);
		int64_t pc = (int64_t)o->wt_fn_at;
		if (o->how == OPAQUE_SIBLING) {
			// x0, the opaque type's arguments, goes on to the helper as they came; a pack that has
			// not filled the slot gets a null witness table back.
			uint64_t slot = witness_helper_slot, plan = o->plan_at;
			uint32_t ins[8] = {
			    adrp(16, pc, (int64_t)slot),
			    ldr_x(16, 16, (unsigned)(slot & 0xfff)),
			    0xb4000000u | (4u << 5) | 16u,                // cbz x16, the movz
			    adrp(1, pc + 12, (int64_t)plan),
			    add_imm(1, 1, (unsigned)(plan & 0xfff)),
			    br_x(16),
			    0xd2800000u,                                  // movz x0, #0
			    0xd65f03c0u };                                // ret
			put(ins, sizeof ins);
		} else if (o->how == OPAQUE_TYPE) {
			uint32_t ins[3] = {
			    adrp(0, pc, (int64_t)o->wt_slot_at),
			    ldr_x(0, 0, (unsigned)(o->wt_slot_at & 0xfff)),
			    0xd65f03c0u };                                // ret
			put(ins, sizeof ins);
		} else {
			uint32_t wt[2] = { ldr_x(0, 0, 8 * (1 + o->n)), 0xd65f03c0u };   // ret
			put(wt, sizeof wt);
		}
	}
	for (unsigned k = 0; k < n_lone; k++) {
		emit_at(syms[lone[k].member.fn].addr);
		put_member(&lone[k].member);
	}
}

const struct piece opaque_code = { "opaque members and accessors", IN_TEXT, place_code,
                                   emit_code };

// ---- __TEXT,__cstring: the mangled names they point at ----

// Each protocol as an extended context, the `x` every requirement and underlying type is about,
// and per descriptor its own parameter and the reference to its conformance accessor -- 0xff,
// 0x09, a 32-bit offset, a nul.
static uint64_t place_names(uint64_t at) {
	if (!n_opaques) return at;
	for (unsigned k = 0; k < n_opaque_protos; k++)
		opaque_protos[k].name_at = reserve(&at, 1, strlen(opaque_protos[k].context) + 1);
	opaque_x_at = reserve(&at, 1, 2);
	for (unsigned k = 0; k < n_opaques; k++) {
		char param[32];
		opaque_param(&opaques[k], param, sizeof param);
		opaques[k].param_at = reserve(&at, 1, strlen(param) + 1);
		opaques[k].wt_ref_at = reserve(&at, 1, 7);
		if (opaques[k].underlying)
			opaques[k].under_at = reserve(&at, 1, strlen(opaques[k].underlying) + 1);
	}
	return at;
}

static void emit_names(void) {
	if (!n_opaques) return;
	for (unsigned k = 0; k < n_opaque_protos; k++) {
		emit_at(opaque_protos[k].name_at);
		put(opaque_protos[k].context, strlen(opaque_protos[k].context) + 1);
	}
	emit_at(opaque_x_at);
	put("x", 2);
	for (unsigned k = 0; k < n_opaques; k++) {
		char param[32];
		opaque_param(&opaques[k], param, sizeof param);
		emit_at(opaques[k].param_at);
		put(param, strlen(param) + 1);
		emit_at(opaques[k].wt_ref_at);
		unsigned char ref[7] = { 0xff, 0x09 };
		int32_t rel = (int32_t)((int64_t)opaques[k].wt_fn_at - (int64_t)(opaques[k].wt_ref_at + 2));
		memcpy(ref + 2, &rel, sizeof rel);
		put(ref, sizeof ref);
		if (opaques[k].underlying) {
			emit_at(opaques[k].under_at);
			put(opaques[k].underlying, strlen(opaques[k].underlying) + 1);
		}
	}
}

const struct piece opaque_names = { "opaque mangled names", IN_CSTRING, place_names,
                                    emit_names };

// ---- __DATA: the context descriptors ----

// The records a descriptor has before its underlying type: the anonymous context, where it has one
// -- not a type's member with no generic parameters, whose parent is the module, as swiftc writes
// it -- and its requirements, two for Self's and its own parameter's, one for a type's.
static int has_anon(const struct opaque *o) {
	return o->how != OPAQUE_TYPE || o->n;
}

static unsigned opaque_reqs(const struct opaque *o) {
	return o->how == OPAQUE_TYPE ? 1 : 2;
}

// The parameters of the member's context: Self and its own, or for a type's member its own.
static unsigned anon_params(const struct opaque *o) {
	return (o->how == OPAQUE_TYPE ? 0 : 1) + o->n;
}

// Per protocol its bind slot, where the OS has the descriptor, and its extension context; per
// member the anonymous context and the opaque type descriptor. Each is its context fields and
// generic header -- 16 bytes, 20 for the extension's extended-context name -- a byte per generic
// parameter padded to a word, 12 per requirement, and for the descriptor its two
// underlying-type references. After them, the slots the binds fill: a type's witness table and
// metadata access function.
static uint64_t place_records(uint64_t at) {
	for (unsigned k = 0; k < n_opaque_protos; k++) {
		struct opaque_proto *p = &opaque_protos[k];
		if (p->layer_proto < 0) {
			p->slot_at = reserve(&at, 8, 8);
			bind_reserve(1, strlen(p->descriptor) + 1);
		}
		p->ext_at = reserve(&at, 8, 20 + 4 + 12);
	}
	for (unsigned k = 0; k < n_opaques; k++) {
		struct opaque *o = &opaques[k];
		unsigned np = anon_params(o), nq = np + 1;
		if (has_anon(o))
			o->anon_at = reserve(&at, 4, 16 + ((np + 3) & ~3u) + (o->how == OPAQUE_TYPE ? 0 : 12));
		syms[o->desc].addr = reserve(&at, 4, 16 + ((nq + 3) & ~3u) + 12 * opaque_reqs(o) + 8);
	}
	// An older sibling's witness plan, after them, and the helper's one slot.
	int any = 0;
	for (unsigned k = 0; k < n_opaques; k++) {
		if (opaques[k].how != OPAQUE_SIBLING) continue;
		if (!any++) {
			witness_helper_slot = reserve(&at, 8, 8);
			bind_reserve(1, sizeof "oslift_opaque_witness");
		}
		opaques[k].plan_at = reserve(&at, 8, sizeof(struct oslift_witness_plan));
		bind_reserve(2, strlen(opaques[k].under_desc) + 1 +
		                strlen(opaque_protos[opaques[k].proto].descriptor) + 1);
	}
	for (unsigned k = 0; k < n_opaques; k++) {
		struct opaque *o = &opaques[k];
		if (o->how != OPAQUE_TYPE) continue;
		o->wt_slot_at = reserve(&at, 8, 8);
		bind_reserve(1, strlen(o->witness_table) + 1);
	}
	for (unsigned k = 0; k < n_opaques + n_lone; k++) {
		struct member *m = k < n_opaques ? (opaques[k].fn >= 0 ? &opaques[k].member : NULL)
		                                 : &lone[k - n_opaques].member;
		if (!m || m->from == SELF_METADATA) continue;
		m->ma_slot_at = reserve(&at, 8, 8);
		bind_reserve(1, strlen(m->ma) + 1);
	}
	return at;
}

static void bound_slot(uint64_t slot, const char *name) {
	emit_at(slot);
	uint64_t zero = 0;
	put(&zero, 8);
	add_bind(slot, BIND_DLSYM, bind_str(name));
}

// Laid out as swiftc emits them for `extension P { func f<T>(...) -> some P { self } }`. Flags:
// 0x40 unique, 0x80 generic, the kind in the low bits -- 1 an extension, 2 anonymous, 4 an opaque
// type, whose 0x2 << 16 says two underlying-type arguments follow, the type and its conformance.
// A parameter byte 0x80 and a requirement's 0x80 both say "has a key argument". For a type's
// member, as swiftc emits them for `extension Image { func f(...) -> some View { self } }`: no
// extension context, the parameters only the member's, and the one requirement its opaque
// parameter's.
static void emit_records(void) {
	for (unsigned k = 0; k < n_opaque_protos; k++) {
		struct opaque_proto *p = &opaque_protos[k];
		if (p->layer_proto < 0) bound_slot(p->slot_at, p->descriptor);
		emit_at(p->ext_at);
		uint64_t e = p->ext_at;
		int32_t w[9] = {
		    0xc1,
		    (int32_t)((int64_t)module_at - (int64_t)(e + 4)),
		    (int32_t)((int64_t)p->name_at - (int64_t)(e + 8)),
		    0x00010001,                                   // Self, and Self: P
		    2,                                            // two key arguments
		    0x80,
		    0x80,
		    (int32_t)((int64_t)opaque_x_at - (int64_t)(e + 28)),
		    opaque_proto_ref(p, e + 32) };
		put(w, sizeof w);
	}
	for (unsigned k = 0; k < n_opaques; k++) {
		const struct opaque *o = &opaques[k];
		const struct opaque_proto *p = &opaque_protos[o->proto];
		int typed = o->how == OPAQUE_TYPE;
		unsigned np = anon_params(o), nq = np + 1;
		unsigned char params[OPAQUE_MAX_PARAMS + 8] = {0};
		memset(params, 0x80, np);
		// The member's generic signature: Self and its own parameters, Self: P; or a type
		// member's own parameters alone, whose requirements are left out as Self's members' are.
		uint64_t a = o->anon_at, ar = a + 16 + ((np + 3) & ~3u);
		if (has_anon(o)) {
			emit_at(a);
			int64_t parent = typed ? (int64_t)module_at : (int64_t)p->ext_at;
			int32_t anon[4] = { 0xc2, (int32_t)(parent - (int64_t)(a + 4)),
			                    (int32_t)(np | (typed ? 0u : 1u) << 16),
			                    (int32_t)(np + (typed ? 0 : 1)) };
			put(anon, sizeof anon);
			put(params, (np + 3) & ~3u);
			if (!typed) {
				int32_t areq[3] = { 0x80, (int32_t)((int64_t)opaque_x_at - (int64_t)(ar + 4)),
				                    opaque_proto_ref(p, ar + 8) };
				put(areq, sizeof areq);
			}
		}
		// The opaque type's: those, its own parameter after them, and both bound to P -- or a
		// type's member's own parameter alone.
		params[np] = 0x80;
		uint64_t d = syms[o->desc].addr, r0 = d + 16 + ((nq + 3) & ~3u), r1 = r0 + 12;
		uint64_t u = r0 + 12 * opaque_reqs(o);
		emit_at(d);
		int64_t parent = has_anon(o) ? (int64_t)a : (int64_t)module_at;
		int32_t desc[4] = { 0x000200c4, (int32_t)(parent - (int64_t)(d + 4)),
		                    (int32_t)(nq | opaque_reqs(o) << 16),
		                    (int32_t)(nq + opaque_reqs(o)) };
		put(desc, sizeof desc);
		put(params, (nq + 3) & ~3u);
		if (typed) {
			int32_t req[3] = { 0x80, (int32_t)((int64_t)o->param_at - (int64_t)(r0 + 4)),
			                   opaque_proto_ref(p, r0 + 8) };
			put(req, sizeof req);
		} else {
			int32_t reqs[6] = {
			    0x80, (int32_t)((int64_t)opaque_x_at - (int64_t)(r0 + 4)),
			    opaque_proto_ref(p, r0 + 8),
			    0x80, (int32_t)((int64_t)o->param_at - (int64_t)(r1 + 4)),
			    opaque_proto_ref(p, r1 + 8) };
			put(reqs, sizeof reqs);
		}
		int32_t under[2] = {
		    (int32_t)((int64_t)(o->underlying ? o->under_at : opaque_x_at) - (int64_t)u),
		    (int32_t)((int64_t)o->wt_ref_at - (int64_t)(u + 4)) };
		put(under, sizeof under);
	}
	int any = 0;
	for (unsigned k = 0; k < n_opaques; k++) {
		const struct opaque *o = &opaques[k];
		if (o->how != OPAQUE_SIBLING) continue;
		if (!any++) bound_slot(witness_helper_slot, "oslift_opaque_witness");
		emit_at(o->plan_at);
		struct oslift_witness_plan plan = o->plan;
		plan.descriptor = plan.protocol = NULL;
		put(&plan, sizeof plan);
		add_bind(o->plan_at, BIND_DLSYM, bind_str(o->under_desc));
		add_bind(o->plan_at + 8, BIND_DLSYM,
		         bind_str(opaque_protos[o->proto].descriptor));
	}
	for (unsigned k = 0; k < n_opaques; k++)
		if (opaques[k].how == OPAQUE_TYPE)
			bound_slot(opaques[k].wt_slot_at, opaques[k].witness_table);
	for (unsigned k = 0; k < n_opaques + n_lone; k++) {
		const struct member *m = k < n_opaques ? (opaques[k].fn >= 0 ? &opaques[k].member : NULL)
		                                       : &lone[k - n_opaques].member;
		if (m && m->from != SELF_METADATA) bound_slot(m->ma_slot_at, m->ma);
	}
}

const struct piece opaque_records = { "opaque context descriptors", IN_DATA, place_records,
                                      emit_records };

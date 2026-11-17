// What this OS has under the names the SDK's renames and equivalences give it (mklayer_match.c):
//
//   equivalent  a gap symbol whose demangled text, once renamed and with each equivalent type
//               replaced, is an export's of this OS, re-exported as that export -- 18's
//               `Tab<A, B, DefaultTabLabel>.init(_:systemImage:value:content:)` is 17.0's
//               `Tab<A, B, Label<Text, Image>>.init(_:systemImage:value:content:)`; or the
//               descriptor of an equivalent type itself, written as a stand-in whose access
//               function returns the other type's metadata, so `Tab<V, C, DefaultTabLabel>`
//               *is* 17.0's `Tab<V, C, Label<Text, Image>>` wherever the app names it
//
// An equivalence only ever replaces a type with one passed the same way -- a resilient struct of
// the newer SDK for a resilient struct of this OS, both by address, or a type a same-type
// constraint fixes, which takes no key argument on either side -- so a re-export is a call with the
// registers it already has. Which types are equivalent is reviewed per SDK, not guessed.
//
// A generic equivalence makes a generic type one of this OS's applied to some of its parameters:
// `TabSection<Header, Content, Footer, Value>` is `Group<Content>`. Its descriptor stays the
// generic stand-in mklayer_standin.c writes, by which the runtime gathers the arguments of a name
// like `TabSection<Text, X, EmptyView, Y>`; its access function, written here, hands the other
// type's access function the arguments that one takes, so the name resolves to `Group<X>`. Its
// initialisers are built as the other type (mklayer_construct.c) and the conformances the app asks
// for are filled from the other type's (mklayer_conform.c), which this OS has to export.
#include "mklayer.h"
#include "mklayer_arm64.h"
#include "../layer_plan.h"

#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>

struct equiv {
	unsigned sym;                   // the stand-in's descriptor
	const char *older;              // the type it is, mangled without $s
	uint64_t plan_at;
};
static struct equiv *equivs;
static unsigned n_equivs;
static uint64_t equiv_helper_slot;

struct gequiv {
	unsigned sym;                   // the generic stand-in's descriptor
	char *access;                   // the other type's access function, for its bind
	uint64_t slot_at;
};
static struct gequiv *gequivs;
static unsigned n_gequivs;

// Whether this OS exports the other type's conformance to the protocol a generic equivalent's
// conformance descriptor `i` names, renamed: Group's to SelectableTabs for TabSection's to
// TabContent. That is the conformance the layer's is filled from.
static int older_conforms(unsigned i, const struct match_generic *g) {
	if (!ends(syms[i].name, "Mc")) return 0;
	char *d = demangle_sym(syms[i].name);
	char *t = d ? match_transform(d, NULL) : NULL;
	const char *colon = t ? strstr(t, " : ") : NULL, *in = colon ? strstr(colon, " in ") : NULL;
	int found = 0;
	if (in) {
		char want[512], type[256], prefix[256];
		snprintf(want, sizeof want, "%.*s", (int)(in + 4 - colon), colon);
		snprintf(type, sizeof type, " %s<", g->text);
		snprintf(prefix, sizeof prefix, "_$s%s", g->nominal);
		const struct export_list *list = match_exports(prefix);
		for (unsigned k = 0; list && k < list->n && !found; k++)
			found = ends(list->names[k], "Mc") && list->texts[k] && strstr(list->texts[k], want) &&
			        strstr(list->texts[k], type);
	}
	free(t);
	free(d);
	return found;
}

// The one export of this OS below the gap symbol's context whose text is the symbol's, renamed and
// with equivalences applied, or -1; *used says whether an equivalence was.
static int older_export(unsigned i, const struct export_list **list, int *used) {
	char *d = demangle_sym(syms[i].name);
	if (!d) return -1;
	char *t = match_transform(d, used);
	char prefix[512];
	*list = NULL;
	if (strcmp(t, d) && match_context_prefix(syms[i].name, prefix, sizeof prefix))
		*list = match_exports(prefix);
	int found = -1, matches = 0;
	for (unsigned k = 0; *list && k < (*list)->n; k++)
		if ((*list)->texts[k] && !strcmp((*list)->texts[k], t)) { found = (int)k; matches++; }
	free(t);
	free(d);
	return matches == 1 ? found : -1;
}

// The gap's async function pointer for the function `i`, its name with Tu after it, or -1.
static int async_pointer_of(unsigned i) {
	char tu[8192];
	snprintf(tu, sizeof tu, "%sTu", syms[i].name);
	int j = find_sym(tu);
	return j >= 0 && syms[j].kind == K_TU ? j : -1;
}

// The export of `list` that is `name` with `suffix` after it, or -1.
static int export_with_suffix(const struct export_list *list, const char *name, const char *suffix) {
	size_t n = strlen(name);
	for (unsigned k = 0; k < list->n; k++)
		if (!strncmp(list->names[k], name, n) && !strcmp(list->names[k] + n, suffix))
			return (int)k;
	return -1;
}

static void alias_to(unsigned i, const struct export_list *list, int found, unsigned ord) {
	syms[i].kind = K_ALIAS;
	syms[i].target = strdup(list->names[found]);
	syms[i].ordinal = ord;
	syms[i].edited = 1;
	syms[i].alias_via = ALIAS_VIA_EQUIVALENT;
	stats.n_alias++;
	stats.n_equivalent++;
}

// Aliases found by meaning, for what the steps before left as a fallback: the gap symbol's text,
// renamed and with equivalences applied, equal to exactly one export's below the same context.
// Run before the stand-ins, so a renamed type's descriptor is the OS's rather than a stand-in. A
// function and its async function pointer go together, both re-exported or neither.
//
// An equivalent type's conformances the app imports have to be the other type's -- the witness
// table the app gets has to describe the metadata it gets -- so each must be this OS's export for
// the other type: SidebarAdaptableTabViewStyle's TabViewStyle table is DefaultTabViewStyle's. One
// that is not -- DefaultTabLabel's View conformance, where Label<Text, Image>'s is conditional, and
// an app hands the runtime no conditional witness tables for a conformance that had none -- takes
// the equivalence back out: a stand-in conforming to View and a function answered as Label's would
// be two answers that disagree on the type's size, so both or neither, and the stand-in is what the
// layer gave before.
void equiv_plan_aliases(void) {
	for (unsigned e = 0; match_equivalent_newer(e); e++) {
		char prefix[1024];
		snprintf(prefix, sizeof prefix, "_$s%s", match_equivalent_newer(e));
		size_t pl = strlen(prefix);
		const struct match_generic *g = match_equivalent_generic(match_equivalent_newer(e));
		for (unsigned i = 0; i < nsyms; i++) {
			const char *n = syms[i].name;
			if (strncmp(n, prefix, pl) || (n[pl] != 'A' && n[pl] != 'y') ||
			    !(ends(n, "Mc") || ends(n, "WP")))
				continue;
			const struct export_list *list;
			int used;
			if (g ? !older_conforms(i, g) : older_export(i, &list, &used) < 0) {
				fprintf(stderr, "   equivalence not applied, nothing on this OS for %s\n", n);
				match_block_equivalent(match_equivalent_newer(e));
				break;
			}
		}
	}
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_CODE && syms[i].kind != K_DATA) continue;
		const struct export_list *list;
		int used;
		int found = older_export(i, &list, &used);
		unsigned ord = found >= 0 ? lib_ordinal(list->library) : 0;
		if (!ord) continue;
		// An async function is called through its async function pointer, which stub_plan_async
		// has not paired with it yet: the two are re-exported together, or the pointer would be
		// left an orphan whose stub aborts.
		int tu = syms[i].kind == K_CODE ? async_pointer_of(i) : -1, tu_found = -1;
		if (tu >= 0 && (tu_found = export_with_suffix(list, list->names[found], "Tu")) < 0) continue;
		alias_to(i, list, found, ord);
		if (tu >= 0) alias_to((unsigned)tu, list, tu_found, ord);
		fprintf(stderr, "   %s: %s\n      -> %s\n", used ? "equivalent" : "renamed",
		        syms[i].name, list->names[found]);
	}
}

// The other type of a generic equivalence, where the stand-in `s` can hand it its arguments: a
// generic struct or enum of this OS whose key arguments are its parameters' metadata alone, at
// most three, as many as the row applies it to, each one of the stand-in's own; and its access
// function, malloc'd, or NULL with `why` set.
static char *generic_target(const struct sym *s, const struct match_generic *g, char *why,
                            size_t whylen) {
	char name[512];
	snprintf(name, sizeof name, "$s%sMn", g->nominal);
	const uint32_t *td = os_sym(name);
	unsigned kind = td ? td[0] & 0x1f : 0;
	if (!td || (kind != 17 && kind != 18) || !(td[0] & 0x80)) {
		snprintf(why, whylen, "no generic struct or enum %s on this OS", g->text);
		return NULL;
	}
	const uint16_t *gh = (const uint16_t *)(td + 9);
	if (gh[0] != g->nargs || gh[1] || gh[2] != g->nargs || g->nargs > 3) {
		snprintf(why, whylen, "%s takes key arguments besides its %u parameters' metadata, or more "
		         "than three", g->text, g->nargs);
		return NULL;
	}
	for (unsigned k = 0; k < g->nargs; k++)
		if (g->args[k] >= s->params) {
			snprintf(why, whylen, "argument %u names a parameter the stand-in does not have", k);
			return NULL;
		}
	snprintf(name, sizeof name, "$s%sMa", g->nominal);
	if (!os_sym(name)) {
		snprintf(why, whylen, "no access function for %s on this OS", g->text);
		return NULL;
	}
	return strdup(name);
}

// Stand-ins of a type the equivalences say is another of this OS's: their access function returns
// that type's metadata instead of a stand-in's.
void equiv_plan(void) {
	equivs = calloc(nsyms ? nsyms : 1, sizeof *equivs);
	gequivs = calloc(nsyms ? nsyms : 1, sizeof *gequivs);
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_STANDIN && syms[i].kind != K_STANDIN_GENERIC) continue;
		const char *n = syms[i].name;
		size_t ln = strlen(n);
		if (strncmp(n, "_$s", 3) || ln < 6) continue;
		char mangled[1024];
		snprintf(mangled, sizeof mangled, "%.*s", (int)(ln - 5), n + 3);
		if (syms[i].kind == K_STANDIN_GENERIC) {
			const struct match_generic *g = match_equivalent_generic(mangled);
			if (!g || syms[i].is_pack) continue;
			char why[256];
			char *access = generic_target(&syms[i], g, why, sizeof why);
			if (!access) {
				fprintf(stderr, "   generic equivalence not applied to %s\n      %s\n", n, why);
				continue;
			}
			gequivs[n_gequivs].sym = i;
			gequivs[n_gequivs++].access = access;
			syms[i].equivalent = g;
			stats.n_equiv_types++;
			fprintf(stderr, "   equivalent generic type: %s is %s, by %s\n", n, g->text, access);
			continue;
		}
		const char *older = match_equivalent_of(mangled);
		if (!older) continue;
		equivs[n_equivs].sym = i;
		equivs[n_equivs].older = older;
		syms[i].kind = K_EQUIV;
		syms[i].entry = n_equivs++;
		stats.n_equiv_types++;
		fprintf(stderr, "   equivalent type: %s is %s\n", n, older);
	}
}

// ---- the kind ----

static const char *equiv_outcome(const struct sym *s, const char **hazard) {
	(void)s;
	*hazard = NULL;
	return "equivalent";
}

static void equiv_report(FILE *f, const struct sym *s) {
	fputs(", \"target\": ", f);
	put_json_string(f, equivs[s->entry].older);
}

const struct kind kind_equiv = { "equivalent type", EXPORT_ADDR, IN_DATA, NULL, 1, equiv_outcome,
                                 equiv_report };

// ---- __TEXT: the access functions ----

// Nine instructions: the plan to the pack's oslift_equivalent_metadata, or a null response while
// the pack has not filled its slot. The Ma symbol the app imports for the type, a K_ACCESSOR, is
// this code too: its address is taken from accessor_addr when the generic code is placed, which
// is after this.
//
// A generic one's: the other type's key arguments taken from the stand-in's -- out of the array x1
// points at when the stand-in has more than three, through x9-x11 out of x1-x3 otherwise, so no
// move reads a register another has written -- then on to the other type's access function
// through its slot, or a null response while the bind has not filled it.
static unsigned generic_words(const struct gequiv *e) {
	unsigned n = syms[e->sym].equivalent->nargs;
	return (standin_key_args(&syms[e->sym]) > 3 ? n : 2 * n) + 7;
}

static uint64_t place_code(uint64_t at) {
	for (unsigned k = 0; k < n_equivs; k++)
		syms[equivs[k].sym].accessor_addr = reserve(&at, 4, 36);
	for (unsigned k = 0; k < n_gequivs; k++)
		syms[gequivs[k].sym].accessor_addr = reserve(&at, 4, 4 * generic_words(&gequivs[k]));
	return at;
}

static void emit_generic(const struct gequiv *e) {
	const struct sym *s = &syms[e->sym];
	const struct match_generic *g = s->equivalent;
	emit_at(s->accessor_addr);
	uint32_t ins[2 * MATCH_GENERIC_ARGS + 7];
	unsigned n = 0;
	if (standin_key_args(s) > 3) {
		// Down to x1, which holds the array until the last load.
		for (unsigned k = g->nargs; k-- > 0;) ins[n++] = ldr_x(1 + k, 1, 8 * g->args[k]);
	} else {
		for (unsigned k = 0; k < g->nargs; k++) ins[n++] = mov_x(9 + k, 1 + g->args[k]);
		for (unsigned k = 0; k < g->nargs; k++) ins[n++] = mov_x(1 + k, 9 + k);
	}
	int64_t pc = (int64_t)s->accessor_addr + 4 * n;
	ins[n++] = adrp(16, pc, (int64_t)e->slot_at);
	ins[n++] = ldr_x(16, 16, (unsigned)(e->slot_at & 0xfff));
	ins[n++] = 0xb4000000u | (2u << 5) | 16u;                 // cbz x16, the movz
	ins[n++] = br_x(16);
	ins[n++] = 0xd2800000u;                                   // movz x0, #0
	ins[n++] = 0xd2800001u;                                   // movz x1, #0
	ins[n++] = 0xd65f03c0u;                                   // ret
	put(ins, n * sizeof *ins);
}

static void emit_code(void) {
	for (unsigned k = 0; k < n_equivs; k++) {
		int64_t pc = (int64_t)syms[equivs[k].sym].accessor_addr;
		uint64_t slot = equiv_helper_slot, plan = equivs[k].plan_at;
		emit_at((uint64_t)pc);
		uint32_t ins[9] = {
		    adrp(16, pc, (int64_t)slot),
		    ldr_x(16, 16, (unsigned)(slot & 0xfff)),
		    0xb4000000u | (4u << 5) | 16u,                    // cbz x16, the movz
		    adrp(0, pc + 12, (int64_t)plan),
		    add_imm(0, 0, (unsigned)(plan & 0xfff)),
		    br_x(16),
		    0xd2800000u,                                      // movz x0, #0
		    0xd2800001u,                                      // movz x1, #0
		    0xd65f03c0u };                                    // ret
		put(ins, sizeof ins);
	}
	for (unsigned k = 0; k < n_gequivs; k++) emit_generic(&gequivs[k]);
}

const struct piece equiv_code = { "equivalent types' access functions", IN_TEXT, place_code,
                                  emit_code };

// ---- __DATA: the descriptors and the plans ----

// Per generic equivalent the slot of the other type's access function. Then the helper's slot,
// and per plain one a descriptor shaped as a plain stand-in's, its access function the one above,
// and its plan, the mangled name in it.
static uint64_t place_records(uint64_t at) {
	for (unsigned k = 0; k < n_gequivs; k++) {
		gequivs[k].slot_at = reserve(&at, 8, 8);
		bind_reserve(1, strlen(gequivs[k].access) + 1);
	}
	if (!n_equivs) return at;
	equiv_helper_slot = reserve(&at, 8, 8);
	bind_reserve(1, sizeof "oslift_equivalent_metadata");
	for (unsigned k = 0; k < n_equivs; k++) {
		struct sym *s = &syms[equivs[k].sym];
		s->addr = reserve(&at, 4, 28 + strlen(s->type_name) + 1);
		equivs[k].plan_at = reserve(&at, 8, 12 + strlen(equivs[k].older) + 1);
	}
	return at;
}

static void emit_records(void) {
	uint64_t zero = 0;
	for (unsigned k = 0; k < n_gequivs; k++) {
		emit_at(gequivs[k].slot_at);
		put(&zero, 8);
		add_bind(gequivs[k].slot_at, BIND_DLSYM, bind_str(gequivs[k].access));
	}
	if (!n_equivs) return;
	emit_at(equiv_helper_slot);
	put(&zero, 8);
	add_bind(equiv_helper_slot, BIND_DLSYM, bind_str("oslift_equivalent_metadata"));
	for (unsigned k = 0; k < n_equivs; k++) {
		const struct sym *s = &syms[equivs[k].sym];
		emit_at(s->addr);
		int32_t d[7];
		d[0] = s->nominal == 'O' ? 0x52 : 0x51;          // Enum/Struct | unique
		d[1] = (int32_t)((int64_t)module_at - (int64_t)(s->addr + 4));
		d[2] = (int32_t)((int64_t)(s->addr + 28) - (int64_t)(s->addr + 8));
		d[3] = (int32_t)((int64_t)s->accessor_addr - (int64_t)(s->addr + 12));
		d[4] = 0;                                         // no field descriptor
		d[5] = 0;                                         // no fields
		d[6] = 2;
		put(d, sizeof d);
		put(s->type_name, strlen(s->type_name) + 1);
		emit_at(equivs[k].plan_at);
		uint64_t cache = 0;
		uint32_t length = (uint32_t)strlen(equivs[k].older);
		put(&cache, sizeof cache);
		put(&length, sizeof length);
		put(equivs[k].older, length + 1);
	}
}

const struct piece equiv_records = { "equivalent types", IN_DATA, place_records, emit_records };

// Protocols: a protocol this OS does not declare gets a synthesised descriptor, so an app's
// conformance to it is sized and indexed from something real rather than from a zero word -- the
// descriptor, its requirement symbols and its requirements base descriptor. One the layer's own
// records name -- a generic stand-in's requirement, a stand-in's conformance -- gets one too,
// with no requirements where the app imports none (proto_written).
//
// The order of the requirements is the layout of every witness table of the protocol, and a client
// reads one part of it at a fixed place: generic code constrained to the protocol loads a base
// protocol's table from the word the SDK gives it, not through a descriptor (measured with swiftc
// -emit-ir against the 27.0 SDK: a `<R: VisionRequest>` reads CustomStringConvertible's table at
// word 1 and Hashable's at word 2, VisionObservation's four bases at 1 to 4, SearchCriteria's
// AppIntents._IntentValue at 1 before Swift.Hashable at 2). So the base protocols come first, in
// the order swiftc sorts a requirement signature's (TypeDecl::compare: the one nested less deeply,
// then by module, then by name, byte for byte); everything else is reached through its descriptor
// -- a dispatch thunk, swift_getAssociatedTypeWitness, swift_getAssociatedConformanceWitness -- in
// whatever order the layer gives it.
#include "mklayer.h"

#include <stdlib.h>
#include <string.h>
#include <zlib.h>

// A protocol descriptor, measured on the device from a protocol this OS does have:
//
//     +0   Flags                        0x00020043 for a resilient, class-constrained protocol
//     +4   Parent                       relative; none
//     +8   Name                         relative
//     +12  NumRequirementsInSignature   zero: there is no Self constraint to check
//     +16  NumRequirements              -- the TL symbol points here, as in a real descriptor
//     +20  AssociatedTypeNames          relative: the associated types' names, a space between,
//                                       in the order of their requirements; none without any
//     +24  ProtocolRequirement[N]       { uint32 Flags; int32 DefaultImplementation }
//
// The class-constraint bit, 0x10000, says `any P` is an opaque existential rather than one class
// reference. It is written set -- a protocol any type conforms to -- unless the SDK's table says
// the protocol is class-bound (a `P!` line, from its declaration), and is otherwise the base
// protocol's, copied in at load (BIND_CLASS_CONSTRAINT). Written clear, as it once was, every
// protocol that refines nothing, or whose base this OS names some other way, was class-bound: of
// the 27.0 SDK's public protocols 17.0 lacks, 107 refine nothing and 20 are class-bound. The names are what the runtime's demangler looks an associated type up
// by in a mangled name -- `A.Result` where A is a VisionRequest, a field's type or a generic
// argument's -- counting the requirements of kind 7 to the one with the name's place.
#define PROTOCOL_FLAGS 0x00020043u
#define CLASS_CONSTRAINT_ANY 0x00010000u

// The requirement symbols are the delicate part. The stubs unit leaves Tq/Tl/Tn undefined on
// purpose (NULL_SUF) because 17.0's instantiateWitnessTable skips a NULL requirement descriptor
// but fatalErrors on a non-NULL one outside the protocol's array. Defining one is only correct
// when the layer also synthesises its protocol, because then it genuinely is inside the array
// -- so exactly the requirements of a synthesised protocol are promoted, and no others.

static int requirement_suffix(const char *name, size_t len) {
	const char *suf = name + len - 2;
	return !strcmp(suf, "Tb") || !strcmp(suf, "Tq") || !strcmp(suf, "Tl") || !strcmp(suf, "Tn");
}

// A protocol in the gap, and what is counted for it before it is planned.
struct proto {
	unsigned sym;
	size_t plen;            // its name less the "Mp": what its own requirements start with
	char *inner;            // less the "_$s" too, what one naming the type first holds, or NULL
	size_t ilen;
	unsigned missed;        // requirements naming the type first
	unsigned last;          // the requirement symbol last counted, plus one
	int next;               // the next protocol whose inner starts with the same eight bytes
};

static void count_one(struct proto *p, unsigned j) {
	if (p->last == j + 1) return;
	p->last = j + 1;
	if (j != p->sym && strncmp(syms[j].name, syms[p->sym].name, p->plen)) p->missed++;
}

// Each requirement symbol is read once, every place in it looked up among the protocols' inners
// by the eight bytes there, rather than every requirement searched for every protocol's inner; an
// inner shorter than eight bytes is still searched for in each.
#define GRAM 8

static uint64_t gram_at(const char *s) {
	uint64_t g;
	memcpy(&g, s, GRAM);
	return g;
}

static void count_missed(struct proto *ps, unsigned n) {
	size_t slots = 1024;
	while (slots < 2 * (size_t)n + 2) slots *= 2;
	int *slot = calloc(slots, sizeof *slot);         // the first protocol with a gram, plus one
	unsigned *shorter = malloc((n ? n : 1) * sizeof *shorter), n_shorter = 0;
	for (unsigned k = 0; k < n; k++) {
		ps[k].next = -1;
		if (!ps[k].inner) continue;
		if (ps[k].ilen < GRAM) { shorter[n_shorter++] = k; continue; }
		uint64_t g = gram_at(ps[k].inner);
		size_t at = (size_t)((g * 0x9e3779b97f4a7c15ull) >> 32) & (slots - 1);
		while (slot[at] && gram_at(ps[slot[at] - 1].inner) != g) at = (at + 1) & (slots - 1);
		if (slot[at]) {
			ps[k].next = ps[slot[at] - 1].next;
			ps[slot[at] - 1].next = (int)k;
		} else {
			slot[at] = (int)k + 1;
		}
	}
	for (unsigned j = 0; j < nsyms; j++) {
		const char *name = syms[j].name;
		size_t jl = strlen(name);
		if (jl < 3 || !requirement_suffix(name, jl)) continue;
		for (unsigned s = 0; s < n_shorter; s++)
			if (strstr(name, ps[shorter[s]].inner)) count_one(&ps[shorter[s]], j);
		for (size_t p = 0; p + GRAM <= jl; p++) {
			uint64_t g = gram_at(name + p);
			size_t at = (size_t)((g * 0x9e3779b97f4a7c15ull) >> 32) & (slots - 1);
			while (slot[at] && gram_at(ps[slot[at] - 1].inner) != g) at = (at + 1) & (slots - 1);
			for (int k = slot[at] - 1; k >= 0; k = ps[k].next)
				if (p + ps[k].ilen <= jl && !memcmp(name + p, ps[k].inner, ps[k].ilen))
					count_one(&ps[k], j);
		}
	}
	free(shorter);
	free(slot);
}

// An associated type's requirement spells the type first -- "$s6Result6Vision0B7RequestPTl", the
// associated type descriptor for Vision.VisionRequest.Result -- and its spelling of the protocol
// need not be the descriptor's (a word substitution counts the name before it), so it is not among
// the names a protocol's own start with. The demangler's text says whose it is: each Tl of the gap
// listed under the dotted name before its last '.', for proto_plan to add to that protocol.
struct sym_list { unsigned n, cap, *at; };
static struct strmap assoc_types;   // dotted protocol name -> struct sym_list *

static void list_add(struct sym_list *l, unsigned i) {
	if (l->n == l->cap) {
		l->cap = l->cap ? l->cap * 2 : 4;
		l->at = realloc(l->at, l->cap * sizeof *l->at);
	}
	l->at[l->n++] = i;
}

static void read_assoc_types(void) {
	static const char pfx[] = "associated type descriptor for ";
	for (unsigned j = 0; j < nsyms; j++) {
		if (!ends(syms[j].name, "Tl") || syms[j].kind == K_SKIP || syms[j].kind == K_ALIAS)
			continue;
		char *d = demangle_sym(syms[j].name);
		const char *t = d && !strncmp(d, pfx, sizeof pfx - 1) ? d + sizeof pfx - 1 : NULL;
		const char *dot = t ? strrchr(t, '.') : NULL;
		if (dot && dot > t && dot[1]) {
			int fresh;
			void **slot = strmap_slot(&assoc_types, t, (size_t)(dot - t), &fresh);
			if (!*slot) *slot = calloc(1, sizeof(struct sym_list));
			list_add(*slot, j);
		}
		free(d);
	}
}

// The name after the last '.' of a symbol's demangled text, malloc'd: an associated type's.
static char *assoc_name(unsigned j) {
	char *d = demangle_sym(syms[j].name);
	const char *dot = d ? strrchr(d, '.') : NULL;
	char *name = dot ? strdup(dot + 1) : NULL;
	free(d);
	return name;
}

// A base protocol's place among a protocol's bases, as swiftc sorts them, by its base conformance
// descriptor's text, "base conformance descriptor for P: <module>.<name>" or, nested in a type,
// "<module>.<type>.<name>": the less deeply nested first, then by module where neither is nested,
// then by name.
struct base_key { unsigned req, depth; char module[128], name[128]; };

static void base_key_of(unsigned req, struct base_key *k) {
	memset(k, 0, sizeof *k);
	k->req = req;
	char *d = demangle_sym(syms[req].name);
	const char *b = d ? strstr(d, ": ") : NULL;
	if (b) {
		b += 2;
		const char *last = strrchr(b, '.');
		for (const char *c = b; *c; c++) k->depth += *c == '.';
		k->depth = k->depth ? k->depth - 1 : 0;
		snprintf(k->module, sizeof k->module, "%.*s", (int)strcspn(b, "."), b);
		snprintf(k->name, sizeof k->name, "%s", last ? last + 1 : b);
	}
	free(d);
}

static int cmp_base(const void *a, const void *b) {
	const struct base_key *x = a, *y = b;
	if (x->depth != y->depth) return x->depth < y->depth ? -1 : 1;
	int c = x->depth ? 0 : strcmp(x->module, y->module);
	if (!c) c = strcmp(x->name, y->name);
	return c ? c : strcmp(syms[x->req].name, syms[y->req].name);
}

// Each protocol's associated types' names, by its symbol's name: AssociatedTypeNames.
static struct strmap assoc_names;

static const char *assoc_names_of(const char *proto_sym) {
	int fresh;
	void **slot = strmap_slot(&assoc_names, proto_sym, strlen(proto_sym), &fresh);
	return *slot;
}

static int cmp_assoc(const void *a, const void *b) {
	return strcmp(*(char *const *)a, *(char *const *)b);
}

// A protocol's requirements in the layout's order: the bases sorted as above, then the rest as the
// names ran, then its associated types by name, `assoc` of them. Their names, in that order, into
// *names, malloc'd, or NULL for none.
static void order_requirements(unsigned *reqs, unsigned nr, unsigned nassoc, char **names) {
	unsigned nb = 0;
	for (unsigned r = 0; r < nr - nassoc; r++) nb += ends(syms[reqs[r]].name, "Tb");
	struct base_key *bases = calloc(nb ? nb : 1, sizeof *bases);
	unsigned *rest = malloc((nr ? nr : 1) * sizeof *rest), b = 0, n_rest = 0;
	for (unsigned r = 0; r < nr - nassoc; r++) {
		if (ends(syms[reqs[r]].name, "Tb")) base_key_of(reqs[r], &bases[b++]);
		else rest[n_rest++] = reqs[r];
	}
	qsort(bases, nb, sizeof *bases, cmp_base);
	for (unsigned k = 0; k < nb; k++) reqs[k] = bases[k].req;
	memcpy(reqs + nb, rest, n_rest * sizeof *rest);
	free(bases);
	free(rest);
	*names = NULL;
	if (!nassoc) return;
	// Each associated type with its name, sorted by it.
	char **pairs = calloc(nassoc, sizeof *pairs);
	size_t total = 0;
	for (unsigned k = 0; k < nassoc; k++) {
		unsigned j = reqs[nr - nassoc + k];
		char *nm = assoc_name(j);
		size_t len = nm ? strlen(nm) : 0;
		pairs[k] = malloc(len + 16);
		snprintf(pairs[k], len + 16, "%s %u", nm ? nm : "", j);
		total += len + 1;
		free(nm);
	}
	qsort(pairs, nassoc, sizeof *pairs, cmp_assoc);
	char *out = malloc(total + 1);
	size_t at = 0;
	for (unsigned k = 0; k < nassoc; k++) {
		char *sp = strrchr(pairs[k], ' ');
		reqs[nr - nassoc + k] = (unsigned)strtoul(sp + 1, NULL, 10);
		at += (size_t)snprintf(out + at, total + 1 - at, "%s%.*s", k ? " " : "",
		                       (int)(sp - pairs[k]), pairs[k]);
		free(pairs[k]);
	}
	free(pairs);
	*names = out;
}

// A protocol's base protocols are what a client reads without a descriptor -- at their place in
// the table -- so an app's gap names them only where the app conforms a type of its own to the
// protocol: the record probe's VisionRequest, imported for its Result alone, was written with no
// bases, its CustomStringConvertible and Hashable words missing and its class constraint, read off
// a base, left class-bound, and the probe's `as? any VisionRequest` died. --sdk-conformances holds
// every base the SDK declares of a protocol it adds, under the prefix of the protocol's
// requirements, `<protocol>P` (tools/mkshim.py's write_sdk_conformances): each one the gap lacks
// is added to it here, as the app would have imported it.
struct name_list { unsigned n, cap; char **at; };
static struct strmap sdk_bases;     // "_$s<protocol>P" -> struct name_list *, its bases' names
static struct strmap class_bound;   // "_$s<protocol>P", and its descriptor's text: class-bound
static int sdk_bases_read;
unsigned proto_bases_added;

static void read_sdk_bases(void) {
	sdk_bases_read = 1;
	const char *path = conform_sdk_table();
	gzFile f = path ? gzopen(path, "rb") : NULL;
	if (!f) return;
	gzbuffer(f, 1 << 16);
	char line[4096], proto[2048] = "";
	struct name_list *at = NULL;
	while (gzgets(f, line, sizeof line)) {
		line[strcspn(line, "\r\n")] = 0;
		if (!line[0] || line[0] == '#') continue;
		if (line[0] != '\t') {
			// A protocol's line ends in P, a type's in its kind letter, a class-bound protocol's
			// in P!.
			at = NULL;
			size_t ll = strlen(line);
			if (ll > 2 && !strcmp(line + ll - 2, "P!")) {
				char key[2048], mp[2100];
				int fresh;
				if (snprintf(key, sizeof key, "_$s%.*s", (int)(ll - 1), line) >= (int)sizeof key)
					continue;
				*strmap_slot(&class_bound, key, strlen(key), &fresh) = &class_bound;
				snprintf(mp, sizeof mp, "%.*sMp", (int)(strlen(key) - 1), key);
				char *d = demangle_sym(mp);
				if (d) *strmap_slot(&class_bound, d, strlen(d), &fresh) = &class_bound;
				free(d);
				continue;
			}
			if (line[strlen(line) - 1] != 'P' ||
			    snprintf(proto, sizeof proto, "_$s%s", line) >= (int)sizeof proto)
				continue;
			int fresh;
			void **slot = strmap_slot(&sdk_bases, proto, strlen(proto), &fresh);
			if (!*slot) *slot = calloc(1, sizeof(struct name_list));
			at = *slot;
			// And under the demangler's text, for a protocol the layer writes under its name
			// spelled out, whose mangling need not be the SDK's (proto_written).
			char mp[2100];
			snprintf(mp, sizeof mp, "%.*sMp", (int)(strlen(proto) - 1), proto);
			char *d = demangle_sym(mp);
			if (d) *strmap_slot(&sdk_bases, d, strlen(d), &fresh) = at;
			free(d);
			continue;
		}
		char *rest = line + 1, *tab = strchr(rest, '\t'), name[4096];
		if (!at) continue;
		if (tab) *tab = 0;
		if (snprintf(name, sizeof name, "%s%sTb", proto, rest) >= (int)sizeof name) continue;
		if (at->n == at->cap) {
			at->cap = at->cap ? at->cap * 2 : 4;
			at->at = realloc(at->at, at->cap * sizeof *at->at);
		}
		at->at[at->n++] = strdup(name);
	}
	gzclose(f);
}

// The base requirements the table names for the protocol whose descriptor symbol is `mp`, or for
// one whose descriptor's demangled text is `text`; NULL for none.
static const struct name_list *sdk_bases_of(const char *mp, const char *text) {
	if (!sdk_bases_read) read_sdk_bases();
	char key[4096];
	size_t n = mp ? strlen(mp) : 0;
	if (text) snprintf(key, sizeof key, "%s", text);
	else if (n < 2 || snprintf(key, sizeof key, "%.*sP", (int)(n - 2), mp) >= (int)sizeof key)
		return NULL;
	int fresh;
	return *strmap_slot(&sdk_bases, key, strlen(key), &fresh);
}

// Whether the table says the protocol whose descriptor symbol is `mp` is class-bound; by its
// descriptor's demangled text too, for one the layer writes under its name spelled out.
static int sdk_class_bound(const char *mp) {
	if (!sdk_bases_read) read_sdk_bases();
	size_t n = strlen(mp);
	char key[4096];
	int fresh;
	if (n > 2 && snprintf(key, sizeof key, "%.*sP", (int)(n - 2), mp) < (int)sizeof key &&
	    *strmap_slot(&class_bound, key, strlen(key), &fresh))
		return 1;
	char *d = demangle_sym(mp);
	int yes = d && *strmap_slot(&class_bound, d, strlen(d), &fresh);
	free(d);
	return yes;
}

// Each base of protocol `mp` the table names and the gap lacks, added to the gap: a symbol of the
// layer's own, left out of the report, which `hidden` keeps out of the exports as well.
static void add_sdk_bases(const char *mp, int hidden) {
	const struct name_list *l = sdk_bases_of(mp, NULL);
	for (unsigned k = 0; l && k < l->n; k++) {
		if (find_sym(l->at[k]) >= 0) continue;
		unsigned j = add_sym(l->at[k]);
		syms[j].kind = K_DATA;
		syms[j].synthetic = 1;
		syms[j].hidden = hidden;
		proto_bases_added++;
	}
}

// The first place in `order` whose name is not below `key`.
static unsigned lower_bound(const unsigned *order, const char *key) {
	unsigned lo = 0, hi = nsyms;
	while (lo < hi) {
		unsigned mid = lo + (hi - lo) / 2;
		if (strcmp(syms[order[mid]].name, key) < 0) lo = mid + 1;
		else hi = mid;
	}
	return lo;
}

// A protocol's requirements are the names that start with its own, so they are one run of the
// names in order, found by bisection -- and in that order, as protogen gives them, but for the
// base protocols, which come first: a conformance subtracts from the base descriptor to get a slot
// index, so the order is the layout, and a base's slot is the one a client reads without one.
void proto_plan(void) {
	for (unsigned i = 0, n = nsyms; i < n; i++) {
		if (!ends(syms[i].name, "Mp") || syms[i].kind == K_SKIP || syms[i].kind == K_ALIAS)
			continue;
		char mp[4096];
		snprintf(mp, sizeof mp, "%s", syms[i].name);
		add_sdk_bases(mp, 0);
	}
	if (proto_bases_added)
		fprintf(stderr, "   %u base protocol requirement(s) the gap lacks added from the SDK's "
		        "table\n", proto_bases_added);
	struct proto *ps = calloc(nsyms ? nsyms : 1, sizeof *ps);
	unsigned n_ps = 0;
	for (unsigned i = 0; i < nsyms; i++) {
		size_t ln = strlen(syms[i].name);
		if (ln < 3 || strcmp(syms[i].name + ln - 2, "Mp")) continue;
		if (syms[i].kind == K_SKIP || syms[i].kind == K_ALIAS) continue;
		struct proto *p = &ps[n_ps++];
		p->sym = i;
		p->plen = ln - 2;
		// The mangling without the leading "_$s" and without the trailing "Mp": what a
		// requirement that names the type first still contains.
		size_t ilen = p->plen > 3 ? p->plen - 3 : 0;
		if (ilen && ilen < 4096) {
			p->inner = strndup(syms[i].name + 3, ilen);
			p->ilen = ilen;
		}
	}
	count_missed(ps, n_ps);
	read_assoc_types();
	unsigned *order = syms_by_name();
	for (unsigned k = 0; k < n_ps; k++) {
		unsigned i = ps[k].sym;
		size_t plen = ps[k].plen;
		char prefix[8192];
		snprintf(prefix, sizeof prefix, "%.*s", (int)plen, syms[i].name);
		unsigned *reqs = NULL, nr = 0;
		for (unsigned at = lower_bound(order, prefix);
		     at < nsyms && !strncmp(syms[order[at]].name, prefix, plen); at++) {
			unsigned j = order[at];
			size_t jl = strlen(syms[j].name);
			if (j == i || jl < plen + 2 || !requirement_suffix(syms[j].name, jl) ||
			    ends(syms[j].name, "Tl"))
				continue;
			reqs = realloc(reqs, (nr + 1) * sizeof *reqs);
			reqs[nr++] = j;
		}
		// Its associated types, found by the demangler's text, after the rest.
		static const char pfx[] = "protocol descriptor for ";
		char *d = demangle_sym(syms[i].name);
		const char *t = d && !strncmp(d, pfx, sizeof pfx - 1) ? d + sizeof pfx - 1 : NULL;
		int fresh;
		const struct sym_list *at = t ? *strmap_slot(&assoc_types, t, strlen(t), &fresh) : NULL;
		unsigned nassoc = 0, spelled_in = 0;
		for (unsigned a = 0; at && a < at->n; a++) {
			reqs = realloc(reqs, (nr + 1) * sizeof *reqs);
			reqs[nr++] = at->at[a];
			nassoc++;
			spelled_in += strstr(syms[at->at[a]].name, ps[k].inner ? ps[k].inner : "\1") != NULL;
		}
		free(d);
		if (!nr) { free(reqs); continue; }
		// A requirement of another protocol that spells this one -- an associated conformance to it
		// -- is counted by count_missed with the associated types that spell it the same way; what
		// is left after those is said, rather than let a short requirement array look deliberate.
		if (ps[k].missed > spelled_in)
			fprintf(stderr, "   %s: %u requirement symbol(s) spell the protocol without starting "
			        "with it and are not its associated types: NumRequirements says %u\n",
			        syms[i].name, ps[k].missed - spelled_in, nr);
		// The base protocols first, sorted as swiftc sorts them (order_requirements), then the rest:
		// by name, DiscreteFormatStyle's base (PAA0cD0Tb) came after its four methods
		// (P13discreteInput..., P5input...), so generic code constrained to it read
		// discreteInput(after:)'s empty word as its FormatStyle table; and VisionRequest's
		// Hashable (PSHTb) sorts before its CustomStringConvertible (Ps23...Tb) by name, which
		// swiftc puts the other way round.
		char *names;
		order_requirements(reqs, nr, nassoc, &names);
		if (names) *strmap_slot(&assoc_names, syms[i].name, strlen(syms[i].name), &fresh) = names;
		syms[i].kind = K_PROTO;
		syms[i].reqs = reqs;
		syms[i].nreqs = nr;
		syms[i].nmissed = ps[k].missed > spelled_in ? ps[k].missed - spelled_in : 0;
		stats.n_proto++;
		for (unsigned r = 0; r < nr; r++) {
			syms[reqs[r]].kind = K_PROTO_REQ;
			stats.n_proto_req++;
		}
		// The requirements base descriptor, if the app imports it.
		char tl[8192];
		snprintf(tl, sizeof tl, "%sTL", prefix);
		int j = find_sym(tl);
		if (j >= 0 && syms[j].kind != K_SKIP) {
			syms[j].kind = K_PROTO_TL;
			syms[j].addr = 0;        // filled with the protocol's addr + 16 at layout
		}
	}
	free(order);
	for (unsigned k = 0; k < n_ps; k++) free(ps[k].inner);
	free(ps);
}

// The layer's descriptor for a protocol this OS does not declare and a record of the layer's
// names -- a generic stand-in's requirement, a stand-in's conformance -- found by the demangler's
// name for it, "protocol descriptor for SwiftUI.ControlWidgetTemplate": the one proto_plan
// synthesised, or the gap's own symbol written as one with no requirements where nothing promoted
// any, or else a descriptor added under `sym` for the layer's use alone, not exported -- where
// this OS lacks it, as opposed to a library of it not being open here (match_os_lacks). With no
// requirements, the record is whole: this OS's code never asks anything of the protocol, and the
// app's reaches each requirement through a dispatch thunk, which is a stub here. Its index, or -1
// where the gap has the symbol as something else -- the pack's -- or where this OS may have it.
//
// The gap's protocol descriptors are looked up by that name in a table of them rather than each
// demangled again at every call: a stand-in's conformance to a protocol this OS lacks asks once,
// and a gap of the whole SDK has thousands of them, each a walk of 400,000 symbols that demangled
// every protocol descriptor on the way -- 84 of the conformance phase's 85 s on the phone, which
// the extended conformance builder took from 1.8 s to 94. The table holds every Mp symbol's index under its text, in order, and the kind is read at the
// call, as the walk did; it is read again when reindex_syms() has moved the symbols, and the
// symbols added since the last call are read in as they come.
struct mp_list { unsigned n, cap, *at; };
static struct strmap mp_by_text;    // demangled text -> struct mp_list *
static struct strmap mp_texts;      // an Mp symbol's name -> its demangled text, kept for a re-read
static unsigned mp_upto, mp_epoch;
static int mp_read;

static void mp_index(unsigned i) {
	const char *name = syms[i].name;
	if (!ends(name, "Mp")) return;
	int fresh;
	void **text = strmap_slot(&mp_texts, name, strlen(name), &fresh);
	if (fresh) *text = demangle_sym(name);
	if (!*text) return;
	void **slot = strmap_slot(&mp_by_text, *text, strlen(*text), &fresh);
	struct mp_list *l = *slot;
	if (!l) *slot = l = calloc(1, sizeof *l);
	if (l->n == l->cap) {
		l->cap = l->cap ? l->cap * 2 : 2;
		l->at = realloc(l->at, l->cap * sizeof *l->at);
	}
	l->at[l->n++] = i;
}

int proto_written(const char *text, const char *sym) {
	if (!mp_read || mp_epoch != syms_epoch) {
		for (size_t k = 0; k < mp_by_text.slots; k++) {
			struct mp_list *l = mp_by_text.slot[k].value;
			if (l) free(l->at);
			free(l);
		}
		strmap_clear(&mp_by_text);
		mp_upto = 0;
		mp_epoch = syms_epoch;
		mp_read = 1;
	}
	for (; mp_upto < nsyms; mp_upto++) mp_index(mp_upto);
	int fresh;
	struct mp_list *l = *strmap_slot(&mp_by_text, text, strlen(text), &fresh);
	for (unsigned k = 0; l && k < l->n; k++) {
		unsigned i = l->at[k];
		if (syms[i].kind != K_PROTO && syms[i].kind != K_DATA) continue;
		if (syms[i].kind == K_DATA) {
			syms[i].kind = K_PROTO;
			stats.n_proto++;
		}
		return (int)i;
	}
	static const char pfx[] = "protocol descriptor for ";
	const char *module = !strncmp(text, pfx, sizeof pfx - 1) ? text + sizeof pfx - 1 : NULL;
	if (!module || !match_os_lacks(module, strcspn(module, "."))) return -1;
	char under[600];
	snprintf(under, sizeof under, "_%s", sym[0] == '_' ? sym + 1 : sym);
	if (find_sym(under) >= 0) return -1;
	unsigned k = add_sym(under);
	syms[k].kind = K_PROTO;
	syms[k].synthetic = 1;
	syms[k].hidden = 1;
	stats.n_proto++;
	// Its base protocols, which the SDK's table names, as a client reads them.
	const struct name_list *bl = sdk_bases_of(NULL, text);
	unsigned *reqs = bl && bl->n ? malloc(bl->n * sizeof *reqs) : NULL, nr = 0;
	for (unsigned b = 0; reqs && b < bl->n; b++) {
		int j = find_sym(bl->at[b]);
		if (j >= 0 && syms[j].kind != K_DATA && syms[j].kind != K_NULL) continue;
		if (j < 0) {
			j = (int)add_sym(bl->at[b]);
			syms[j].synthetic = 1;
			syms[j].hidden = 1;
			proto_bases_added++;
		}
		syms[j].kind = K_PROTO_REQ;
		reqs[nr++] = (unsigned)j;
		stats.n_proto_req++;
	}
	if (nr) {
		char *names;
		order_requirements(reqs, nr, 0, &names);
		syms[k].reqs = reqs;
		syms[k].nreqs = nr;
	} else {
		free(reqs);
	}
	return (int)k;
}

// ---- the kinds ----

static const char *proto_outcome(const struct sym *s, const char **hazard) {
	(void)s;
	*hazard = NULL;
	return "protocol";
}

// A protocol descriptor names no parent, but a layer with one reserves the module descriptor all
// the same (place_module in mklayer_standin.c): leaving it out would move every record after it.
const struct kind kind_proto = { "protocol", EXPORT_ADDR, IN_DATA, NULL, 1, proto_outcome, NULL };
const struct kind kind_proto_req = { "protocol requirement", EXPORT_ADDR, IN_DATA, NULL, 0,
                                     proto_outcome, NULL };
const struct kind kind_proto_tl = { "protocol requirements base", EXPORT_ADDR, IN_DATA, NULL, 0,
                                    proto_outcome, NULL };

// ---- __DATA: the descriptors ----

// Per protocol its descriptor, a requirement record for each requirement symbol, and its name. The
// requirement symbols are their records, and the TL symbol overlaps NumRequirements, as it does in
// a real descriptor. One bind, for the class constraint, when the protocol refines one.

// The base protocol a synthesised one refines, as its base-protocol requirement spells it -- this
// protocol's prefix, the base's substitution, then Tb -- or NULL when it refines nothing: the
// first base, as proto_base_descriptor reads it.
static const char *proto_base(const struct sym *s) {
	size_t plen = strlen(s->name) - 2;
	for (unsigned k = 0; k < s->nreqs; k++) {
		const char *nm = syms[s->reqs[k]].name;
		size_t nl = strlen(nm);
		if (nl > plen + 2 && !strcmp(nm + nl - 2, "Tb")) return nm + plen;
	}
	return NULL;
}

// The base's descriptor symbol, into `out`: the one this OS has under the name the base
// requirement's text gives it -- "base conformance descriptor for Foundation.DiscreteFormatStyle:
// Foundation.FormatStyle" -- or else "$s" + the requirement's substitution + "Mp", which is a
// symbol only for the standard library's (SH, Hashable). The substitution of any other refers back
// into the protocol's own name: DiscreteFormatStyle's base is PAA0cD0, and "$sPAA0cD0Mp", which
// nothing exports, left the class-constraint bit as it was written -- `any DiscreteFormatStyle`
// one word, as for a class-bound protocol, where FormatStyle's existential is five, so the
// runtime turned a struct's cast to it down and laid out another's as a class reference. 0 where it
// refines nothing.
static int proto_base_descriptor(const struct sym *s, char *out, size_t cap) {
	const char *base = proto_base(s);
	if (!base || strlen(base) <= 2) return 0;
	for (unsigned k = 0; k < s->nreqs; k++) {
		const char *nm = syms[s->reqs[k]].name;
		if (!ends(nm, "Tb")) continue;
		static const char pfx[] = "base conformance descriptor for ";
		char *d = demangle_sym(nm);
		const char *colon = d && !strncmp(d, pfx, sizeof pfx - 1) ? strstr(d, ": ") : NULL;
		char *found = colon ? match_descriptor(colon + 2, 1) : NULL;
		free(d);
		if (found && snprintf(out, cap, "%s", found) < (int)cap) {
			free(found);
			return 1;
		}
		free(found);
		break;
	}
	// The standard library's protocols are their own two-letter substitution, Hashable SH. Any
	// other substitution refers back into the protocol's own name and is no symbol: the Claude
	// app's layer bound $sPAA0aD0Mp for URLRepresentableEnum's AppEnum.
	if (strlen(base) != 4 || base[0] != 'S') return 0;
	return snprintf(out, cap, "$s%.2sMp", base) < (int)cap;
}

// The base's descriptor name is given the room the table has always counted for it -- the
// protocol's own name and eight -- or its own length where that is more: room counted short would
// have overrun the table.
static size_t proto_bind_room(const struct sym *s) {
	char want[4096];
	size_t need = proto_base_descriptor(s, want, sizeof want) ? strlen(want) + 1 : 0;
	size_t room = strlen(s->name) + 8;
	return need > room ? need : room;
}

static uint64_t place_protos(uint64_t at) {
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_PROTO) continue;
		syms[i].type_name = syms[i].name[0] == '_' ? syms[i].name + 1 : syms[i].name;
		const char *names = assoc_names_of(syms[i].name);
		syms[i].addr = reserve(&at, 4, 24 + 8ull * syms[i].nreqs + strlen(syms[i].type_name) + 1 +
		                               (names ? strlen(names) + 1 : 0));
		for (unsigned k = 0; k < syms[i].nreqs; k++)
			syms[syms[i].reqs[k]].addr = syms[i].addr + 24 + 8ull * k;
		size_t plen = strlen(syms[i].name) - 2;
		char tl[8192];
		snprintf(tl, sizeof tl, "%.*sTL", (int)plen, syms[i].name);
		int j = find_sym(tl);
		if (j >= 0 && syms[j].kind == K_PROTO_TL) syms[j].addr = syms[i].addr + 16;
		bind_reserve(1, proto_bind_room(&syms[i]));
	}
	return at;
}

static void emit_protos(void) {
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_PROTO) continue;
		emit_at(syms[i].addr);
		uint64_t name_at = syms[i].addr + 24 + 8ull * syms[i].nreqs;
		const char *names = assoc_names_of(syms[i].name);
		uint64_t names_at = name_at + strlen(syms[i].type_name) + 1;
		uint32_t rec[6];
		int bound = sdk_class_bound(syms[i].name);
		rec[0] = PROTOCOL_FLAGS | (bound ? 0 : CLASS_CONSTRAINT_ANY);
		rec[1] = 0;                                       // no parent
		rec[2] = (uint32_t)(int32_t)((int64_t)name_at - (int64_t)(syms[i].addr + 8));
		rec[3] = 0;                                       // no Self constraint to check
		rec[4] = syms[i].nreqs;
		rec[5] = names ? (uint32_t)(int32_t)((int64_t)names_at - (int64_t)(syms[i].addr + 20)) : 0;
		put(rec, sizeof rec);
		for (unsigned k = 0; k < syms[i].nreqs; k++) {
			const char *nm = syms[syms[i].reqs[k]].name;
			const char *suf = nm + strlen(nm) - 2;
			uint32_t rk = !strcmp(suf, "Tb") ? 0u : !strcmp(suf, "Tq") ? 1u
			            : !strcmp(suf, "Tl") ? 7u : 8u;
			uint32_t req[2] = { rk, 0 };                  // no default implementation
			put(req, sizeof req);
		}
		put(syms[i].type_name, strlen(syms[i].type_name) + 1);
		if (names) put(names, strlen(names) + 1);
		// The class constraint is read off the base at load, unless the protocol is class-bound
		// itself: a base it shares with structs (Observable) would say it is not.
		char want[4096];
		if (bound) {
			fprintf(stderr, "   %s is class-bound, as the SDK declares it\n", syms[i].name);
		} else if (proto_base_descriptor(&syms[i], want, sizeof want)) {
			add_bind(syms[i].addr, BIND_CLASS_CONSTRAINT, bind_str(want));
		} else {
			fprintf(stderr, "   %s refines nothing to read a class constraint from\n",
			        syms[i].name);
		}
	}
}

const struct piece proto_records = { "protocol descriptors", IN_DATA, place_protos, emit_protos };

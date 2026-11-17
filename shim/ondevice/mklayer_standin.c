// Stand-ins: a nominal type this OS does not have, written here as a type descriptor -- with its
// metadata and an access function for a struct or enum, the same for a class, with the metaclass
// and read-only data the Objective-C runtime registers it from, and for a generic a metadata
// pattern, an instantiation cache and the functions the runtime calls to instantiate it. A
// metadata accessor the app imports for one is that access function.
//
// Also the layer's module descriptor, which every record of this and the other record units names
// as its parent.
#include "mklayer.h"
#include "mklayer_arm64.h"
#define FROZEN_LAYOUT_ENCODER
#include "../frozen_layout.h"

#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>

uint64_t module_at;
static uint32_t vwt_name;

// ---- the shapes table, derived here rather than carried ----
//
// A descriptor's generic arity is not in its own mangled name, so typegen recovers it by looking
// at how every *other* symbol in the gap spells the type out and taking the largest argument list.
// This is tools/typegen.py's components/_arguments/shape_in/measure, in C, against this OS's own
// demangler -- so the table is a property of the app and the OS rather than a file to ship.

// The argument slices of one `<...>`, counted; sets *pack for a parameter pack. The slice after a
// comma starts at the comma's next character, exactly as the Python does, because the "each "
// test is against that raw slice. A constrained extension prints its signature in the brackets --
// `Bindable<A where A: AnyObject, A: Observation.Observable>` -- and the commas after `where`
// separate requirements, not arguments: counted as arguments, they made Bindable two-parameter,
// and the Claude app's Bindable<Model> read a leftover register as the second type and trapped.
static int count_args(const char *t, size_t i, size_t *end, int *pack) {
	size_t len = strlen(t), start;
	int depth = 1, n = 0, in_where = 0;
	i++;
	start = i;
	for (; i < len; i++) {
		char c = t[i];
		if (depth == 1 && c == ' ' && !strncmp(t + i, " where ", 7)) in_where = 1;
		if (c == '<' || c == '{') depth++;
		else if (c == '}') depth--;
		else if (c == ',' && depth == 1 && in_where) continue;
		else if (c == '>' || (c == ',' && depth == 1)) {
			if (c == '>' && --depth) continue;
			size_t alen = i - start;
			if (memmem(t + start, alen, "Pack{", 5)) *pack = 1;
			if (alen >= 5 && !memcmp(t + start, "each ", 5)) *pack = 1;
			n++;
			if (c == '>') { *end = i + 1; return n; }
			start = i + 1;
		}
	}
	*end = i;
	return n;
}

// The arguments a spelled-out use gives every level of comps, summed, or -1 if it is not in it.
// Of the type's occurrences in the use, the one with the most arguments: a member's owner is
// printed without them, so in `X.init(A) -> X<A>` the first X says nothing and the second says one
// (SwiftUI._ControlWidgetAdaptor, whose initialiser was the only use the Claude app's gap had: a
// non-generic stand-in, and every widget bundle naming it at one argument failed to form).
static int shape_in(const char *use, char **comps, int nc, int *pack) {
	size_t ulen = strlen(use), c0 = strlen(comps[0]);
	int best = -1, best_pack = 0;
	for (const char *m = strstr(use, comps[0]); m; m = strstr(m + 1, comps[0])) {
		size_t after = (size_t)(m - use) + c0;
		char nx = after < ulen ? use[after] : 0;
		if ((nx >= 'A' && nx <= 'Z') || (nx >= 'a' && nx <= 'z') ||
		    (nx >= '0' && nx <= '9') || nx == '_') continue;        // \b after comps[0]
		size_t i = (size_t)(m - use);
		int total = 0, lp = 0, whole = 0;
		for (int k = 0; k < nc; k++) {
			size_t cl = strlen(comps[k]);
			if (strncmp(use + i, comps[k], cl)) break;
			i += cl;
			if (i < ulen && use[i] == '<') {
				size_t e;
				total += count_args(use, i, &e, &lp);
				i = e;
			}
			if (k + 1 == nc) { whole = 1; break; }
			if (i >= ulen || use[i] != '.') break;
			i++;
		}
		if (whole && total > best) { best = total; best_pack = lp; }
	}
	if (best >= 0) *pack = best_pack;
	return best;
}

// "nominal type descriptor for X.Y" -> the dotted components, with a leading extension stripped.
static int components(const char *dem, char *scratch, size_t cap, char **comps, int max) {
	static const char pfx[] = "nominal type descriptor for ";
	if (!dem || strncmp(dem, pfx, sizeof pfx - 1)) return 0;
	const char *p = dem + sizeof pfx - 1;
	if (!strncmp(p, "(extension in ", 14)) {
		const char *q = p + 14;
		while ((*q >= 'A' && *q <= 'Z') || (*q >= 'a' && *q <= 'z') ||
		       (*q >= '0' && *q <= '9') || *q == '_') q++;
		if (q[0] == ')' && q[1] == ':') p = q + 2;
	}
	if (strlen(p) + 1 > cap) return 0;
	memcpy(scratch, p, strlen(p) + 1);
	int n = 0;
	for (char *t = scratch; t && n < max; ) {
		comps[n++] = t;
		char *dot = strchr(t, '.');
		if (!dot) break;
		*dot = 0;
		t = dot + 1;
	}
	return n;
}

// ---- measuring, a use at a time ----
//
// Asking every symbol about every descriptor is quadratic: hours of shape_in() for a gap of the
// whole SDK. A use can only hold a type whose second component is an identifier where an
// identifier starts right after a '.' with that component as its prefix, so each use is read once
// instead, every such identifier is looked up a prefix at a time among the descriptors' second
// components, and shape_in() decides as before for the descriptors found that could follow that
// '.' (could_follow). One whose second component is not an identifier is still compared with every
// use. Uses are taken in the same order as before, so the last of the largest still sets the pack.

struct shape {
	unsigned sym;
	char *text, *comps[16];         // the components, in text
	int nc;
	size_t first_len;               // comps[0]'s
	size_t key_len;                 // comps[1], the key, when it is an identifier; 0 otherwise
	uint64_t key_hash;
	int params, pack, found;
	unsigned seen;                  // the last use compared with: its place in the order, plus one
	int next;                       // the next shape with the same key, or -1
};

static int ident_char(char c) {
	return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
}

// The shapes by key, open addressed: each slot is the first shape with that key, plus one.
static int *key_slot;
static size_t key_slots;

static int key_find(const struct shape *sh, uint64_t h, const char *key, size_t len) {
	for (size_t at = h & (key_slots - 1); key_slot[at]; at = (at + 1) & (key_slots - 1)) {
		const struct shape *s = &sh[key_slot[at] - 1];
		if (s->key_hash == h && s->key_len == len && !memcmp(s->comps[1], key, len))
			return key_slot[at] - 1;
	}
	return -1;
}

static void key_insert(struct shape *sh, int k) {
	size_t at = sh[k].key_hash & (key_slots - 1);
	for (; key_slot[at]; at = (at + 1) & (key_slots - 1)) {
		struct shape *s = &sh[key_slot[at] - 1];
		if (s->key_hash == sh[k].key_hash && s->key_len == sh[k].key_len &&
		    !memcmp(s->comps[1], sh[k].comps[1], sh[k].key_len)) {
			sh[k].next = s->next;
			s->next = k;
			return;
		}
	}
	key_slot[at] = k + 1;
}

// What shape_in() needs of the '.' before the key: that it follows the first component, or the '>'
// closing that component's arguments; and where the key is not the last component, that the
// identifier after the '.' ends with it, at a '<' or a '.'.
static int could_follow(const struct shape *s, const char *use, const char *dot) {
	size_t at = (size_t)(dot - use);
	if (!(at > 0 && dot[-1] == '>') &&
	    (at < s->first_len || memcmp(dot - s->first_len, s->comps[0], s->first_len)))
		return 0;
	return s->nc == 2 || !ident_char(dot[1 + s->key_len]);
}

static void measure_one(struct shape *s, const char *use, unsigned j, unsigned seen) {
	if (s->sym == j || s->seen == seen) return;
	s->seen = seen;
	int lp = 0, n = shape_in(use, s->comps, s->nc, &lp);
	if (n < 0) return;
	s->found = 1;
	if (n >= s->params) { s->params = n; s->pack = lp; }
}

// Every shape's measure, from the uses in `order`.
static void measure(struct shape *sh, unsigned n_sh, char **dem, const unsigned *order) {
	key_slots = 1024;
	while (key_slots < 2 * (size_t)n_sh + 2) key_slots *= 2;
	key_slot = calloc(key_slots, sizeof *key_slot);
	size_t longest = 0;
	unsigned *scan = malloc((n_sh ? n_sh : 1) * sizeof *scan), n_scan = 0;
	for (unsigned k = 0; k < n_sh; k++) {
		struct shape *s = &sh[k];
		s->next = -1;
		const char *key = s->nc >= 2 ? s->comps[1] : "";
		size_t len = 0;
		uint64_t h = FNV_BASIS;
		while (ident_char(key[len])) h = fnv_step(h, key[len++]);
		if (!len || key[len]) { scan[n_scan++] = k; continue; }
		s->first_len = strlen(s->comps[0]);
		s->key_len = len;
		s->key_hash = h;
		if (len > longest) longest = len;
		key_insert(sh, (int)k);
	}
	for (unsigned oj = 0; oj < nsyms; oj++) {
		unsigned j = order[oj];
		const char *use = dem[j];
		if (!use) continue;
		for (unsigned k = 0; k < n_scan; k++) measure_one(&sh[scan[k]], use, j, oj + 1);
		for (const char *dot = strchr(use, '.'); dot; dot = strchr(dot + 1, '.')) {
			uint64_t h = FNV_BASIS;
			for (size_t len = 1; len <= longest && ident_char(dot[len]); len++) {
				h = fnv_step(h, dot[len]);
				for (int k = key_find(sh, h, dot + 1, len); k >= 0; k = sh[k].next)
					if (could_follow(&sh[k], use, dot)) measure_one(&sh[k], use, j, oj + 1);
			}
		}
	}
	free(scan);
	free(key_slot);
	key_slot = NULL;
}

// ---- generic requirements, from the SDK ----
//
// A generic type's requirements are not in any mangled name that uses it, yet each conformance
// requirement adds a key argument: a witness table the caller passes after the metadata, and the
// access function takes more than three key arguments as a pointer to them in x1. A stand-in that
// declares fewer than the real type read that pointer as metadata: GroupElementsOfContent<Subviews:
// View, Content: View> takes four, and ChatGPT died in its access function. tools/mkshim.py writes
// what the SDK's symbol graphs say about each new generic type, generic-requirements.txt: the
// descriptor, its parameter count, and `index:protocol descriptor` per requirement that adds a key
// argument, or `?` where their order is not certain.

struct req_row { char *sym; unsigned params; char *reqs; };
static struct req_row *req_rows;
static unsigned n_req_rows;

static int cmp_req_row(const void *a, const void *b) {
	return strcmp(((const struct req_row *)a)->sym, ((const struct req_row *)b)->sym);
}

int standin_read_requirements(const char *path) {
	FILE *f = fopen(path, "r");
	if (!f) return 0;
	char line[8192];
	unsigned cap = 0;
	while (fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		char *params = strchr(line, '\t');
		char *reqs = params ? strchr(params + 1, '\t') : NULL;
		if (!reqs) continue;
		*params++ = 0;
		*reqs++ = 0;
		if (n_req_rows == cap) {
			cap = cap ? cap * 2 : 256;
			req_rows = realloc(req_rows, cap * sizeof *req_rows);
		}
		req_rows[n_req_rows++] = (struct req_row){ strdup(line),
		                                           (unsigned)strtoul(params, NULL, 10),
		                                           strdup(reqs) };
	}
	fclose(f);
	qsort(req_rows, n_req_rows, sizeof *req_rows, cmp_req_row);
	return 1;
}

// The protocols the requirements name: this OS's through a bind slot, or the layer's own
// descriptor where it synthesised the protocol or, for one this OS does not declare, writes it
// (proto_written).
#define MAX_REQ_PROTOS 64
static struct { char *descriptor; int layer, used; uint64_t slot_at; } req_protos[MAX_REQ_PROTOS];
static unsigned n_req_protos;
// The mangled names of the parameters a requirement is about, x, q_, q0_, ... up to the highest
// one any requirement names, one after another.
static uint64_t req_names_at;
static unsigned n_req_names;

static int req_proto_of(const char *descriptor) {
	for (unsigned k = 0; k < n_req_protos; k++)
		if (!strcmp(req_protos[k].descriptor, descriptor)) return (int)k;
	if (n_req_protos == MAX_REQ_PROTOS) return -1;
	char under[600];
	snprintf(under, sizeof under, "_%s", descriptor);
	int layer = find_sym(under);
	if (layer >= 0 && syms[layer].kind != K_PROTO) layer = -1;
	if (layer < 0 && !os_sym(descriptor)) {
		char *text = demangle_one(descriptor);
		layer = text ? proto_written(text, descriptor) : -1;
		free(text);
		if (layer < 0) return -1;
	}
	req_protos[n_req_protos].descriptor = strdup(descriptor);
	req_protos[n_req_protos].layer = layer;
	return (int)n_req_protos++;
}

// Depth 0, index n: x, then q_, q0_, q1_, ... as swiftc spells a type's own parameters.
static void param_mangling(unsigned n, char *out, size_t cap) {
	if (!n) snprintf(out, cap, "x");
	else if (n == 1) snprintf(out, cap, "q_");
	else snprintf(out, cap, "q%u_", n - 2);
}

static uint64_t param_name_offset(unsigned n) {
	uint64_t off = 0;
	for (unsigned k = 0; k < n; k++) {
		char m[16];
		param_mangling(k, m, sizeof m);
		off += strlen(m) + 1;
	}
	return off;
}

static const struct req_row *requirements_row(const char *sym) {
	struct req_row key = { (char *)sym, 0, NULL };
	return n_req_rows ? bsearch(&key, req_rows, n_req_rows, sizeof *req_rows, cmp_req_row) : NULL;
}

// Declares a generic stand-in's requirements where the table states them with certainty; anything
// less leaves the stand-in as it was and says why in the report, rather than declaring a guess. By
// index: a protocol the layer writes for a requirement is a symbol added to the table.
static void plan_requirements(unsigned i) {
	struct sym *s = &syms[i];
	const struct req_row *row = requirements_row(s->name);
	if (!row) return;                         // a type the SDK's graphs leave out, an underscored one
	if (!strcmp(row->reqs, "?")) { s->req_hazard = "requirements-unknown"; goto unknown; }
	if (row->params != s->params) { s->req_hazard = "requirements-arity"; goto unknown; }
	if (!*row->reqs) return;                  // stated, and there are none
	if (s->is_pack) { s->req_hazard = "requirements-pack"; goto unknown; }
	unsigned params = s->params, n = 1;
	for (const char *p = row->reqs; *p; p++) n += *p == ' ';
	struct keyreq *reqs = calloc(n, sizeof *reqs);
	unsigned got = 0;
	for (const char *p = row->reqs; *p && got < n; ) {
		char *end, descriptor[600];
		unsigned param = (unsigned)strtoul(p, &end, 10);
		size_t len = *end == ':' ? strcspn(end + 1, " ") : 0;
		if (!len || len >= sizeof descriptor || param >= params) break;
		memcpy(descriptor, end + 1, len);
		descriptor[len] = 0;
		int proto = req_proto_of(descriptor);
		if (proto < 0) break;
		reqs[got++] = (struct keyreq){ param, (unsigned)proto };
		for (p = end + 1 + len; *p == ' '; p++) {}
	}
	s = &syms[i];
	// A protocol the layer cannot write either -- the gap has its descriptor as the pack's: a
	// requirement naming nothing is a crash the first time the runtime checks it, so the stand-in
	// keeps the shape it had.
	if (got != n) {
		free(reqs);
		s->req_hazard = "requirements-unresolved";
		goto unknown;
	}
	s->nkeyreqs = got;
	s->keyreqs = reqs;
	for (unsigned k = 0; k < got; k++) {
		req_protos[reqs[k].proto].used = 1;
		if (reqs[k].param + 1 > n_req_names) n_req_names = reqs[k].param + 1;
	}
	stats.n_generic_reqs++;
	return;
unknown:
	stats.n_generic_unknown++;
}

// ---- frozen layouts, from the SDK ----
//
// A stand-in has the empty tuple's witnesses, size 0, which is wrong for a @frozen type: the app
// compiles its layout in. ChatGPT writes `_ContainerValueWritingModifier<Bool>` as a key path and a
// Bool and `ScrollPhase?` as one byte whose nil is 5, while SwiftUI and ChatGPT's own
// runtime-laid-out structs sized them at 0. tools/mkshim.py writes frozen-layouts.txt -- each
// frozen type's fields, or an enum's case count -- and frozen_layout.h's encoder turns a row into
// the table the shim lays the type out from (docs/ondevice-frozen.md).

struct frozen_row { char *sym; char *line; };
static struct frozen_row *frozen_rows;
static unsigned n_frozen_rows;

static int cmp_frozen_row(const void *a, const void *b) {
	return strcmp(((const struct frozen_row *)a)->sym, ((const struct frozen_row *)b)->sym);
}

int standin_read_frozen(const char *path) {
	FILE *f = fopen(path, "r");
	if (!f) return 0;
	char line[16384];
	unsigned cap = 0;
	while (fgets(line, sizeof line, f)) {
		if (line[0] == '#' || line[0] == '\n') continue;
		line[strcspn(line, "\r\n")] = 0;
		char *tab = strchr(line, '\t');
		if (!tab) continue;
		if (n_frozen_rows == cap) {
			cap = cap ? cap * 2 : 256;
			frozen_rows = realloc(frozen_rows, cap * sizeof *frozen_rows);
		}
		frozen_rows[n_frozen_rows++] = (struct frozen_row){ strndup(line, (size_t)(tab - line)),
		                                                    strdup(line) };
	}
	fclose(f);
	qsort(frozen_rows, n_frozen_rows, sizeof *frozen_rows, cmp_frozen_row);
	return 1;
}

// The rows as read, for a stub returning a frozen type the gap may not name (mklayer_stubs.c): how
// many, and row i's descriptor and whole line.
unsigned standin_frozen_rows(void) {
	return n_frozen_rows;
}

const char *standin_frozen_row(unsigned i, const char **line) {
	*line = frozen_rows[i].line;
	return frozen_rows[i].sym;
}

static int frozen_is_enum(const struct frozen_table *t) {
	return t->records == 1 && t->fields == 1 && t->field[0].kind == FROZEN_ENUM;
}

// Gives a stand-in its table where the row fits it; anything that does not fit leaves the stand-in
// as it was -- the empty one -- and is counted, never written half right.
static void plan_frozen(struct sym *s) {
	struct frozen_row key = { s->name, NULL };
	const struct frozen_row *row = n_frozen_rows ? bsearch(&key, frozen_rows, n_frozen_rows,
	                                                        sizeof *frozen_rows, cmp_frozen_row)
	                                             : NULL;
	if (!row) return;
	unsigned char buf[16384];
	char descriptor[1024];
	size_t len = frozen_encode_row(row->line, buf, sizeof buf, descriptor, sizeof descriptor);
	const struct frozen_table *t = (const void *)buf;
	int refused = !len;
	if (!refused) {
		int is_enum = frozen_is_enum(t);
		// A struct's row on an enum's descriptor or the other way round: the metadata kind and the
		// descriptor's fields would disagree with the witnesses.
		refused = is_enum != (s->nominal == 'O');
		// A generic stand-in without the real type's requirements takes fewer key arguments than
		// the app passes, so the field offsets would not be where the app reads them.
		refused |= s->kind == K_STANDIN_GENERIC && s->req_hazard != NULL;
		for (uint32_t k = 0; k < t->records && !refused; k++)
			if (t->field[k].kind == FROZEN_PARAM)
				refused = s->kind != K_STANDIN_GENERIC || t->field[k].arg >= s->params;
	}
	if (refused) {
		stats.n_frozen_refused++;
		return;
	}
	s->frozen = malloc(len);
	memcpy(s->frozen, buf, len);
	s->frozen_len = (uint32_t)len;
	if (frozen_is_enum(t)) {
		s->frozen_cases = t->field[0].arg;
		stats.n_frozen_enum++;
	} else {
		s->frozen_fields = t->fields;
	}
	stats.n_frozen++;
}

// The field offset vector a frozen struct's metadata carries: 32 bits a field, to a word.
static uint64_t frozen_offsets_size(const struct sym *s) {
	return ((uint64_t)s->frozen_fields * 4 + 7) & ~7ull;
}

// ---- stand-ins by type name ----
//
// The stubs and the register counts ask whether a type is a stand-in once per symbol and
// parameter, so the stand-ins are hashed by type name once planned, each name's in the table's
// order -- class stand-ins with them, which a stub's result asks about too. A later step can only
// make a stand-in something else -- an equivalent type -- never make one, so a lookup takes the
// first that still is the kind it asks for.

static int *named_slot;         // the first stand-in with a type name, plus one
static int *named_next;         // per symbol, the next stand-in with its type name, or -1
static size_t named_slots;

static int is_standin(const struct sym *s) {
	return s->kind == K_STANDIN || s->kind == K_STANDIN_GENERIC;
}

static int is_class_standin(const struct sym *s) {
	return s->kind == K_STANDIN_CLASS;
}

static int same_name(unsigned i, const char *t, size_t n) {
	return strlen(syms[i].type_name) == n && !memcmp(syms[i].type_name, t, n);
}

static void index_standins(void) {
	named_slots = 1024;
	while (named_slots < 2 * (size_t)nsyms + 2) named_slots *= 2;
	named_slot = calloc(named_slots, sizeof *named_slot);
	named_next = malloc((nsyms ? nsyms : 1) * sizeof *named_next);
	// Backwards, each pushed in front of its name's chain, so a chain is in the table's order.
	for (unsigned i = nsyms; i-- > 0; ) {
		named_next[i] = -1;
		if ((!is_standin(&syms[i]) && !is_class_standin(&syms[i])) || !syms[i].type_name)
			continue;
		size_t n = strlen(syms[i].type_name);
		size_t at = fnv_bytes(syms[i].type_name, n) & (named_slots - 1);
		while (named_slot[at] && !same_name((unsigned)named_slot[at] - 1, syms[i].type_name, n))
			at = (at + 1) & (named_slots - 1);
		named_next[i] = named_slot[at] - 1;
		named_slot[at] = (int)i + 1;
	}
}

// The first symbol named t[0, n) that `want` takes, or -1.
static int first_named(const char *t, size_t n, int (*want)(const struct sym *)) {
	if (!named_slots) return -1;
	size_t at = fnv_bytes(t, n) & (named_slots - 1);
	for (; named_slot[at]; at = (at + 1) & (named_slots - 1)) {
		if (!same_name((unsigned)named_slot[at] - 1, t, n)) continue;
		for (int i = named_slot[at] - 1; i >= 0; i = named_next[i])
			if (want(&syms[i])) return i;
		return -1;
	}
	return -1;
}

int standin_named(const char *t, size_t n) {
	return first_named(t, n, is_standin);
}

int class_standin_named(const char *t, size_t n) {
	return first_named(t, n, is_class_standin);
}

// ---- planning ----

// How much of a type's metadata accessor ("VMa", "OMa", "CMa") or a struct's or enum's metadata
// symbol ("VN", "ON") names the type, the part its descriptor shares; 0 for any other symbol.
static size_t metadata_stem(const struct sym *s) {
	size_t ln = strlen(s->name);
	if (ln < 6) return 0;
	if (s->kind == K_CODE && (ends(s->name, "VMa") || ends(s->name, "OMa") || ends(s->name, "CMa")))
		return ln - 2;
	if (s->kind == K_DATA && (ends(s->name, "VN") || ends(s->name, "ON"))) return ln - 1;
	return 0;
}

// The descriptor of the type a gap symbol reaches without it, into `mn`: a type's metadata
// accessor or symbol, or a conformance of a type this OS does not have (mklayer_conform.c reads
// which). 0 for any other symbol.
static int reached_type(const struct sym *s, char *mn, size_t cap) {
	size_t stem = metadata_stem(s);
	if (stem) return strncmp(s->name, "_$s", 3) ? 0 : snprintf(mn, cap, "%.*sMn", (int)stem,
	                                                             s->name) < (int)cap;
	return s->kind == K_DATA && (ends(s->name, "Mc") || ends(s->name, "WP")) &&
	       conform_type_descriptor(s->name, mn, cap);
}

// The shapes table is per OS pair, derived once by typegen: a descriptor's generic arity is not in
// its own mangled name, so it is data the writer is told rather than something it can work out --
// or, with --derive-standins, works out from the gap and this OS's demangler instead of reading a
// file. The rows are written out when asked (--dump-standins) so they can be diffed against the
// table typegen produced.
int standin_plan(int derive, const char *dumpfile, const char *standinfile) {
	// A type the app reaches only through its metadata accessor, its metadata symbol or a
	// conformance has no descriptor in the gap, so nothing below would give it a stand-in: the
	// accessor would be a stub handing back a null metadata pointer -- 13 of Goodnotes' were --
	// the symbol a zero word, and the conformance a zero word with no type to be one of. Its
	// descriptor is added here, marked as not the app's own, so the measuring below sizes it like
	// any other and each can be the stand-in's.
	unsigned first_synthetic = nsyms;
	if (derive) {
		unsigned have = nsyms;
		for (unsigned i = 0; i < have; i++) {
			char mn[8192];
			if (!reached_type(&syms[i], mn, sizeof mn)) continue;
			if (find_sym(mn) >= 0) continue;
			unsigned k = add_sym(mn);
			syms[k].kind = K_DATA;
			syms[k].synthetic = 1;
		}
	}
	if (derive) {
		if (!load_demangler()) {
			fprintf(stderr, "no swift_demangle_getDemangledName on this OS\n");
			return 0;
		}
		char **dem = calloc(nsyms, sizeof *dem);
		for (unsigned i = 0; i < nsyms; i++) {
			const char *s = syms[i].name;
			dem[i] = demangle_one(s[0] == '_' ? s + 1 : s);
		}
		phase("demangle");
		// Sorted, because measure keeps the last of equal-sized uses and the gap file's order is
		// a hash walk: the table has to come out the same every run.
		unsigned *order = syms_by_name();
		phase("sort");
		// The descriptors to measure, in that order.
		struct shape *sh = NULL;
		unsigned n_sh = 0, cap_sh = 0;
		for (unsigned oi = 0; oi < nsyms; oi++) {
			unsigned i = order[oi];
			size_t ln = strlen(syms[i].name);
			if (ln < 5 || strcmp(syms[i].name + ln - 2, "Mn")) continue;
			char kind = syms[i].name[ln - 3];
			if (kind != 'V' && kind != 'O' && kind != 'C') continue;
			if (strncmp(syms[i].name, "_$s", 3) && strncmp(syms[i].name, "$s", 2)) continue;
			char scratch[4096];
			if (n_sh == cap_sh) {
				cap_sh = cap_sh ? cap_sh * 2 : 256;
				sh = realloc(sh, cap_sh * sizeof *sh);
			}
			struct shape *s = &sh[n_sh];
			memset(s, 0, sizeof *s);
			s->nc = components(dem[i], scratch, sizeof scratch, s->comps, 16);
			if (!s->nc) { stats.n_unmeasured++; continue; }
			size_t used = (size_t)(s->comps[s->nc - 1] - scratch) + strlen(s->comps[s->nc - 1]) + 1;
			s->text = malloc(used);
			memcpy(s->text, scratch, used);
			for (int k = 0; k < s->nc; k++) s->comps[k] = s->text + (s->comps[k] - scratch);
			s->sym = i;
			n_sh++;
		}
		measure(sh, n_sh, dem, order);
		FILE *df = dumpfile ? fopen(dumpfile, "w") : NULL;
		for (unsigned si = 0; si < n_sh; si++) {
			unsigned i = sh[si].sym;
			char kind = syms[i].name[strlen(syms[i].name) - 3];
			char **comps = sh[si].comps;
			int nc = sh[si].nc, params = sh[si].params, pack = sh[si].pack;
			if (!sh[si].found) { stats.n_unmeasured++; continue; }
			char dotted[4096];
			size_t at = 0;
			for (int k = 0; k < nc && at < sizeof dotted; k++)
				at += (size_t)snprintf(dotted + at, sizeof dotted - at, "%s%s",
				                       k ? "." : "", comps[k]);
			if (df) fprintf(df, "%s\t%d\t%d\t%s\n", syms[i].name, params, pack, dotted);
			if (syms[i].kind == K_SKIP || syms[i].kind == K_ALIAS) continue;
			// One trailing pack and nothing before it is the shape the gap asks for; anything
			// else would need the pack-shape region indexed differently, so it is refused.
			if (pack && params != 1) { stats.standin_pack++; continue; }
			// A non-generic class gets a descriptor and nothing else; a generic one is refused,
			// because its metadata pattern is where the class shape stops being a variation on
			// the struct one.
			if (kind == 'C') {
				if (params) { stats.standin_class++; continue; }
				syms[i].nominal = kind;
				syms[i].type_name = strdup(dotted);
				syms[i].kind = K_STANDIN_CLASS;
				stats.n_class++;
				continue;
			}
			syms[i].nominal = kind;
			syms[i].type_name = strdup(dotted);
			if (params) { syms[i].kind = K_STANDIN_GENERIC; syms[i].params = (unsigned)params;
			              syms[i].is_pack = pack ? 1 : 0; stats.n_generic++; }
			else        { syms[i].kind = K_STANDIN; stats.n_standin++; }
		}
		if (df) fclose(df);
		for (unsigned si = 0; si < n_sh; si++) free(sh[si].text);
		free(sh);
		for (unsigned i = 0; i < nsyms; i++) free(dem[i]);
		free(dem);
		free(order);
		phase("measure");
	}
	if (standinfile) {
		FILE *tf = fopen(standinfile, "r");
		if (!tf) { perror(standinfile); return 0; }
		char tl[8192];
		while (fgets(tl, sizeof tl, tf)) {
			if (*tl == '#' || *tl == '\n') continue;
			char *f[4] = {0};
			unsigned nf = 0;
			for (char *q = tl; *q && nf < 4; ) {
				f[nf++] = q;
				while (*q && *q != '\t' && *q != '\n') q++;
				if (*q) *q++ = 0;
			}
			if (nf < 4 || !f[0] || !*f[0]) continue;
			unsigned params = (unsigned)strtoul(f[1], NULL, 10);
			int at = find_sym(f[0]);
			struct sym *found = at >= 0 ? &syms[at] : NULL;
			if (!found || found->kind == K_SKIP || found->kind == K_ALIAS) continue;
			// The kind is the letter before the Mn, and it is not a flag bit: a class descriptor
			// has a different tail and metadata the ObjC runtime has to accept, so a class
			// described as a struct is wrong in a way the name check cannot see.
			size_t n = strlen(f[0]);
			char nominal = n >= 3 ? f[0][n - 3] : 'V';
			int file_pack = params && f[2] && *f[2] != '0';
			if (file_pack && params != 1) { stats.standin_pack++; continue; }
			if (nominal == 'C') {
				if (params) { stats.standin_class++; continue; }
				found->nominal = nominal;
				found->type_name = strdup(f[3]);
				found->kind = K_STANDIN_CLASS;
				stats.n_class++;
				continue;
			}
			if (nominal != 'V' && nominal != 'O') { stats.standin_class++; continue; }
			found->nominal = nominal;
			found->type_name = strdup(f[3]);
			if (params) {
				found->kind = K_STANDIN_GENERIC;
				found->params = params;
				found->is_pack = file_pack ? 1 : 0;
				stats.n_generic++;
			} else {
				found->kind = K_STANDIN;
				stats.n_standin++;
			}
		}
		fclose(tf);
	}

	// A generic stand-in added above is kept only where a row states its requirements with
	// certainty: the report leaves out what mklayer added for its own use, so a hazard on one
	// would go unsaid.
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_STANDIN_GENERIC) continue;
		const struct req_row *row = syms[i].synthetic ? requirements_row(syms[i].name) : NULL;
		if (!syms[i].synthetic || (row && strcmp(row->reqs, "?") && row->params == syms[i].params))
			plan_requirements(i);
	}

	// A class the SDK says is generic, which nothing in the gap spelled with its arguments -- its
	// accessor's name spells none -- keeps the descriptor alone: a class written here is one
	// metadata, where the real one is a metadata per set of arguments.
	for (unsigned i = 0; i < nsyms; i++) {
		const struct req_row *row = syms[i].kind == K_STANDIN_CLASS
		                            ? requirements_row(syms[i].name) : NULL;
		if (row) syms[i].params = row->params;
	}

	// A descriptor added above that did not become a stand-in -- one nothing measures, a generic
	// whose requirements are not certain, a generic class -- is dropped again: it was never the
	// app's to answer. They are the tail of the table, with the protocols the layer writes for a
	// requirement, so the tail is compacted in place and those protocols found again by name.
	unsigned out_i = first_synthetic;
	for (unsigned i = first_synthetic; i < nsyms; i++) {
		const struct req_row *row = syms[i].kind == K_STANDIN_GENERIC
		                            ? requirements_row(syms[i].name) : NULL;
		int certain = row && strcmp(row->reqs, "?") && row->params == syms[i].params &&
		              !syms[i].req_hazard;
		if (syms[i].kind == K_STANDIN || (syms[i].kind == K_STANDIN_CLASS && !syms[i].params) ||
		    syms[i].kind == K_PROTO || certain)
			syms[out_i++] = syms[i];
		else
			free(syms[i].name);
	}
	nsyms = out_i;
	reindex_syms();
	for (unsigned k = 0; k < n_req_protos; k++) {
		if (req_protos[k].layer < (int)first_synthetic) continue;
		char under[600];
		snprintf(under, sizeof under, "_%s", req_protos[k].descriptor);
		req_protos[k].layer = find_sym(under);
	}

	for (unsigned i = 0; i < nsyms; i++)
		if (syms[i].kind == K_STANDIN || syms[i].kind == K_STANDIN_GENERIC)
			plan_frozen(&syms[i]);
	index_standins();
	return 1;
}

// A value type's metadata accessor, where the type has a stand-in, returns that stand-in's
// metadata, complete, instead of a null pointer. Its metadata symbol, which an app reads directly
// for a frozen type, is that metadata rather than a zero word: the runtime took ScrollPhase's zero
// word for a class and faulted checking its state under ChatGPT's home view.
void standin_plan_accessors(void) {
	for (unsigned i = 0; i < nsyms; i++) {
		size_t stem = metadata_stem(&syms[i]);
		int direct = syms[i].kind == K_DATA;
		if (!stem && (syms[i].kind != K_CODE || !ends(syms[i].name, "Ma"))) continue;
		if (!stem) stem = strlen(syms[i].name) - 2;
		char mn[8192];
		snprintf(mn, sizeof mn, "%.*sMn", (int)stem, syms[i].name);
		// A generic one too: its access function takes the request and the key arguments as a
		// metadata accessor is called. Left a stub, GroupElementsOfContent's Ma handed ChatGPT a
		// null metadata, and Group<null> faulted resolving a body type. A generic has no metadata
		// symbol of its own; the runtime makes one per set of arguments. And a class's, which
		// ChatGPT reads the instance size and alignment out of to allocate one.
		int j = find_sym(mn);
		if (j >= 0 && (syms[j].kind == K_STANDIN ||
		               (!direct && (syms[j].kind == K_STANDIN_GENERIC ||
		                            (syms[j].kind == K_STANDIN_CLASS && !syms[j].params))))) {
			syms[i].kind = direct ? K_STANDIN_METADATA : K_ACCESSOR;
			syms[i].standin = (unsigned)j;
		}
	}
}

// ---- the kinds ----

// A generic stand-in that is another type of this OS (mklayer_equiv.c) is that type's metadata:
// only the runtime's lookup by name calls its access function, with the arguments its own
// descriptor gathers, so what it declares of the SDK's requirements does not matter there.
static const char *standin_outcome(const struct sym *s, const char **hazard) {
	if (s->equivalent) {
		*hazard = NULL;
		return "equivalent";
	}
	*hazard = s->kind == K_STANDIN_GENERIC ? s->req_hazard : NULL;
	return "standin";
}

// One word per key argument: each parameter, a pack's shape class, and a witness table per
// requirement, in that order. The descriptor, the instantiation function's extra data and the
// access function's calling convention all count the same thing, so they count it here.
unsigned standin_key_args(const struct sym *s) {
	return s->params + (s->is_pack ? 1 : 0) + s->nkeyreqs;
}

// A stand-in laid out from a frozen table says so, and how: its fields' count, or its cases'.
static void standin_report(FILE *f, const struct sym *s) {
	if (s->equivalent) {
		fputs(", \"target\": ", f);
		put_json_string(f, s->equivalent->text);
	}
	if (s->frozen_cases) fprintf(f, ", \"frozen\": \"enum of %u cases\"", s->frozen_cases);
	else if (s->frozen) fprintf(f, ", \"frozen\": \"%u fields\"", s->frozen_fields);
}

// The descriptor is what the app imports; a generic's metadata is instantiated by the runtime
// rather than written here.
const struct kind kind_standin = { "stand-in", EXPORT_ADDR, IN_DATA, NULL, 1, standin_outcome,
                                   standin_report };
const struct kind kind_standin_generic = { "generic stand-in", EXPORT_ADDR, IN_DATA, NULL, 1,
                                           standin_outcome, standin_report };
const struct kind kind_standin_class = { "class stand-in", EXPORT_ADDR, IN_DATA, NULL, 1,
                                         standin_outcome, NULL };
const struct kind kind_accessor = { "stand-in accessor", EXPORT_ADDR, IN_TEXT, NULL, 0,
                                    standin_outcome, NULL };
const struct kind kind_standin_metadata = { "stand-in metadata", EXPORT_ADDR, IN_DATA, NULL, 0,
                                            standin_outcome, NULL };

// ---- __TEXT: access functions ----

// The shared slots a class stand-in's code calls through: swift_once, swift_instantiateObjCClass,
// which hands the Objective-C runtime a class written as a compiler writes one
// (objc_readClassPair), and swift_deallocClassInstance.
static uint64_t class_once_at, class_register_at, class_dealloc_at;

// A class's access function, sixteen instructions, and its instances' destroyer, five. The first
// call registers the class with the Objective-C runtime, once whichever thread gets there first --
// what an image's class list would have it do at load -- and every call returns the metadata,
// complete. The destroyer is a class with no stored properties' deinit: the object freed at the
// size and alignment the metadata gives it.
#define CLASS_ACCESSOR_WORDS 16
#define CLASS_DESTROYER_WORDS 5

// Whether a class stand-in is written as a class: one the SDK says is generic is its descriptor
// alone, with no metadata and no access function, as every class stand-in once was.
static int class_written(const struct sym *s) {
	return s->kind == K_STANDIN_CLASS && !s->params;
}

// A stand-in's metadata access function: four instructions returning its metadata, complete.
// The descriptor names it, which is how the runtime gets from a mangled name to the metadata:
// without one, any name with a stand-in in it failed to resolve, and ChatGPT's login screen
// died on a body type holding SwiftUI.AutomaticHoverEffect. The type's Ma symbol, where the
// app imports one, is the same code.
static uint64_t place_accessors(uint64_t at) {
	for (unsigned i = 0; i < nsyms; i++)
		if (syms[i].kind == K_STANDIN) syms[i].accessor_addr = reserve(&at, 4, 16);
		else if (class_written(&syms[i]))
			syms[i].accessor_addr = reserve(&at, 4, 4 * (CLASS_ACCESSOR_WORDS +
			                                             CLASS_DESTROYER_WORDS));
	return at;
}

// Where a class stand-in's records are, from its descriptor on: the descriptor and its name, then
// on a word the metadata, three words before its address point and ten after, the metaclass, the
// class's and the metaclass's read-only data, the once token and the Objective-C name.
struct class_records { uint64_t md, metaclass, ro, ro_meta, token, objc_name, end; };
#define CLASS_DESCRIPTOR 44
#define CLASS_HEADER (3 * 8)
#define CLASS_METADATA (CLASS_HEADER + 10 * 8)
#define CLASS_METACLASS (5 * 8)
#define CLASS_RO 72

// The Objective-C name of a class stand-in: what swiftc gives a class of that module and name,
// _TtC9MetricKit13MetricManager, every component of a nested one's length-prefixed the same way.
static void objc_class_name(const struct sym *s, char *out, size_t cap) {
	size_t o = (size_t)snprintf(out, cap, "_TtC");
	for (const char *c = s->type_name; *c && o < cap; ) {
		size_t n = strcspn(c, ".");
		o += (size_t)snprintf(out + o, cap - o, "%zu%.*s", n, (int)n, c);
		c += n + (c[n] == '.');
	}
}

// From `base`, which is on a word: the descriptor's address, or 0 for the records' sizes.
static struct class_records class_records(const struct sym *s, uint64_t base) {
	char name[1024];
	objc_class_name(s, name, sizeof name);
	struct class_records r;
	r.md = base + ((CLASS_DESCRIPTOR + strlen(s->type_name) + 1 + 7) & ~7ull) + CLASS_HEADER;
	r.metaclass = r.md - CLASS_HEADER + CLASS_METADATA;
	r.ro = r.metaclass + CLASS_METACLASS;
	r.ro_meta = r.ro + CLASS_RO;
	r.token = r.ro_meta + CLASS_RO;
	r.objc_name = r.token + 8;
	r.end = r.objc_name + strlen(name) + 1;
	return r;
}

// swift_once(token, swift_instantiateObjCClass, class), the class and a complete state back; then
// swift_deallocClassInstance(object, 16, 7).
static void emit_class_code(const struct sym *s) {
	struct class_records r = class_records(s, s->addr);
	int64_t pc = (int64_t)s->accessor_addr;
	uint32_t ins[CLASS_ACCESSOR_WORDS + CLASS_DESTROYER_WORDS] = {
	    0xa9bf7bfdu,                                      // stp x29, x30, [sp, #-16]!
	    0x910003fdu,                                      // mov x29, sp
	    adrp(0, pc + 8, (int64_t)r.token),
	    add_imm(0, 0, (unsigned)(r.token & 0xfff)),
	    adrp(1, pc + 16, (int64_t)class_register_at),
	    ldr_x(1, 1, (unsigned)(class_register_at & 0xfff)),
	    adrp(2, pc + 24, (int64_t)r.md),
	    add_imm(2, 2, (unsigned)(r.md & 0xfff)),
	    adrp(16, pc + 32, (int64_t)class_once_at),
	    ldr_x(16, 16, (unsigned)(class_once_at & 0xfff)),
	    blr_x(16),
	    adrp(0, pc + 44, (int64_t)r.md),
	    add_imm(0, 0, (unsigned)(r.md & 0xfff)),
	    movz_x(1, 0, 0),                                  // complete
	    0xa8c17bfdu,                                      // ldp x29, x30, [sp], #16
	    0xd65f03c0u,                                      // ret
	    movz_w(1, 16),                                    // the instance size
	    movz_w(2, 7),                                     // and alignment mask
	    adrp(16, pc + 72, (int64_t)class_dealloc_at),
	    ldr_x(16, 16, (unsigned)(class_dealloc_at & 0xfff)),
	    br_x(16) };
	put(ins, sizeof ins);
}

// MetadataResponse is the metadata in x0 and its state in x1, and 0 is Complete: the stand-in
// is a finished record from the moment its binds are filled.
static void emit_accessors(void) {
	for (unsigned i = 0; i < nsyms; i++) {
		if (class_written(&syms[i])) {
			emit_at(syms[i].accessor_addr);
			emit_class_code(&syms[i]);
			continue;
		}
		if (syms[i].kind != K_STANDIN) continue;
		emit_at(syms[i].accessor_addr);
		int64_t pc = (int64_t)syms[i].accessor_addr;
		uint64_t md = syms[i].md_addr;
		uint32_t ins[4] = { adrp(0, pc, (int64_t)md),
		                    add_imm(0, 0, (unsigned)(md & 0xfff)),
		                    0xd2800001u,                  // movz x1, #0
		                    0xd65f03c0u };                // ret
		put(ins, sizeof ins);
	}
}

const struct piece standin_accessors = { "stand-in access functions", IN_TEXT, place_accessors,
                                         emit_accessors };

// Every generic wants the same three words -- the empty tuple's value witnesses, the allocator
// its instantiation function calls, and swift_getGenericMetadata for its access function -- so
// one slot each serves all of them, and the group costs three binds.
static uint64_t gen_vwt_at, gen_fn_at, gen_get_at;
// And every generic enum the pack's enum table, as a plain one (emit_plain), in a slot of its
// own: the empty tuple's, then the pack's.
static uint64_t gen_enum_vwt_at;
// And, where any generic has a frozen table, the slot its completion trampolines branch through:
// the shim's oslift_frozen_complete.
static uint64_t gen_complete_at;

// A generic's instantiation function. swiftc emits two instructions for it; this has to load
// the allocator out of a slot instead of branching to it, because the layer has no imports.
// And its metadata access function, which the descriptor names and the runtime calls when it
// meets the type in a mangled name -- RangeSet<Int> as "<ref>ySiG" -- rather than with its
// arguments in hand. Without one that lookup fails, and Goodnotes died reading the null it got
// for RangeSet<Int>; swift_getGenericMetadata does not call it. Thirteen instructions: room for
// the three-register case, which is the longest. A stand-in that is another type has its access
// function from mklayer_equiv.c, placed before this.
static uint64_t place_generic_code(uint64_t at) {
	for (unsigned i = 0; i < nsyms; i++)
		if (syms[i].kind == K_STANDIN_GENERIC) {
			syms[i].tramp_addr = reserve(&at, 4, 16);
			if (!syms[i].equivalent) syms[i].accessor_addr = reserve(&at, 4, 52);
			if (syms[i].frozen) syms[i].complete_addr = reserve(&at, 4, 36);
		}
	// An imported Ma is its stand-in's access function, plain or generic, now both are placed.
	for (unsigned i = 0; i < nsyms; i++)
		if (syms[i].kind == K_ACCESSOR) syms[i].addr = syms[syms[i].standin].accessor_addr;
	return at;
}

// The access function: MetadataResponse(request, args...), with up to three key arguments in x1-x3
// and more than three as a pointer to them in x1, which is how the runtime calls one. Either way
// it becomes swift_getGenericMetadata(request, args, descriptor), x0 left as the request. Three or
// fewer are spilled to the frame to make the array.
static void emit_access(const struct sym *s, unsigned keys) {
	emit_at(s->accessor_addr);
	int64_t ac = (int64_t)s->accessor_addr;
	uint64_t desc = s->addr;
	if (keys <= 3) {
		uint32_t acc[13] = {
		    0xa9bd7bfdu,                                  // stp x29, x30, [sp, #-48]!
		    0x910003fdu,                                  // mov x29, sp
		    0xa9010be1u,                                  // stp x1, x2, [sp, #16]
		    0xf90013e3u,                                  // str x3, [sp, #32]
		    0x910043e1u,                                  // add x1, sp, #16
		    adrp(2, ac + 20, (int64_t)desc),
		    add_imm(2, 2, (unsigned)(desc & 0xfff)),
		    adrp(16, ac + 28, (int64_t)gen_get_at),
		    ldr_x(16, 16, (unsigned)(gen_get_at & 0xfff)),
		    0xd63f0200u,                                  // blr x16
		    0xa8c37bfdu,                                  // ldp x29, x30, [sp], #48
		    0xd65f03c0u,                                  // ret
		    0xd503201fu };                                // nop: the slot is 13 words
		put(acc, sizeof acc);
	} else {
		uint32_t acc[13] = {
		    adrp(2, ac, (int64_t)desc),
		    add_imm(2, 2, (unsigned)(desc & 0xfff)),
		    adrp(16, ac + 8, (int64_t)gen_get_at),
		    ldr_x(16, 16, (unsigned)(gen_get_at & 0xfff)),
		    br_x(16),
		    0xd503201fu, 0xd503201fu, 0xd503201fu, 0xd503201fu, 0xd503201fu,
		    0xd503201fu, 0xd503201fu, 0xd503201fu };
		put(acc, sizeof acc);
	}
}

// x0-x2 (descriptor, arguments, pattern) pass straight through; w3 is the extra data size,
// one word per generic *key argument* -- a pack contributes two, its shape class and itself,
// so counting parameters here would under-allocate. x16 is IP0, call-clobbered and never an
// argument.
static void emit_generic_code(void) {
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_STANDIN_GENERIC) continue;
		emit_at(syms[i].tramp_addr);
		int64_t pc = (int64_t)syms[i].tramp_addr;
		unsigned keys = standin_key_args(&syms[i]);
		// A frozen struct's field offset vector follows the key arguments in the extra data.
		uint32_t ins[4] = { movz_w(3, (unsigned)(8 * keys + frozen_offsets_size(&syms[i]))),
		                    adrp(16, pc + 4, (int64_t)gen_fn_at),
		                    ldr_x(16, 16, (unsigned)(gen_fn_at & 0xfff)),
		                    br_x(16) };
		put(ins, sizeof ins);
		if (!syms[i].equivalent) emit_access(&syms[i], keys);
		// The pattern's completion function, for a frozen one: its table in x2 where the runtime
		// passes the pattern, the metadata and context in x0 and x1 straight through, on to the
		// shim's oslift_frozen_complete -- or, where the slot stayed empty because no shim with
		// it is loaded, back with no dependency, which completes the stand-in as the empty one it
		// would have been without a table. tryfrozen ran these nine instructions on the phone.
		if (!syms[i].frozen) continue;
		emit_at(syms[i].complete_addr);
		int64_t cp = (int64_t)syms[i].complete_addr;
		uint64_t table = syms[i].frozen_at;
		uint32_t complete[9] = {
		    adrp(2, cp, (int64_t)table),
		    add_imm(2, 2, (unsigned)(table & 0xfff)),
		    adrp(16, cp + 8, (int64_t)gen_complete_at),
		    ldr_x(16, 16, (unsigned)(gen_complete_at & 0xfff)),
		    0xb4000000u | (2u << 5) | 16u,                    // cbz x16, past the br
		    br_x(16),
		    0xd2800000u,                                      // movz x0, #0
		    0xd2800001u,                                      // movz x1, #0: no dependency
		    0xd65f03c0u };                                    // ret
		put(complete, sizeof complete);
	}
}

const struct piece generic_code = { "generic instantiation and access functions", IN_TEXT,
                                    place_generic_code, emit_generic_code };

// ---- __DATA: the module descriptor ----

// The module descriptor is every record's parent, so it is reserved whenever a kind that names it
// is written, protocols included. The records after it start on a word, so the metadata words
// land right.
static uint64_t place_module(uint64_t at) {
	for (unsigned i = 0; i < nsyms; i++)
		if (syms[i].kind->needs_module) {
			module_at = reserve(&at, 8, 12 + 16);        // module descriptor + "osliftlayer"
			at = (at + 7) & ~7ull;
			break;
		}
	return at;
}

// Module descriptor: context kind 0, no parent, a relative name.
// Every relative pointer in a context descriptor is measured from its own field, not
// from the start of the record: the name sits 12 bytes in and the field 8, so 4.
static void emit_module(void) {
	if (!module_at) return;
	emit_at(module_at);
	uint32_t mod[3] = { 0, 0, 4 };
	put(mod, sizeof mod);
	char name[16] = "osliftlayer";
	put(name, sizeof name);
	vwt_name = bind_vwt_name();
}

const struct piece standin_module = { "module descriptor", IN_DATA, place_module, emit_module };

// ---- __DATA: plain stand-ins ----

// Whether a stand-in's witness word is bound to the pack's enum table after the empty tuple's: an
// enum's, but not a frozen one's, which the shim lays out with enum witnesses of its own.
static int enum_witnessed(const struct sym *s) {
	return s->nominal == 'O' && !s->frozen;
}

// Per stand-in a descriptor, its metadata and its name; two slots -- the value witnesses and the
// descriptor pointer -- for the binds to fill, and the witness slot's second bind for an enum's,
// whose table's name is pooled once. A frozen one's metadata carries its field offset vector after
// the descriptor word, and its field table follows its name.
static uint64_t place_plain(uint64_t at) {
	int enums = 0;
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_STANDIN) continue;
		syms[i].addr = reserve(&at, 8, 28);              // the Mn descriptor
		// metadata points past its witness slot
		syms[i].md_addr = reserve(&at, 8, 24 + frozen_offsets_size(&syms[i])
		                                  + strlen(syms[i].type_name) + 1) + 8;
		if (syms[i].frozen) syms[i].frozen_at = reserve(&at, 8, syms[i].frozen_len);
		bind_reserve(enum_witnessed(&syms[i]) ? 3 : 2, 0);
		enums |= enum_witnessed(&syms[i]);
	}
	if (enums) bind_reserve(0, sizeof ENUM_VWT_NAME);
	// An imported metadata symbol is its stand-in's metadata, now that is placed.
	for (unsigned i = 0; i < nsyms; i++)
		if (syms[i].kind == K_STANDIN_METADATA) syms[i].addr = syms[syms[i].standin].md_addr;
	return at;
}

static void emit_plain(void) {
	int enum_named = 0;
	uint32_t enum_vwt = 0;
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_STANDIN) continue;
		emit_at(syms[i].addr);
		uint64_t offsets = frozen_offsets_size(&syms[i]);
		uint64_t name_at = syms[i].md_addr - 8 + 24 + offsets;
		int32_t d[7];
		d[0] = syms[i].nominal == 'O' ? 0x52 : 0x51;              // Enum/Struct | unique
		d[1] = (int32_t)((int64_t)module_at - (int64_t)(syms[i].addr + 4));
		d[2] = (int32_t)((int64_t)name_at - (int64_t)(syms[i].addr + 8));
		d[3] = (int32_t)((int64_t)syms[i].accessor_addr - (int64_t)(syms[i].addr + 12));
		d[4] = 0;                                                 // no field descriptor
		d[5] = 0;                                                 // no fields
		d[6] = 2;                                                 // field offsets would start here
		// A frozen struct declares its fields, whose offsets the shim writes from word 2. A frozen
		// enum's words are NumPayloadCasesAndPayloadSizeOffset, none, and NumEmptyCases. Fields
		// stays 0 either way: with no field descriptor the runtime's Mirror calls the type not
		// reflectable rather than reading one this would have to invent.
		if (syms[i].frozen_fields) d[5] = (int32_t)syms[i].frozen_fields;
		if (syms[i].frozen_cases) d[6] = (int32_t)syms[i].frozen_cases;
		put(d, sizeof d);
		emit_at(syms[i].md_addr - 8);
		uint64_t md[3] = { 0, syms[i].nominal == 'O' ? 0x201 : 0x200, 0 };
		put(md, sizeof md);
		if (syms[i].frozen) {
			unsigned char zero[8] = {0};
			for (uint64_t k = 0; k < offsets; k += 8) put(zero, 8);
			// The descriptor first: the layout reads it for where the offsets go.
			add_bind(syms[i].md_addr + 8, BIND_IMAGE_RELATIVE, (uint32_t)syms[i].addr);
			add_bind(syms[i].md_addr - 8, BIND_FROZEN_LAYOUT, (uint32_t)syms[i].frozen_at);
		} else {
			add_bind(syms[i].md_addr - 8, BIND_DLSYM, vwt_name);
			// An enum's metadata is used through its enum witnesses too -- getEnumTag at 0x58,
			// destructiveInjectEnumTag at 0x68, where making a case calls it -- which the empty
			// tuple's table ends before. The pack's has them, and one case that writes nothing; a
			// pack without it leaves the empty tuple's, the filler skipping a name it cannot find.
			if (enum_witnessed(&syms[i])) {
				if (!enum_named) { enum_vwt = bind_str(ENUM_VWT_NAME); enum_named = 1; }
				add_bind(syms[i].md_addr - 8, BIND_DLSYM, enum_vwt);
			}
			add_bind(syms[i].md_addr + 8, BIND_IMAGE_RELATIVE, (uint32_t)syms[i].addr);
		}
		put(syms[i].type_name, strlen(syms[i].type_name) + 1);
		if (syms[i].frozen) {
			emit_at(syms[i].frozen_at);
			put(syms[i].frozen, syms[i].frozen_len);
		}
	}
}

const struct piece standin_plain = { "stand-ins", IN_DATA, place_plain, emit_plain };

// ---- __DATA: class stand-ins ----

// A class stand-in is a descriptor and a class: the metadata swiftc writes for `public class C {}`
// less its one vtable entry, a subclass of SwiftObject as every root Swift class is, with the
// metaclass and read-only data the Objective-C runtime needs to take it as a class of its own.
// ChatGPT reads the instance size and alignment out of what AuthenticationServices'
// ASCredentialDataManager accessor returns and allocates one, which a null metadata faults on;
// casts, type names and generic arguments want a class the runtime knows.
//
// What the metadata holds is either fixed -- its flags (Swift refcounting), a 16-byte instance
// aligned to 8 with no fields, its own size and address point -- or an address, filled by a bind:
// the destroyer, the value witnesses for a native reference ($sBoWV), the metaclass, SwiftObject
// as its superclass, the empty method cache, its read-only data with the Swift bit (2), and its
// descriptor. The Objective-C runtime takes the class at its first access (emit_class_code).
static uint64_t place_classes(uint64_t at) {
	int any = 0;
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_STANDIN_CLASS) continue;
		if (!class_written(&syms[i])) {
			syms[i].addr = reserve(&at, 4, CLASS_DESCRIPTOR + strlen(syms[i].type_name) + 1);
			continue;
		}
		any = 1;
		syms[i].addr = reserve(&at, 8, class_records(&syms[i], 0).end);
		syms[i].md_addr = class_records(&syms[i], syms[i].addr).md;
		bind_reserve(13, sizeof "$sBoWV" + sizeof "OBJC_CLASS_$__TtCs12_SwiftObject" +
		                 2 * sizeof "_objc_empty_cache" +
		                 2 * sizeof "OBJC_METACLASS_$__TtCs12_SwiftObject");
	}
	if (any) {
		class_once_at = reserve(&at, 8, 24);
		class_register_at = class_once_at + 8;
		class_dealloc_at = class_once_at + 16;
		bind_reserve(3, sizeof "swift_once" + sizeof "swift_instantiateObjCClass" +
		                sizeof "swift_deallocClassInstance");
	}
	return at;
}

// A word a bind fills: zero in the file.
static void bound(uint64_t at, uint32_t kind, uint32_t arg) {
	uint64_t zero = 0;
	put(&zero, 8);
	add_bind(at, kind, arg);
}

// The read-only data, class_ro_t: flags, the instance's start and size, the name; no methods,
// protocols, ivars or properties.
static void emit_ro(uint64_t at, uint32_t flags, uint32_t size, uint64_t name_at) {
	uint32_t head[4] = { flags, size, size, 0 };
	put(head, sizeof head);
	uint64_t zero = 0;
	put(&zero, 8);                                    // no ivar layout
	bound(at + 24, BIND_IMAGE_RELATIVE, (uint32_t)name_at);
	for (unsigned k = 0; k < 5; k++) put(&zero, 8);
}

// The descriptor and its name: with the access function and the metadata's bounds of a class
// written here, or for a generic one with neither, the shape every class stand-in once had.
static void emit_class_descriptor(const struct sym *s) {
	int written = class_written(s);
	int32_t d[11];
	// 0x50 is the same byte the struct writes with the kind changed: Class instead of Struct. The
	// vtable bit (0x8000) that every OS class descriptor carries stays clear, because this one has
	// no vtable to describe -- that bit is what makes the runtime read a trailing header that would
	// not be there.
	d[0] = 0x50;
	d[1] = (int32_t)((int64_t)module_at - (int64_t)(s->addr + 4));
	d[2] = (int32_t)((int64_t)(s->addr + CLASS_DESCRIPTOR) - (int64_t)(s->addr + 8));
	d[3] = written ? (int32_t)((int64_t)s->accessor_addr - (int64_t)(s->addr + 12)) : 0;
	d[4] = 0;                                     // no field descriptor
	d[5] = 0;                                     // superclass type: a root class
	d[6] = written ? CLASS_HEADER / 8 : 2;        // metadata negative size in words
	d[7] = written ? (CLASS_METADATA - CLASS_HEADER) / 8 : 11;    // and positive
	d[8] = 0;                                     // no immediate members
	d[9] = 0;                                     // no fields
	d[10] = written ? d[7] : 0;                   // where a field offset vector would start
	put(d, sizeof d);
	put(s->type_name, strlen(s->type_name) + 1);
}

static void emit_classes(void) {
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_STANDIN_CLASS) continue;
		emit_at(syms[i].addr);
		emit_class_descriptor(&syms[i]);
		if (!class_written(&syms[i])) continue;
		struct class_records r = class_records(&syms[i], syms[i].addr);
		pad(r.md - CLASS_HEADER);
		uint64_t md = r.md, zero = 0;
		put(&zero, 8);                                // no layout string
		bound(md - 16, BIND_IMAGE_RELATIVE,
		      (uint32_t)(syms[i].accessor_addr + 4 * CLASS_ACCESSOR_WORDS));
		bound(md - 8, BIND_DLSYM, bind_str("$sBoWV"));
		bound(md, BIND_IMAGE_RELATIVE, (uint32_t)r.metaclass);
		bound(md + 8, BIND_DLSYM, bind_str("OBJC_CLASS_$__TtCs12_SwiftObject"));
		bound(md + 16, BIND_DLSYM, bind_str("_objc_empty_cache"));
		put(&zero, 8);                                // no vtable cache
		bound(md + 32, BIND_IMAGE_RELATIVE, (uint32_t)(r.ro + 2));
		uint32_t fixed[6] = {
		    2,                                        // flags: Swift refcounting
		    0,                                        // instance address point
		    16, 7,                                    // instance size; alignment mask, reserved
		    CLASS_METADATA, CLASS_HEADER };           // class size and address point
		put(fixed, sizeof fixed);
		bound(md + 64, BIND_IMAGE_RELATIVE, (uint32_t)syms[i].addr);
		put(&zero, 8);                                // no ivar destroyer
		bound(r.metaclass, BIND_DLSYM, bind_str("OBJC_METACLASS_$__TtCs12_SwiftObject"));
		bound(r.metaclass + 8, BIND_DLSYM, bind_str("OBJC_METACLASS_$__TtCs12_SwiftObject"));
		bound(r.metaclass + 16, BIND_DLSYM, bind_str("_objc_empty_cache"));
		put(&zero, 8);
		bound(r.metaclass + 32, BIND_IMAGE_RELATIVE, (uint32_t)r.ro_meta);
		// RO_IS_ARC; the metaclass's is RO_META as well, sized as an objc_class.
		emit_ro(r.ro, 0x80, 16, r.objc_name);
		emit_ro(r.ro_meta, 0x81, 40, r.objc_name);
		put(&zero, 8);                                // the once token
		char objc[1024];
		objc_class_name(&syms[i], objc, sizeof objc);
		put(objc, strlen(objc) + 1);
	}
	if (!class_once_at) return;
	emit_at(class_once_at);
	bound(class_once_at, BIND_DLSYM, bind_str("swift_once"));
	bound(class_register_at, BIND_DLSYM, bind_str("swift_instantiateObjCClass"));
	bound(class_dealloc_at, BIND_DLSYM, bind_str("swift_deallocClassInstance"));
}

const struct piece standin_classes = { "class stand-ins", IN_DATA, place_classes, emit_classes };

// ---- __DATA: generic stand-ins ----

// A generic descriptor: 44 bytes and one parameter byte each, padded to a word, then 12 bytes per
// requirement, then for a pack a GenericPackShapeHeader and one GenericPackShapeDescriptor -- the
// order the runtime reads them in. emit_generics() writes exactly this.
static uint64_t generic_desc_size(const struct sym *s) {
	return 44 + ((s->params + 3) & ~3u) + 12ull * s->nkeyreqs + (s->is_pack ? 12 : 0);
}

// The three shared slots, a slot per protocol of this OS a requirement names and the parameters'
// mangled names, then per generic its descriptor, a 16-byte metadata pattern, a 128-byte
// instantiation cache and its name.
static uint64_t place_generics(uint64_t at) {
	int any = 0;
	for (unsigned i = 0; i < nsyms && !any; i++) any = syms[i].kind == K_STANDIN_GENERIC;
	if (!any) return at;
	gen_vwt_at = reserve(&at, 8, 24);
	gen_fn_at = gen_vwt_at + 8;
	gen_get_at = gen_vwt_at + 16;
	bind_reserve(3, sizeof "swift_allocateGenericValueMetadata"
	                + sizeof "swift_getGenericMetadata");
	int enums = 0;
	for (unsigned i = 0; i < nsyms && !enums; i++)
		enums = syms[i].kind == K_STANDIN_GENERIC && syms[i].nominal == 'O';
	if (enums) {
		gen_enum_vwt_at = reserve(&at, 8, 8);
		bind_reserve(2, sizeof ENUM_VWT_NAME);
	}
	int frozen = 0;
	for (unsigned i = 0; i < nsyms && !frozen; i++)
		frozen = syms[i].kind == K_STANDIN_GENERIC && syms[i].frozen;
	if (frozen) {
		gen_complete_at = reserve(&at, 8, 8);
		bind_reserve(1, sizeof "oslift_frozen_complete");
	}
	for (unsigned k = 0; k < n_req_protos; k++) {
		if (!req_protos[k].used || req_protos[k].layer >= 0) continue;
		req_protos[k].slot_at = reserve(&at, 8, 8);
		bind_reserve(1, strlen(req_protos[k].descriptor) + 1);
	}
	if (n_req_names) req_names_at = reserve(&at, 1, param_name_offset(n_req_names));
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_STANDIN_GENERIC) continue;
		syms[i].addr = reserve(&at, 8, generic_desc_size(&syms[i]));   // the generic Mn descriptor
		syms[i].pattern_addr = reserve(&at, 8, 16);
		syms[i].cache_addr = reserve(&at, 8, 128 + strlen(syms[i].type_name) + 1);
		if (syms[i].frozen) syms[i].frozen_at = reserve(&at, 8, syms[i].frozen_len);
	}
	return at;
}

static void emit_generics(void) {
	if (!gen_vwt_at) return;
	emit_at(gen_vwt_at);
	uint64_t zero = 0;
	put(&zero, 8);                                        // the shared witness slot
	put(&zero, 8);                                        // the shared allocator slot
	put(&zero, 8);                                        // the access functions' callee
	add_bind(gen_vwt_at, BIND_DLSYM, vwt_name);
	// No leading underscore: dlsym adds one, the way VWT_NAME is spelled.
	add_bind(gen_fn_at, BIND_DLSYM, bind_str("swift_allocateGenericValueMetadata"));
	add_bind(gen_get_at, BIND_DLSYM, bind_str("swift_getGenericMetadata"));
	if (gen_enum_vwt_at) {
		emit_at(gen_enum_vwt_at);
		put(&zero, 8);
		add_bind(gen_enum_vwt_at, BIND_DLSYM, vwt_name);
		add_bind(gen_enum_vwt_at, BIND_DLSYM, bind_str(ENUM_VWT_NAME));
	}
	if (gen_complete_at) {
		emit_at(gen_complete_at);
		put(&zero, 8);
		add_bind(gen_complete_at, BIND_DLSYM, bind_str("oslift_frozen_complete"));
	}
	for (unsigned k = 0; k < n_req_protos; k++) {
		if (!req_protos[k].used || req_protos[k].layer >= 0) continue;
		emit_at(req_protos[k].slot_at);
		put(&zero, 8);
		add_bind(req_protos[k].slot_at, BIND_DLSYM, bind_str(req_protos[k].descriptor));
	}
	if (n_req_names) {
		emit_at(req_names_at);
		for (unsigned k = 0; k < n_req_names; k++) {
			char m[16];
			param_mangling(k, m, sizeof m);
			put(m, strlen(m) + 1);
		}
	}
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_STANDIN_GENERIC) continue;
		emit_at(syms[i].addr);
		unsigned np = syms[i].params;
		// A pack is passed as two arguments, its shape class and the pack itself, and
		// everything downstream counts key arguments rather than parameters: the field
		// offset vector starts one word later, the metadata's extra data is one word
		// bigger, and the generic flags gain HasTypePacks. Read off what swiftc emits
		// for `public struct P<each A> {}` next to `public struct T<A0> {}`.
		unsigned shapes = syms[i].is_pack ? 1 : 0;
		unsigned keys = standin_key_args(&syms[i]);
		uint64_t name_at = syms[i].cache_addr + 128;
		// 48 bytes for one parameter, as read off what swiftc emits for
		// `public struct T<A0> {}`: the seven words, the cache and pattern, the four
		// counts, then one descriptor byte per parameter.
		uint64_t size = generic_desc_size(&syms[i]);
		unsigned char *rec = calloc(1, size);
		uint32_t *w = (uint32_t *)rec;
		w[0] = syms[i].nominal == 'O' ? 0xd2 : 0xd1;      // Enum/Struct | unique | generic
		w[1] = (uint32_t)(int32_t)((int64_t)module_at - (int64_t)(syms[i].addr + 4));
		w[2] = (uint32_t)(int32_t)((int64_t)name_at - (int64_t)(syms[i].addr + 8));
		w[3] = (uint32_t)(int32_t)((int64_t)syms[i].accessor_addr
		                           - (int64_t)(syms[i].addr + 12));
		w[4] = 0;                                         // no field descriptor
		w[5] = 0;                                         // no fields
		w[6] = 2 + keys;                                  // the arguments sit from word 2
		// A frozen struct declares its fields, whose offsets the completion function writes after
		// the key arguments; a frozen enum's words are no payload cases and its empty cases.
		if (syms[i].frozen_fields) w[5] = syms[i].frozen_fields;
		if (syms[i].frozen_cases) w[6] = syms[i].frozen_cases;
		w[7] = (uint32_t)(int32_t)((int64_t)syms[i].cache_addr
		                           - (int64_t)(syms[i].addr + 28));
		w[8] = (uint32_t)(int32_t)((int64_t)syms[i].pattern_addr
		                           - (int64_t)(syms[i].addr + 32));
		uint16_t *h = (uint16_t *)(rec + 36);
		h[0] = (uint16_t)np;                              // numParams
		h[1] = (uint16_t)syms[i].nkeyreqs;                // numRequirements
		h[2] = (uint16_t)keys;                            // numKeyArguments
		h[3] = (uint16_t)(shapes ? 1 : 0);                // flags: HasTypePacks
		for (unsigned p = 0; p < np; p++)
			rec[44 + p] = 0x80;                           // hasKeyArgument, kind Type
		unsigned reclen = 44 + ((np + 3) & ~3u);
		// A requirement: flags 0x80 (a protocol requirement with a key argument, as swiftc writes
		// `struct T<A0: P>`), the parameter it is about as a mangled name, and the protocol --
		// through its slot, indirect, or the layer's own descriptor, direct.
		for (unsigned r = 0; r < syms[i].nkeyreqs; r++, reclen += 12) {
			const struct keyreq *q = &syms[i].keyreqs[r];
			uint64_t field = syms[i].addr + reclen;
			uint64_t pname = req_names_at + param_name_offset(q->param);
			int layer = req_protos[q->proto].layer;
			int32_t *req = (int32_t *)(rec + reclen);
			req[0] = 0x80;
			req[1] = (int32_t)((int64_t)pname - (int64_t)(field + 4));
			req[2] = layer >= 0
			         ? (int32_t)((int64_t)syms[layer].addr - (int64_t)(field + 8))
			         : (int32_t)(((int64_t)req_protos[q->proto].slot_at - (int64_t)(field + 8)) | 1);
		}
		if (shapes) {
			// The pack is the last parameter: kind TypePack rather than Type.
			rec[44 + np - 1] = 0x81;
			uint16_t *s = (uint16_t *)(rec + reclen);
			s[0] = 1;                                     // numPacks
			s[1] = 1;                                     // numShapeClasses
			// Kind 0 (metadata pack), and the index it sits at in the argument array:
			// the non-pack parameters, then the shape class, then the pack.
			s[2] = 0;
			s[3] = (uint16_t)(np - 1 + shapes);
			s[4] = 0;                                     // shape class 0
			s[5] = 0;
			reclen += 12;
		}
		put(rec, reclen);
		free(rec);
		emit_at(syms[i].pattern_addr);
		int32_t pat[4];
		pat[0] = (int32_t)((int64_t)syms[i].tramp_addr - (int64_t)syms[i].pattern_addr);
		// The completion function, where the stand-in is frozen; none otherwise.
		pat[1] = syms[i].frozen ? (int32_t)((int64_t)syms[i].complete_addr
		                                    - (int64_t)(syms[i].pattern_addr + 4)) : 0;
		// The metadata kind the allocator gives the instance, at bit 21: 0x200 a struct, 0x201 an
		// enum, as the descriptor says.
		pat[2] = syms[i].nominal == 'O' ? 0x40200000 : 0x40000000;
		// Low bit set means indirect: the runtime loads the pointer out of the slot. An enum's
		// is the enum table's slot -- a frozen one's too, whose completion replaces it where its
		// table lays out and leaves it where it does not.
		uint64_t vwt_slot = syms[i].nominal == 'O' ? gen_enum_vwt_at : gen_vwt_at;
		pat[3] = (int32_t)(((int64_t)vwt_slot - (int64_t)(syms[i].pattern_addr + 12)) | 1);
		put(pat, sizeof pat);
		emit_at(syms[i].cache_addr);
		unsigned char cache[128] = {0};
		put(cache, sizeof cache);
		put(syms[i].type_name, strlen(syms[i].type_name) + 1);
		if (syms[i].frozen) {
			emit_at(syms[i].frozen_at);
			put(syms[i].frozen, syms[i].frozen_len);
		}
	}
}

const struct piece standin_generics = { "generic stand-ins", IN_DATA, place_generics,
                                        emit_generics };

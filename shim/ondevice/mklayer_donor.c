// Opaque type descriptors answered by a donor: one this OS exports with the same generic signature.
//
// An app built against a newer SDK imports a descriptor for each opaque result it compiled a use
// of, and a view's body type names them: the runtime resolves the whole type before the
// availability check that guards the branch holding one can run, so a null there fails the body.
// What the runtime reads of an opaque type descriptor is its generic context, which binds the
// arguments the name supplies, and the mangled names of its underlying type and conformances,
// which it instantiates with them. A descriptor of the same generic signature takes the same
// arguments and gives a type that forms -- not the one the newer OS would give, but the member
// returning it is behind the check this OS cannot pass.
//
// The donor is chosen as tools/opaquegen.py chooses one, from this OS's own exports, and the app's
// name is re-exported to it: dyld binds every reference to the donor itself, with nothing in the
// pack and nothing written after load. No copy is made: the runtime takes a descriptor by its
// address and never by its name, and a copy here could not reach the donor's context in any case,
// every pointer in a descriptor being 32 bits relative to its own position.
//
// The signature is not all a donor has to share. Code holding a value of the result asks the
// descriptor for its conformances, so the donor's underlying type has to conform to what the SDK
// says the result does, and a member of a generic type takes that type's arguments too. Both are
// tools/mkshim.py's table (--opaque-protocols), and both are checked against the donor's own
// descriptor. A descriptor no donor qualifies for stays the zero word it was before donors, which
// the pack's type lookups already handle: a name holding one fails, said by name, or where the
// argument has only to be a View is answered with EmptyView (mangled_rewrite.c). A donor of
// another protocol would form a type, and hand the app another protocol's witness table for it.
#include "mklayer.h"
#include "exporttrie.h"

#include <ctype.h>
#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <stdlib.h>
#include <string.h>

static const char *donor_outcome(const struct sym *s, const char **hazard) {
	(void)s;
	*hazard = NULL;
	return "opaque-donor";
}

static void donor_report(FILE *f, const struct sym *s) {
	fputs(", \"donor\": ", f);
	put_json_string(f, s->target);
}

const struct kind kind_opaque_donor = { "opaque type descriptor from a donor", EXPORT_REEXPORT,
                                        IN_NONE, NULL, 0, donor_outcome, donor_report };

// ---- the key: opaquegen.signature(), read off this OS's demangler ----
//
// The context the member is declared in, how many generic parameters it declares and its where
// clause with the parameters written as positions -- which is what decides whether the arguments
// an app's type name supplies are the ones a donor's signature asks for. Each step is the Python's,
// in order, because the two have to agree on which descriptors are interchangeable: a key this
// reads more loosely matches a donor the Mac would have refused.

static int word_char(char c) {
	return isalnum((unsigned char)c) || c == '_';
}

// opaquegen.ANY_CONCRETE: a member of a non-generic type and a member of another ask the runtime
// for the same thing.
#define ANY_CONCRETE "<a non-generic context>"

// opaquegen.is_protocol_extension: `P(?:AA|\d+[A-Za-z_][A-Za-z0-9_]*)E` anywhere before the first
// `Qr`, the letter being what tells a protocol from a type.
static int is_protocol_extension(const char *sym) {
	const char *qr = strstr(sym, "Qr");
	size_t n = qr ? (size_t)(qr - sym) : strlen(sym);
	for (size_t i = 0; i < n; i++) {
		if (sym[i] != 'P') continue;
		if (i + 3 < n && !strncmp(sym + i + 1, "AAE", 3)) return 1;
		size_t k = i + 1;
		while (k < n && isdigit((unsigned char)sym[k])) k++;
		if (k == i + 1 || k >= n || !(isalpha((unsigned char)sym[k]) || sym[k] == '_')) continue;
		for (size_t e = k + 1; e < n && word_char(sym[e]); e++)
			if (sym[e] == 'E') return 1;
	}
	return 0;
}

// opaquegen.MEMBER on what follows the owner's last dot, rest[0, n): a member name, then optionally
// `<generics>`, then optionally `(...)`, and nothing else. The name is a whole identifier, and the
// generic clause runs to the last `>` that leaves a valid tail, as the regex's greedy groups do;
// *g and *gn are the clause without its brackets.
static int member_tail(const char *rest, size_t n, const char **g, size_t *gn) {
	*g = NULL;
	*gn = 0;
	if (!n || !(isalpha((unsigned char)rest[0]) || rest[0] == '_')) return 0;
	size_t i = 1;
	while (i < n && word_char(rest[i])) i++;
	if (i == n) return 1;
	if (rest[i] == '(') return n - i >= 2 && rest[n - 1] == ')';
	if (rest[i] != '<') return 0;
	for (size_t j = n - 1; j > i; j--) {
		if (rest[j] != '>') continue;
		size_t t = j + 1;
		if (t == n || (rest[t] == '(' && n - t >= 2 && rest[n - 1] == ')')) {
			*g = rest + i + 1;
			*gn = j - (i + 1);
			return 1;
		}
	}
	return 0;
}

static void trim(const char **s, size_t *n) {
	while (*n && isspace((unsigned char)**s)) { (*s)++; (*n)--; }
	while (*n && isspace((unsigned char)(*s)[*n - 1])) (*n)--;
}

// A string being built: appended to, grown as it goes, always terminated.
struct text { char *s; size_t len, cap; };

static void append(struct text *t, const char *s, size_t n) {
	if (t->len + n + 1 > t->cap) {
		t->cap = (t->len + n + 1) * 2;
		t->s = realloc(t->s, t->cap);
	}
	memcpy(t->s + t->len, s, n);
	t->len += n;
	t->s[t->len] = 0;
}

// `re.sub(rf"\b{name}\d*\b", f"p{index}", c)`: the parameter, however many digits the demangler
// numbered it with, as a whole word.
static char *positional(const char *c, const char *name, size_t nn, unsigned index) {
	struct text out = {0};
	char with[16];
	int wn = snprintf(with, sizeof with, "p%u", index);
	size_t n = strlen(c);
	append(&out, "", 0);
	for (size_t at = 0; at < n;) {
		int before = at > 0 && word_char(c[at - 1]);
		if (at + nn <= n && !strncmp(c + at, name, nn) && before != word_char(name[0])) {
			size_t end = at + nn, k = end;
			while (k < n && isdigit((unsigned char)c[k])) k++;
			// \d* gives digits back until the boundary after it holds, or has none left to give.
			int found = 0;
			for (;; k--) {
				if (word_char(c[k - 1]) != (k < n && word_char(c[k]))) { found = 1; break; }
				if (k == end) break;
			}
			if (found) {
				append(&out, with, (size_t)wn);
				at = k;
				continue;
			}
		}
		append(&out, c + at, 1);
		at++;
	}
	return out.s;
}

// The key for an opaque type descriptor's demangled name `text`, malloc'd, or NULL where the name
// is not an opaque result's: owner, parameter count and constraints, each of the first two ended
// by a 0x1f and each constraint by a 0x1e.
static char *signature_key(const char *text, const char *sym) {
	static const char marker[] = "opaque return type of ";
	const char *decl = text ? strstr(text, marker) : NULL;
	if (!decl) return NULL;
	decl += sizeof marker - 1;
	const char *a = strstr(decl, " -> some>>"), *b = strstr(decl, " : some>>");
	const char *end = !a ? b : !b ? a : a < b ? a : b;
	if (!end) return NULL;
	size_t n = (size_t)(end - decl);
	// EXTENSION_IN, at the start only: a `static ` in front of it keeps it.
	if (n > 14 && !strncmp(decl, "(extension in ", 14)) {
		size_t k = 14;
		while (k < n && word_char(decl[k])) k++;
		if (k > 14 && k + 1 < n && decl[k] == ')' && decl[k + 1] == ':') {
			decl += k + 2;
			n -= k + 2;
		}
	}
	// The owner is the longest prefix ending in a dot that leaves a member after it.
	const char *g = NULL;
	size_t gn = 0, owner = 0;
	for (size_t dot = n; dot-- > 0;) {
		if (decl[dot] == '.' && member_tail(decl + dot + 1, n - dot - 1, &g, &gn)) {
			owner = dot + 1;
			break;
		}
	}
	if (!owner) return NULL;

	// The generic clause: its parameters before the first ` where `, its constraints between that
	// and the next.
	const char *where = NULL;
	for (size_t i = 0; g && i + 7 <= gn; i++)
		if (!strncmp(g + i, " where ", 7)) { where = g + i; break; }
	size_t pn = where ? (size_t)(where - g) : gn;
	const char *cs = NULL;
	size_t cn = 0;
	if (where) {
		cs = where + 7;
		cn = gn - pn - 7;
		for (size_t i = 0; i + 7 <= cn; i++)
			if (!strncmp(cs + i, " where ", 7)) { cn = i; break; }
	}
	const char *pst[64];
	size_t pln[64];
	unsigned np = 0;
	for (size_t s = 0; g && s <= pn;) {
		size_t e = s;
		while (e < pn && g[e] != ',') e++;
		const char *p = g + s;
		size_t l = e - s;
		trim(&p, &l);
		if (l) {
			if (np == sizeof pst / sizeof *pst) return NULL;
			pst[np] = p;
			pln[np++] = l;
		}
		s = e + 1;
	}

	struct text key = {0};
	if (!memchr(decl, '<', owner) && !is_protocol_extension(sym))
		append(&key, ANY_CONCRETE, strlen(ANY_CONCRETE));
	else
		append(&key, decl, owner);
	char count[24];
	int cl = snprintf(count, sizeof count, "\x1f%u\x1f", np);
	append(&key, count, (size_t)cl);
	// Every parameter is replaced in each constraint in turn, the first parameter's name first, as
	// the Python's loop over them does; a constraint is kept even when it is empty.
	for (size_t s = 0; cs && s <= cn;) {
		size_t e = s;
		while (e < cn && cs[e] != ',') e++;
		const char *c = cs + s;
		size_t l = e - s;
		trim(&c, &l);
		char *cur = strndup(c, l);
		for (unsigned i = 0; cur && i < np; i++) {
			char *next = positional(cur, pst[i], pln[i], i);
			free(cur);
			cur = next;
		}
		if (cur) append(&key, cur, strlen(cur));
		append(&key, "\x1e", 1);
		free(cur);
		s = e + 1;
	}
	return key.s;
}

// opaquegen.module_of: the first identifier after `$s`, which ranks a donor of the app's own module
// first.
static size_t module_of(const char *sym, const char **module) {
	const char *p = sym + (sym[0] == '_');
	if (strncmp(p, "$s", 2) || !isdigit((unsigned char)p[2])) return 0;
	char *after;
	size_t n = strtoul(p + 2, &after, 10);
	if (strnlen(after, n) < n) return 0;
	*module = after;
	return n;
}

// ---- the donors this OS has ----

struct donor {
	char *name;             // with the linker's underscore, as the gap spells names
	char *key;
	const char *image;      // a loaded image that exports it
	int linked;             // that image is one the app links
	const char *module;     // module_of, for the rank
	size_t module_len, len;
};
static struct donor *pool;
static unsigned n_pool, pool_cap;

static int linked(const char *image) {
	for (unsigned i = 0; i < n_app_libs; i++)
		if (!strcmp(app_libs[i], image)) return 1;
	return 0;
}

static void consider(const char *name, void *image) {
	if (!ends(name, "QOMQ")) return;
	if (n_pool == pool_cap) {
		pool_cap = pool_cap ? pool_cap * 2 : 1024;
		pool = realloc(pool, pool_cap * sizeof *pool);
	}
	struct donor *d = &pool[n_pool++];
	memset(d, 0, sizeof *d);
	d->name = strdup(name);
	d->image = image;
}

static int by_name(const void *a, const void *b) {
	return strcmp(((const struct donor *)a)->name, ((const struct donor *)b)->name);
}

static int by_key(const void *a, const void *b) {
	const struct donor *x = a, *y = b;
	int c = strcmp(x->key, y->key);
	return c ? c : strcmp(x->name, y->name);
}

// Every opaque type descriptor the OS images loaded here export, keyed. What is loaded is what the
// gap was computed against -- the libraries the app links, opened from --libs, and what they link
// -- so a donor is in an image the app loads too. The Mac's pool was every image of every
// supported OS: a donor it would pick from an image nothing here loads is the one way the two
// choices can part.
static void collect_pool(void) {
	uint32_t n = _dyld_image_count();
	for (uint32_t k = 0; k < n; k++) {
		const char *image = _dyld_get_image_name(k);
		if (!image || (strncmp(image, "/System/", 8) && strncmp(image, "/usr/lib/", 9))) continue;
		size_t size = 0;
		const uint8_t *trie = oslift_exports_of(
		    (const struct mach_header_64 *)_dyld_get_image_header(k), &size);
		if (trie) oslift_exports_each(trie, size, consider, (void *)image);
	}
	for (unsigned i = 0; i < n_pool; i++) pool[i].linked = linked(pool[i].image);
	// A name one image re-exports from another is the same descriptor, kept once, as linked if
	// either image is: opaquegen asks whether any image exporting it is one the app links.
	qsort(pool, n_pool, sizeof *pool, by_name);
	unsigned kept = 0;
	for (unsigned i = 0; i < n_pool; i++) {
		if (kept && !strcmp(pool[kept - 1].name, pool[i].name)) {
			pool[kept - 1].linked |= pool[i].linked;
			free(pool[i].name);
			continue;
		}
		pool[kept++] = pool[i];
	}
	n_pool = kept;
	kept = 0;
	for (unsigned i = 0; i < n_pool; i++) {
		struct donor *d = &pool[i];
		char *text = demangle_sym(d->name);
		d->key = signature_key(text, d->name);
		free(text);
		if (!d->key) { free(d->name); continue; }
		d->module_len = module_of(d->name, &d->module);
		d->len = strlen(d->name);
		pool[kept++] = *d;
	}
	n_pool = kept;
	qsort(pool, n_pool, sizeof *pool, by_key);
}

// ---- what the SDK says the result is ----
//
// tools/mkshim.py's table, from the SDK's symbol graphs: an opaque type descriptor's symbol, the
// generic parameters of the type its member is in, and the protocols its `some` names that its
// underlying type conforms to with a witness table, by descriptor symbol, tab-separated:
//
//   _$s9MetricKit0A7ManagerC13metricReportsQrvpQOMQ	0	$sSciMp
//
// A descriptor with no row, or a row naming no protocol, is chosen for by the key alone.

struct result_row {
	char *sym;
	unsigned context;       // the generic parameters of the type the member is in
	unsigned n;
	char **protocols;
};
static struct result_row *rows;
static unsigned n_rows;

static int by_row(const void *a, const void *b) {
	return strcmp(((const struct result_row *)a)->sym, ((const struct result_row *)b)->sym);
}

int donor_read_table(const char *path) {
	FILE *f = fopen(path, "r");
	if (!f) return 0;
	char line[8192];
	unsigned cap = 0;
	while (fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		char *context = strchr(line, '\t');
		char *list = context ? strchr(context + 1, '\t') : NULL;
		if (line[0] == '#' || !list) continue;
		*context++ = 0;
		*list++ = 0;
		if (n_rows == cap) {
			cap = cap ? cap * 2 : 256;
			rows = realloc(rows, cap * sizeof *rows);
		}
		struct result_row *r = &rows[n_rows++];
		*r = (struct result_row){ strdup(line), (unsigned)strtoul(context, NULL, 10), 0, NULL };
		for (char *p = list; *p;) {
			size_t n = strcspn(p, " ");
			if (n) {
				r->protocols = realloc(r->protocols, (r->n + 1) * sizeof *r->protocols);
				r->protocols[r->n++] = strndup(p, n);
			}
			p += n + (p[n] == ' ');
		}
	}
	fclose(f);
	qsort(rows, n_rows, sizeof *rows, by_row);
	return 1;
}

static const struct result_row *row_of(const char *sym) {
	struct result_row key = { .sym = (char *)sym };
	return n_rows ? bsearch(&key, rows, n_rows, sizeof *rows, by_row) : NULL;
}

const char *const *donor_result_protocols(const char *sym, unsigned *n) {
	const struct result_row *r = row_of(sym);
	*n = r ? r->n : 0;
	return r ? (const char *const *)r->protocols : NULL;
}

// ---- what the donor's own descriptor says ----
//
// The key cannot promise everything the runtime checks. A member of a non-generic type is keyed as
// one of "a non-generic context", and the demangler prints a generic type's members the same way --
// `SwiftUI.Form.body`, Form being Form<Content> -- so by the key alone the shortest donor for every
// such descriptor is a generic view's body: Form's, Chart's, Link's, List's. The name an app holds
// for Image.widgetAccentedRenderingMode(_:)'s type supplies no arguments, Form's context wants one,
// and the runtime gives the type up (tryopaquelayer: null by name). So the donor's own descriptor
// is asked how many generic parameters its context declares -- the member's own, and its type's
// where the table says the type is generic -- and what its result conforms to.

// What a relative pointer in this OS's records points at where it may be indirect: its low bit
// says the field holds the offset of a pointer to it, and `low` is that bit and any other the
// field keeps below the offset. An indirect pointer is one the shared cache may have signed, so it
// is stripped as witness_table_bind.c strips a signed slot. NULL for a zero one.
static const uint8_t *indirectable(const void *field, int32_t low) {
	int32_t rel = *(const int32_t *)field;
	if (!rel) return NULL;
	const uint8_t *p = (const uint8_t *)field + (rel & ~low);
	if (rel & 1) p = (const uint8_t *)(*(const uintptr_t *)p & 0x0000007fffffffffULL);
	return p;
}

// The generic parameters a context declares, its parents' included, and the key arguments they
// take -- a metadata each, then a witness table per conformance requirement -- from its generic
// header; none for one that is not generic. 0 for a kind whose header this does not know where to
// find.
static int context_generics(const uint8_t *ctx, unsigned *params, unsigned *keys) {
	uint32_t flags = *(const uint32_t *)ctx;
	*params = *keys = 0;
	if (!(flags & 0x80)) return 1;
	unsigned at;
	switch (flags & 0x1f) {
	case 1: at = 12; break;                  // extension: flags, parent, extended context
	case 2: at = 8; break;                   // anonymous: flags, parent
	case 16: at = 44 + 8; break;             // class: eleven words, then its cache and pattern
	case 17: case 18: at = 28 + 8; break;    // struct, enum: seven words, then the same two
	default: return 0;
	}
	*params = *(const uint16_t *)(ctx + at);
	*keys = *(const uint16_t *)(ctx + at + 4);
	return 1;
}

// Whether the donor at `desc` takes the arguments an app's name for `key` supplies, where the key
// alone cannot say: for a member of a non-generic context, the donor's context -- its parent, read
// only inside an image -- has to declare exactly the member's own parameters, and for a member of
// a generic type the type's as well. The app's code passes that type's key arguments to the
// descriptor, its witness tables among them, and which protocols those are for the table does not
// say; so the donor's context may take nothing but its parameters' metadata, which the app passes
// first and in the same places.
static int fits(const uint8_t *desc, const char *key, const struct result_row *row) {
	if (strncmp(key, ANY_CONCRETE "\x1f", sizeof ANY_CONCRETE)) return 1;
	unsigned nparams = (unsigned)strtoul(key + sizeof ANY_CONCRETE, NULL, 10);
	unsigned context = row ? row->context : 0, params, keys;
	const uint8_t *parent = indirectable(desc + 4, 1);
	Dl_info info;
	return parent && dladdr(parent, &info) && context_generics(parent, &params, &keys) &&
	       params == nparams + context && (!context || keys == params);
}

// One index of a generic parameter's mangling: `_` is 0, `<n>_` is n + 1. NULL where p does not
// start one.
static const char *mangled_index(const char *p, unsigned *v) {
	if (*p == '_') {
		*v = 0;
		return p + 1;
	}
	if (!isdigit((unsigned char)*p)) return NULL;
	char *end;
	unsigned long n = strtoul(p, &end, 10);
	if (*end != '_') return NULL;
	*v = (unsigned)n + 1;
	return end + 1;
}

// The depth and index of a generic parameter as a requirement names it -- `x`; `q_`, `q0_`... at
// depth 0; `qd__`, `qd_0_`, `qd0__`... below it -- or 0 where the name is not a parameter itself.
static int param_position(const char *m, unsigned *depth, unsigned *index) {
	if (m[0] == 'x' && !m[1]) {
		*depth = *index = 0;
		return 1;
	}
	if (m[0] != 'q') return 0;
	const char *p = m + 1;
	if (*p == 'd') {
		unsigned d;
		if (!(p = mangled_index(p + 1, &d)) || !(p = mangled_index(p, index))) return 0;
		*depth = d + 1;
	} else {
		if (!(p = mangled_index(p, index))) return 0;
		*depth = 0;
		(*index)++;
	}
	return !*p;
}

// The protocols an opaque type's underlying type conforms to with a witness table, from its
// descriptor's generic requirements, into out; how many, or -1 where the descriptor does not say.
//
// Those requirements are the member's signature's and then the result's own parameter's, which is
// the last and deepest: each conformance of it the compiler records -- not a marker protocol's,
// which has no table, nor an Objective-C protocol's -- in the order it sorts protocols, which is
// also the order of the conformance accessors after the underlying type. The parameter is the
// deepest any requirement names; where it has none of its own that is another, which the count of
// accessors gives away.
static int result_protocols(const uint8_t *desc, const void **out, unsigned cap) {
	uint32_t flags = *(const uint32_t *)desc;
	if ((flags & 0x1f) != 4 || !(flags & 0x80)) return -1;
	unsigned nparams = *(const uint16_t *)(desc + 8), nreqs = *(const uint16_t *)(desc + 10);
	const uint8_t *reqs = desc + 16 + ((nparams + 3) & ~3u);
	unsigned depth = 0, index = 0, d, i;
	for (unsigned k = 0; k < nreqs; k++) {
		const char *param = relative(reqs + 12 * k + 4);
		if (param && param_position(param, &d, &i) &&
		    (d > depth || (d == depth && i > index))) {
			depth = d;
			index = i;
		}
	}
	unsigned n = 0;
	for (unsigned k = 0; k < nreqs; k++) {
		const uint8_t *r = reqs + 12 * k;
		uint32_t rf = *(const uint32_t *)r;
		// A protocol (kind 0) with a key argument; the protocol's field says Objective-C in its
		// second bit.
		if ((rf & 0x1f) || !(rf & 0x80) || (*(const int32_t *)(r + 8) & 2)) continue;
		const char *param = relative(r + 4);
		if (!param || !param_position(param, &d, &i) || d != depth || i != index) continue;
		if (n == cap) return -1;
		out[n++] = indirectable(r + 8, 3);
	}
	return n == (flags >> 16) - 1 ? (int)n : -1;
}

// Whether the donor at `desc`'s underlying type conforms to exactly the protocols `want` lists,
// this OS's descriptors for the row's. Exactly: the app finds each conformance by its place among
// the result's, and a donor with one more could have another protocol's table in that place.
static int conforms(const uint8_t *desc, const void *const *want, unsigned n) {
	const void *have[16];
	int got = result_protocols(desc, have, sizeof have / sizeof *have);
	if (got != (int)n) return 0;
	for (unsigned k = 0; k < n; k++) {
		int found = 0;
		for (unsigned j = 0; j < n; j++) found |= have[j] == want[k];
		if (!found) return 0;
	}
	return 1;
}

// opaquegen's rank: the app's own module first, then a library the app links, then the shortest
// name, then the first by name.
static int better(const struct donor *x, const struct donor *y, const char *mod, size_t ml) {
	int xo = !(ml && x->module_len == ml && !strncmp(x->module, mod, ml));
	int yo = !(ml && y->module_len == ml && !strncmp(y->module, mod, ml));
	if (xo != yo) return xo < yo;
	if (x->linked != y->linked) return x->linked;
	if (x->len != y->len) return x->len < y->len;
	return strcmp(x->name, y->name) < 0;
}

// Opaque type descriptors the steps before left as zero words, each re-exported to the best donor
// of its signature this OS has that takes the arguments the app's name supplies, conforms to what
// the SDK says the result does and whose library dyld can name. The pool is read only when one is
// wanted, demangling every descriptor the OS images export being most of what this costs.
void donor_plan(void) {
	char **keys = calloc(nsyms ? nsyms : 1, sizeof *keys);
	unsigned wanted = 0;
	for (unsigned i = 0; keys && i < nsyms; i++) {
		if (syms[i].kind != K_DATA || !ends(syms[i].name, "QOMQ")) continue;
		char *text = demangle_sym(syms[i].name);
		keys[i] = signature_key(text, syms[i].name);
		free(text);
		wanted += keys[i] != NULL;
		stats.n_donor_unread += keys[i] == NULL;
	}
	if (wanted) collect_pool();
	for (unsigned i = 0; wanted && i < nsyms; i++) {
		if (!keys[i]) continue;
		const char *mod = NULL;
		size_t ml = module_of(syms[i].name, &mod);
		struct donor want = { .name = "", .key = keys[i] };
		unsigned lo = 0, hi = n_pool;
		while (lo < hi) {
			unsigned mid = lo + (hi - lo) / 2;
			if (by_key(&pool[mid], &want) < 0) lo = mid + 1;
			else hi = mid;
		}
		unsigned first = lo, last = lo;
		while (last < n_pool && !strcmp(pool[last].key, keys[i])) last++;
		// The protocols the row names, as this OS has them. No donor here conforms to one it
		// lacks, so then there are no candidates.
		const struct result_row *row = row_of(syms[i].name);
		const void *protocols[16];
		unsigned n_protocols = row ? row->n : 0;
		for (unsigned k = 0; k < n_protocols && last > first; k++)
			if (k == sizeof protocols / sizeof *protocols ||
			    !(protocols[k] = os_sym(row->protocols[k])))
				last = first;
		// Best first, then the next best where the one before does not fit, does not conform or
		// dyld cannot name its library.
		unsigned char *tried = calloc(last - first + 1, 1);
		for (unsigned round = first; tried && round < last; round++) {
			unsigned best = last;
			for (unsigned d = first; d < last; d++)
				if (!tried[d - first] && (best == last || better(&pool[d], &pool[best], mod, ml)))
					best = d;
			tried[best - first] = 1;
			const char *name = pool[best].name;
			void *p = os_sym(name + 1);
			if (p && !fits(p, keys[i], row)) {
				stats.n_donor_unfit++;
				continue;
			}
			if (p && n_protocols && !conforms(p, protocols, n_protocols)) {
				stats.n_donor_wrong++;
				continue;
			}
			Dl_info info;
			unsigned ord = p && dladdr(p, &info) && info.dli_fname ? lib_ordinal(info.dli_fname) : 0;
			if (!ord) continue;
			syms[i].kind = K_OPAQUE_DONOR;
			syms[i].target = name;
			syms[i].ordinal = ord;
			stats.n_donors++;
			break;
		}
		free(tried);
		stats.n_donor_none += syms[i].kind != K_OPAQUE_DONOR;
	}
	for (unsigned i = 0; keys && i < nsyms; i++) free(keys[i]);
	free(keys);
}

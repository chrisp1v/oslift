// Re-exports: a gap symbol this OS has under another name or in another library, answered with
// "this symbol is that symbol in library N", which dyld resolves at load. No code, no slot and no
// fixup -- only the export and a load command for the library.
//
//   os-moved  from an --alias table: reexports.txt for symbols the OS moved, renames.txt for the
//             SDK's renames
//   alias     from the spelling this OS has for it, found by rewriting the name (abirewrite.c), in
//             the library's exports (one that differs by _const alone) or by a reviewed rename
//             family (--family-alias, osliftfamily's table), checked with dlsym
//   equivalent       found by meaning: the same text once the SDK's renames and equivalences are
//                    applied (mklayer_equiv.c)
//   opaque-concrete  an opaque result's member, re-exported as its older sibling with a concrete
//                    result (mklayer_opaque.c)
#include "mklayer.h"
#include "abirewrite.h"
#include "exporttrie.h"

#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <stdlib.h>
#include <string.h>

static const char *alias_outcome(const struct sym *s, const char **hazard) {
	*hazard = NULL;
	if (s->alias_via == ALIAS_VIA_EQUIVALENT) return "equivalent";
	if (s->alias_via == ALIAS_VIA_CONCRETE) return "opaque-concrete";
	return s->edited ? "alias" : "os-moved";
}

// The target, for an alias found by meaning: what it was taken to mean is the point of the line.
static void alias_report(FILE *f, const struct sym *s) {
	if (!s->alias_via) return;
	fputs(", \"target\": ", f);
	put_json_string(f, s->target);
}

const struct kind kind_alias = { "alias", EXPORT_REEXPORT, IN_NONE, NULL, 0, alias_outcome,
                                 alias_report };

// An alias is a name pair: what this OS calls the thing the app asks for. The target's library is
// looked up here rather than carried in the table, so the table stays names and where the symbol
// actually lives is dyld's answer rather than ours. dlsym only answers for images the process has
// loaded, so an alias target in UIKit is invisible until UIKit is open: main() opens the --libs
// list, the one the gap was computed against, before this runs.
int alias_plan_tables(const char *const *files, const int *renamed, unsigned n) {
	for (unsigned t = 0; t < n; t++) {
		const char *aliasfile = files[t];
		FILE *af = fopen(aliasfile, "r");
		if (!af) { perror(aliasfile); return 0; }
		char al[8192];
		while (fgets(al, sizeof al, af)) {
			char *h = al;
			while (*h == ' ' || *h == '\t') h++;
			if (*h == '#' || *h == '\n' || *h == '\r' || !*h) continue;
			char *sep = h;
			while (*sep && *sep != ' ' && *sep != '\t') sep++;
			if (!*sep) continue;
			*sep++ = 0;
			while (*sep == ' ' || *sep == '\t') sep++;
			char *end = sep + strlen(sep);
			while (end > sep && (end[-1] == '\n' || end[-1] == '\r' ||
			                     end[-1] == ' ' || end[-1] == '\t')) *--end = 0;
			if (!*sep) continue;
			// Every row, the app's or not: the units that answer by meaning learn this OS's names
			// from them (mklayer_match.c).
			match_add_alias_row(h, sep);
			int at = find_sym(h);
			if (at < 0) continue;        // not in this app's gap; nothing to publish
			struct sym *found = &syms[at];
			void *p = os_sym(sep[0] == '_' ? sep + 1 : sep);
			Dl_info info;
			if (!p || !dladdr(p, &info) || !info.dli_fname) {
				fprintf(stderr, "   alias target not on this OS, left to be stubbed: %s\n", sep);
				stats.alias_absent++;
				continue;
			}
			unsigned ord = lib_ordinal(info.dli_fname);
			if (!ord) continue;
			found->kind = K_ALIAS;
			found->target = strdup(sep);
			found->ordinal = ord;
			found->edited = renamed[t];
			stats.n_alias++;
		}
		fclose(af);
	}
	return 1;
}

// The re-export ordinal for a rewritten name, or 0 when it is not one to take: it must resolve,
// and into a library the app links or the Swift runtime -- a rewrite is a guess until the OS
// says the name exists where the original was looked for.
static unsigned edit_target_ordinal(const char *name) {
	void *p = os_sym(name[0] == '_' ? name + 1 : name);
	Dl_info info;
	if (!p || !dladdr(p, &info) || !info.dli_fname) return 0;
	int expected = !strncmp(info.dli_fname, "/usr/lib/swift/", 15);
	for (unsigned i = 0; !expected && i < n_app_libs; i++)
		expected = !strcmp(app_libs[i], info.dli_fname);
	return expected ? lib_ordinal(info.dli_fname) : 0;
}

// ---- names that differ only by _const ----
//
// _const on a parameter is `Yt` after its type in the mangling and nothing in the calling
// convention: it asks the compiler for a literal argument, for the metadata it extracts from an
// app's intents, and the argument is then passed like any other. A newer SDK that drops it --
// AppIntents' IntentParameter initialisers lost it on `default:` -- renames the function and
// changes nothing else. Where this OS's spelling is the one with the `Yt`, no edit of the app's
// name can say which parameter it belongs to, so the library's own exports are read for a name
// equal to the app's once every `Yt` is out of both.

// `s` without any "Yt", malloc'd. One inside an identifier makes a different name, which the
// demangled comparison in const_spelling refuses.
static char *without_const(const char *s) {
	char *out = malloc(strlen(s) + 1), *o = out;
	if (!out) return NULL;
	for (const char *p = s; *p; p++) {
		if (p[0] == 'Y' && p[1] == 't') { p++; continue; }
		*o++ = *p;
	}
	*o = 0;
	return out;
}

// The exported names of one library that carry a `Yt`, each with its spelling without, sorted by
// that spelling.
struct const_name { char *name, *key; };
struct const_index {
	struct const_name *e;
	unsigned n, cap;
};

// Every terminal under `node` whose name has a `Yt`. The name is built in `name`, `len` long so
// far; an edge that would overflow it is not followed, and neither is an offset out of the trie.
static void walk_exports(const uint8_t *trie, const uint8_t *end, const uint8_t *node,
                         char *name, size_t len, size_t cap, struct const_index *ix) {
	const uint8_t *p = node;
	uint64_t terminal = oslift_read_uleb(&p, end);
	if (terminal > (uint64_t)(end - p)) return;
	if (terminal && strstr(name, "Yt")) {
		if (ix->n == ix->cap) {
			ix->cap = ix->cap ? ix->cap * 2 : 64;
			ix->e = realloc(ix->e, ix->cap * sizeof *ix->e);
		}
		ix->e[ix->n++] = (struct const_name){ strdup(name), without_const(name) };
	}
	p += terminal;
	if (p >= end) return;
	for (unsigned kids = *p++; kids && p < end; kids--) {
		size_t elen = strnlen((const char *)p, (size_t)(end - p));
		const char *edge = (const char *)p;
		p += elen + 1;
		uint64_t off = oslift_read_uleb(&p, end);
		if (off >= (uint64_t)(end - trie) || len + elen >= cap) continue;
		memcpy(name + len, edge, elen);
		name[len + elen] = 0;
		walk_exports(trie, end, trie + off, name, len + elen, cap, ix);
		name[len] = 0;
	}
}

static int by_key(const void *a, const void *b) {
	return strcmp(((const struct const_name *)a)->key, ((const struct const_name *)b)->key);
}

// The index for the library the app links whose file is named after `module` -- AppIntents for
// $s10AppIntents..., libswiftFoo.dylib for Foo -- built on first use and kept per module, as is a
// module with none: every code symbol in the gap asks, and the libraries are all open by then.
// NULL when the app links no such library: a module that lives in a library of another name is
// not searched.
static struct const_index *const_index_for(const char *module, size_t mlen) {
	static struct strmap built;
	int fresh;
	void **slot = strmap_slot(&built, module, mlen, &fresh);
	if (!fresh) return *slot;
	const char *lib = NULL;
	for (unsigned i = 0; i < n_app_libs && !lib; i++) {
		const char *base = strrchr(app_libs[i], '/');
		base = base ? base + 1 : app_libs[i];
		if ((strlen(base) == mlen && !strncmp(base, module, mlen)) ||
		    (!strncmp(base, "libswift", 8) && strlen(base) == 8 + mlen + 6 &&
		     !strncmp(base + 8, module, mlen) && !strcmp(base + 8 + mlen, ".dylib")))
			lib = app_libs[i];
	}
	if (!lib) return NULL;
	struct const_index *ix = calloc(1, sizeof *ix);
	for (uint32_t k = 0; k < _dyld_image_count(); k++) {
		const char *name = _dyld_get_image_name(k);
		if (!name || strcmp(name, lib)) continue;
		size_t size = 0;
		const uint8_t *trie = oslift_exports_of(
		    (const struct mach_header_64 *)_dyld_get_image_header(k), &size);
		char buf[8192] = "";
		if (trie) walk_exports(trie, trie + size, trie, buf, 0, sizeof buf, ix);
		break;
	}
	qsort(ix->e, ix->n, sizeof *ix->e, by_key);
	*slot = ix;
	return ix;
}

// Removes every "_const " from `s` in place.
static void drop_const_words(char *s) {
	char *o = s;
	for (char *p = s; *p;) {
		if (!strncmp(p, "_const ", 7)) { p += 7; continue; }
		*o++ = *p++;
	}
	*o = 0;
}

// This OS's spelling of `name` where the two differ only by _const, malloc'd, or NULL. The
// candidate is the one export of the module's library equal to `name` without its `Yt`s -- or,
// where this OS's spelling has none, that spelling itself -- and the OS's demangler has to print
// both alike once `_const` is out of them.
static char *const_spelling(const char *name) {
	const char *body = name + (name[0] == '_') + 2;
	if (strncmp(body - 2, "$s", 2) || *body < '1' || *body > '9') return NULL;
	char *after;
	size_t mlen = strtoul(body, &after, 10);
	if (strnlen(after, mlen) < mlen) return NULL;
	struct const_index *ix = const_index_for(after, mlen);
	char *key = without_const(name);
	if (!ix || !key) { free(key); return NULL; }
	// The run of names with this key, found by bisection.
	const char *found = NULL;
	unsigned matches = 0, lo = 0, hi = ix->n;
	while (lo < hi) {
		unsigned mid = lo + (hi - lo) / 2;
		if (strcmp(ix->e[mid].key, key) < 0) lo = mid + 1;
		else hi = mid;
	}
	for (unsigned i = lo; i < ix->n && !strcmp(ix->e[i].key, key); i++)
		if (strcmp(ix->e[i].name, name)) {
			found = ix->e[i].name;
			matches++;
		}
	if (!matches && strcmp(key, name) && os_sym(key + (key[0] == '_'))) {
		found = key;
		matches = 1;
	}
	char *spelling = NULL;
	if (matches == 1) {
		char *dn = demangle_sym(name), *dfound = demangle_sym(found);
		if (dn && dfound) {
			drop_const_words(dn);
			drop_const_words(dfound);
			if (!strcmp(dn, dfound)) spelling = strdup(found);
		}
		free(dn);
		free(dfound);
	}
	free(key);
	return spelling;
}

// A symbol this OS has under another spelling with the same calling convention. The
// difference is one the convention does not see -- @Sendable, which abirewrite.c edits out of
// the name, or _const, which const_spelling finds in the library's exports -- the rest of the
// name is untouched, and the result has to resolve into a library the app links or the Swift
// runtime, so a rewrite that happens to name something unrelated is not taken. A function and
// its async function pointer go together or not at all: one aliased beside a stubbed other is
// a record pointing at an entry that does not match it.
void alias_plan_rewrites(void) {
	unsigned n_rewritten = 0;
	for (unsigned i = 0; i < nsyms; i++) {
		if (!fallback_kind(syms[i].kind) || ends(syms[i].name, "Tu")) continue;
		char *plain = abirewrite_unsendable(syms[i].name);
		if (!plain && syms[i].kind == K_CODE) plain = const_spelling(syms[i].name);
		if (!plain) continue;
		unsigned ord = edit_target_ordinal(plain);
		// Its Tu record, if the app imports that too.
		char tu[8192];
		snprintf(tu, sizeof tu, "%sTu", syms[i].name);
		int j = find_sym(tu);
		struct sym *rec = j >= 0 && fallback_kind(syms[j].kind) ? &syms[j] : NULL;
		char plain_tu[8192];
		snprintf(plain_tu, sizeof plain_tu, "%sTu", plain);
		unsigned tu_ord = rec ? edit_target_ordinal(plain_tu) : 0;
		if (!ord || (rec && !tu_ord)) { free(plain); continue; }
		syms[i].kind = K_ALIAS; syms[i].target = plain; syms[i].ordinal = ord; syms[i].edited = 1;
		n_rewritten++;
		if (rec) {
			rec->kind = K_ALIAS; rec->target = strdup(plain_tu); rec->ordinal = tu_ord;
			rec->edited = 1;
			n_rewritten++;
		}
	}
	stats.n_alias += n_rewritten;
}

// ---- this OS before the pack ----
//
// Every import is a flat lookup (the dyld hook), and the pack is inserted ahead of the libraries
// the app links, so a symbol both define resolves to the pack's. The pack defines what none of the
// OSes it was checked against has -- 15.0, 16.5, 17.0 -- but any point release between them can
// have it, and there the pack's forward or stand-in would replace Apple's implementation for the
// whole app. The layer is inserted ahead of the pack, so for an import this OS has, which is why
// it is not in the gap, and the pack defines too, the layer re-exports this OS's own. A symbol the
// pack replaces on purpose (pack-overrides.txt, from its OSLIFT_OVERRIDES markers) is left to it.

static char **read_names(const char *path, unsigned *n) {
	FILE *f = path ? fopen(path, "r") : NULL;
	if (!f) return NULL;
	char **names = NULL, line[8192];
	unsigned cap = 0;
	while (fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n\t ")] = 0;
		if (!*line || *line == '#') continue;
		if (*n == cap) {
			cap = cap ? cap * 2 : 256;
			names = realloc(names, cap * sizeof *names);
		}
		names[(*n)++] = strdup(line);
	}
	fclose(f);
	return names;
}

static int cmp_name(const void *a, const void *b) {
	return strcmp(*(char *const *)a, *(char *const *)b);
}

// The library of this OS that defines `name` itself, or NULL: the images are asked one by one,
// because RTLD_DEFAULT can answer with the pack, and a handle also answers for what the image
// only links.
static const char *os_definer(const char *name) {
	for (uint32_t k = 0; k < _dyld_image_count(); k++) {
		const char *image = _dyld_get_image_name(k);
		if (!image || (strncmp(image, "/System/", 8) && strncmp(image, "/usr/lib/", 9))) continue;
		void *h = dlopen(image, RTLD_NOLOAD | RTLD_LAZY);
		if (!h) continue;
		void *p = dlsym(h, name);
		Dl_info info;
		int own = p && dladdr(p, &info) && info.dli_fname && !strcmp(info.dli_fname, image);
		dlclose(h);
		if (own) return image;
	}
	return NULL;
}

void alias_plan_protect(const char *importsfile, const char *overridesfile) {
	if (!importsfile || !pack_handle || !pack_image) return;
	unsigned n_imports = 0, n_overrides = 0;
	char **imports = read_names(importsfile, &n_imports);
	char **overrides = read_names(overridesfile, &n_overrides);
	if (overrides) qsort(overrides, n_overrides, sizeof *overrides, cmp_name);
	char **gap = malloc((nsyms ? nsyms : 1) * sizeof *gap);
	for (unsigned i = 0; i < nsyms; i++) gap[i] = syms[i].name;
	qsort(gap, nsyms, sizeof *gap, cmp_name);
	unsigned have = nsyms;
	// Only a name the pack's own trie exports can resolve to an address dladdr places in the pack,
	// so dlsym, a fraction of a millisecond an import, is asked about those alone.
	struct export_set own = {0};
	int filtered = export_set_of(&own, pack_image);
	for (unsigned i = 0; i < n_imports; i++) {
		const char *name = imports[i];
		if (name[0] != '_') continue;
		if (have && bsearch(&name, gap, have, sizeof *gap, cmp_name)) continue;
		if (overrides && bsearch(&name, overrides, n_overrides, sizeof *overrides, cmp_name))
			continue;
		if (filtered && !export_set_has(&own, name)) continue;
		void *p = dlsym(pack_handle, name + 1);
		Dl_info info;
		if (!p || !dladdr(p, &info) || !info.dli_fname || strcmp(info.dli_fname, pack_image))
			continue;
		const char *lib = os_definer(name + 1);
		unsigned ord = lib ? lib_ordinal(lib) : 0;
		if (!ord) continue;
		unsigned at = add_sym(name);
		syms[at].kind = K_ALIAS;
		syms[at].target = strdup(name);
		syms[at].ordinal = ord;
		syms[at].synthetic = 1;              // not the app's gap, so not in its report
		stats.n_protected++;
	}
	free(gap);
	free(own.slot);
	for (unsigned i = 0; i < n_imports; i++) free(imports[i]);
	free(imports);
	for (unsigned i = 0; i < n_overrides; i++) free(overrides[i]);
	free(overrides);
}

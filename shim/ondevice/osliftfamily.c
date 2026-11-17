// The SDK's reviewed rename families, applied to one app's gap on the phone: which of the symbols
// the app imports this OS exports under a family's older names, written as an alias table for
// mklayer --family-alias.
//
//   osliftfamily <aliases.txt> --families <rename-families.txt> --gap <gap.json> [--quiet]
//
// A family is a set of identifier renames reviewed once per SDK (tools/renamefamilies.py proposes
// them; shim/ondevice/rename-families.txt is what was accepted). iOS 17.0's SwiftUI has the iOS 18
// Tab API under earlier names, so an app's
//
//     SwiftUI.TabView.init<A where B == SwiftUI.TabContentBuilder<A>.Content<A1>,
//                          A1: SwiftUI.TabContent>(selection:content:)
//
// with TabContentBuilder -> SelectableTabsBuilder and TabContent -> SelectableTabs is, exactly, a
// symbol 17.0 exports. Which symbols that holds for is a property of this app and this OS -- every
// point release differs, and 15.0 has none of them -- so the table is applied here rather than
// carried: for each gap symbol whose demangled text names a family's newer identifier, rename
// those identifiers and find the one export of the symbol's library whose demangled text is
// exactly the result. A row is written only when there is exactly one, every difference is a
// family's row (the renames are the only edit made), and dlsym resolves it to an OS library. A
// function and its async function pointer go together or not at all, as mklayer's own rewrites do.
//
// The input is the gap as osliftgap --json writes it rather than the flat list mklayer reads: the
// same symbols, each with the library it is imported from, which is the library searched -- with
// the libraries it re-exports, which is how a stand-in for one the SDK moved reaches its older
// home.
//
// Demangling every export of SwiftUI to find the dozens that matter would cost most of this, so an
// export is demangled only when it can name one of the older identifiers wanted, read off the
// mangled name. Not as the length-prefixed identifier (`14SelectableTabs`), which misses names the
// mangler compressed: measured over 17.0's and 16.5's SwiftUI, 4 of the 66 exports naming one of the
// Tab family's older identifiers spell it only as a word substitution -- `_BadgedTabs<A:
// SelectableTabs>` is `11_BadgedTabs...010SelectableD0`, its `Tabs` a reference back. A substituted
// word always appears literally earlier in the same name, though, so an identifier can be there only
// if each of its words is: that admits 80 of 26170 exports on 17.0 and misses none.
#include "exporttrie.h"

#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAX_WORDS 16
#define MAX_ROWS 1024

static double now(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

// ---- identifiers and their words ----

struct ident {
	char *s;
	char *words[MAX_WORDS];
	unsigned nwords;
};

// The words of an identifier as Swift's mangler splits it (ManglingUtils.h): a word starts at
// anything but a digit or '_', and ends before a '_' or before an uppercase letter that follows a
// non-uppercase one. Only words of two or more characters are substituted, so only those are
// required. Past MAX_WORDS the rest are not required either, which admits more and misses nothing.
static void split_words(struct ident *id) {
	const char *s = id->s;
	size_t start = (size_t)-1, len = strlen(s);
	for (size_t i = 0; i <= len; i++) {
		char c = s[i];
		if (start != (size_t)-1 &&
		    (c == '_' || c == 0 || (c >= 'A' && c <= 'Z' && !(s[i - 1] >= 'A' && s[i - 1] <= 'Z')))) {
			if (i - start >= 2 && id->nwords < MAX_WORDS)
				id->words[id->nwords++] = strndup(s + start, i - start);
			start = (size_t)-1;
		}
		if (start == (size_t)-1 && c && c != '_' && !(c >= '0' && c <= '9')) start = i;
	}
}

// Whether a mangled name can name `id`: every word of it occurs in the name.
static bool may_name(const char *mangled, const struct ident *id) {
	for (unsigned i = 0; i < id->nwords; i++)
		if (!strstr(mangled, id->words[i])) return false;
	return true;
}

static bool ident_char(unsigned char c) {
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
	       c == '$' || c >= 0x80;
}

// ---- the families ----

struct row {
	struct ident newer, older;
	unsigned family;
	bool dropped;
};
static struct row rows[MAX_ROWS];
static unsigned n_rows, n_families;
// Each family's first newer identifier, which is what the log calls it.
static const char *family_name[MAX_ROWS];

static bool valid_ident(const char *s) {
	if (!*s || (*s >= '0' && *s <= '9')) return false;
	for (; *s; s++)
		if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') ||
		      *s == '_')) return false;
	return true;
}

// `# comment` lines, blank lines, and rows `<newer identifier>\t<older identifier>`; a blank line
// ends a family. A newer identifier given two older ones, or an older one given to two newer ones,
// is no rename at all, and both rows are dropped rather than one picked.
static bool read_families(const char *path) {
	FILE *f = fopen(path, "r");
	if (!f) { perror(path); return false; }
	char line[1024];
	bool in_family = false;
	while (fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		if (line[0] == '#') continue;
		char *tab = strchr(line, '\t');
		if (!tab) {
			if (line[strspn(line, " \t")] == 0) in_family = false;
			else fprintf(stderr, "   not a row, ignored: %s\n", line);
			continue;
		}
		*tab = 0;
		char *older = tab + 1;
		older[strcspn(older, " \t")] = 0;
		if (!valid_ident(line) || !valid_ident(older) || !strcmp(line, older)) {
			fprintf(stderr, "   not an identifier pair, ignored: %s -> %s\n", line, older);
			continue;
		}
		if (n_rows == MAX_ROWS) { fprintf(stderr, "   more than %d rows\n", MAX_ROWS); break; }
		if (!in_family) {
			family_name[n_families++] = strdup(line);
			in_family = true;
		}
		struct row *r = &rows[n_rows++];
		r->newer.s = strdup(line);
		r->older.s = strdup(older);
		r->family = n_families - 1;
		split_words(&r->newer);
		split_words(&r->older);
	}
	fclose(f);
	for (unsigned i = 0; i < n_rows; i++)
		for (unsigned j = i + 1; j < n_rows; j++) {
			bool same_new = !strcmp(rows[i].newer.s, rows[j].newer.s);
			bool same_old = !strcmp(rows[i].older.s, rows[j].older.s);
			if (same_new && same_old) rows[j].dropped = true;
			else if (same_new || same_old) {
				fprintf(stderr, "   not one-to-one, both dropped: %s -> %s, %s -> %s\n",
				        rows[i].newer.s, rows[i].older.s, rows[j].newer.s, rows[j].older.s);
				rows[i].dropped = rows[j].dropped = true;
			}
		}
	return true;
}

static const struct row *row_for(const char *tok, size_t len) {
	for (unsigned i = 0; i < n_rows; i++)
		if (!rows[i].dropped && strlen(rows[i].newer.s) == len &&
		    !strncmp(rows[i].newer.s, tok, len)) return &rows[i];
	return NULL;
}

// ---- the gap, as osliftgap --json writes it ----

// As many as the gap names: an app's are a hundred or so, the whole SDK's over five hundred.
static char **libs;
static unsigned n_libs, cap_libs;

struct cand {
	char *sym;              // as the app imports it, leading underscore and all
	unsigned lib;
	char *text, *renamed;   // demangled, and with the families' renames made
	unsigned family;        // of the first row that renamed something in it, for the log
	bool *uses;             // which rows renamed something in it
	char *target;           // the export it becomes
	const char *home;       // the library dladdr names for that export
	const char *why;        // why it does not become one
};
static struct cand *cands;
static unsigned n_cands, cap_cands;
static unsigned n_named;    // gap symbols that may name a newer identifier, before demangling

static const char *skip_ws(const char *p) {
	while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++;
	return p;
}

// A JSON string at *p, unescaped and malloc'd; *p is left after it. NULL if *p is not one.
// osliftgap escapes only '"', '\\' and control characters, none of which a symbol has.
static char *json_string(const char **pp) {
	const char *p = skip_ws(*pp);
	if (*p != '"') return NULL;
	p++;
	size_t cap = 64, n = 0;
	char *out = malloc(cap);
	while (*p && *p != '"') {
		char c = *p++;
		if (c == '\\' && *p) {
			c = *p++;
			if (c == 'u') {                       // a control character; kept as '?'
				for (int i = 0; i < 4 && *p; i++) p++;
				c = '?';
			} else if (c == 'n') c = '\n';
			else if (c == 't') c = '\t';
		}
		if (n + 2 > cap) out = realloc(out, cap *= 2);
		out[n++] = c;
	}
	if (*p != '"') { free(out); return NULL; }
	out[n] = 0;
	*pp = p + 1;
	return out;
}

// Past one JSON value of any kind at p; NULL where the text is not JSON.
static const char *skip_value(const char *p) {
	p = skip_ws(p);
	if (*p == '"') {
		char *s = json_string(&p);
		if (!s) return NULL;
		free(s);
		return p;
	}
	if (*p == '{' || *p == '[') {
		char close = *p == '{' ? '}' : ']';
		p = skip_ws(p + 1);
		if (*p == close) return p + 1;
		for (;;) {
			if (close == '}') {
				char *k = json_string(&p);
				if (!k) return NULL;
				free(k);
				p = skip_ws(p);
				if (*p++ != ':') return NULL;
			}
			if (!(p = skip_value(p))) return NULL;
			p = skip_ws(p);
			if (*p == ',') { p++; continue; }
			return *p == close ? p + 1 : NULL;
		}
	}
	while (*p && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\n') p++;
	return p;
}

static void add_cand(char *sym, unsigned lib) {
	if (n_cands == cap_cands) {
		cap_cands = cap_cands ? cap_cands * 2 : 64;
		cands = realloc(cands, cap_cands * sizeof *cands);
	}
	memset(&cands[n_cands], 0, sizeof *cands);
	cands[n_cands].sym = sym;
	cands[n_cands].lib = lib;
	n_cands++;
}

// Keeps the Swift symbols that may name a newer identifier, each with its library.
static void take(char *sym, unsigned lib) {
	if (strncmp(sym, "_$s", 3)) { free(sym); return; }
	for (unsigned i = 0; i < n_rows; i++)
		if (!rows[i].dropped && may_name(sym, &rows[i].newer)) {
			n_named++;
			add_cand(sym, lib);
			return;
		}
	free(sym);
}

// "missing": {"<library>": {"strong": [...], "weak": [...]}, ...}; everything else is skipped.
static bool read_gap(const char *path) {
	FILE *f = fopen(path, "rb");
	if (!f) { perror(path); return false; }
	fseek(f, 0, SEEK_END);
	long size = ftell(f);
	fseek(f, 0, SEEK_SET);
	char *buf = malloc((size_t)size + 1);
	size_t got = buf ? fread(buf, 1, (size_t)size, f) : 0;
	fclose(f);
	if (!buf || got != (size_t)size) { fprintf(stderr, "could not read %s\n", path); return false; }
	buf[size] = 0;
	const char *p = skip_ws(buf);
	bool ok = *p++ == '{';
	while (ok) {
		p = skip_ws(p);
		if (*p == '}') break;
		char *key = json_string(&p);
		p = skip_ws(p);
		if (!key || *p++ != ':') { free(key); ok = false; break; }
		if (strcmp(key, "missing")) {
			free(key);
			ok = (p = skip_value(p)) != NULL;
		} else {
			free(key);
			p = skip_ws(p);
			ok = *p++ == '{';
			while (ok) {
				p = skip_ws(p);
				if (*p == '}') { p++; break; }
				char *lib = json_string(&p);
				p = skip_ws(p);
				if (!lib || *p++ != ':' || *(p = skip_ws(p)) != '{') {
					free(lib);
					ok = false;
					break;
				}
				if (n_libs == cap_libs) {
					cap_libs = cap_libs ? cap_libs * 2 : 64;
					libs = realloc(libs, cap_libs * sizeof *libs);
				}
				unsigned li = n_libs;
				libs[n_libs++] = lib;
				p++;
				while (ok) {
					p = skip_ws(p);
					if (*p == '}') { p++; break; }
					char *strength = json_string(&p);
					p = skip_ws(p);
					if (!strength || *p++ != ':' || *(p = skip_ws(p)) != '[') {
						free(strength);
						ok = false;
						break;
					}
					free(strength);
					p++;
					while (ok) {
						p = skip_ws(p);
						if (*p == ']') { p++; break; }
						char *sym = json_string(&p);
						if (!sym) { ok = false; break; }
						take(sym, li);
						p = skip_ws(p);
						if (*p == ',') p++;
					}
					p = skip_ws(p);
					if (*p == ',') p++;
				}
				p = skip_ws(p);
				if (*p == ',') p++;
			}
		}
		p = skip_ws(p);
		if (*p == ',') p++;
	}
	free(buf);
	if (!ok) fprintf(stderr, "%s is not the gap osliftgap --json writes\n", path);
	return ok;
}

// ---- demangling, with this OS's own demangler ----

typedef size_t (*getname_fn)(const char *, char *, size_t);
static getname_fn demangler;

static char *demangle(const char *sym) {
	char buf[16384];
	size_t n = demangler(sym[0] == '_' ? sym + 1 : sym, buf, sizeof buf);
	if (!n || n >= sizeof buf || !buf[0]) return NULL;
	return strdup(buf);
}

// `text` with every identifier a row renames replaced by its older one, malloc'd; NULL if no row
// applies. `uses` records which rows did.
static char *apply_rows(const char *text, bool *uses, unsigned *family) {
	size_t cap = strlen(text) + 64, n = 0;
	char *out = malloc(cap);
	bool any = false;
	for (const char *p = text; *p;) {
		size_t len = 0;
		if (ident_char((unsigned char)*p) && !(*p >= '0' && *p <= '9'))
			while (ident_char((unsigned char)p[len])) len++;
		const struct row *r = len ? row_for(p, len) : NULL;
		const char *put = r ? r->older.s : p;
		size_t putlen = r ? strlen(r->older.s) : (len ? len : 1);
		if (r) {
			if (!any) *family = r->family;
			uses[r - rows] = any = true;
		}
		if (n + putlen + 1 > cap) out = realloc(out, cap = (cap + putlen) * 2);
		memcpy(out + n, put, putlen);
		n += putlen;
		p += len ? len : 1;
	}
	out[n] = 0;
	if (!any) { free(out); return NULL; }
	return out;
}

// ---- this OS's exports, by demangled text ----

struct by_text {
	char *text, *name;
	unsigned count;         // distinct names with this text
};
static struct by_text *table;
static unsigned table_cap, table_n;

static uint64_t hash(const char *s) {
	uint64_t h = 0xcbf29ce484222325ull;
	for (; *s; s++) h = (h ^ (unsigned char)*s) * 0x100000001b3ull;
	return h;
}

static struct by_text *slot(const char *text) {
	unsigned i = (unsigned)(hash(text) & (table_cap - 1));
	while (table[i].text && strcmp(table[i].text, text)) i = (i + 1) & (table_cap - 1);
	return &table[i];
}

static void table_reset(void) {
	for (unsigned i = 0; i < table_cap; i++) {
		free(table[i].text);
		free(table[i].name);
	}
	free(table);
	table_cap = 1024;
	table_n = 0;
	table = calloc(table_cap, sizeof *table);
}

static void table_add(char *text, const char *name) {
	if (table_n * 2 >= table_cap) {
		struct by_text *old = table;
		unsigned oc = table_cap;
		table_cap *= 2;
		table = calloc(table_cap, sizeof *table);
		for (unsigned i = 0; i < oc; i++)
			if (old[i].text) *slot(old[i].text) = old[i];
		free(old);
	}
	struct by_text *e = slot(text);
	if (!e->text) {
		e->text = text;
		e->name = strdup(name);
		e->count = 1;
		table_n++;
		return;
	}
	if (strcmp(e->name, name)) e->count++;
	free(text);
}

// What one library's walk is looking for: the older identifiers its candidates were renamed to.
struct wanted {
	const struct ident *older[MAX_ROWS];
	unsigned n;
	unsigned seen, demangled;
};

static void consider(const char *name, void *ctx) {
	struct wanted *w = ctx;
	w->seen++;
	if (strncmp(name, "_$s", 3)) return;
	bool may = false;
	for (unsigned i = 0; i < w->n && !may; i++) may = may_name(name, w->older[i]);
	if (!may) return;
	char *text = demangle(name);
	if (!text) return;
	w->demangled++;
	table_add(text, name);
}

static bool os_path(const char *p) {
	return p && (!strncmp(p, "/System/", 8) || !strncmp(p, "/usr/", 5));
}

// The exports of `mh` and of every library it re-exports, a stand-in's older home among them. Only
// an OS library's own trie is read: one of oslift's stand-ins defines nothing an alias may name.
static void search(const struct mach_header_64 *mh, const char *name, struct wanted *w,
                   const struct mach_header_64 **seen, unsigned *n_seen) {
	for (unsigned i = 0; i < *n_seen; i++)
		if (seen[i] == mh) return;
	if (*n_seen == 64) return;
	seen[(*n_seen)++] = mh;
	if (os_path(name)) {
		size_t size = 0;
		const uint8_t *trie = oslift_exports_of(mh, &size);
		if (trie) oslift_exports_each(trie, size, consider, w);
	}
	const struct load_command *lc = (const void *)(mh + 1);
	for (uint32_t i = 0; i < mh->ncmds; i++, lc = (const void *)((const char *)lc + lc->cmdsize)) {
		if (lc->cmd != LC_REEXPORT_DYLIB) continue;
		const struct dylib_command *d = (const void *)lc;
		const char *child = (const char *)lc + d->dylib.name.offset;
		const char *at = NULL;
		const struct mach_header_64 *cm = oslift_loaded_image(child, &at);
		if (cm) search(cm, at, w, seen, n_seen);
	}
}

static int by_sym(const void *a, const void *b) {
	return strcmp(((const struct cand *)a)->sym, ((const struct cand *)b)->sym);
}

static struct cand *find_cand(const char *sym) {
	for (unsigned i = 0; i < n_cands; i++)
		if (!strcmp(cands[i].sym, sym)) return &cands[i];
	return NULL;
}

int main(int argc, char **argv) {
	if (argc < 2) {
		fprintf(stderr, "usage: osliftfamily <aliases.txt> --families <rename-families.txt> "
		                "--gap <gap.json> [--quiet]\n");
		return 2;
	}
	const char *out = argv[1], *families = NULL, *gap = NULL;
	bool quiet = false;
	for (int i = 2; i < argc; i++) {
		if (!strcmp(argv[i], "--families") && i + 1 < argc) families = argv[++i];
		else if (!strcmp(argv[i], "--gap") && i + 1 < argc) gap = argv[++i];
		else if (!strcmp(argv[i], "--quiet")) quiet = true;
	}
	if (!families || !gap) {
		fprintf(stderr, "osliftfamily: --families and --gap are both needed\n");
		return 2;
	}
	double t0 = now();
	if (!read_families(families) || !read_gap(gap)) return 1;
	unsigned live = 0;
	for (unsigned i = 0; i < n_rows; i++) live += !rows[i].dropped;

	void *dm = dlopen("/usr/lib/swift/libswiftDemangle.dylib", RTLD_NOW);
	demangler = dm ? (getname_fn)dlsym(dm, "swift_demangle_getDemangledName") : NULL;
	if (!demangler) {
		fprintf(stderr, "osliftfamily: no swift_demangle_getDemangledName on this OS\n");
		return 1;
	}

	// Demangled and renamed. A symbol this OS's demangler cannot read -- a newer mangling -- is
	// left alone rather than guessed at.
	unsigned n_renamed = 0, n_unreadable = 0;
	for (unsigned i = 0; i < n_cands; i++) {
		struct cand *c = &cands[i];
		c->uses = calloc(n_rows, sizeof *c->uses);
		c->text = demangle(c->sym);
		if (!c->text) { c->why = "this OS's demangler cannot read it"; n_unreadable++; continue; }
		c->renamed = apply_rows(c->text, c->uses, &c->family);
		if (c->renamed) n_renamed++;
	}
	double t1 = now();

	// One library at a time: opened, as mklayer opens it, so that dlsym answers for it and dyld's
	// image list has it; its exports, and those of what it re-exports, indexed by demangled text
	// where they can name an older identifier one of its candidates was renamed to.
	unsigned n_libs_searched = 0, n_seen = 0, n_demangled = 0;
	for (unsigned li = 0; li < n_libs; li++) {
		struct wanted w = { .n = 0 };
		bool any = false;
		for (unsigned i = 0; i < n_cands; i++) {
			if (cands[i].lib != li || !cands[i].renamed) continue;
			any = true;
			for (unsigned r = 0; r < n_rows; r++) {
				if (!cands[i].uses[r]) continue;
				bool have = false;
				for (unsigned k = 0; k < w.n && !have; k++) have = w.older[k] == &rows[r].older;
				if (!have && w.n < MAX_ROWS) w.older[w.n++] = &rows[r].older;
			}
		}
		if (!any) continue;
		const char *at = NULL;
		const struct mach_header_64 *mh = dlopen(libs[li], RTLD_LAZY | RTLD_GLOBAL)
		                                  ? oslift_loaded_image(libs[li], &at) : NULL;
		if (!mh) {
			for (unsigned i = 0; i < n_cands; i++)
				if (cands[i].lib == li && cands[i].renamed)
					cands[i].why = "its library is not on this OS";
			continue;
		}
		table_reset();
		const struct mach_header_64 *seen[64];
		unsigned nseen = 0;
		search(mh, at, &w, seen, &nseen);
		n_libs_searched++;
		n_seen += w.seen;
		n_demangled += w.demangled;
		for (unsigned i = 0; i < n_cands; i++) {
			struct cand *c = &cands[i];
			if (c->lib != li || !c->renamed) continue;
			struct by_text *e = slot(c->renamed);
			if (!e->text) { c->why = "this OS exports nothing by the renamed name"; continue; }
			if (e->count != 1) { c->why = "more than one export has the renamed name"; continue; }
			void *p = dlsym(RTLD_DEFAULT, e->name + 1);
			Dl_info info;
			if (!p || !dladdr(p, &info) || !os_path(info.dli_fname)) {
				c->why = "the export does not resolve to an OS library";
				continue;
			}
			c->target = strdup(e->name);
			c->home = strdup(info.dli_fname);
		}
	}
	table_reset();

	// An async function and its function pointer record, both in the gap, go together: one aliased
	// beside a stub of the other is a record pointing at an entry that does not match it.
	unsigned n_split = 0;
	for (unsigned i = 0; i < n_cands; i++) {
		struct cand *c = &cands[i];
		size_t n = strlen(c->sym);
		if (n < 3 || strcmp(c->sym + n - 2, "Tu")) continue;
		char *fn = strndup(c->sym, n - 2);
		struct cand *f = find_cand(fn);
		free(fn);
		if (!f || !f->renamed || !c->renamed || !f->target == !c->target) continue;
		struct cand *lone = c->target ? c : f;
		free(lone->target);
		lone->target = NULL;
		lone->why = "its async function and function pointer do not both have an export";
		n_split++;
	}

	// Sorted, so the same gap and OS write the same table.
	qsort(cands, n_cands, sizeof *cands, by_sym);
	unsigned n_alias = 0, n_none = 0, n_ambiguous = 0, n_unresolved = 0, n_nolib = 0;
	for (unsigned i = 0; i < n_cands; i++) {
		const struct cand *c = &cands[i];
		if (!c->renamed) continue;
		if (c->target) n_alias++;
		else if (!c->why) continue;
		else if (strstr(c->why, "nothing")) n_none++;
		else if (strstr(c->why, "more than one")) n_ambiguous++;
		else if (strstr(c->why, "resolve")) n_unresolved++;
		else if (strstr(c->why, "library")) n_nolib++;
	}
	// No time in it: it heads the table, and the same gap on the same OS writes the same file.
	char summary[512];
	snprintf(summary, sizeof summary,
	         "%u row(s) in %u famil%s; %u gap symbol(s) name a newer identifier, %u aliased; left: "
	         "%u with no export of the renamed name, %u ambiguous, %u unresolved, %u in a library "
	         "this OS lacks, %u split async pair(s), %u unreadable",
	         live, n_families, n_families == 1 ? "y" : "ies", n_renamed, n_alias, n_none,
	         n_ambiguous, n_unresolved, n_nolib, n_split, n_unreadable);

	FILE *f = fopen(out, "w");
	if (!f) { perror(out); return 1; }
	fprintf(f, "# %s\n", summary);
	fprintf(f, "# Gap symbols this OS exports under a reviewed rename family's older names (%s),\n"
	           "# found by osliftfamily for this app on this OS; mklayer --family-alias reads it.\n#\n"
	           "#   <symbol the app imports>\t<symbol this OS exports>\n", families);
	for (unsigned i = 0; i < n_cands; i++) {
		const struct cand *c = &cands[i];
		if (!c->target) continue;
		const char *lib = strrchr(c->home, '/');
		fprintf(f, "\n# family %s, in %s: %s\n%s\t%s\n", family_name[c->family],
		        lib ? lib + 1 : c->home, c->text, c->sym, c->target);
	}
	int bad = ferror(f);
	if (fclose(f) || bad) { fprintf(stderr, "could not write %s\n", out); return 1; }

	if (!quiet)
		for (unsigned i = 0; i < n_cands; i++) {
			const struct cand *c = &cands[i];
			if (!c->renamed) continue;
			if (c->target) fprintf(stderr, "   alias %s\n      -> %s\n", c->text, c->renamed);
			else fprintf(stderr, "   left  %s\n      (%s)\n", c->text, c->why);
		}
	fprintf(stderr, "osliftfamily: %s; %.3f s\n", summary, now() - t0);
	fprintf(stderr, "   %u gap symbol(s) could name a newer identifier, demangled in %.3f s; %u "
	                "librar%s searched, %u exports read, %u demangled\n",
	        n_named, t1 - t0, n_libs_searched, n_libs_searched == 1 ? "y" : "ies", n_seen,
	        n_demangled);
	return 0;
}

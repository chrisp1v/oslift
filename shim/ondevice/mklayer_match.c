// What a gap symbol means, in this OS's terms: the units that answer a symbol by an older sibling --
// an export of this OS that is the same function under the names this OS uses -- find it here.
//
// Two sources say what this OS calls a thing, and neither is a list of functions:
//
//   renames       identifiers the newer SDK gave a type, protocol or associated type this OS has
//                 under another -- TabContent is 17.0's SelectableTabs, its TabValue SelectableTabs'
//                 TabIdentifier. The reviewed rename families (--families, rename-families.txt),
//                 and besides them whatever the --alias tables' type-level rows (descriptors,
//                 conformances) teach: two sides that demangle to texts differing in identifiers
//                 alone are a rename of those identifiers.
//   equivalences  types the newer SDK added that are an existing type of this OS: DefaultTabLabel is
//                 Label<Text, Image>, TabSection<A, B, C, D> is Group<B>. Per-SDK reviewed data,
//                 --equivalents.
//
// A gap symbol's demangled text with those applied is compared with the demangled texts of this
// OS's exports under the same context -- the library's export trie walked below the context's
// mangled prefix, so a comparison costs the few dozen members of one type, not the library.
#include "mklayer.h"
#include "exporttrie.h"

#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

// ---- the --alias tables, whole ----

struct row { char *name, *target; };
static struct row *rows;
static unsigned n_rows, rows_cap;

void match_add_alias_row(const char *name, const char *target) {
	if (n_rows == rows_cap) {
		rows_cap = rows_cap ? rows_cap * 2 : 256;
		rows = realloc(rows, rows_cap * sizeof *rows);
	}
	rows[n_rows].name = strdup(name);
	rows[n_rows].target = strdup(target);
	n_rows++;
}

// ---- --equivalents ----

struct equivalent {
	char *newer, *older;            // mangled type names, without $s
	char *newer_text, *older_text;  // as this OS's demangler prints them
	int blocked;                    // a conformance of the newer type the app imports has none
	struct match_generic generic;   // nargs > 0: the older type is a generic one applied to some
	                                // of the newer type's parameters, which the texts carry
};
static struct equivalent equivalents[64];
static unsigned n_equivalents;

// An older type that is a nominal applied to the newer type's own parameters -- `7SwiftUI5GroupVyq_G`,
// Group<B> -- read from the end: `G`, the arguments, each `x` or `q_` or `q<n>_`, then the `y`
// that opens them after the nominal's kind. Anything else -- concrete arguments, as Label<Text,
// Image> has -- is not a generic equivalence and leaves `g` empty.
static void parse_generic(const char *older, struct match_generic *g) {
	memset(g, 0, sizeof *g);
	size_t n = strlen(older);
	if (n < 4 || older[n - 1] != 'G') return;
	unsigned args[MATCH_GENERIC_ARGS], nargs = 0;
	size_t i = n - 1;
	while (i > 0 && nargs < MATCH_GENERIC_ARGS) {
		if (older[i - 1] == 'x') {
			args[nargs++] = 0;
			i--;
		} else if (older[i - 1] == '_') {
			size_t q = i - 1;
			while (q > 0 && older[q - 1] >= '0' && older[q - 1] <= '9') q--;
			if (q == 0 || older[q - 1] != 'q') break;
			args[nargs++] = q == i - 1 ? 1 : (unsigned)strtoul(older + q, NULL, 10) + 2;
			i = q - 1;
		} else {
			break;
		}
	}
	if (!nargs || i < 2 || older[i - 1] != 'y' || !strchr("VOC", older[i - 2])) return;
	g->nominal = strndup(older, i - 1);
	g->nargs = nargs;
	for (unsigned k = 0; k < nargs; k++) g->args[k] = args[nargs - 1 - k];
}

// A parameter the newer SDK added whose one value is what the older function does: a call is
// forwarded to the older function without it (mklayer_drop.c). Reviewed per SDK, so scoped by the
// member's name and the parameter's label and type as the demangler prints them.
struct droppable { char *member_prefix, *label, *type; };
static struct droppable droppables[32];
static unsigned n_droppables;

// A parameter this OS's function requires that the newer SDK made optional, whose value when the
// app leaves it out the newer function itself supplies: a call is forwarded with it put first
// (mklayer_drop.c). Scoped by the member's dotted path, as match_member_path prints it.
static struct match_insert insertions[8];
static unsigned n_insertions;

// Rows of tab-separated fields, `type <newer> <older>`, `parameter <member prefix> <label>
// <type>` and `insert <member path> <label> <type> <accessor> <literal>`. A `member` row is the
// table's form for a member this OS has under another name, which no unit takes yet: it is passed
// over like any row this does not know.
int match_read_equivalents(const char *path) {
	FILE *f = fopen(path, "r");
	if (!f) return 0;
	char line[8192];
	while (fgets(line, sizeof line, f)) {
		if (*line == '#' || *line == '\n') continue;
		line[strcspn(line, "\r\n")] = 0;
		char *field[6] = {0};
		unsigned n = 0;
		for (char *p = line; p && n < 6; n++) {
			field[n] = p;
			p = strchr(p, '\t');
			if (p) *p++ = 0;
			while (p && *p == '\t') p++;
		}
		if (n < 3 || !*field[1] || !*field[2]) continue;
		if (!strcmp(field[0], "type") && n_equivalents < sizeof equivalents / sizeof *equivalents) {
			equivalents[n_equivalents].newer = strdup(field[1]);
			equivalents[n_equivalents].older = strdup(field[2]);
			parse_generic(field[2], &equivalents[n_equivalents].generic);
			n_equivalents++;
		} else if (!strcmp(field[0], "parameter") && n == 4 && *field[3] &&
		           n_droppables < sizeof droppables / sizeof *droppables) {
			droppables[n_droppables++] = (struct droppable){ strdup(field[1]), strdup(field[2]),
			                                                 strdup(field[3]) };
		} else if (!strcmp(field[0], "insert") && n == 6 && *field[3] && *field[4] && *field[5] &&
		           n_insertions < sizeof insertions / sizeof *insertions) {
			insertions[n_insertions++] = (struct match_insert){
			    strdup(field[1]), strdup(field[2]), strdup(field[3]), strdup(field[4]),
			    strdup(field[5]), 0 };
		}
	}
	fclose(f);
	return 1;
}

// A member's dotted path as its demangled text names it, for an `insert` row: the context and the
// member's base name without the extension's module, generic arguments or where clauses --
// "AppIntents.IntentParameter.init" for `(extension in AppIntents):AppIntents.IntentParameter<
// where A.ValueType: AppIntents.AppEnum>.init<A where ...>(...)` -- into out.
void match_member_path(const char *t, size_t open, char *out, size_t cap) {
	size_t o = 0, from = 0;
	if (!strncmp(t, "(extension in ", 14)) {
		const char *c = strstr(t, "):");
		if (c && (size_t)(c - t) < open) from = (size_t)(c + 2 - t);
	}
	int depth = 0;
	for (size_t i = from; i < open && o + 1 < cap; i++) {
		if (t[i] == '<') depth++;
		else if (t[i] == '>' && i && t[i - 1] != '-') depth--;
		else if (!depth) out[o++] = t[i];
	}
	out[o] = 0;
}

// The `insert` row for a member's dotted path, or NULL. Its accessor and literal are held to its
// type the first time it is asked for, on this OS: the accessor must be the type's metadata
// accessor and the literal its init(stringLiteral:), as this OS's demangler reads them, or the row
// gives nothing.
const struct match_insert *match_insertion(const char *path) {
	for (unsigned i = 0; i < n_insertions; i++) {
		struct match_insert *r = &insertions[i];
		if (strcmp(r->member, path)) continue;
		if (!r->checked) {
			char want[1024];
			char *acc = os_sym(r->accessor) ? demangle_one(r->accessor) : NULL;
			char *lit = os_sym(r->literal) ? demangle_one(r->literal) : NULL;
			snprintf(want, sizeof want, "type metadata accessor for %s", r->type);
			int ok = acc && !strcmp(acc, want);
			snprintf(want, sizeof want, "%s.init(stringLiteral: Swift.String) -> %s", r->type,
			         r->type);
			ok = ok && lit && !strcmp(lit, want);
			if (!ok)
				fprintf(stderr, "   the insert row for %s is not this OS's: %s, %s\n", path,
				        acc ? acc : r->accessor, lit ? lit : r->literal);
			r->checked = ok ? 1 : -1;
			free(acc);
			free(lit);
		}
		return r->checked > 0 ? r : NULL;
	}
	return NULL;
}

// Whether a `parameter` row lets the parameter labelled label[0, ln) of type type[0, tn) be left
// out of a call to `member`, the member's base name.
int match_droppable(const char *member, const char *label, size_t ln, const char *type, size_t tn) {
	for (unsigned i = 0; i < n_droppables; i++) {
		const struct droppable *d = &droppables[i];
		if (!strncmp(member, d->member_prefix, strlen(d->member_prefix)) &&
		    strlen(d->label) == ln && !strncmp(label, d->label, ln) &&
		    strlen(d->type) == tn && !strncmp(type, d->type, tn))
			return 1;
	}
	return 0;
}

// ---- renames, read off the tables ----

struct rename { char *from, *to; int conflict, reviewed; };
static struct rename renames[128];
static unsigned n_renames;

static int ident_char(char c) {
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

// The suffixes of a type-level record. A function's row is left out: renames.txt renames members
// (UIListContentConfiguration.header to plainHeader), and a member's name applied to every text
// that mentions it as a label would rename what it does not mean.
static const char *TYPE_LEVEL[] = { "Mn", "Mp", "Mc", "WP", "Tl", "Ma", "MXX", NULL };

static void note_rename(const char *from, size_t fl, const char *to, size_t tl) {
	for (unsigned i = 0; i < n_renames; i++) {
		if (strlen(renames[i].from) != fl || strncmp(renames[i].from, from, fl)) continue;
		if ((strlen(renames[i].to) != tl || strncmp(renames[i].to, to, tl)) && !renames[i].reviewed)
			renames[i].conflict = 1;
		return;
	}
	if (n_renames == sizeof renames / sizeof *renames) return;
	renames[n_renames].from = strndup(from, fl);
	renames[n_renames].to = strndup(to, tl);
	renames[n_renames].conflict = 0;
	renames[n_renames].reviewed = 0;
	n_renames++;
}

// The identifiers two demangled texts differ in, when that is all they differ in: the same
// punctuation in the same places and the same number of identifiers. Anything else is a row that
// says more than a rename, and teaches nothing.
static void learn_from(const char *a, const char *b) {
	struct { const char *s; size_t n; } da[64], db[64];
	unsigned nd = 0;
	const char *p = a, *q = b;
	while (*p && *q) {
		if (ident_char(*p) && ident_char(*q)) {
			const char *pe = p, *qe = q;
			while (ident_char(*pe)) pe++;
			while (ident_char(*qe)) qe++;
			if ((size_t)(pe - p) != (size_t)(qe - q) || strncmp(p, q, (size_t)(pe - p))) {
				if (nd == 64) return;
				da[nd].s = p; da[nd].n = (size_t)(pe - p);
				db[nd].s = q; db[nd].n = (size_t)(qe - q);
				nd++;
			}
			p = pe;
			q = qe;
		} else if (*p == *q && !ident_char(*p)) {
			p++;
			q++;
		} else {
			return;
		}
	}
	if (*p || *q) return;
	for (unsigned i = 0; i < nd; i++) {
		// A generic parameter or a number differing is not a rename.
		if (da[i].s[0] >= '0' && da[i].s[0] <= '9') continue;
		if (da[i].n <= 2 && da[i].s[0] >= 'A' && da[i].s[0] <= 'Z') continue;
		note_rename(da[i].s, da[i].n, db[i].s, db[i].n);
	}
}

// The reviewed families' rows, `<newer identifier>\t<older identifier>`, ahead of anything the
// tables teach: a row learnt later that disagrees with one of these is the one dropped.
int match_read_families(const char *path) {
	FILE *f = fopen(path, "r");
	if (!f) return 0;
	char line[1024];
	while (fgets(line, sizeof line, f)) {
		if (*line == '#' || *line == '\n') continue;
		line[strcspn(line, "\r\n")] = 0;
		char *tab = strchr(line, '\t');
		if (!tab) continue;
		*tab++ = 0;
		while (*tab == '\t') tab++;
		if (*line && *tab && n_renames < sizeof renames / sizeof *renames) {
			renames[n_renames].from = strdup(line);
			renames[n_renames].to = strdup(tab);
			renames[n_renames].conflict = 0;
			renames[n_renames].reviewed = 1;
			n_renames++;
		}
	}
	fclose(f);
	return 1;
}

// Renames from every type-level table row both of whose sides this OS's demangler reads, and the
// equivalences' texts. Called once the demangler is loaded.
void match_prepare(void) {
	for (unsigned i = 0; i < n_rows; i++) {
		const char *nm = rows[i].name;
		int typelevel = 0;
		for (const char **s = TYPE_LEVEL; *s && !typelevel; s++) typelevel = ends(nm, *s);
		if (!typelevel) continue;
		char *a = demangle_sym(nm), *b = demangle_sym(rows[i].target);
		if (a && b) learn_from(a, b);
		free(a);
		free(b);
	}
	for (unsigned i = 0; i < n_renames; i++)
		if (!renames[i].conflict)
			fprintf(stderr, "   rename%s: %s -> %s\n", renames[i].reviewed ? ", reviewed" :
			        " from the alias tables", renames[i].from, renames[i].to);
	for (unsigned i = 0; i < n_equivalents; i++) {
		if (equivalents[i].blocked) continue;
		char a[1024], b[1024];
		snprintf(a, sizeof a, "$s%sD", equivalents[i].newer);
		snprintf(b, sizeof b, "$s%sD", equivalents[i].older);
		equivalents[i].newer_text = demangle_one(a);
		equivalents[i].older_text = demangle_one(b);
		struct match_generic *g = &equivalents[i].generic;
		if (g->nominal) {
			// What the transform writes for it: the older nominal's own text, applied to the
			// newer type's arguments where it finds them.
			snprintf(b, sizeof b, "$s%sD", g->nominal);
			g->text = demangle_one(b);
			if (!g->text) {
				free(equivalents[i].older_text);
				equivalents[i].older_text = NULL;
			}
		}
		if (equivalents[i].newer_text && equivalents[i].older_text)
			fprintf(stderr, "   equivalent: %s is %s\n", equivalents[i].newer_text,
			        equivalents[i].older_text);
	}
}

// The generic equivalence whose newer type is `newer`, mangled without $s, or NULL.
const struct match_generic *match_equivalent_generic(const char *newer) {
	for (unsigned i = 0; i < n_equivalents; i++)
		if (!strcmp(equivalents[i].newer, newer) && equivalents[i].generic.nominal &&
		    equivalents[i].newer_text && equivalents[i].older_text)
			return &equivalents[i].generic;
	return NULL;
}

// The generic equivalence whose newer type prints as text[0, n), or NULL.
const struct match_generic *match_generic_of_text(const char *text, size_t n) {
	for (unsigned i = 0; i < n_equivalents; i++) {
		const char *nt = equivalents[i].newer_text;
		if (equivalents[i].generic.nominal && nt && equivalents[i].older_text && strlen(nt) == n &&
		    !strncmp(nt, text, n))
			return &equivalents[i].generic;
	}
	return NULL;
}

// A generic equivalence's newer type where it stands at p with its arguments, `nl` long: the older
// nominal applied to the arguments it takes, each transformed in turn, appended to out. 0 where p
// is not followed by an argument list -- a bare name, or an extension's `< where ...>`.
static int transform_generic(const struct match_generic *g, const char *p, size_t nl, char **out,
                             size_t *o, size_t *cap, size_t *consumed) {
	if (p[nl] != '<' || p[nl + 1] == ' ') return 0;
	size_t len = strlen(p), close = (size_t)-1;
	for (size_t c = nl; c < len && close == (size_t)-1; c++)
		if (p[c] == '>' && p[c - 1] != '-' && match_open(p, c) == nl) close = c;
	if (close == (size_t)-1) return 0;
	size_t st[16], en[16];
	int n = match_split(p, nl + 1, close, st, en, 16);
	for (unsigned k = 0; k < g->nargs; k++)
		if (n < 0 || g->args[k] >= (unsigned)n) return 0;
	struct { const char *s; size_t n; } piece[3 + MATCH_GENERIC_ARGS * 2];
	unsigned np = 0;
	char *args[MATCH_GENERIC_ARGS];
	piece[np].s = g->text; piece[np++].n = strlen(g->text);
	piece[np].s = "<"; piece[np++].n = 1;
	for (unsigned k = 0; k < g->nargs; k++) {
		char *a = strndup(p + st[g->args[k]], en[g->args[k]] - st[g->args[k]]);
		args[k] = match_transform(a, NULL);
		free(a);
		if (k) { piece[np].s = ", "; piece[np++].n = 2; }
		piece[np].s = args[k]; piece[np++].n = strlen(args[k]);
	}
	piece[np].s = ">"; piece[np++].n = 1;
	for (unsigned k = 0; k < np; k++) {
		while (*o + piece[k].n + 1 > *cap) { *cap *= 2; *out = realloc(*out, *cap); }
		memcpy(*out + *o, piece[k].s, piece[k].n);
		*o += piece[k].n;
	}
	for (unsigned k = 0; k < g->nargs; k++) free(args[k]);
	*consumed = close + 1;
	return 1;
}

// Takes an equivalence back out: equiv_plan_aliases found a conformance of its newer type that the
// older type does not answer.
void match_block_equivalent(const char *newer) {
	for (unsigned i = 0; i < n_equivalents; i++)
		if (!strcmp(equivalents[i].newer, newer)) {
			equivalents[i].blocked = 1;
			free(equivalents[i].newer_text);
			equivalents[i].newer_text = NULL;
		}
}

// The equivalences, for equiv_plan_aliases to try each one's conformances: the newer type's
// mangling, or NULL past the last.
const char *match_equivalent_newer(unsigned i) {
	return i < n_equivalents ? equivalents[i].newer : NULL;
}

const char *match_rename(const char *ident, size_t n) {
	for (unsigned i = 0; i < n_renames; i++)
		if (!renames[i].conflict && strlen(renames[i].from) == n && !strncmp(renames[i].from, ident, n))
			return renames[i].to;
	return NULL;
}

// The equivalence whose newer type is `newer`, a mangled type name without $s, or NULL.
const char *match_equivalent_of(const char *newer) {
	for (unsigned i = 0; i < n_equivalents; i++)
		if (!strcmp(equivalents[i].newer, newer) && equivalents[i].newer_text &&
		    equivalents[i].older_text)
			return equivalents[i].older;
	return NULL;
}

// `text` with every rename and equivalence applied, malloc'd; *used, when given, says whether an
// equivalence was. An equivalence's type is replaced where it stands as a whole qualified name --
// a generic one's only where it stands with its arguments -- a rename where its identifier stands
// as a whole.
char *match_transform(const char *text, int *used) {
	size_t cap = strlen(text) * 2 + 256, o = 0;
	char *out = malloc(cap);
	if (used) *used = 0;
	for (const char *p = text; *p;) {
		if (o + 512 > cap) { cap *= 2; out = realloc(out, cap); }
		int at_start = p == text || !(ident_char(p[-1]) || p[-1] == '.');
		int replaced = 0;
		for (unsigned i = 0; at_start && i < n_equivalents && !replaced; i++) {
			const char *nt = equivalents[i].newer_text, *ot = equivalents[i].older_text;
			if (!nt || !ot) continue;
			size_t nl = strlen(nt);
			if (strncmp(p, nt, nl) || ident_char(p[nl])) continue;
			if (equivalents[i].generic.nominal) {
				size_t consumed;
				if (!transform_generic(&equivalents[i].generic, p, nl, &out, &o, &cap, &consumed))
					continue;
				p += consumed;
				replaced = 1;
				if (used) *used = 1;
				continue;
			}
			size_t ol = strlen(ot);
			while (o + ol + 1 > cap) { cap *= 2; out = realloc(out, cap); }
			memcpy(out + o, ot, ol);
			o += ol;
			p += nl;
			replaced = 1;
			if (used) *used = 1;
		}
		if (replaced) continue;
		if (ident_char(*p)) {
			const char *e = p;
			while (ident_char(*e)) e++;
			const char *to = match_rename(p, (size_t)(e - p));
			const char *src = to ? to : p;
			size_t sl = to ? strlen(to) : (size_t)(e - p);
			while (o + sl + 1 > cap) { cap *= 2; out = realloc(out, cap); }
			memcpy(out + o, src, sl);
			o += sl;
			p = e;
			continue;
		}
		out[o++] = *p++;
	}
	out[o] = 0;
	return out;
}

// ---- reading a demangled signature ----

// The bracket that opens the one closing at s[close], an arrow's '>' not counted as one; (size_t)-1
// when none does.
size_t match_open(const char *s, size_t close) {
	int depth = 0;
	for (size_t i = close + 1; i-- > 0;) {
		if (s[i] == ')' || s[i] == ']' || (s[i] == '>' && !(i && s[i - 1] == '-'))) depth++;
		else if (s[i] == '(' || s[i] == '[' || s[i] == '<') {
			if (--depth == 0) return i;
		}
	}
	return (size_t)-1;
}

// The top-level ", "-separated items of s[from, to), as start/end pairs; how many, or -1.
int match_split(const char *s, size_t from, size_t to, size_t *st, size_t *en, int max) {
	int n = 0, depth = 0;
	size_t at = from;
	if (from >= to) return 0;
	for (size_t i = from; i < to; i++) {
		if (s[i] == '(' || s[i] == '[' || s[i] == '<') depth++;
		else if (s[i] == ')' || s[i] == ']' || (s[i] == '>' && s[i - 1] != '-')) depth--;
		else if (!depth && s[i] == ',' && s[i + 1] == ' ') {
			if (n == max) return -1;
			st[n] = at; en[n] = i; n++;
			at = i + 2;
		}
	}
	if (n == max) return -1;
	st[n] = at; en[n] = to;
	return n + 1;
}

// A function's parameter list in its demangled text: the brackets around it, before the last arrow
// outside every bracket, and the result after that arrow; 0 when the text is not a function's.
int match_signature(const char *d, size_t *open, size_t *close, const char **result) {
	const char *arrow = NULL;
	int depth = 0;
	for (const char *p = d; *p; p++) {
		if (*p == '(' || *p == '[' || *p == '<') depth++;
		else if (*p == ')' || *p == ']' || (*p == '>' && p > d && p[-1] != '-')) depth--;
		else if (!depth && !strncmp(p, " -> ", 4)) arrow = p;
	}
	if (!arrow || arrow == d || arrow[-1] != ')') return 0;
	*close = (size_t)(arrow - d) - 1;
	*open = match_open(d, *close);
	*result = arrow + 4;
	return *open != (size_t)-1;
}

// ---- mangling a simple type ----
//
// The few type names a unit has to hand the runtime -- an opaque type's underlying type, a
// descriptor to dlsym -- are a module, nominal types nested in it, and generic arguments that are
// parameters or such types again. Mangled without substitutions, which the runtime reads as well
// as the compressed form, and checked by demangling the result back to the text it came from.

static int append(char *out, size_t cap, size_t *o, const char *s, size_t n) {
	if (*o + n + 1 > cap) return 0;
	memcpy(out + *o, s, n);
	*o += n;
	out[*o] = 0;
	return 1;
}

// An index as the mangling writes one: `_` for zero, N-1 and `_` otherwise.
static void mangle_index(char *buf, size_t cap, unsigned n) {
	if (n) snprintf(buf, cap, "%u_", n - 1);
	else snprintf(buf, cap, "_");
}

// "A" is depth 0 index 0, "C" index 2, "A1" depth 1 index 0: the demangler's names.
static int generic_param_mangling(const char *t, size_t n, char *buf, size_t cap) {
	if (!n || t[0] < 'A' || t[0] > 'Z') return 0;
	unsigned index = (unsigned)(t[0] - 'A'), depth = 0;
	for (size_t i = 1; i < n; i++) {
		if (t[i] < '0' || t[i] > '9') return 0;
		depth = depth * 10 + (unsigned)(t[i] - '0');
	}
	char a[16], b[16];
	if (!depth && !index) snprintf(buf, cap, "x");
	else if (!depth) { mangle_index(a, sizeof a, index - 1); snprintf(buf, cap, "q%s", a); }
	else {
		mangle_index(a, sizeof a, depth - 1);
		mangle_index(b, sizeof b, index);
		snprintf(buf, cap, "qd%s%s", a, b);
	}
	return 1;
}

static size_t close_angle(const char *t, size_t open, size_t n) {
	int depth = 0;
	for (size_t i = open; i < n; i++) {
		if (t[i] == '<') depth++;
		else if (t[i] == '>' && !(i && t[i - 1] == '-') && --depth == 0) return i;
	}
	return 0;
}

static int mangle_into(const char *t, size_t n, char *out, size_t cap, size_t *o) {
	char buf[64];
	if (generic_param_mangling(t, n, buf, sizeof buf)) return append(out, cap, o, buf, strlen(buf));
	size_t lt = 0;
	while (lt < n && t[lt] != '<') lt++;
	// The dotted path: a module, then nominal types, each found by its descriptor.
	size_t at = 0, start_o = *o;
	int first = 1;
	while (at < lt) {
		size_t e = at;
		while (e < lt && t[e] != '.') e++;
		if (e == at) return 0;
		for (size_t k = at; k < e; k++) if (!ident_char(t[k])) return 0;
		if (first && e - at == 5 && !strncmp(t + at, "Swift", 5)) {
			if (!append(out, cap, o, "s", 1)) return 0;
		} else {
			snprintf(buf, sizeof buf, "%zu", e - at);
			if (!append(out, cap, o, buf, strlen(buf)) || !append(out, cap, o, t + at, e - at))
				return 0;
		}
		if (!first) {
			// Which kind of nominal it is, by which descriptor this OS has.
			static const char *const kinds[] = { "V", "O", "C" };
			int found = 0;
			for (unsigned k = 0; k < 3 && !found; k++) {
				char sym[1024];
				snprintf(sym, sizeof sym, "$s%.*s%sMn", (int)(*o - start_o), out + start_o, kinds[k]);
				if (os_sym(sym)) found = append(out, cap, o, kinds[k], 1);
			}
			if (!found) return 0;
		}
		first = 0;
		at = e + 1;
	}
	if (first) return 0;
	if (lt == n) return 1;
	size_t close = close_angle(t, lt, n);
	if (close != n - 1) return 0;
	if (!append(out, cap, o, "y", 1)) return 0;
	size_t a = lt + 1;
	int depth = 0;
	for (size_t i = lt + 1; i <= close; i++) {
		if (i < close && t[i] == '<') depth++;
		else if (i < close && t[i] == '>' && t[i - 1] != '-') depth--;
		if (i == close || (!depth && t[i] == ',' && t[i + 1] == ' ')) {
			if (!mangle_into(t + a, i - a, out, cap, o)) return 0;
			a = i + 2;
		}
	}
	return append(out, cap, o, "G", 1);
}

char *match_mangle_type(const char *text) {
	char out[1024];
	size_t o = 0;
	out[0] = 0;
	if (!mangle_into(text, strlen(text), out, sizeof out, &o)) return NULL;
	char check[1100];
	snprintf(check, sizeof check, "$s%sD", out);
	char *back = demangle_one(check);
	int same = back && !strcmp(back, text);
	free(back);
	return same ? strdup(out) : NULL;
}

// The standard library's protocols that its mangling spells as a substitution -- Equatable is SQ,
// AsyncSequence Sci -- rather than by name: the descriptor of the one the demangler names
// "Swift.<name>", or NULL.
static char *standard_protocol(const char *name) {
	static const char letters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
	static char *texts[2][sizeof letters - 1];
	static int read;
	char want[256], sym[16];
	for (unsigned c = 0; c < 2 && !read; c++)
		for (unsigned k = 0; k < sizeof letters - 1; k++) {
			snprintf(sym, sizeof sym, "$sS%s%cMp", c ? "c" : "", letters[k]);
			texts[c][k] = demangle_one(sym);
		}
	read = 1;
	snprintf(want, sizeof want, "protocol descriptor for Swift.%s", name);
	for (unsigned c = 0; c < 2; c++)
		for (unsigned k = 0; k < sizeof letters - 1; k++) {
			if (!texts[c][k] || strcmp(texts[c][k], want)) continue;
			snprintf(sym, sizeof sym, "$sS%s%cMp", c ? "c" : "", letters[k]);
			return os_sym(sym) ? strdup(sym) : NULL;
		}
	return NULL;
}

// Answers that depend on nothing but the images loaded, kept until those change: the stubs ask
// about each result type and the conformances about each protocol once per symbol, which for a gap
// of the whole SDK is the same few thousand names a hundred thousand times. A kept NULL is
// `kept_none`.
static struct strmap kept_descriptors, kept_lacks;
static uint32_t kept_images;
static char kept_none;

static void **kept_slot(struct strmap *m, const char *key, size_t len, int *fresh) {
	if (_dyld_image_count() != kept_images) {
		for (size_t k = 0; k < kept_descriptors.slots; k++)
			if (kept_descriptors.slot[k].value != &kept_none) free(kept_descriptors.slot[k].value);
		strmap_clear(&kept_descriptors);
		strmap_clear(&kept_lacks);
		kept_images = _dyld_image_count();
	}
	return strmap_slot(m, key, len, fresh);
}

static char *descriptor_of(const char *dotted, int protocol);

// The descriptor symbol of the nominal type or protocol a dotted name names, as dlsym finds it on
// this OS -- "$s7SwiftUI14SelectableTabsMp" for "SwiftUI.SelectableTabs" -- or NULL.
char *match_descriptor(const char *dotted, int protocol) {
	// The two kinds of name kept apart: a protocol's is read as its name and P, a type's mangled.
	char key[1100];
	int kl = snprintf(key, sizeof key, "%c%s", protocol ? 'P' : 'T', dotted);
	if (kl < 0 || (size_t)kl >= sizeof key) return descriptor_of(dotted, protocol);
	int fresh;
	void **slot = kept_slot(&kept_descriptors, key, (size_t)kl, &fresh);
	if (fresh) {
		char *d = descriptor_of(dotted, protocol);
		*slot = d ? (void *)d : &kept_none;
	}
	return *slot == &kept_none ? NULL : strdup(*slot);
}

static char *descriptor_of(const char *dotted, int protocol) {
	if (protocol) {
		// A protocol is not a nominal type to mangle_into: its name and P.
		const char *dot = strchr(dotted, '.');
		if (!dot || strchr(dot + 1, '.')) return NULL;
		char sym[512];
		snprintf(sym, sizeof sym, "$s%zu%.*s%zu%sMp", (size_t)(dot - dotted), (int)(dot - dotted),
		         dotted, strlen(dot + 1), dot + 1);
		if (!strncmp(dotted, "Swift.", 6)) snprintf(sym, sizeof sym, "$ss%zu%sMp", strlen(dot + 1),
		                                             dot + 1);
		if (os_sym(sym)) return strdup(sym);
		if (!strncmp(dotted, "Swift.", 6)) return standard_protocol(dot + 1);
		// A name that repeats a word of what comes before it is mangled with a word substitution
		// -- AppIntents.AppEnum is $s10AppIntents0A4EnumMp, ExtensionFoundation.AppExtension
		// $s19ExtensionFoundation03AppA0Mp -- so it is found among its module's exports by what
		// the demangler reads, as it is asked for. Spelled out, it named no symbol, and a protocol
		// refining one of them kept the class constraint it was written with.
		char prefix[300], want[600];
		snprintf(prefix, sizeof prefix, "_$s%zu%.*s", (size_t)(dot - dotted), (int)(dot - dotted),
		         dotted);
		snprintf(want, sizeof want, "protocol descriptor for %s", dotted);
		const struct export_list *list = match_exports(prefix);
		for (unsigned k = 0; list && k < list->n; k++)
			if (ends(list->names[k], "Mp") && list->texts[k] && !strcmp(list->texts[k], want))
				return strdup(list->names[k] + 1);
		return NULL;
	}
	char *m = match_mangle_type(dotted);
	if (!m) return NULL;
	char sym[1100];
	snprintf(sym, sizeof sym, "$s%sMn", m);
	free(m);
	return os_sym(sym) ? strdup(sym) : NULL;
}

// ---- this OS's exports below a context ----

// The loaded image of the library the app links whose file is named after `module`, as the
// _const index finds it (mklayer_alias.c), or NULL.
static const struct mach_header_64 *module_image(const char *module, size_t mlen,
                                                 const char **path) {
	for (unsigned i = 0; i < n_app_libs; i++) {
		const char *base = strrchr(app_libs[i], '/');
		base = base ? base + 1 : app_libs[i];
		if (!((strlen(base) == mlen && !strncmp(base, module, mlen)) ||
		      (!strncmp(base, "libswift", 8) && strlen(base) == 8 + mlen + 6 &&
		       !strncmp(base + 8, module, mlen) && !strcmp(base + 8 + mlen, ".dylib"))))
			continue;
		for (uint32_t k = 0; k < _dyld_image_count(); k++) {
			const char *name = _dyld_get_image_name(k);
			if (name && !strcmp(name, app_libs[i])) {
				*path = app_libs[i];
				return (const struct mach_header_64 *)_dyld_get_image_header(k);
			}
		}
	}
	return NULL;
}

// Whether a failed dlsym says this OS lacks a symbol of `module`: the module's library is open in
// this process, and so was searched, or this OS has no such library. Otherwise it says only that
// the library is not open -- mklayer opens what the app links, not everything -- and a type or
// protocol written in its place would stand in for one this OS has.
static int os_lacks(const char *module, size_t n);

int match_os_lacks(const char *module, size_t n) {
	int fresh;
	void **slot = kept_slot(&kept_lacks, module, n, &fresh);
	if (fresh) *slot = os_lacks(module, n) ? &kept_none : NULL;
	return *slot != NULL;
}

static int os_lacks(const char *module, size_t n) {
	char paths[2][320];
	unsigned np = 0;
	// What Clang imports has no library of its own, and its descriptors are the importer's.
	if (!strncmp(module, "__C", 3)) return 0;
	if (n == 5 && !strncmp(module, "Swift", 5)) {
		snprintf(paths[np++], sizeof paths[0], "/usr/lib/swift/libswiftCore.dylib");
	} else {
		snprintf(paths[np++], sizeof paths[0], "/usr/lib/swift/libswift%.*s.dylib", (int)n, module);
		snprintf(paths[np++], sizeof paths[0], "/System/Library/Frameworks/%.*s.framework/%.*s",
		         (int)n, module, (int)n, module);
	}
	int exists = 0;
	for (unsigned k = 0; k < np; k++) {
		void *h = dlopen(paths[k], RTLD_NOLOAD | RTLD_LAZY);
		if (h) {
			dlclose(h);
			return 1;
		}
		exists |= _dyld_shared_cache_contains_path(paths[k]) || !access(paths[k], F_OK);
	}
	return !exists;
}

// Every terminal under `node` whose name starts with `prefix`, an edge followed only while it
// agrees with the prefix as far as both go.
static void walk_prefix(const uint8_t *trie, const uint8_t *end, const uint8_t *node, char *name,
                        size_t len, size_t cap, const char *prefix, struct export_list *out) {
	size_t pl = strlen(prefix);
	const uint8_t *p = node;
	uint64_t terminal = oslift_read_uleb(&p, end);
	if (terminal > (uint64_t)(end - p)) return;
	if (terminal && len >= pl) {
		if (out->n == out->cap) {
			out->cap = out->cap ? out->cap * 2 : 64;
			out->names = realloc(out->names, out->cap * sizeof *out->names);
			out->texts = realloc(out->texts, out->cap * sizeof *out->texts);
		}
		out->names[out->n] = strdup(name);
		out->texts[out->n] = demangle_sym(name);
		out->n++;
	}
	p += terminal;
	if (p >= end) return;
	for (unsigned kids = *p++; kids && p < end; kids--) {
		size_t elen = strnlen((const char *)p, (size_t)(end - p));
		const char *edge = (const char *)p;
		p += elen + 1;
		uint64_t off = oslift_read_uleb(&p, end);
		if (off >= (uint64_t)(end - trie) || len + elen >= cap) continue;
		size_t common = len < pl ? pl - len : 0;
		if (common > elen) common = elen;
		if (strncmp(edge, prefix + len, common)) continue;
		memcpy(name + len, edge, elen);
		name[len + elen] = 0;
		walk_prefix(trie, end, trie + off, name, len + elen, cap, prefix, out);
		name[len] = 0;
	}
}

// The exports of this OS below `prefix` ("_$s7SwiftUI3Tab"), each with its demangled text, in the
// library the app links for the prefix's module; built once per prefix, and kept, as is a prefix
// with no such library: the libraries are all open by the time anything asks, and a gap of the
// whole SDK asks about thousands. NULL when there is no such library.
const struct export_list *match_exports(const char *prefix) {
	static struct strmap built;
	const char *body = prefix + (prefix[0] == '_') + 2;
	if (strncmp(body - 2, "$s", 2) || *body < '1' || *body > '9') return NULL;
	int fresh;
	void **slot = strmap_slot(&built, prefix, strlen(prefix), &fresh);
	if (!fresh) return *slot;
	char *after;
	size_t mlen = strtoul(body, &after, 10);
	const char *path = NULL;
	const struct mach_header_64 *mh = module_image(after, mlen, &path);
	if (!mh) return NULL;
	struct export_list *out = calloc(1, sizeof *out);
	out->library = path;
	size_t size = 0;
	const uint8_t *trie = oslift_exports_of(mh, &size);
	char name[8192] = "";
	if (trie) walk_prefix(trie, trie + size, trie, name, 0, sizeof name, prefix, out);
	*slot = out;
	return out;
}

// The mangled prefix of the context a gap symbol is in -- its module and outermost type, under the
// name this OS has for it: "_$s7SwiftUI14SelectableTabs" for TabContent's badge, "_$s7SwiftUI3Tab"
// for an initialiser of Tab -- into `out`, or 0. Read off the symbol's own mangling, where both
// come first, length-prefixed; a type spelled with a word substitution or the standard library's
// is not one to search.
int match_context_prefix(const char *sym, char *out, size_t cap) {
	const char *p = sym + (sym[0] == '_');
	if (strncmp(p, "$s", 2)) return 0;
	p += 2;
	char *module, *ident;
	unsigned long ml = strtoul(p, &module, 10);
	if (module == p || !ml || strnlen(module, ml) < ml) return 0;
	unsigned long il = strtoul(module + ml, &ident, 10);
	if (ident == module + ml || !il || strnlen(ident, il) < il) return 0;
	const char *to = match_rename(ident, il);
	// A type with an equivalence is searched for under the other type's context.
	char head[512];
	snprintf(head, sizeof head, "%lu%.*s%lu%.*s", ml, (int)ml, module, il, (int)il, ident);
	size_t hl = strlen(head);
	for (unsigned i = 0; !to && i < n_equivalents; i++) {
		const char *nw = equivalents[i].newer, *ol = equivalents[i].older;
		if (!equivalents[i].newer_text || strncmp(nw, head, hl) || !nw[hl] || nw[hl + 1]) continue;
		char *om, *oi;
		unsigned long oml = strtoul(ol, &om, 10);
		unsigned long oil = oml && strnlen(om, oml) == oml ? strtoul(om + oml, &oi, 10) : 0;
		if (!oil || strnlen(oi, oil) < oil) continue;
		return snprintf(out, cap, "_$s%lu%.*s%lu%.*s", oml, (int)oml, om, oil, (int)oil, oi) <
		       (int)cap;
	}
	return snprintf(out, cap, "_$s%lu%.*s%zu%.*s", ml, (int)ml, module, to ? strlen(to) : il,
	                (int)(to ? strlen(to) : il), to ? to : ident) < (int)cap;
}

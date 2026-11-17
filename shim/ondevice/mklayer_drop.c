// A function this OS has without one Optional parameter the newer SDK added: the call forwarded to
// it with that parameter's registers taken out. The isolation: forwarders (mklayer_forward.c) do
// the same for one parameter of one type, async; this is any Optional, for a synchronous call.
// Also a parameter equivalents.txt names, where one value of it is what the older function does:
// iOS 18's `accessibilityLabel(_:isEnabled:)` is 17.0's `accessibilityLabel(_:)` when enabled.
//
// iOS 18's `Tab(_:systemImage:value:role:content:)` is 17.0's `Tab(_:systemImage:value:content:)`
// with a `role: TabRole?` -- once DefaultTabLabel is Label<Text, Image> (mklayer_equiv.c). The older
// function is found by its text: the newer one's, renamed, with equivalences applied and the
// Optional parameter removed, must be exactly one export's below the same context. Nothing names it.
//
// The registers are counted from the signature: the parameters before the dropped one have to be
// of a kind whose registers the text says -- a generic parameter or a resilient stand-in passed by
// address, a String or a closure in two, an Int, UInt or Bool, an Array, a Dictionary or a Set in
// one, SwiftUI's Text and LocalizedStringKey in four, as swiftc lowers them, a type of this OS's
// the app's imports say it does not know the size of (LocalizedStringResource) by address, a class
// reference in one -- and the dropped one an Optional passed by address, so one register. An
// initialiser owns its arguments, and dropping one would leak it, so there it has to be a stand-in's
// Optional, which has no storage, or a reviewed parameter that is a scalar, or a class reference,
// which the forwarder releases once the target has returned: iOS 18's EntityProperty(title:
// indexingKey:) is 17.0's EntityProperty(title:) with its key path given back.
//
// Everything after the dropped register moves down by one, the first stack argument into x7, and
// the rest of the stack down a word. How many stack arguments there are is the generic signature's
// business, which the text does not settle for certain (a requirement made redundant by a same-type
// constraint is dropped from it), so the forwarder calls rather than tail-calls, copying a fixed
// number of the caller's stack words into its own frame: reading past the caller's arguments reads
// the caller's own frame, and the callee reads no further than its own arguments.
//
// The other way round, a parameter this OS's function requires and the newer SDK made optional is
// put in: an `insert` row of equivalents.txt names it, by the member's dotted path, with the value
// the newer function itself gives it when the app leaves it out -- its type's empty string literal.
// iOS 18 made `title:` optional in IntentParameter's and EntityProperty's initialisers, and its own
// title-less initialisers build `LocalizedStringResource(stringLiteral: "")` and go on as with a
// title (read in macOS 27's AppIntents); 17.0's require one, first. The forwarder builds that
// value in its own frame -- the type's size from its metadata, the value by its init(stringLiteral:)
// -- and passes its address, which the initialiser takes as its own, so nothing is left to destroy.
// With a reviewed parameter or an Optional dropped as well, the registers between them move up one
// and the stack stays where it is: iOS 18's EntityProperty(indexingKey:) is 17.0's
// EntityProperty(title:) with "" and the key given back. Without one, every register from the
// inserted one moves up, x7 to the first stack word and the caller's stack words up a word -- which
// is the convention only where every stack argument is a whole word, so every parameter has to be
// counted and none that takes less than a word (a Bool, an Optional's tag) may reach the stack.
// Generic arguments and witness tables after them are pointers.
//
//   drop-optional     forwarded to "target" with the Optional in register "first" left out
//   drop-parameter    the same for a parameter equivalents.txt names, "parameter" saying which;
//                     "released" where it is a reference an initialiser owns
//   insert-parameter  forwarded to "target" with the `insert` row's parameter "inserted" put in
//                     register "at", the value its type's "literal" makes, sized by its
//                     "accessor"; "first", "parameter" and "released" as above where one is dropped
#include "mklayer.h"
#include "mklayer_arm64.h"

#include <ctype.h>
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>

// Stack words copied past the dropped one: room for eight more key arguments than registers hold,
// which no measured signature reaches.
#define DROP_STACK_WORDS 16

struct drop {
	unsigned sym;
	char *target;
	const char *lib;
	int first;                  // the dropped parameter's register, or -1 where nothing is
	char *reviewed;             // a reviewed parameter's label, or NULL for an Optional
	int release;                // an initialiser's dropped class reference, which it owns: released
	                            // once the target has returned
	int at;                     // the inserted parameter's register, or -1 where nothing is
	const struct match_insert *insert;
	uint64_t slot_at;
};
static struct drop *drops;
static unsigned n_drops;

// The `insert` rows the forwarders use, with the slots their accessor and literal are bound into.
struct inserted_value { const struct match_insert *row; uint64_t accessor_at, literal_at; };
static struct inserted_value values[8];
static unsigned n_values;

// A generic parameter, as the demangler names one: "A", "B1".
static int generic_param(const char *t, size_t n) {
	return n && t[0] >= 'A' && t[0] <= 'Z' && (n == 1 || (n == 2 && t[1] >= '0' && t[1] <= '9'));
}

static int is(const char *t, size_t n, const char *word) {
	return strlen(word) == n && !strncmp(t, word, n);
}

// The type a parameter's item spells without `_const`, which says the argument is a compile-time
// constant and changes nothing about how it is passed.
static void unconst(const char **t, size_t *n) {
	if (*n > 7 && !strncmp(*t, "_const ", 7)) { *t += 7; *n -= 7; }
}

// Whether t[0, n) is a member type of a generic parameter -- A.UnwrappedType, A1.Element.Index --
// which the signature leaves abstract: it is the reduced type the mangling spells, so no same-type
// requirement made it a concrete one.
static int dependent_member(const char *t, size_t n) {
	size_t k = 1;
	if (!n || t[0] < 'A' || t[0] > 'Z') return 0;
	while (k < n && t[k] >= '0' && t[k] <= '9') k++;
	if (k >= n || t[k] != '.') return 0;
	for (; k < n; k++)
		if (t[k] != '.' && t[k] != '_' && !isalnum((unsigned char)t[k])) return 0;
	return t[n - 1] != '.';
}

// The integer registers a parameter of type t[0, n) takes, or -1. As swiftc lowers each (-emit-ir,
// the 27.0 SDK, an iOS 17.0 target): a generic parameter, a member type of one or an Optional of
// either by address; String? in two, Int? in a word and its tag's; an Optional Array, Dictionary or
// Set one pointer, nil 0; and a frozen struct of floating-point values -- CGRect, UnitPoint -- in v
// registers, none of the integer ones.
static int registers_of(const char *t, size_t n) {
	unconst(&t, &n);
	if (generic_param(t, n)) return 1;                    // by address
	if (dependent_member(t, n) || (n > 1 && t[n - 1] == '?' && (generic_param(t, n - 1) ||
	                                                           dependent_member(t, n - 1))))
		return 1;
	if (is(t, n, "Swift.String")) return 2;
	if (is(t, n, "Swift.Int") || is(t, n, "Swift.UInt") || is(t, n, "Swift.Bool")) return 1;
	if (is(t, n, "Swift.String?") || is(t, n, "Swift.Int?") || is(t, n, "Swift.UInt?") ||
	    is(t, n, "Swift.Double?"))
		return 2;
	if (is(t, n, "Swift.Bool?")) return 1;
	static const char *const floats[] = {
		"Swift.Double", "Swift.Float", "CoreGraphics.CGFloat", "__C.CGPoint", "__C.CGSize",
		"__C.CGVector", "__C.CGRect", "SwiftUI.UnitPoint", "SwiftUI.Angle", "SwiftUI.EdgeInsets",
		NULL };
	for (const char *const *f = floats; *f; f++)
		if (is(t, n, *f)) return 0;
	// Frozen, so laid out alike on every OS, and as swiftc lowers them for an iOS 17.0 target
	// (-emit-ir, the 27.0 SDK): Text is two words, a byte and a pointer, LocalizedStringKey a word, a
	// pointer, a bit and a pointer. iOS 18 added an isEnabled: after Text to five accessibility
	// modifiers, which the Claude app and ChatGPT call.
	if (is(t, n, "SwiftUI.Text") || is(t, n, "SwiftUI.LocalizedStringKey")) return 4;
	// An Array, a Dictionary or a Set, or an Optional of one: one reference, whatever it holds.
	if (n >= 3 && t[0] == '[' && t[n - 1] == '?' && t[n - 2] == ']') n--;
	if (n >= 2 && t[0] == '[' && t[n - 1] == ']') {
		int open = 0;
		size_t i = 0;
		for (; i < n; i++) {
			if (t[i] == '(' || t[i] == '[' || t[i] == '<') open++;
			else if (t[i] == ')' || t[i] == ']' || (t[i] == '>' && i && t[i - 1] != '-')) open--;
			if (!open) break;
		}
		if (i == n - 1) return 1;
	}
	// A Swift closure, a function and its context; not a C or block one.
	int depth = 0;
	for (size_t i = 0; i + 4 <= n; i++) {
		if (t[i] == '(' || t[i] == '[' || t[i] == '<') depth++;
		else if (t[i] == ')' || t[i] == ']' || (t[i] == '>' && i && t[i - 1] != '-')) depth--;
		else if (!depth && !strncmp(t + i, " -> ", 4))
			return memmem(t, n, "@convention", 11) ? -1 : 2;
	}
	if (standin_type(t, n)) return 1;                     // resilient to the app: by address
	// A type of this OS's the app does not know the size of -- LocalizedStringResource, an
	// IntentDialog? -- by address, as its imports say (mklayer_stubs.c); a class, or nil of one, a
	// pointer.
	if (stub_by_address(t, n)) return 1;
	if (stub_names_class(t, n) || (n > 1 && t[n - 1] == '?' && stub_names_class(t, n - 1)))
		return 1;
	return -1;
}

// A type nested in a generic one, as a parameter's text names it and as the app's imports name its
// accessor: without the extension's module and without the arguments that are the context's own
// parameters -- `(extension in AppIntents):AppIntents.IntentParameter<A>< where ...>.Area` is
// `AppIntents.IntentParameter< where ...>.Area`, `AppIntents.IntentParameter<A>.DateKind`
// `AppIntents.IntentParameter.DateKind`.
static size_t as_accessor_names(const char *t, size_t n, char *out, size_t cap) {
	size_t o = 0, i = 0;
	if (n > 14 && !strncmp(t, "(extension in ", 14)) {
		const char *c = memmem(t, n, "):", 2);
		if (c) i = (size_t)(c + 2 - t);
	}
	while (i < n && o + 1 < cap) {
		if (t[i] == '<') {
			// Generic parameters alone, "A" or "A, B1", between the brackets.
			size_t j = i + 1, k = i + 1;
			int params = 1;
			for (; j < n && t[j] != '>'; j = k) {
				k = j;
				while (k < n && t[k] != ',' && t[k] != '>') k++;
				if (!generic_param(t + j, k - j)) { params = 0; break; }
				if (k < n && t[k] == ',') k += 2;
			}
			if (params && j < n && j > i + 1) { i = j + 1; continue; }
		}
		out[o++] = t[i++];
	}
	out[o] = 0;
	return o;
}

// The integer registers a parameter of type t[0, n) takes as a forwarder that puts one in counts
// them, and in *partial a bit for each of them that holds less than a word: registers_of's, and
// what swiftc passes for AppIntents' initialisers' parameters (-emit-ir, the 27.0 SDK, a 17.0
// target). A Bool is an i1; Int?, UInt? and Double? a word and a tag byte; Bool? a byte; a range's
// Optional, (lowerBound: Int, upperBound: Int)? or of Doubles, two words and a tag byte; a member
// of a generic parameter (A.UnwrappedType) or an Optional of one or of a parameter by address; a
// type nested in a generic one, which the app's imports say it reaches through its accessor, by
// address -- IntentParameter<A>.DateKind.
static int pieces_of(const char *t, size_t n, unsigned *partial) {
	unconst(&t, &n);
	*partial = 0;
	if (is(t, n, "Swift.Bool") || is(t, n, "Swift.Bool?")) { *partial = 1; return 1; }
	if (is(t, n, "SwiftUI.Text") || is(t, n, "SwiftUI.LocalizedStringKey")) {
		*partial = 1u << 2;
		return 4;
	}
	if (is(t, n, "Swift.Int?") || is(t, n, "Swift.UInt?") || is(t, n, "Swift.Double?")) {
		*partial = 1u << 1;
		return 2;
	}
	if (is(t, n, "(lowerBound: Swift.Int, upperBound: Swift.Int)?") ||
	    is(t, n, "(lowerBound: Swift.Double, upperBound: Swift.Double)?")) {
		*partial = 1u << 2;
		return 3;
	}
	size_t m = n && t[n - 1] == '?' ? n - 1 : n;
	if (generic_param(t, m)) return 1;
	// A.UnwrappedType, A1.Element.ID: a parameter's member, whose layout the caller does not know.
	const char *dot = memchr(t, '.', m);
	if (dot && generic_param(t, (size_t)(dot - t))) {
		size_t i = (size_t)(dot - t);
		while (i < m && (t[i] == '.' || isalnum((unsigned char)t[i]) || t[i] == '_')) i++;
		if (i == m) return 1;
	}
	int r = registers_of(t, n);
	if (r >= 0) return r;
	char named[1024];
	size_t nl = as_accessor_names(t, m, named, sizeof named);
	return nl && (nl != m || strncmp(named, t, m)) && stub_by_address(named, nl) ? 1 : -1;
}

// Whether a parameter's type is a class reference, which an initialiser that is handed it owns.
static int class_param(const char *t, size_t n) {
	unconst(&t, &n);
	return stub_names_class(t, n);
}

// The parameter item s[st, en) without its label.
static void param_type(const char *s, size_t st, size_t en, const char **t, size_t *n) {
	const char *p = s + st;
	size_t pn = en - st;
	const char *colon = memchr(p, ':', pn);
	if (colon && colon[1] == ' ') { pn -= (size_t)(colon + 2 - p); p = colon + 2; }
	*t = p;
	*n = pn;
}

int drop_params_registers(const char *t, size_t open, size_t close) {
	size_t st[16], en[16];
	int np = match_split(t, open + 1, close, st, en, 16), total = 0;
	if (np < 0) return -1;
	for (int k = 0; k < np; k++) {
		const char *pt;
		size_t pn;
		param_type(t, st[k], en[k], &pt, &pn);
		int r = registers_of(pt, pn);
		if (r < 0) return -1;
		total += r;
	}
	return total;
}

// Whether a parameter item starts with its label: an identifier and ": ", which no type's text does.
static int labelled(const char *s, size_t st, size_t en) {
	size_t i = st;
	while (i < en && (isalnum((unsigned char)s[i]) || s[i] == '_')) i++;
	return i > st && i + 1 < en && s[i] == ':' && s[i + 1] == ' ';
}

// The member's base name, the identifier just before its parameter list or its own generic clause,
// copied into out.
static void member_name(const char *t, size_t open, char *out, size_t cap) {
	size_t end = open;
	if (end && t[end - 1] == '>') {
		size_t lt = match_open(t, end - 1);
		if (lt != (size_t)-1) end = lt;
	}
	size_t start = end;
	while (start && (isalnum((unsigned char)t[start - 1]) || t[start - 1] == '_')) start--;
	snprintf(out, cap, "%.*s", (int)(end - start), t + start);
}

// Whether a parameter may be left out: an Optional, which the older function does without, or one a
// reviewed row names for this member -- in one register, so the forwarder's single shift holds.
static int droppable(const char *member, const char *s, size_t st, size_t en, int *reviewed) {
	const char *pt;
	size_t pn;
	param_type(s, st, en, &pt, &pn);
	*reviewed = 0;
	if (pn && pt[pn - 1] == '?') return 1;
	const char *colon = memchr(s + st, ':', en - st);
	if (!colon || !match_droppable(member, s + st, (size_t)(colon - (s + st)), pt, pn) ||
	    generic_param(pt, pn) || registers_of(pt, pn) != 1)
		return 0;
	*reviewed = 1;
	return 1;
}

// The text without parameter `drop`, as the demangler would print the function that lacks it:
// with the other parameters' labels, unless every one left is `_`, which it prints as no label at
// all -- `(_: A1, isEnabled: Swift.Bool)` without the flag is `(A1)`.
static char *text_without(const char *t, size_t open, size_t close, const size_t *st,
                          const size_t *en, int np, int drop) {
	int unlabelled = 1;
	for (int k = 0; k < np; k++)
		if (k != drop && strncmp(t + st[k], "_: ", 3)) unlabelled = 0;
	size_t cap = strlen(t) + 1, o = 0;
	char *out = malloc(cap);
	o += (size_t)snprintf(out, cap, "%.*s", (int)(open + 1), t);
	for (int k = 0, first = 1; k < np; k++) {
		if (k == drop) continue;
		size_t from = st[k] + (unlabelled ? 3 : 0);
		o += (size_t)snprintf(out + o, cap - o, "%s%.*s", first ? "" : ", ", (int)(en[k] - from),
		                      t + from);
		first = 0;
	}
	snprintf(out + o, cap - o, "%s", t + close);
	return out;
}

// The text with `row`'s parameter first and without parameter `drop` (-1 for none): every
// parameter labelled then, `_: ` where the newer text printed none.
static char *text_with(const char *t, size_t open, size_t close, const size_t *st, const size_t *en,
                       int np, int drop, const struct match_insert *row) {
	size_t cap = strlen(t) + strlen(row->label) + strlen(row->type) + 8 + 3 * (size_t)np, o = 0;
	char *out = malloc(cap);
	o += (size_t)snprintf(out, cap, "%.*s%s: %s", (int)(open + 1), t, row->label, row->type);
	for (int k = 0; k < np; k++) {
		if (k == drop) continue;
		o += (size_t)snprintf(out + o, cap - o, ", %s%.*s", labelled(t, st[k], en[k]) ? "" : "_: ",
		                      (int)(en[k] - st[k]), t + st[k]);
	}
	snprintf(out + o, cap - o, "%s", t + close);
	return out;
}

// Two texts alike once every `_const ` is out of them, which changes nothing about how an argument
// is passed (mklayer_alias.c).
static int same_but_const(const char *a, const char *b) {
	char pa = 0, pb = 0;
	for (;;) {
		if (!(isalnum((unsigned char)pa) || pa == '_') && !strncmp(a, "_const ", 7)) { a += 7; continue; }
		if (!(isalnum((unsigned char)pb) || pb == '_') && !strncmp(b, "_const ", 7)) { b += 7; continue; }
		if (*a != *b) return 0;
		if (!*a) return 1;
		pa = *a++;
		pb = *b++;
	}
}

// The registers of a forwarder that puts `row`'s parameter in first, with parameter `drop` left
// out or none (-1): dr->at and dr->first. With one dropped, only the parameters before it have to
// be counted -- the registers between move up one and nothing after it moves; without, every one,
// and no register that holds less than a word may move onto the stack.
static int insert_registers(const char *name, const char *t, const size_t *st, const size_t *en,
                            int np, int drop, struct drop *dr) {
	int reg = 0;
	dr->at = 0;
	for (int k = 0; k < (drop >= 0 ? drop : np); k++) {
		const char *pt;
		size_t pn;
		unsigned partial;
		param_type(t, st[k], en[k], &pt, &pn);
		int r = pieces_of(pt, pn, &partial);
		if (r < 0) {
			fprintf(stderr, "   not forwarded with its %s: %s\n      a parameter this cannot count: "
			        "%.*s\n", dr->insert->label, name, (int)pn, pt);
			return 0;
		}
		for (int q = 0; q < r; q++)
			if (drop < 0 && (partial >> q & 1) && reg + q + 1 > 7) {
				fprintf(stderr, "   not forwarded with its %s: %s\n      less than a word would "
				        "move onto the stack: %.*s\n", dr->insert->label, name, (int)pn, pt);
				return 0;
			}
		reg += r;
	}
	// Stack words the caller passes that the forwarder copies: the generic arguments after these
	// are a few words at most.
	if (drop < 0 && reg > 8 + DROP_STACK_WORDS - 8) return 0;
	dr->first = drop >= 0 ? reg : -1;
	return drop < 0 || reg <= 7;
}

static int plan_one(unsigned i, struct drop *dr) {
	const char *name = syms[i].name;
	char *d = demangle_sym(name);
	char *t = d ? match_transform(d, NULL) : NULL;
	size_t open, close;
	const char *result;
	char prefix[512];
	const struct export_list *list = NULL;
	int ok = 0;
	if (!t || strstr(t, " throws") || strstr(t, " async") ||
	    !match_signature(t, &open, &close, &result) ||
	    !match_context_prefix(name, prefix, sizeof prefix) || !(list = match_exports(prefix)))
		goto out;
	size_t st[16], en[16];
	int np = match_split(t, open + 1, close, st, en, 16);
	// An initialiser owns its arguments, the allocating entry (fC) and the one a subclass's
	// super.init calls with self (fc) alike.
	int init = ends(name, "fC") || ends(name, "fc");
	int found = -1, found_param = -1, found_reviewed = 0, found_insert = 0;
	char member[256], path[1024];
	member_name(t, open, member, sizeof member);
	// A parameter this OS's member requires first, which the newer one's calls may leave out --
	// where they have none of that label.
	match_member_path(t, open, path, sizeof path);
	const struct match_insert *row = np >= 0 ? match_insertion(path) : NULL;
	for (int k = 0; row && k < np; k++) {
		const char *colon = memchr(t + st[k], ':', en[k] - st[k]);
		if (labelled(t, st[k], en[k]) && (size_t)(colon - (t + st[k])) == strlen(row->label) &&
		    !strncmp(t + st[k], row->label, strlen(row->label)))
			row = NULL;
	}
	for (int k = -1; k < np; k++) {
		int reviewed = 0;
		if (k >= 0 && !droppable(member, t, st[k], en[k], &reviewed)) continue;
		for (int insert = 0; insert <= (row != NULL); insert++) {
			if (k < 0 && !insert) continue;
			char *older = insert ? text_with(t, open, close, st, en, np, k, row)
			                     : text_without(t, open, close, st, en, np, k);
			for (unsigned e = 0; e < list->n; e++)
				if (list->texts[e] && (insert ? same_but_const(list->texts[e], older)
				                              : !strcmp(list->texts[e], older))) {
					if (found >= 0) { free(older); goto out; }   // two: neither is taken
					found = (int)e;
					found_param = k;
					found_reviewed = reviewed;
					found_insert = insert;
				}
			free(older);
		}
	}
	if (found < 0) goto out;
	dr->at = -1;
	dr->insert = NULL;
	dr->first = -1;
	int reg = 0;
	if (found_insert) {
		dr->insert = row;
		if (!insert_registers(name, t, st, en, np, found_param, dr)) goto out;
		reg = dr->first;
	}
	// The registers up to the dropped parameter, and the dropped one's.
	for (int k = 0; !found_insert && k <= found_param; k++) {
		const char *pt;
		size_t pn;
		param_type(t, st[k], en[k], &pt, &pn);
		// The dropped one by address: an Optional of a stand-in, which has nothing to destroy, or
		// of a generic parameter where the function only borrows it. A reviewed one is a single
		// register of a plain value, checked when it was taken.
		int r = k != found_param ? registers_of(pt, pn)
		      : found_reviewed ? 1
		      : standin_type(pt, pn - 1) || (!init && generic_param(pt, pn - 1)) ? 1 : -1;
		if (r < 0) {
			fprintf(stderr, "   not forwarded without its %s: %s\n      a parameter this "
			        "cannot count: %.*s\n", found_reviewed ? "parameter" : "Optional", name,
			        (int)pn, pt);
			goto out;
		}
		if (k == found_param) break;
		reg += r;
	}
	if (found_param >= 0 && found_insert && !found_reviewed) {
		// The same for an Optional dropped where one is put in.
		const char *pt;
		size_t pn;
		param_type(t, st[found_param], en[found_param], &pt, &pn);
		if (!(standin_type(pt, pn - 1) || (!init && generic_param(pt, pn - 1)))) {
			fprintf(stderr, "   not forwarded with its %s: %s\n      an Optional it would leave "
			        "out: %.*s\n", row->label, name, (int)pn, pt);
			goto out;
		}
	}
	if (found_param >= 0 && reg > 7) goto out;
	// An initialiser owns what it is handed. A reviewed parameter it drops is a scalar, which has
	// nothing to give back, or a class reference, which the forwarder releases.
	int release = 0;
	if (init && found_reviewed) {
		const char *pt;
		size_t pn;
		param_type(t, st[found_param], en[found_param], &pt, &pn);
		release = class_param(pt, pn);
		if (!release && !is(pt, pn, "Swift.Bool") && !is(pt, pn, "Swift.Int") &&
		    !is(pt, pn, "Swift.UInt")) {
			fprintf(stderr, "   not forwarded without its parameter: %s\n      an initialiser "
			        "owns it, and it is neither a scalar nor a reference: %.*s\n", name, (int)pn,
			        pt);
			goto out;
		}
	}
	dr->release = release;
	dr->sym = i;
	dr->target = strdup(list->names[found]);
	dr->lib = list->library;
	dr->first = found_param >= 0 ? reg : -1;
	if (found_reviewed) {
		const char *colon = memchr(t + st[found_param], ':', en[found_param] - st[found_param]);
		dr->reviewed = strndup(t + st[found_param], (size_t)(colon - (t + st[found_param])));
	}
	ok = 1;
out:
	free(d);
	free(t);
	return ok;
}

// The library an inserted value's accessor and literal are in, so it is mapped by the time the
// binds look them up; and the row's slots.
static int value_of(const struct match_insert *row) {
	for (unsigned k = 0; k < n_values; k++)
		if (values[k].row == row) return 1;
	Dl_info info;
	void *p = os_sym(row->accessor);
	if (n_values == sizeof values / sizeof *values || !p || !dladdr(p, &info) || !info.dli_fname)
		return 0;
	lib_ordinal(info.dli_fname);
	values[n_values++] = (struct inserted_value){ row, 0, 0 };
	return 1;
}

// Functions this OS has without an Optional parameter, or with one it requires put in, where
// nothing before claimed them.
void drop_plan(void) {
	drops = calloc(nsyms ? nsyms : 1, sizeof *drops);
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_CODE || syms[i].async_entry) continue;
		struct drop *dr = &drops[n_drops];
		if (!plan_one(i, dr)) continue;
		if (dr->insert && !value_of(dr->insert)) {
			free(dr->target);
			free(dr->reviewed);
			memset(dr, 0, sizeof *dr);
			continue;
		}
		syms[i].kind = K_DROP;
		syms[i].entry = n_drops++;
		// A load command for the library, so it is mapped by the time the bind looks its target up.
		lib_ordinal(dr->lib);
		if (dr->insert) {
			stats.n_insert++;
			fprintf(stderr, "   forwarded with its %s in x%d", dr->insert->label, dr->at);
			if (dr->first >= 0)
				fprintf(stderr, " and without its %s in x%d", dr->reviewed ? dr->reviewed :
				        "Optional", dr->first);
			fprintf(stderr, ": %s\n      -> %s\n", syms[i].name, dr->target);
			continue;
		}
		stats.n_drop++;
		if (dr->reviewed)
			fprintf(stderr, "   forwarded without its %s: in x%d: %s\n      -> %s\n", dr->reviewed,
			        dr->first, syms[i].name, dr->target);
		else
			fprintf(stderr, "   forwarded without its Optional in x%d: %s\n      -> %s\n",
			        dr->first, syms[i].name, dr->target);
	}
}

// ---- the kind ----

static const char *drop_outcome(const struct sym *s, const char **hazard) {
	*hazard = NULL;
	return drops[s->entry].insert ? "insert-parameter"
	     : drops[s->entry].reviewed ? "drop-parameter" : "drop-optional";
}

static void drop_report(FILE *f, const struct sym *s) {
	const struct drop *dr = &drops[s->entry];
	fputs(", \"target\": ", f);
	put_json_string(f, dr->target);
	if (dr->insert) {
		fputs(", \"inserted\": ", f);
		put_json_string(f, dr->insert->label);
		fprintf(f, ", \"at\": %d, \"accessor\": ", dr->at);
		put_json_string(f, dr->insert->accessor);
		fputs(", \"literal\": ", f);
		put_json_string(f, dr->insert->literal);
	}
	if (dr->first >= 0) fprintf(f, ", \"first\": %d", dr->first);
	if (dr->reviewed) {
		fputs(", \"parameter\": ", f);
		put_json_string(f, dr->reviewed);
	}
	if (dr->release) fputs(", \"released\": 1", f);
}

// Its name is its stub's, which it falls back on while its slot is empty.
const struct kind kind_drop = { "forwarder without an Optional", EXPORT_ADDR, IN_TEXT,
                                always_names_itself, 0, drop_outcome, drop_report };

// ---- __TEXT: the forwarders ----

// What releasing a dropped reference adds: keeping it, keeping what the target returned around the
// release, and the release.
#define RELEASE_WORDS 14
// Where in the frame, past the copied stack words: the reference, then x0-x3 and d0-d3.
#define KEPT_AT (8 * DROP_STACK_WORDS)
#define RESULTS_AT (KEPT_AT + 8)
#define RELEASE_FRAME (8 * DROP_STACK_WORDS + 80)

static uint64_t release_slot;

static unsigned code_words(const struct drop *dr) {
	return 3 + 3 + 3 + (unsigned)(7 - dr->first) + 1 + 2 * DROP_STACK_WORDS + 4 +
	       (dr->release ? RELEASE_WORDS : 0);
}

// stp and ldp of two d registers at an offset from sp, a multiple of 8.
static uint32_t stp_d(unsigned rt, unsigned rt2, int off) {
	return 0x6d000000u | (uint32_t)((off / 8) & 0x7f) << 15 | (rt2 << 10) | (31u << 5) | rt;
}
static uint32_t ldp_d(unsigned rt, unsigned rt2, int off) {
	return 0x6d400000u | (uint32_t)((off / 8) & 0x7f) << 15 | (rt2 << 10) | (31u << 5) | rt;
}
// stp and ldp of two q registers at an offset from xn, a multiple of 16.
static uint32_t stp_q(unsigned rt, unsigned rt2, unsigned rn, int off) {
	return 0xad000000u | (uint32_t)((off / 16) & 0x7f) << 15 | (rt2 << 10) | (rn << 5) | rt;
}
static uint32_t ldp_q(unsigned rt, unsigned rt2, unsigned rn, int off) {
	return 0xad400000u | (uint32_t)((off / 16) & 0x7f) << 15 | (rt2 << 10) | (rn << 5) | rt;
}

// A forwarder that puts a parameter in keeps the caller's registers above its frame record, at
// x29 + 16: x0-x7, x8 and x20, the target, then q0-q7, which the accessor and the literal may use.
// The caller's stack arguments are past them.
#define SAVED 224
#define SAVED_X8 64
#define SAVED_TARGET 80
#define SAVED_Q 96
#define CALLER_STACK (16 + SAVED)

static const struct inserted_value *value_for(const struct match_insert *row) {
	for (unsigned k = 0; k < n_values; k++)
		if (values[k].row == row) return &values[k];
	return NULL;
}

// The register of the caller's a register of the target's is handed, or -1 for the inserted value:
// those before it as they are, those from it up one until the dropped one, which they close over,
// or to the end.
static int source_of(const struct drop *dr, int r) {
	if (r < dr->at) return r;
	if (r == dr->at) return -1;
	return dr->first >= 0 && r > dr->first ? r : r - 1;
}

// The forwarder that puts a parameter in, into ins (NULL to count it), its words' count back: the
// stub; the target's and the value's slots, falling back on the stub while any is empty; the
// caller's registers kept; the value's size from its metadata, the value built by its literal in
// a frame of that size; the caller's stack words copied below it, up a word where x7 moves onto
// the stack; the registers handed on as source_of says, the value's address in its place; the
// call, and a dropped reference released as the forwarder without a parameter releases it.
static unsigned insert_code(const struct drop *dr, const struct sym *s, uint32_t *ins) {
	uint32_t scratch[160];
	uint32_t *w = ins ? ins : scratch;
	unsigned n = 0;
	const struct inserted_value *v = value_for(dr->insert);
	int64_t stub = (int64_t)s->tramp_addr;
#define PC ((int64_t)s->tramp_addr + 4 * (int64_t)n)
	w[n++] = adrp(0, stub, (int64_t)s->name_at);
	w[n++] = add_imm(0, 0, (unsigned)(s->name_at & 0xfff));
	w[n++] = b_to(stub + 8, (int64_t)stub_ret_tail);
	const uint64_t slots[3] = { dr->slot_at, v ? v->accessor_at : 0, v ? v->literal_at : 0 };
	for (unsigned k = 0; k < 3; k++) {
		unsigned r = k ? 17 : 16;
		w[n] = adrp(r, PC, (int64_t)slots[k]); n++;
		w[n++] = ldr_x(r, r, (unsigned)(slots[k] & 0xfff));
		w[n] = cbz_x(r, (int)n, 0); n++;
	}
	w[n++] = sub_imm(31, 31, SAVED);
	for (unsigned r = 0; r < 8; r += 2) w[n++] = stp_x(r, r + 1, 31, 8 * (int)r);
	w[n++] = stp_x(8, 20, 31, SAVED_X8);
	w[n++] = str_x(16, 31, SAVED_TARGET);
	for (unsigned q = 0; q < 8; q += 2) w[n++] = stp_q(q, q + 1, 31, SAVED_Q + 16 * (int)q);
	w[n++] = 0xa9bf7bfdu;                                // stp x29, x30, [sp, #-16]!
	w[n++] = 0x910003fdu;                                // mov x29, sp
	// The type's metadata, complete, and its size from its value witnesses.
	w[n++] = movz_x(0, 0, 0);
	w[n] = adrp(16, PC, (int64_t)slots[1]); n++;
	w[n++] = ldr_x(16, 16, (unsigned)(slots[1] & 0xfff));
	w[n++] = blr_x(16);
	w[n++] = ldur_x(9, 0, -8);
	w[n++] = ldr_x(9, 9, 64);
	// More than a page would want the stack probed first, as swiftc's ___chkstk_darwin does: the
	// stub instead, the frame given back.
	w[n++] = 0xf140053fu;                                // cmp x9, #0x1000
	w[n++] = 0x540000a9u;                                // b.ls past the next four
	w[n++] = add_imm(31, 29, 0);                         // mov sp, x29
	w[n++] = 0xa8c17bfdu;                                // ldp x29, x30, [sp], #16
	w[n++] = add_imm(31, 31, SAVED);
	w[n] = b_to(PC, stub); n++;
	w[n++] = add_imm(9, 9, 15);
	w[n++] = 0x927ced29u;                                // and x9, x9, #~15
	w[n++] = 0xcb2963ffu;                                // sub sp, sp, x9
	// The empty string literal into it: x8 the value, "" in x0 and x1.
	w[n++] = add_imm(8, 31, 0);
	w[n++] = movz_x(0, 0, 0);
	w[n++] = movz_x(1, 0xe000, 3);
	w[n] = adrp(16, PC, (int64_t)slots[2]); n++;
	w[n++] = ldr_x(16, 16, (unsigned)(slots[2] & 0xfff));
	w[n++] = blr_x(16);
	w[n++] = add_imm(10, 31, 0);                         // mov x10, sp: the value
	w[n++] = sub_imm(31, 31, 8 * DROP_STACK_WORDS);
	if (dr->first < 0) {
		w[n++] = ldr_x(17, 29, 16 + 56);                 // the caller's x7, the first stack word
		w[n++] = str_x(17, 31, 0);
	}
	for (unsigned k = 0; k < DROP_STACK_WORDS - (dr->first < 0); k++) {
		w[n++] = ldr_x(17, 29, CALLER_STACK + 8 * k);
		w[n++] = str_x(17, 31, 8 * (k + (dr->first < 0)));
	}
	for (int r = 0; r < 8; r++) {
		int from = source_of(dr, r);
		w[n++] = from < 0 ? mov_x((unsigned)r, 10) : ldr_x((unsigned)r, 29, 16 + 8 * (unsigned)from);
	}
	for (unsigned q = 0; q < 8; q += 2) w[n++] = ldp_q(q, q + 1, 29, 16 + SAVED_Q + 16 * (int)q);
	w[n++] = ldp_x(8, 20, 29, 16 + SAVED_X8);
	w[n++] = ldr_x(16, 29, 16 + SAVED_TARGET);
	w[n++] = blr_x(16);
	if (dr->release) {
		// What the target returned kept in the copied stack words' place, which the call is done
		// with.
		w[n++] = stp_x(0, 1, 31, 0);
		w[n++] = stp_x(2, 3, 31, 16);
		w[n++] = stp_d(0, 1, 32);
		w[n++] = stp_d(2, 3, 48);
		w[n++] = ldr_x(0, 29, 16 + 8 * (unsigned)dr->first);
		w[n] = adrp(16, PC, (int64_t)release_slot); n++;
		w[n++] = ldr_x(16, 16, (unsigned)(release_slot & 0xfff));
		w[n] = cbz_x(16, (int)n, (int)n + 2); n++;      // past the blr while the slot is empty
		w[n++] = blr_x(16);                              // swift_unknownObjectRelease
		w[n++] = ldp_x(0, 1, 31, 0);
		w[n++] = ldp_x(2, 3, 31, 16);
		w[n++] = ldp_d(0, 1, 32);
		w[n++] = ldp_d(2, 3, 48);
	}
	w[n++] = add_imm(31, 29, 0);                         // mov sp, x29
	w[n++] = 0xa8c17bfdu;                                // ldp x29, x30, [sp], #16
	w[n++] = add_imm(31, 31, SAVED);
	w[n++] = 0xd65f03c0u;                                // ret
#undef PC
	return n;
}

static uint64_t place_code(uint64_t at) {
	for (unsigned k = 0; k < n_drops; k++) {
		struct sym *s = &syms[drops[k].sym];
		unsigned words = drops[k].insert ? insert_code(&drops[k], s, NULL) : code_words(&drops[k]);
		s->tramp_addr = reserve(&at, 4, 4ull * words);
		s->addr = s->tramp_addr + 12;
	}
	return at;
}

// The stub; the slot, falling back on the stub while empty; a frame with room for the copied stack
// words; x(first+1)-x7 down one, the caller's first stack word into x7 and the rest into the new
// frame; the call; the frame gone. x8, x20 and x21 -- the result buffer, self, the error -- reach
// the target as the caller left them, and come back as the target left them.
//
// An initialiser's dropped reference is kept in the frame before the registers move, and released
// once the target has returned, with what it returned -- x0-x3, d0-d3 -- kept across the release
// and x21 kept by the release itself. With the release's slot empty it is left, a leak.
static void emit_code(void) {
	for (unsigned k = 0; k < n_drops; k++) {
		const struct drop *dr = &drops[k];
		const struct sym *s = &syms[dr->sym];
		emit_at(s->tramp_addr);
		if (dr->insert) {
			uint32_t ins[160];
			put(ins, insert_code(dr, s, ins) * sizeof *ins);
			continue;
		}
		int64_t stub = (int64_t)s->tramp_addr, pc = (int64_t)s->addr;
		uint32_t ins[3 + 3 + 3 + 8 + 1 + 2 * DROP_STACK_WORDS + 4 + RELEASE_WORDS];
		unsigned n = 0, frame = dr->release ? RELEASE_FRAME : 8u * DROP_STACK_WORDS;
		ins[n++] = adrp(0, stub, (int64_t)s->name_at);
		ins[n++] = add_imm(0, 0, (unsigned)(s->name_at & 0xfff));
		ins[n++] = b_to(stub + 8, (int64_t)stub_ret_tail);
		ins[n++] = adrp(16, pc, (int64_t)dr->slot_at);
		ins[n++] = ldr_x(16, 16, (unsigned)(dr->slot_at & 0xfff));
		ins[n++] = 0xb4000000u | (((uint32_t)((stub - (pc + 8)) >> 2) & 0x7ffff) << 5) | 16u;
		ins[n++] = 0xa9bf7bfdu;                           // stp x29, x30, [sp, #-16]!
		ins[n++] = 0x910003fdu;                           // mov x29, sp
		ins[n++] = sub_imm(31, 31, frame);                // sub sp, sp, #frame
		if (dr->release) ins[n++] = str_x((unsigned)dr->first, 31, KEPT_AT);
		for (unsigned r = (unsigned)dr->first; r < 7; r++) ins[n++] = mov_x(r, r + 1);
		ins[n++] = ldr_x(7, 29, 16);                      // the caller's first stack word
		for (unsigned w = 0; w < DROP_STACK_WORDS; w++) {
			ins[n++] = ldr_x(17, 29, 16 + 8 * (w + 1));
			ins[n++] = str_x(17, 31, 8 * w);
		}
		ins[n++] = 0xd63f0200u;                           // blr x16
		if (dr->release) {
			int64_t at = (int64_t)s->tramp_addr + 4 * n;
			ins[n++] = stp_x(0, 1, 31, RESULTS_AT);
			ins[n++] = stp_x(2, 3, 31, RESULTS_AT + 16);
			ins[n++] = stp_d(0, 1, RESULTS_AT + 32);
			ins[n++] = stp_d(2, 3, RESULTS_AT + 48);
			ins[n++] = ldr_x(0, 31, KEPT_AT);
			ins[n++] = adrp(16, at + 20, (int64_t)release_slot);
			ins[n++] = ldr_x(16, 16, (unsigned)(release_slot & 0xfff));
			ins[n++] = cbz_x(16, 0, 2);                   // past the blr while the slot is empty
			ins[n++] = 0xd63f0200u;                       // blr x16: swift_unknownObjectRelease
			ins[n++] = ldp_x(0, 1, 31, RESULTS_AT);
			ins[n++] = ldp_x(2, 3, 31, RESULTS_AT + 16);
			ins[n++] = ldp_d(0, 1, RESULTS_AT + 32);
			ins[n++] = ldp_d(2, 3, RESULTS_AT + 48);
		}
		ins[n++] = add_imm(31, 29, 0);                    // mov sp, x29
		ins[n++] = 0xa8c17bfdu;                           // ldp x29, x30, [sp], #16
		ins[n++] = 0xd65f03c0u;                           // ret
		put(ins, n * sizeof *ins);
	}
}

const struct piece drop_code = { "forwarders without an Optional", IN_TEXT, place_code, emit_code };

// ---- __DATA: their slots ----

// The release a dropped reference is given back with, which takes a Swift object or an Objective-C
// one alike.
#define RELEASE "swift_unknownObjectRelease"

// No leading underscore in a bind's name: dlsym adds one.
static const char *dlsym_name(const char *t) {
	return t[0] == '_' ? t + 1 : t;
}

static uint64_t place_slots(uint64_t at) {
	int releases = 0;
	for (unsigned k = 0; k < n_drops; k++) {
		drops[k].slot_at = reserve(&at, 8, 8);
		bind_reserve(1, strlen(drops[k].target) + 1);
		releases |= drops[k].release;
	}
	release_slot = 0;
	if (releases) {
		release_slot = reserve(&at, 8, 8);
		bind_reserve(1, sizeof RELEASE);
	}
	// An inserted value's accessor and literal, one pair for each row the forwarders use.
	for (unsigned k = 0; k < n_values; k++) {
		values[k].accessor_at = reserve(&at, 8, 8);
		bind_reserve(1, strlen(dlsym_name(values[k].row->accessor)) + 1);
		values[k].literal_at = reserve(&at, 8, 8);
		bind_reserve(1, strlen(dlsym_name(values[k].row->literal)) + 1);
	}
	return at;
}

static void emit_slots(void) {
	uint64_t zero = 0;
	for (unsigned k = 0; k < n_drops; k++) {
		emit_at(drops[k].slot_at);
		put(&zero, 8);
		add_bind(drops[k].slot_at, BIND_DLSYM, bind_str(dlsym_name(drops[k].target)));
	}
	if (release_slot) {
		emit_at(release_slot);
		put(&zero, 8);
		add_bind(release_slot, BIND_DLSYM, bind_str(RELEASE));
	}
	for (unsigned k = 0; k < n_values; k++) {
		emit_at(values[k].accessor_at);
		put(&zero, 8);
		add_bind(values[k].accessor_at, BIND_DLSYM, bind_str(dlsym_name(values[k].row->accessor)));
		emit_at(values[k].literal_at);
		put(&zero, 8);
		add_bind(values[k].literal_at, BIND_DLSYM, bind_str(dlsym_name(values[k].row->literal)));
	}
}

const struct piece drop_slots = { "forwarders' targets", IN_DATA, place_slots, emit_slots };

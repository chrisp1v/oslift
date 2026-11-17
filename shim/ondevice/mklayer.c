// Writes the layer for a gap: a dylib defining what this OS cannot bind, with each gap symbol
// given the kind of definition it actually needs rather than all of them made functions.
//
// This is tools/mkshim.py's classify() and emit_stubs_asm() without a compiler, grown since: the
// kinds are in mklayer.h, each family of them in a unit of its own, and mklayer_layout.c lays
// their records out. This file reads the gap, asks the units in turn what each symbol becomes, and
// reports.
//
//   mklayer <out.dylib> [options] < gap.txt
//
// main() reads the options; the daemon's are in dyldhook/oslift_build.c. --suppress names symbols
// to answer here although the pack answers them, one to a line: how a generated forwarder is
// checked against the hand-written one it would replace.
//
// --report writes what became of every gap symbol, as JSON whose first line is the summary:
//
//   pack             the pack answers it (a forward or a stand-in compiled on the Mac)
//   os-moved         re-exported from where this OS keeps it (an --alias table)
//   alias            re-exported from the spelling this OS has for it, found by rewriting the name
//                    (abirewrite.c), in the library's exports (one that differs by _const alone) or
//                    by a reviewed rename family (--family-alias), and checked with dlsym
//   equivalent       found by meaning (mklayer_equiv.c): re-exported as the one export whose text
//                    is the symbol's once the SDK's renames and equivalences are applied, or an
//                    equivalent type's descriptor answered with the other type; "target" says which
//   shuffle          a forwarder to the older entry point with the isolated parameter's registers
//                    closed up; "target", "first" and "count" say to what and which registers
//   rotate           a dispatch thunk's forwarder to its protocol extension member; "target" and
//                    "first", the register the error buffer arrives in
//   drop-optional    a forwarder to this OS's function without an Optional parameter the SDK
//                    added; "target", and "first", the register left out
//   drop-parameter   the same without a parameter equivalents.txt names; "parameter" is its label,
//                    and "released" says an initialiser's dropped reference is given back
//   insert-parameter a forwarder to this OS's function with a parameter it requires put in, which
//                    an `insert` row of equivalents.txt names: "inserted" its label, "at" its
//                    register, "accessor" and "literal" its type's metadata accessor and the
//                    init(stringLiteral:) its empty value is made by; "first", "parameter" and
//                    "released" as above where one is left out as well
//   register-form    a retain or release taking its argument in another register than x0, moved
//                    there and on to the base function; "target" and "register" say which
//   memberwise       an initialiser of a type this OS has, built field by field by the pack's
//                    oslift_construct; "type" is the descriptor it reads
//   standin          a type descriptor written here; "frozen" says how one laid out from
//                    --frozen-layouts' table is: its fields' count, or an enum's cases'
//   enum-tag         a case of a stand-in enum, holding its "tag" from --enum-tags' table
//   protocol         a protocol descriptor, or one of its requirements, written here
//   opaque-self      an opaque result type written here with `self` as its underlying type, or the
//                    protocol extension member returning it, which copies self into its result --
//                    or a type's member's, the type underlying it ("type"); a member says where it
//                    finds Self's "metadata", or self's "value" or "address"
//   opaque-concrete  an opaque result type written here with the concrete type its older sibling
//                    returns, or the member re-exported as that sibling
//   opaque-donor     an opaque result type re-exported to one this OS has with the same generic
//                    signature, conforming to what the SDK says the result does
//                    (--opaque-protocols); "donor" says which
//   conformance      a stand-in's conformance: a neutral type's witness table, one built from the
//                    protocol's requirements, or the other type's for a generic equivalent
//   default:<t>      a code stub that logs and returns a value of the declared type: zero,
//                    nil (an Optional), float, string (empty), name, a static String property's
//                    own name as the String, empty (Data()), empty-array,
//                    empty-dictionary, empty-set, standin -- a type with no storage to write --
//                    defaultValue, a lookup by key type answered with the key's own, metadata, a
//                    value the pack's oslift_default_value builds from the type's metadata through
//                    x8 (or a class stand-in's instance), "type" the descriptor it reads, init,
//                    this OS's own init() of a resilient type, tail-called, literal, the type's
//                    own init(<kind>Literal:) with "", 0, false or nil, tail-called, or self,
//                    a class's non-allocating initialiser handing back the object it was handed, or
//                    equal, == of a stand-in with no storage, which has one value, or text, an
//                    empty Text in its four registers; an async
//                    one resumes its caller. "ret" says how where the value is more than a tail's
//                    registers -- "modify" for a modify coroutine yielding the value, with
//                    "release" what its continuation releases. A C variable (--c-variables) is
//                    default:own-name, a string constant holding its own name, or default:zero,
//                    "variable" bytes of zeros. A function that throws, whose result none of these
//                    gives, is default:error: it throws a CancellationError, and its async
//                    function pointer says "throws"
//   stub-report      a code stub that logs and returns zeros in every register a result comes
//                    back in, x0-x3 and v0-v3, the type being one it cannot answer for
//   stub-abort       an async entry stub whose result it cannot give: the shim logs the name and
//                    returns to the executor, its task left suspended (the word is older than
//                    that, and kept as the reports have it)
//   asyncptr         an async function pointer, pointing at its entry's stub
//   zero-data        a zero word
//   null             left undefined on purpose
//   objc-nil         an ObjC class left nil, the answer an availability check wants
//
// and a hazard where the outcome is a promise that breaks on use: "async" for an async entry with
// nothing behind it, "null-witness-table" for a conformance descriptor answered with a zero word,
// "null-metadata" for a metadata accessor, "indirect-result" for a stub whose caller expects a
// result written through x8, "result-unknown" for a Swift result type it cannot size, and
// "requirements-*" for a generic stand-in whose requirements could not be declared -- unknown
// (their order is not certain), arity (the SDK and the app disagree on the parameters), pack, or
// unresolved (a protocol neither this OS nor the layer has) -- so it takes fewer key arguments
// than the real type.
//
// After the symbols, "sdk-conformances" lists the conformances of stand-ins the layer wrote that
// the app does not import (--sdk-conformances), one to a line as a symbol is, and the summary
// counts them: they are the SDK's, not the app's gap.
#include "mklayer.h"
#include "abirewrite.h"
#include "exporttrie.h"

#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>
#include <mach-o/loader.h>
#include <ptrauth.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>

struct sym *syms;
unsigned nsyms;
static unsigned syms_cap;
struct stats stats;

// ---- names ----

int ends(const char *s, const char *suf) {
	size_t ls = strlen(s), lf = strlen(suf);
	return ls >= lf && !strcmp(s + ls - lf, suf);
}

int any_ends(const char *s, const char **list) {
	for (const char **p = list; *p; p++) if (ends(s, *p)) return 1;
	return 0;
}

// The names are hashed, open addressing over indices into syms: every unit asks find_sym() about
// names, many once per gap symbol, and a walk of the table each time made a gap of the whole SDK's
// hours of strcmp. A name the gap holds twice answers with its first index, as the walk did.
static unsigned *name_slot;     // an index into syms plus one; 0 is an empty slot
static size_t name_slots;       // a power of two, kept at least twice nsyms

static size_t name_hash(const char *s) {
	return (size_t)fnv_bytes(s, strlen(s));
}

static void name_insert(unsigned i) {
	size_t mask = name_slots - 1;
	for (size_t at = name_hash(syms[i].name) & mask;; at = (at + 1) & mask) {
		if (!name_slot[at]) { name_slot[at] = i + 1; return; }
		if (!strcmp(syms[name_slot[at] - 1].name, syms[i].name)) return;
	}
}

unsigned syms_epoch;

// Inserting in index order is what keeps a repeated name on its first index.
void reindex_syms(void) {
	syms_epoch++;
	size_t want = 1024;
	while (want < 2 * (size_t)nsyms + 2) want *= 2;
	free(name_slot);
	name_slot = calloc(want, sizeof *name_slot);
	name_slots = want;
	for (unsigned i = 0; i < nsyms; i++) name_insert(i);
}

int find_sym(const char *name) {
	if (!name_slots) return -1;
	size_t mask = name_slots - 1;
	for (size_t at = name_hash(name) & mask; name_slot[at]; at = (at + 1) & mask)
		if (!strcmp(syms[name_slot[at] - 1].name, name)) return (int)name_slot[at] - 1;
	return -1;
}

static struct strmap_slot *strmap_find(struct strmap_slot *slot, size_t slots, const char *key,
                                       size_t len) {
	size_t at = fnv_bytes(key, len) & (slots - 1);
	while (slot[at].key && (strlen(slot[at].key) != len || memcmp(slot[at].key, key, len)))
		at = (at + 1) & (slots - 1);
	return &slot[at];
}

void **strmap_slot(struct strmap *m, const char *key, size_t len, int *fresh) {
	if (2 * (m->n + 1) > m->slots) {
		size_t slots = m->slots ? m->slots * 2 : 256;
		struct strmap_slot *bigger = calloc(slots, sizeof *bigger);
		for (size_t k = 0; k < m->slots; k++)
			if (m->slot[k].key)
				*strmap_find(bigger, slots, m->slot[k].key, strlen(m->slot[k].key)) = m->slot[k];
		free(m->slot);
		m->slot = bigger;
		m->slots = slots;
	}
	struct strmap_slot *s = strmap_find(m->slot, m->slots, key, len);
	*fresh = !s->key;
	if (!s->key) {
		s->key = strndup(key, len);
		s->value = NULL;
		m->n++;
	}
	return &s->value;
}

void strmap_clear(struct strmap *m) {
	for (size_t k = 0; k < m->slots; k++) free(m->slot[k].key);
	free(m->slot);
	*m = (struct strmap){0};
}

// Every field starts zero: synthetic, hidden and the forwarder's are read of every symbol.
unsigned add_sym(const char *name) {
	if (nsyms == syms_cap) {
		syms_cap = syms_cap ? syms_cap * 2 : 1024;
		syms = realloc(syms, syms_cap * sizeof *syms);
	}
	memset(&syms[nsyms], 0, sizeof syms[nsyms]);
	syms[nsyms].name = strdup(name);
	nsyms++;
	if (2 * (size_t)nsyms + 2 > name_slots) reindex_syms();
	else name_insert(nsyms - 1);
	return nsyms - 1;
}

static int cmp_str(const void *a, const void *b) {
	return strcmp(*(char *const *)a, *(char *const *)b);
}

// The index breaks a tie, so a name the gap holds twice still sorts the same every run.
static int by_name_then_index(const void *a, const void *b) {
	unsigned i = *(const unsigned *)a, j = *(const unsigned *)b;
	int c = strcmp(syms[i].name, syms[j].name);
	return c ? c : (i > j) - (i < j);
}

unsigned *syms_by_name(void) {
	unsigned *order = malloc((nsyms ? nsyms : 1) * sizeof *order);
	if (!order) { perror("mklayer"); exit(1); }
	for (unsigned i = 0; i < nsyms; i++) order[i] = i;
	qsort(order, nsyms, sizeof *order, by_name_then_index);
	return order;
}

// iOS 17.0 exports swift_demangle_getDemangledName from /usr/lib/swift/libswiftDemangle.dylib,
// and every unit that reads a type out of a name reads it from this OS's own demangler.
typedef size_t (*getname_fn)(const char *, char *, size_t);
static getname_fn demangler;

int load_demangler(void) {
	void *lib = dlopen("/usr/lib/swift/libswiftDemangle.dylib", RTLD_NOW);
	if (lib) demangler = (getname_fn)dlsym(lib, "swift_demangle_getDemangledName");
	return demangler != NULL;
}

char *demangle_one(const char *sym) {
	char buf[16384];
	if (!demangler) return NULL;
	size_t n = demangler(sym, buf, sizeof buf);
	if (!n || n >= sizeof buf || !buf[0]) return NULL;
	return strdup(buf);
}

char *demangle_sym(const char *sym) {
	return demangle_one(sym[0] == '_' ? sym + 1 : sym);
}

// ---- the pack and the app's libraries ----

void *pack_handle;
const char *pack_image;
const char **app_libs;
unsigned n_app_libs;
static unsigned app_libs_cap;

// Whether `p`, which the pack defines, is one of its stubs: tools/mkshim.py puts every stub in a
// section of its own (STUB_SECTIONS there), in whichever image of the pack defines it.
int pack_stub(const void *p) {
	static const char *const where[][2] = {
		{ "__TEXT", "__oslift_stubs" }, { "__TEXT", "__oslift_stubtu" },
		{ "__DATA", "__oslift_stubs" } };
	// dlsym hands an arm64e process a signed code address, which is never inside a section's range.
	// mklayer is built arm64 to load the arm64 pack, where the strip is a no-op; it is kept for a
	// build that is not.
	p = ptrauth_strip(p, ptrauth_key_function_pointer);
	Dl_info info;
	if (!dladdr(p, &info) || !info.dli_fbase) return 0;
	for (unsigned i = 0; i < sizeof where / sizeof *where; i++) {
		unsigned long size = 0;
		const uint8_t *at = getsectiondata((const struct mach_header_64 *)info.dli_fbase,
		                                   where[i][0], where[i][1], &size);
		if (at && (const uint8_t *)p >= at && (const uint8_t *)p < at + size) return 1;
	}
	return 0;
}

// ---- what the loaded images export ----
//
// dlsym on the pack's handle searches the pack and every image it loads -- most of the shared cache
// -- and costs about 0.45 ms a symbol on the phone whether or not anything has it: three minutes
// for a gap of the whole SDK, and twenty seconds for the imports it does not hold. A name no image
// searched exports cannot be found, so the names those images export are hashed, and dlsym is asked
// only about one whose hash is among them. The hashes are 64 bits and the names are not kept: a
// collision costs one dlsym, never an answer.

static void export_insert(struct export_set *s, uint64_t h) {
	size_t at = h & (s->slots - 1);
	while (s->slot[at] && s->slot[at] != h) at = (at + 1) & (s->slots - 1);
	if (!s->slot[at]) { s->slot[at] = h; s->n++; }
}

static void export_add(const char *name, void *ctx) {
	struct export_set *s = ctx;
	if (2 * (s->n + 1) > s->slots) {
		struct export_set bigger = { calloc(s->slots * 2, sizeof *s->slot), s->slots * 2, 0 };
		for (size_t k = 0; k < s->slots; k++)
			if (s->slot[k]) export_insert(&bigger, s->slot[k]);
		free(s->slot);
		*s = bigger;
	}
	export_insert(s, fnv_bytes(name, strlen(name)) | 1);
}

// An image that keeps its exports somewhere other than a trie this can read makes the set unusable:
// only dlsym can say what it has.
static int image_exports(struct export_set *s, const struct mach_header_64 *mh) {
	const struct load_command *lc = (const void *)(mh + 1);
	int has_trie = 0;
	uint32_t declared = 0;
	for (uint32_t c = 0; c < mh->ncmds; c++, lc = (const void *)((const char *)lc + lc->cmdsize))
		if (lc->cmd == LC_DYLD_EXPORTS_TRIE) {
			has_trie = 1;
			declared = ((const struct linkedit_data_command *)lc)->datasize;
		} else if (lc->cmd == LC_DYLD_INFO || lc->cmd == LC_DYLD_INFO_ONLY) {
			has_trie = 1;
			declared = ((const struct dyld_info_command *)lc)->export_size;
		}
	size_t size = 0;
	const uint8_t *trie = has_trie ? oslift_exports_of(mh, &size) : NULL;
	if (!has_trie || (declared && !trie)) return 0;
	if (trie) oslift_exports_each(trie, size, export_add, s);
	return 1;
}

int export_set_of(struct export_set *s, const char *image) {
	s->n = 0;
	s->slots = 1024;
	s->slot = calloc(s->slots, sizeof *s->slot);
	int found = !image;
	for (uint32_t k = 0; k < _dyld_image_count(); k++) {
		const char *name = _dyld_get_image_name(k);
		if (image && (!name || strcmp(name, image))) continue;
		found = 1;
		if (!image_exports(s, (const struct mach_header_64 *)_dyld_get_image_header(k))) {
			found = 0;
			break;
		}
	}
	if (!found) {
		free(s->slot);
		*s = (struct export_set){0};
	}
	return found;
}

int export_set_has(const struct export_set *s, const char *name) {
	uint64_t h = FNV_BASIS;
	if (name[0] != '_') h = fnv_step(h, '_');
	for (const char *p = name; *p; p++) h = fnv_step(h, *p);
	h |= 1;
	for (size_t at = h & (s->slots - 1); s->slot[at]; at = (at + 1) & (s->slots - 1))
		if (s->slot[at] == h) return 1;
	return 0;
}

// ---- what this OS has, by name ----
//
// The units ask dlsym(RTLD_DEFAULT) about this OS's descriptors, protocols and requirements, and a
// gap of the whole SDK asks about the same few thousand names tens of thousands of times -- a
// protocol once for every conformance to it -- and about tens of thousands of types this OS lacks,
// each a search of every loaded image (over 1,000 with the SDK's libraries open) that finds
// nothing. So every answer is kept, and once enough names have been missed for it to pay, a name no
// loaded image exports is answered from their exports' hashes (export_set_of) without a search:
// an app's layer, which misses fewer, never builds them. On the phone, for the whole SDK, this took
// the demangle phase (a conformance's type) from 6.7 s to 0.8, opaque donors from 5.3 to 2.1,
// aliases and protocols from 4.4 to 2.2 and conformances from 3.6 to 0.8. Both are dropped when the
// loaded images change, which could change an answer; the answers themselves are dlsym's, so the
// layer is the same.
#define OS_SYM_MISSES_BEFORE_SET 512

static struct strmap os_answers;
static struct export_set os_exports;
static int os_exports_read;     // 1 built, -1 some image's exports unreadable, 0 not yet
static uint32_t os_images;
static unsigned os_misses;
static char os_none;            // what is kept for a name dlsym does not find

void *os_sym(const char *name) {
	uint32_t images = _dyld_image_count();
	if (images != os_images) {
		strmap_clear(&os_answers);
		free(os_exports.slot);
		os_exports = (struct export_set){0};
		os_exports_read = 0;
		os_misses = 0;
		os_images = images;
	}
	int fresh;
	void **slot = strmap_slot(&os_answers, name, strlen(name), &fresh);
	if (!fresh) return *slot == &os_none ? NULL : *slot;
	// dlsym's name is the C one: the export is that with an underscore before it.
	uint64_t h = fnv_step(FNV_BASIS, '_');
	for (const char *p = name; *p; p++) h = fnv_step(h, *p);
	h |= 1;
	int exported = os_exports_read != 1;
	for (size_t at = h & (os_exports.slots - 1); !exported && os_exports.slot[at];
	     at = (at + 1) & (os_exports.slots - 1))
		exported = os_exports.slot[at] == h;
	void *p = exported ? dlsym(RTLD_DEFAULT, name) : NULL;
	if (!p && !os_exports_read && ++os_misses == OS_SYM_MISSES_BEFORE_SET)
		os_exports_read = export_set_of(&os_exports, NULL) ? 1 : -1;
	*slot = p ? p : &os_none;
	return p;
}

// A zero word is not an answer for these: they are records the runtime reads and follows, so the
// build answers them with a stand-in. --skip-standins leaves them undefined instead, which hands
// them to whatever is behind this layer in the loader set.
static const char *STANDIN_SUF[] = { "Mn", "Mc", "WP", "Mp", "N", NULL };

// Where the time goes, a phase at a time. Run by the daemon this took 24.6 s where a shell took 10
// on the same bundle and arguments, and a per-process total cannot say whether one phase expanded
// or all of them -- the difference between a bug here and a scheduling property of the daemon's
// children.
static double phase_t0, run_t0;

static double now(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

void phase(const char *name) {
	double t = now();
	if (name) fprintf(stderr, "   phase %-18s %6.2f s\n", name, t - phase_t0);
	else run_t0 = t;
	phase_t0 = t;
}

// The whole run, and the most memory it held at once: a gap of the whole SDK is what decides
// whether this fits on the phone at all.
static void phase_total(void) {
	struct rusage ru;
	getrusage(RUSAGE_SELF, &ru);
	fprintf(stderr, "   %.2f s in all, peak memory %.1f MB\n", now() - run_t0,
	        ru.ru_maxrss / 1048576.0);
}

// ---- the report ----

static int by_name(const void *a, const void *b) {
	return strcmp(syms[*(const unsigned *)a].name, syms[*(const unsigned *)b].name);
}

// A symbol name as a JSON string. Mangled names never need escaping, but nothing checks that the
// gap holds only those; what needs none is written a run at a time.
void put_json_string(FILE *f, const char *s) {
	static const char escaped[] = "\"\\\x01\x02\x03\x04\x05\x06\x07\x08\x09\x0a\x0b\x0c\x0d\x0e\x0f"
	                              "\x10\x11\x12\x13\x14\x15\x16\x17\x18\x19\x1a\x1b\x1c\x1d\x1e\x1f";
	fputc('"', f);
	for (;;) {
		size_t run = strcspn(s, escaped);
		fwrite(s, 1, run, f);
		s += run;
		if (!*s) break;
		if (*s == '"' || *s == '\\') fprintf(f, "\\%c", *s);
		else fprintf(f, "\\u%04x", *s);
		s++;
	}
	fputc('"', f);
}

// Sorted by name, one symbol to a line, so two reports diff line by line; the summary is the first
// line on its own, so the daemon can log it without parsing the rest. Every outcome a kind can give
// has its place in the summary's order; one that has none stops the report rather than going
// uncounted.
static int write_report(const char *path) {
	static const char *const order[] = { "pack", "os-moved", "alias", "equivalent", "shuffle",
	                                     "rotate", "drop-optional", "drop-parameter",
	                                     "insert-parameter", "register-form", "memberwise",
	                                     "standin", "enum-tag",
	                                     "protocol", "opaque-self", "opaque-concrete", "opaque-donor",
	                                     "conformance",
	                                     "default:zero", "default:nil", "default:float",
	                                     "default:string", "default:name", "default:empty",
	                                     "default:empty-array", "default:empty-dictionary",
	                                     "default:empty-set", "default:standin",
	                                     "default:defaultValue", "default:metadata", "default:init",
	                                     "default:literal", "default:receiver",
	                                     "default:self", "default:equal", "default:text",
	                                     "default:own-name",
	                                     "default:error",
	                                     "stub-report",
	                                     "stub-abort", "asyncptr", "zero-data", "null", "objc-nil" };
	enum { N_OUTCOMES = sizeof order / sizeof *order };
	unsigned count[N_OUTCOMES] = {0}, hazards = 0, reported = 0, added = 0;
	unsigned *idx = malloc((nsyms ? nsyms : 1) * sizeof *idx);
	unsigned *sdk = malloc((nsyms ? nsyms : 1) * sizeof *sdk);
	if (!idx || !sdk) { perror(path); free(idx); free(sdk); return 0; }
	// What mklayer added for its own use is not the app's gap; the SDK's conformances it wrote are
	// listed apart.
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].sdk_added && syms[i].kind == K_CONFORM) sdk[added++] = i;
		if (syms[i].synthetic) continue;
		idx[reported++] = i;
		const char *hazard, *o = syms[i].kind->outcome(&syms[i], &hazard);
		unsigned k = 0;
		while (k < N_OUTCOMES && strcmp(order[k], o)) k++;
		if (k == N_OUTCOMES) {
			fprintf(stderr, "the report has no place for %s, the outcome of %s\n", o, syms[i].name);
			free(idx);
			free(sdk);
			return 0;
		}
		count[k]++;
		hazards += hazard != NULL;
	}
	qsort(idx, reported, sizeof *idx, by_name);
	qsort(sdk, added, sizeof *sdk, by_name);

	FILE *f = fopen(path, "w");
	if (!f) { perror(path); free(idx); free(sdk); return 0; }
	fprintf(f, "{\"summary\": {\"symbols\": %u, \"hazards\": %u", reported, hazards);
	for (unsigned k = 0; k < N_OUTCOMES; k++)
		if (count[k]) fprintf(f, ", \"%s\": %u", order[k], count[k]);
	if (added) fprintf(f, ", \"sdk-conformances\": %u", added);
	for (int part = 0; part < 2; part++) {
		const unsigned *list = part ? sdk : idx;
		unsigned n_list = part ? added : reported;
		if (part && !added) break;
		fprintf(f, part ? "\n },\n \"sdk-conformances\": {" : "},\n \"symbols\": {");
		for (unsigned n = 0; n < n_list; n++) {
			const struct sym *s = &syms[list[n]];
			const char *hazard, *o = s->kind->outcome(s, &hazard);
			fprintf(f, "%s\n  ", n ? "," : "");
			put_json_string(f, s->name);
			fprintf(f, ": {\"outcome\": \"%s\"", o);
			if (hazard) fprintf(f, ", \"hazard\": \"%s\"", hazard);
			if (s->kind->report) s->kind->report(f, s);
			fputc('}', f);
		}
	}
	fprintf(f, "\n }\n}\n");
	free(idx);
	free(sdk);
	if (fclose(f)) { perror(path); return 0; }
	return 1;
}

int main(int argc, char **argv) {
	if (argc < 2) { fprintf(stderr, "usage: mklayer <out.dylib> [--objc f] [--null f] "
	                                "[--cdhash f]\n"); return 2; }
	phase(NULL);
	const char *out = argv[1], *objcout = NULL, *nullout = NULL, *cdhashout = NULL;
	const char *reportout = NULL;
	int skip_standins = 0, objc_alias = 0, derive_standins = 0, protocols_on = 0;
	const char *dumpstandins = NULL;
	const char *pack = NULL, *libsfile = NULL, *standinfile = NULL, *suppressfile = NULL;
	const char *importsfile = NULL, *overridesfile = NULL;
	// Repeatable: reexports.txt for symbols the OS moved, renames.txt for the SDK's renames.
	const char *aliasfiles[8];
	int aliasrenamed[8];
	unsigned n_aliasfiles = 0;
	for (int i = 2; i < argc; i++) {
		if (!strcmp(argv[i], "--cdhash") && i + 1 < argc) cdhashout = argv[++i];
		else if (!strcmp(argv[i], "--objc") && i + 1 < argc) objcout = argv[++i];
		else if (!strcmp(argv[i], "--null") && i + 1 < argc) nullout = argv[++i];
		else if (!strcmp(argv[i], "--report") && i + 1 < argc) reportout = argv[++i];
		// Only matters while the reporter slot is empty, before the shim fills it or with no shim
		// at all: verification wants a stub that names itself; a real launch wants the zero
		// oslift_missing returns, since a non-zero return is a garbage value the app will act on.
		else if (!strcmp(argv[i], "--zero")) stub_zero_ret = 1;
		else if (!strcmp(argv[i], "--skip-standins")) skip_standins = 1;
		else if (!strcmp(argv[i], "--objc-classes")) objc_alias = 1;
		else if (!strcmp(argv[i], "--derive-standins")) derive_standins = 1;
		else if (!strcmp(argv[i], "--protocols")) protocols_on = 1;
		else if (!strcmp(argv[i], "--dump-standins") && i + 1 < argc) dumpstandins = argv[++i];
		else if (!strcmp(argv[i], "--provided-by") && i + 1 < argc) pack = argv[++i];
		else if (!strcmp(argv[i], "--suppress") && i + 1 < argc) suppressfile = argv[++i];
		// --family-alias is a table of the same rows, found by applying a rename family rather
		// than read off a library that moved, so the report calls its rows what they are.
		else if ((!strcmp(argv[i], "--alias") || !strcmp(argv[i], "--family-alias")) &&
		         i + 1 < argc) {
			if (n_aliasfiles == sizeof aliasfiles / sizeof *aliasfiles) {
				fprintf(stderr, "too many --alias tables\n");
				return 2;
			}
			aliasrenamed[n_aliasfiles] = !strcmp(argv[i], "--family-alias");
			aliasfiles[n_aliasfiles++] = argv[++i];
		}
		else if (!strcmp(argv[i], "--libs") && i + 1 < argc) libsfile = argv[++i];
		else if (!strcmp(argv[i], "--opaque-self") && i + 1 < argc) {
			// Optional, like the table it names: without it no opaque result is written here.
			if (!opaque_read_table(argv[++i]))
				fprintf(stderr, "   no opaque-self table at %s\n", argv[i]);
		}
		else if (!strcmp(argv[i], "--opaque-protocols") && i + 1 < argc) {
			// Optional as well: without it a donor is chosen by its signature alone.
			if (!donor_read_table(argv[++i]))
				fprintf(stderr, "   no opaque protocols table at %s\n", argv[i]);
		}
		else if (!strcmp(argv[i], "--requirements") && i + 1 < argc) {
			// Optional too: without it a generic stand-in declares no requirements.
			if (!standin_read_requirements(argv[++i]))
				fprintf(stderr, "   no generic requirements table at %s\n", argv[i]);
		}
		else if (!strcmp(argv[i], "--frozen-layouts") && i + 1 < argc) {
			// And this: without it every stand-in keeps the empty tuple's witnesses.
			if (!standin_read_frozen(argv[++i]))
				fprintf(stderr, "   no frozen layout table at %s\n", argv[i]);
		}
		else if (!strcmp(argv[i], "--families") && i + 1 < argc) {
			// The reviewed rename families themselves, which the units that answer by meaning
			// apply to a gap symbol's text (mklayer_match.c); optional like the rest.
			if (!match_read_families(argv[++i]))
				fprintf(stderr, "   no rename families at %s\n", argv[i]);
		}
		else if (!strcmp(argv[i], "--equivalents") && i + 1 < argc) {
			// Optional as well: without it only the alias tables' renames are applied.
			if (!match_read_equivalents(argv[++i]))
				fprintf(stderr, "   no equivalents table at %s\n", argv[i]);
		}
		else if (!strcmp(argv[i], "--frozen-types") && i + 1 < argc) {
			// Optional: without it a result of a frozen type this OS has is laid out only where
			// the app imports the type's metadata itself.
			if (!stub_read_frozen_types(argv[++i]))
				fprintf(stderr, "   no frozen types table at %s\n", argv[i]);
		}
		else if (!strcmp(argv[i], "--enum-tags") && i + 1 < argc) {
			// Optional too: without it every case symbol of a stand-in enum is a zero word.
			if (!enumtag_read_table(argv[++i]))
				fprintf(stderr, "   no enum tags table at %s\n", argv[i]);
		}
		else if (!strcmp(argv[i], "--c-variables") && i + 1 < argc) {
			// Optional, as the other tables are: without it every C variable stays a stub.
			if (!cvar_read_table(argv[++i]))
				fprintf(stderr, "   no C variables table at %s\n", argv[i]);
		}
		else if (!strcmp(argv[i], "--sdk-conformances") && i + 1 < argc) {
			// Optional: without it a stand-in has the conformances the app imports, and no other.
			if (!conform_read_sdk_table(argv[++i]))
				fprintf(stderr, "   no SDK conformances table at %s\n", argv[i]);
		}
		else if (!strcmp(argv[i], "--standins") && i + 1 < argc) standinfile = argv[++i];
		else if (!strcmp(argv[i], "--imports") && i + 1 < argc) importsfile = argv[++i];
		else if (!strcmp(argv[i], "--overrides") && i + 1 < argc) overridesfile = argv[++i];
	}

	// The tweak ships a pack of forwards and stand-ins: real implementations, compiled, the same
	// for every app on this OS pair. Anything it already answers must be left alone -- a stub
	// here would shadow a working forward, which is how a layer makes an app worse rather than
	// better. Which symbols those are is a question for the pack, not a list to carry.
	if (pack) {
		pack_handle = dlopen(pack, RTLD_LAZY | RTLD_LOCAL);
		if (!pack_handle) { fprintf(stderr, "pack %s: %s\n", pack, dlerror()); return 1; }
		// The pack's path as dyld records it -- through /var/jb's symlink, the preboot path --
		// which is what dladdr will name it by when the bind checks a forwarder's target at load.
		for (uint32_t k = 0; k < _dyld_image_count() && !pack_image; k++) {
			const char *name = _dyld_get_image_name(k);
			void *same = name ? dlopen(name, RTLD_NOLOAD | RTLD_LAZY) : NULL;
			if (!same) continue;
			if (same == pack_handle) pack_image = strdup(name);
			dlclose(same);
		}
		phase("pack dlopen");
	}

	// Sorted, so a gap symbol is looked up by bisection.
	char **suppressed = NULL;
	unsigned n_suppressed = 0;
	if (suppressfile) {
		FILE *sf = fopen(suppressfile, "r");
		if (!sf) { perror(suppressfile); return 1; }
		char sl[8192];
		unsigned scap = 0;
		while (fgets(sl, sizeof sl, sf)) {
			sl[strcspn(sl, "\r\n \t")] = 0;
			if (!*sl || *sl == '#') continue;
			if (n_suppressed == scap) {
				scap = scap ? scap * 2 : 64;
				suppressed = realloc(suppressed, scap * sizeof *suppressed);
			}
			suppressed[n_suppressed++] = strdup(sl);
		}
		fclose(sf);
		qsort(suppressed, n_suppressed, sizeof *suppressed, cmp_str);
	}

	char line[8192];
	while (fgets(line, sizeof line, stdin)) {
		char *e = line + strlen(line);
		while (e > line && (e[-1] == '\n' || e[-1] == '\r' || e[-1] == ' ')) *--e = 0;
		if (!*line) continue;
		unsigned at = add_sym(line);
		struct sym *s = &syms[at];
		s->kind = stub_classify(line);
		if (skip_standins && s->kind == K_DATA && any_ends(line, STANDIN_SUF))
			s->kind = K_SKIP;
	}
	// What dlsym on the pack's handle could find: what any image loaded now exports. Read with
	// the pack and its libraries loaded and the app's not yet, it took 0.06 s on the phone, the
	// cost of some 130 dlsyms.
	struct export_set loaded = {0};
	int filtered = pack_handle && export_set_of(&loaded, NULL);
	// The pack's conformance anchors, which sit among its stubs but are its answer.
	int (*anchor)(const void *) = pack_handle ? (int (*)(const void *))dlsym(pack_handle,
	                                                    "oslift_conformance_anchor") : NULL;
	for (unsigned i = 0; pack_handle && i < nsyms; i++) {
		struct sym *s = &syms[i];
		const char *name = s->name;
		// K_OBJC is asked about too: the pack builds real classes for the ones an app references
		// strongly, and those are the pack's to answer. So is K_NULL: the layer leaves a
		// requirement or associated type descriptor undefined either way, and dyld binds one the
		// pack defines to the pack's, so the report names the pack rather than null, and the units
		// that read associated types and build conformances see the descriptor as the pack's.
		//
		// A symbol the pack only stubs is not answered by it, and is written here instead: this
		// knows its return type from the phone's demangler, and the layer is ahead of the pack in
		// dyld's flat search, so its answer is the one the app gets.
		void *in_pack = !filtered || export_set_has(&loaded, name)
		                    ? dlsym(pack_handle, name[0] == '_' ? name + 1 : name) : NULL;
		const char *key = name;
		if (in_pack && n_suppressed &&
		    bsearch(&key, suppressed, n_suppressed, sizeof *suppressed, cmp_str)) {
			in_pack = NULL;
			stats.n_suppress_hit++;
		}
		if (in_pack && pack_stub(in_pack) && !(anchor && anchor(in_pack))) stats.n_pack_stubs++;
		else if (in_pack) s->kind = K_SKIP;
	}
	free(loaded.slot);
	// An empty gap is an answer, not an error: an app can ask for a newer OS and import nothing this
	// one lacks, and its empty layer is cached like any other rather than built at every launch.
	phase("gap + provided-by");

	// dlsym only answers for images the process has loaded, so an alias target in UIKit is
	// invisible until UIKit is open. The list is the one the gap was computed against.
	if (libsfile) {
		FILE *lf = fopen(libsfile, "r");
		char lb[4096];
		unsigned opened = 0;
		while (lf && fgets(lb, sizeof lb, lf)) {
			char *e = lb + strlen(lb);
			while (e > lb && (e[-1] == '\n' || e[-1] == '\r')) *--e = 0;
			if (*lb && dlopen(lb, RTLD_LAZY | RTLD_GLOBAL)) {
				opened++;
				if (n_app_libs == app_libs_cap) {
					app_libs_cap = app_libs_cap ? app_libs_cap * 2 : 256;
					app_libs = realloc(app_libs, app_libs_cap * sizeof *app_libs);
				}
				app_libs[n_app_libs++] = strdup(lb);
			}
		}
		if (lf) fclose(lf);
		fprintf(stderr, "   opened %u librar%s to resolve alias targets\n",
		        opened, opened == 1 ? "y" : "ies");
		phase("libs dlopen");
	}

	// What each symbol becomes, unit by unit. The order is the answer's: a symbol keeps the first
	// definition that claims it, and each step only takes what the steps before it left as a
	// fallback -- a zero word, a stub, an async record.
	if (!alias_plan_tables(aliasfiles, aliasrenamed, n_aliasfiles)) return 1;
	// The demangler is loaded here, for const_spelling's comparison and the forwarders' signatures
	// below.
	load_demangler();
	match_prepare();
	alias_plan_rewrites();
	fwd_plan();
	// Ahead of the stand-ins, so a type the SDK renamed is this OS's rather than one written here.
	equiv_plan_aliases();

	// No step answers an ObjC class (K_OBJC), and it is NOT re-exported onto NSObject. The symbol's
	// address *is* the class object, so there is no slot an allocated class could be written into,
	// and aliasing it to NSObject does make the symbol resolve -- which is exactly the damage.
	//
	// An app references one of these weakly when it is availability-gated: it tests the class for
	// nil and takes a fallback path when the OS is too old. nil is therefore the *correct* answer,
	// and the one the app was compiled to handle. Aliasing to NSObject makes the test succeed and
	// sends the app down a path this OS cannot support, where the first message kills it:
	//
	//     +[NSObject feedbackGeneratorForView:]: unrecognized selector sent to class
	//     *** Terminating app due to uncaught exception 'NSInvalidArgumentException'
	//
	// The forwarding net in objc_standins.x does not save it. That net covers the classes the pack
	// *builds*, by name, and a class aliased to NSObject resolves by name to NSObject, which the
	// pack refuses to install methods on -- rightly, since that would give the selector to every
	// object in the process. A class method has no instance to forward from either.
	//
	// A class the app references strongly has to be defined by something or the image will not
	// load, and that something is the pack, which builds a real class with methods; those are
	// skipped above. So the layer leaves every class alone, and --objc-classes changes nothing.
	(void)objc_alias;

	if (protocols_on) proto_plan();
	// A retain or release this OS has under another register, and a C variable, which no name
	// says is not a function, before the stubs are given returns.
	regform_plan();
	cvar_plan();
	stub_plan_async();
	stub_plan_returns();
	phase("aliases + protos");
	if (!standin_plan(derive_standins, dumpstandins, standinfile)) return 1;
	standin_plan_accessors();
	// From here a stand-in's type is one every caller passes by address, which the register counts
	// of the opaque members below take into account.
	abirewrite_indirect_type = standin_type;
	equiv_plan();
	// Once it is settled which enums the layer writes: their case symbols' tags.
	enumtag_plan();
	// An older function of this OS's before a value built field by field: it is what the OS does.
	// The app's imports say which of its parameters' types it passes by address.
	stub_read_imports(importsfile);
	drop_plan();
	construct_plan();
	stub_plan_standin_returns();
	// After the stand-ins and the pack's types: a result neither answers, built from its metadata
	// where the app's imports say it comes back through x8.
	stub_plan_built_returns(importsfile);
	opaque_plan();
	donor_plan();
	phase("opaque donors");
	// After every step that gives a value of the declared result: a function that throws and has
	// none left throws, sync or async.
	throw_plan();
	phase("throws");
	// The SDK's conformances of the stand-ins planned above that the app does not import, as gap
	// symbols of the layer's own for conform_plan.
	conform_plan_sdk();
	phase("sdk conformances");
	conform_plan();
	phase("conformances");
	// Last: it adds re-exports for imports outside the gap, which no step above should see.
	alias_plan_protect(importsfile, overridesfile);
	phase("imports kept");

	// Conformance descriptors answered with a zero word are counted apart from the other data
	// stubs. They are not inert: the app loads the descriptor out of its __got and calls
	// swift_getWitnessTable on it, and a descriptor of zeros means kind "witness table" with a
	// relative pointer of zero, so the table is null and the first protocol call through it
	// branches to a small address with nothing in the log. A zero here is a promise that breaks
	// on use, so it belongs in the report rather than inside a data-stub total.
	unsigned n_conf_zero = 0;
	unsigned n_code = 0, n_data = 0, n_tu = 0, n_null = 0, n_objc = 0, n_skip = 0;
	for (unsigned i = 0; i < nsyms; i++) {
		const struct kind *k = syms[i].kind;
		if (k == K_CODE) n_code++;
		else if (k == K_DATA) { n_data++; n_conf_zero += ends(syms[i].name, "Mc"); }
		else if (k == K_TU) n_tu++;
		else if (k == K_NULL) n_null++;
		else if (k == K_OBJC) n_objc++;
		else if (k == K_SKIP) n_skip += !syms[i].sdk_added;
	}

	struct written w;
	if (layout_write(&w)) return 1;
	phase("emit + sign");

	FILE *f = fopen(out, "wb");
	if (!f) { perror("open"); return 1; }
	fwrite(buf, 1, len, f);
	fclose(f);
	phase("write");

	// The cdhash goes to a file rather than to stdout: it has to reach the jailbreak's dynamic
	// trustcache, which is rebuilt every boot, and whoever does that should not have to parse a
	// report to find it.
	if (cdhashout) {
		FILE *c = fopen(cdhashout, "w");
		if (!c) { perror(cdhashout); return 1; }
		fprintf(c, "%s\n", w.cdhash);
		fclose(c);
	}
	printf("signed, cdhash %s\n", w.cdhash);

	if (objcout) {
		FILE *o = fopen(objcout, "w");
		for (unsigned i = 0; i < nsyms; i++)
			if (syms[i].kind == K_OBJC) fprintf(o, "%s\n", syms[i].name);
		fclose(o);
	}
	if (nullout) {
		FILE *o = fopen(nullout, "w");
		for (unsigned i = 0; i < nsyms; i++)
			if (syms[i].kind == K_NULL) fprintf(o, "%s\n", syms[i].name);
		fclose(o);
	}
	if (reportout && !write_report(reportout)) return 1;
	if (reportout) phase("report");

	const struct stats *st = &stats;
	fprintf(stderr, "%s: %zu bytes  exported %u  (code %u, data %u, async ptr %u)\n",
	        out, len, w.exported, n_code, n_data, n_tu);
	fprintf(stderr, "   left undefined on purpose: %u null, %u objc (class pairs at runtime)%s",
	        n_null, n_objc, n_skip ? ",\n" : "\n");
	if (n_skip)
		fprintf(stderr, "      %u stand-in records handed to whatever is behind this layer\n",
		        n_skip);
	fprintf(stderr, "   async entry points paired: %u, %u answered elsewhere given an abort stub here"
	                "   trie %zu bytes\n", st->n_async, st->n_orphan, w.trie_len);
	if (st->n_opaques || st->n_opaque_fn)
		fprintf(stderr, "   opaque results answered with self: %u descriptor(s), %u of them a "
		        "type's own, %u member(s)\n", st->n_opaques, st->n_opaque_typed, st->n_opaque_fn);
	if (st->n_donors || st->n_donor_none || st->n_donor_unread)
		fprintf(stderr, "   opaque results answered by a donor of the same signature: %u; %u with "
		        "none on this OS, %u whose signature its name does not give; %u donor(s) "
		        "passed over for a generic context, %u for what their result conforms to\n",
		        st->n_donors, st->n_donor_none, st->n_donor_unread, st->n_donor_unfit,
		        st->n_donor_wrong);
	if (st->n_conforms)
		fprintf(stderr, "   stand-in conformances witnessed by a neutral type: %u\n",
		        st->n_conforms);
	if (st->n_conform_synth)
		fprintf(stderr, "      %u of them by a table built from the protocol's requirements\n",
		        st->n_conform_synth);
	if (st->n_conform_built || st->n_conform_inferred)
		fprintf(stderr, "      %u result(s) built through x8, %u associated type(s) read off the "
		        "type's own members\n", st->n_conform_built, st->n_conform_inferred);
	if (st->n_opaque_concrete)
		fprintf(stderr, "   opaque results answered by an older sibling's concrete type: %u\n",
		        st->n_opaque_concrete);
	if (st->n_drop)
		fprintf(stderr, "   forwarded to this OS's function without an added Optional: %u\n",
		        st->n_drop);
	if (st->n_insert)
		fprintf(stderr, "   forwarded to this OS's function with a parameter it requires: %u\n",
		        st->n_insert);
	if (st->n_construct)
		fprintf(stderr, "   initialisers built memberwise from this OS's fields: %u\n",
		        st->n_construct);
	if (st->n_equivalent || st->n_equiv_types)
		fprintf(stderr, "   answered under this OS's names: %u alias(es), %u equivalent type(s)\n",
		        st->n_equivalent, st->n_equiv_types);
	if (st->n_standin_ret)
		fprintf(stderr, "   stubs returning a stand-in, which has nothing to write: %u\n",
		        st->n_standin_ret);
	if (st->n_built)
		fprintf(stderr, "   stubs whose result the pack builds from the type's metadata: %u\n",
		        st->n_built);
	if (st->n_throw || st->n_throw_orphans || st->n_throw_refused)
		fprintf(stderr, "   stubs that throw a CancellationError: %u, %u of them async and %u in place "
		        "of a typed value, and %u orphaned async function pointers; %u that throw left as "
		        "they were\n", st->n_throw, st->n_throw_async, st->n_throw_over_typed,
		        st->n_throw_orphans, st->n_throw_refused);
	fprintf(stderr, "   stubs returning a value of their declared type: %u of %u, %u of them async"
	                " of %u\n", st->n_typed, n_code, st->n_async_typed, st->n_async);
	if (st->n_pack_stubs)
		fprintf(stderr, "   answered here rather than by the pack's own stub: %u\n",
		        st->n_pack_stubs);
	if (st->n_standin || st->n_generic || st->n_class || st->standin_class || st->standin_pack)
		fprintf(stderr, "   stand-ins written: %u plain + %u generic + %u class, "
		        "%u bind slot(s); %u generic class and %u pack left to the pack\n",
		        st->n_standin, st->n_generic, st->n_class, n_binds, st->standin_class,
		        st->standin_pack);
	if (st->n_protected)
		fprintf(stderr, "   imports this OS has and the pack defines, kept on this OS's own: %u\n",
		        st->n_protected);
	if (st->n_generic_reqs || st->n_generic_unknown)
		fprintf(stderr, "   generic stand-ins declaring the SDK's requirements: %u; "
		        "%u left without them\n", st->n_generic_reqs, st->n_generic_unknown);
	if (st->n_frozen || st->n_frozen_refused)
		fprintf(stderr, "   frozen stand-ins laid out from the SDK's table: %u, %u of them enums; "
		        "%u rows that did not fit their stand-in left at size 0\n", st->n_frozen,
		        st->n_frozen_enum, st->n_frozen_refused);
	if (derive_standins)
		fprintf(stderr, "   shapes derived here: %u measured, %u whose arity nothing spells out\n",
		        st->n_standin + st->n_generic + st->n_class + st->standin_class + st->standin_pack,
		        st->n_unmeasured);
	if (st->n_proto)
		fprintf(stderr, "   protocols synthesised: %u with %u requirement(s) promoted\n",
		        st->n_proto, st->n_proto_req);
	if (n_conf_zero)
		fprintf(stderr, "   conformance descriptors answered with a zero word: %u -- each one is "
		        "a null witness table on use, not an inert stub\n", n_conf_zero);
	if (n_objc)
		fprintf(stderr, "   ObjC classes left nil (the answer an availability check wants): %u\n",
		        n_objc);
	if (st->n_alias || st->alias_absent)
		fprintf(stderr, "   re-exported to this OS: %u alias(es) across %u librar%s%s\n",
		        st->n_alias, n_alias_libs, n_alias_libs == 1 ? "y" : "ies",
		        st->alias_absent ? " (some targets absent)" : "");
	if (st->n_shuffle || st->n_rotate || st->n_fwd_alias || st->n_fwd_refused)
		fprintf(stderr, "   forwarders written: %u shuffle, %u rotate; %u symbol(s) aliased with "
		        "nothing to move; %u candidate(s) left as they were\n",
		        st->n_shuffle, st->n_rotate, st->n_fwd_alias, st->n_fwd_refused);
	if (suppressfile)
		fprintf(stderr, "   answered here although the pack does: %u of the %u --suppress names\n",
		        st->n_suppress_hit, n_suppressed);
	phase_total();
	return 0;
}

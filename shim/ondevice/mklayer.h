// What the layer writer's files share: the gap's symbols, the kinds of definition one can get, and
// the two halves every record is written in -- placed, then emitted.
//
// The writer is split by what it writes. mklayer.c reads the gap and decides, in a fixed order,
// what each symbol becomes. Each unit owns one family of kinds: which gap symbols it claims, where
// its records go, their bytes, the binds they need filled and what the report calls them --
//
//   mklayer_stubs.c     code stubs, typed defaults, async records, zero words, the shared tails
//   mklayer_alias.c     re-exports: the --alias tables and the names rewritten to this OS's
//   mklayer_forward.c   forwarders that shuffle or rotate argument registers
//   mklayer_standin.c   stand-in nominal types, plain, class and generic, and their accessors
//   mklayer_proto.c     protocol descriptors
//   mklayer_opaque.c    opaque result types answered with self, or with the concrete type an
//                       older sibling returns
//   mklayer_donor.c     opaque result types re-exported to a donor of the same signature and
//                       the same protocols
//   mklayer_conform.c   stand-in conformances: a neutral type's witness table, one built from the
//                       protocol's requirements, or the other type's for a generic equivalent
//   mklayer_construct.c initialisers of an OS type built field by field from its metadata
//   mklayer_equiv.c     types and members this OS has under the names the SDK's renames and
//                       equivalences give them
//   mklayer_drop.c      forwarders to the function this OS has without an added Optional, or with
//                       a parameter it requires put in
//   mklayer_regform.c   register forms of retain and release, onto their base functions
//   mklayer_cvar.c      the C and Objective-C global variables the SDK adds, as data
//   mklayer_throw.c     missing functions that throw: a stub that throws a CancellationError
//
// The units that answer by meaning -- the last three, and the opaque and conformance units -- read
// a gap symbol in this OS's names through mklayer_match.c. mklayer_layout.c holds the map of the
// file, the order every unit's pieces are laid out in, and checks each record is emitted at the
// address and size it was placed with; mklayer_macho.c is the Mach-O around them, and
// mklayer_arm64.h the instructions.
//
// Adding a kind is a unit: its struct kind, a plan step main() calls in order, a piece in the map
// for each section it writes into, and its report word in write_report()'s order. Whatever it
// reserves in place() it has to write in emit(), byte for byte and bind for bind, or the build
// stops and says which piece and where.
#ifndef OSLIFT_MKLAYER_H
#define OSLIFT_MKLAYER_H

#include "codesign.h"
#include "../layer_plan.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define PAGE 0x4000u
#define ASYNC_CONTEXT_SIZE 256

// ---- what a symbol is ----

struct sym;

// A generic stand-in's requirement that adds a key argument: which parameter, conforming to which
// protocol (an index into the stand-in unit's protocol slots).
struct keyreq { unsigned param, proto; };

// Where a record's address is: the sections of the file, in file order.
enum sect { IN_NONE, IN_TEXT, IN_CONST, IN_CSTRING, IN_PROTO, IN_DATA, N_SECTS };

enum export_as {
	EXPORT_NONE,            // left undefined, or handed to whatever is behind the layer
	EXPORT_ADDR,            // an address in this image, with an nlist entry
	EXPORT_REEXPORT,        // "this symbol is that symbol in library N", resolved by dyld at load
};

// Everything outside a kind's own unit needs to know about it. Defined in the unit, so a kind is
// one object rather than an enum value and a row in several switches.
struct kind {
	const char *name;
	enum export_as export;
	enum sect sect;          // where its address is, for its nlist entry
	// Whether its code puts its own name in x0 before reaching a reporter, so the stub names hold
	// it. NULL for a kind that never does.
	int (*names_itself)(const struct sym *);
	// Whether a record of it names the layer's module descriptor as its parent.
	int needs_module;
	// The report's word for what became of the symbol, and its hazard, if any.
	const char *(*outcome)(const struct sym *, const char **hazard);
	// More of the report's line for it, or NULL.
	void (*report)(FILE *, const struct sym *);
};

// names_itself for a kind whose every symbol starts on a stub that names it.
static inline int always_names_itself(const struct sym *s) {
	(void)s;
	return 1;
}

// What a plain code stub returns, in register terms. The typed ones (RET_ZERO through RET_MODIFY)
// are a value of the declared type; the rest return a zero word and are reported as hazards,
// because the caller will read something the stub did not write. The classes up to RET_REGS are
// set by a shared tail once the reporter has returned, RET_WORDS and RET_REGS from what their stub
// hands the tail; the four after them write nothing in a tail, and the last three do their work in
// the stub itself or in the pack's helper it hands the result to. RET_MODIFY is a coroutine of its
// own, a stub and a tail that yield and a continuation that takes the value back.
enum ret {
	RET_NONE,           // not a Swift function this could read a type from (a C function)
	RET_ZERO,           // void, an integer, a Bool, a pointer, or nil of an Optional of a class
	                    // reference, an Array, a Dictionary or a Set: x0 = 0
	RET_FLOAT,          // Double, Float, CGFloat, and up to four of them -- CGRect, EdgeInsets --
	                    // returned in v0-v3: all four zero
	RET_STRING,         // String: the empty string's two words
	RET_EMPTY_ARRAY,    // Array: the runtime's empty-array singleton
	RET_EMPTY_DICT,     // Dictionary: its empty singleton
	RET_EMPTY_SET,      // Set: its empty singleton
	RET_ZERO_PAIR,      // two words of zero: Int128, UInt128, and String? as nil
	RET_NIL_TAGGED,     // nil of an Optional whose payload fills x0, its tag the low bit of x1:
	                    // Int?, Double?, CGFloat? -- x0 = 0, x1 = 1
	RET_NIL_BYTE,       // nil of an Optional whose payload is one byte with spare values: Bool?,
	                    // or a two-case enum's -- w0 = 2, the first value past the cases
	RET_NIL_PAIR,       // nil of an Optional whose payload fills x0 and x1, its tag the low bit
	                    // of x2: Int128?, UInt128? -- x0 = x1 = 0, w2 = 1
	RET_ZERO_SCALARS,   // a frozen type this OS lacks, of plain data in up to four registers,
	                    // integer or floating-point ones: x0-x3 and v0-v3 zero -- Span, UTF8Span
	RET_SELF,           // a class's non-allocating initialiser (fc), which a subclass's
	                    // super.init calls with self in x20 and gets the same self back: x0 = x20;
	                    // its destroying deinit (Cfd) likewise, which a subclass's deinit calls
	RET_TRUE,           // == of two values of a stand-in with no storage, which has one value:
	                    // w0 = 1
	RET_TEXT,           // SwiftUI.Text, four registers: Text(verbatim: "") -- the empty string's
	                    // two words, the verbatim case's tag 0 and no modifiers, the empty array
	RET_WORDS,          // ret_words in x0-x2, which the stub names: nil of an Optional whose tag
	                    // is a bit past its payload -- UInt32? as 1 << 32 -- or in its spare bits
	                    // -- Data? as x1 = 0xf000000000000000
	RET_REGS,           // ret_words in x0-x3 and v0-v3 zero: nil of an Optional whose payload of
	                    // 24 to 31 bytes leaves its tag in x3 -- CMTime? as x3 = 1
	RET_STANDIN,        // a type with no storage -- a stand-in this layer writes, or a struct
	                    // whose descriptor declares no stored properties: nothing to write
	RET_ZERO_BYTES,     // a value the stub writes through the caller's result pointer before it
	                    // names itself: ret_bytes zero bytes, then ret_tag at ret_tag_at where it
	                    // is not zero -- nil of an Optional of a stand-in, or a frozen type of
	                    // plain data too big for registers
	RET_KEY_DEFAULT,    // K.Value of a lookup by a key type K whose protocol requires a static
	                    // defaultValue: K's own witness, called from the stub
	RET_BUILT,          // a type the app reaches through its accessor, so returned through x8, or
	                    // a class stand-in: built from the type's metadata by the pack's
	                    // oslift_default_value, which the stub hands x8 and its plan -- or for
	                    // an async entry x0
	RET_INIT,           // a resilient struct this OS has whose init() it exports, returned through
	                    // x8: the stub reports and tail-calls that init through a bind slot
	                    // (ret_init), so the caller gets T() -- AttributedString(), IndexSet()
	RET_RECEIVER,       // a method of a value type returning a value of its own type -- a format
	                    // style's notation(_:), an accessibility modifier on ModifiedContent --
	                    // the receiver as it is: the pack's oslift_copy_self copies self (x20)
	                    // into x8 by the type's own witness, its metadata the register after the
	                    // formal parameters for a generic type (ret_self_md), or its accessor's
	                    // (ret_accessor, bound into ret_plan_at) for another
	RET_OWN_NAME,       // an imported string type -- NSNotificationName, NSAttributedStringKey,
	                    // a struct of one NSString -- a constant CFString holding the stub's own
	                    // name, as a C string constant of the SDK's is (mklayer_cvar.c): a name
	                    // nothing posts or reads, where a null one is every notification
	RET_MODIFY,         // a modify coroutine: it yields the caller's own buffer holding ret_words,
	                    // a value of the property's type of the class ret_inner, and resumes on a
	                    // continuation that releases what the caller left there (ret_release)
	RET_INDIRECT,       // a generic or opaque result, written through x8, which a stub never does
	RET_METADATA,       // a metadata accessor: a null metadata pointer is a crash on first use
	RET_UNKNOWN,        // a Swift type this cannot size
};

// Whether a stub returning `r` gives the caller a value of the declared type.
static inline int typed_ret(enum ret r) {
	return r >= RET_ZERO && r <= RET_MODIFY;
}

// What a modify coroutine's continuation releases of the value in the caller's buffer, which the
// caller may have replaced: nothing for plain data, the word a String, an Array, a Dictionary or a
// Set keeps its storage in -- a bridge object -- or an Optional class reference.
enum release {
	RELEASE_NONE,
	RELEASE_BRIDGE_0,   // swift_bridgeObjectRelease of the first word: the collections
	RELEASE_BRIDGE_1,   // of the second: String, String?, Character?, an Optional closure's context
	RELEASE_OBJECT_0,   // swift_unknownObjectRelease of the first: an Optional class reference
	N_RELEASES,
};

enum fwd { FWD_SHUFFLE = 1, FWD_ROTATE };

struct sym {
	char *name;
	const struct kind *kind;
	uint64_t addr;
	uint64_t name_at;       // a stub that names itself: its name in __cstring
	int async_entry;        // a code stub whose Tu record is also in the gap
	int orphan;             // K_TU: its entry is answered elsewhere, so it gets an abort stub here
	int throws;             // K_TU: its function throws, and the record leads to a stub that
	                        // throws -- its entry's, or for an orphan its own (mklayer_throw.c)
	enum ret ret;           // K_CODE: what the stub gives back, from the demangled type
	uint32_t ret_bytes;     // RET_ZERO_BYTES: how many zero bytes it writes through the result
	uint32_t ret_tag_at;    //   pointer, and where the one byte ret_tag goes after them, if
	uint32_t ret_tag;       //   ret_tag is not zero
	uint32_t ret_witness;   // RET_KEY_DEFAULT: defaultValue's getter's offset in K's witness table
	uint64_t ret_words[4];  // RET_WORDS: x0, x1 and x2, each one movz; RET_REGS: x0-x3; RET_MODIFY:
	                        //   the value's four words in the buffer, the first the empty
	                        //   singleton of ret_inner's collection where that is an empty one
	enum ret ret_inner;     // RET_MODIFY: what a getter of the property's type would give
	enum release ret_release; // RET_MODIFY: what its continuation releases
	uint32_t ret_how;       // RET_BUILT: what the pack's helper builds (enum oslift_default_how),
	uint32_t ret_flags;     //   the plan's flags, the descriptor it binds -- by name, or where
	const char *ret_type;   //   that is NULL the class stand-in syms[ret_standin]'s own address
	unsigned ret_standin;   //   in the layer -- and where the plan is; RET_INIT: the type's
	uint64_t ret_plan_at;   //   descriptor and the init's slot
	const char *ret_accessor; // RET_RECEIVER: a type's metadata accessor, as this OS exports it,
	int ret_self_md;        //   or -1 where Self's metadata is passed in x<ret_self_md>
	const char *ret_init;   // RET_INIT: the init() it tail-calls, as this OS exports it, or the
	uint8_t ret_literal;    //   type's own literal initialiser, whose argument -- LIT_* in
	                        //   mklayer_stubs.c -- the stub puts in first
	int synthetic;          // added here, not the app's: left out of the report
	int sdk_added;          // a conformance of a stand-in's the SDK declares and the app does not
	                        // import (conform_plan_sdk): reported apart where it is built, and
	                        // not written where it is not
	unsigned standin;       // K_ACCESSOR, K_STANDIN_METADATA: the index of the stand-in whose
	                        // metadata it returns, or is
	const char *target;     // K_ALIAS: the name this OS has; K_OPAQUE_DONOR: the donor's; K_FWD:
	                        // the entry point it reaches
	unsigned ordinal;       // K_ALIAS, K_OPAQUE_DONOR: which library it lives in
	int edited;             // K_ALIAS: the target is not a table's own row but a rewritten name,
	                        // a family's rename or found by meaning
	int alias_via;          // K_ALIAS: ALIAS_VIA_* when found by meaning (mklayer_equiv.c, _opaque)
	const char *type_name;  // a stand-in or K_PROTO: the name its descriptor carries
	uint64_t md_addr;       // K_STANDIN, K_STANDIN_CLASS: its metadata, for the N and Ma spellings
	char nominal;           // a stand-in: 'V' struct, 'O' enum or 'C' class, from the mangling
	unsigned nreqs;         // K_PROTO: how many requirements
	unsigned *reqs;         // K_PROTO: indices of the requirement symbols, in order
	unsigned nmissed;       // K_PROTO: requirement symbols that spell the protocol without starting
	                        // with it and are not its associated types (proto_plan), for the log
	unsigned params;        // K_STANDIN_GENERIC: generic parameter count; K_STANDIN_CLASS: the
	                        // SDK's, for a generic class written as its descriptor alone
	char is_pack;           // K_STANDIN_GENERIC: its last parameter is a pack (`each A`)
	unsigned nkeyreqs;      // K_STANDIN_GENERIC: requirements that take a key argument, a witness
	struct keyreq *keyreqs; //   table each, in the signature's order (mklayer_standin.c)
	const char *req_hazard; // K_STANDIN_GENERIC: why its requirements are not declared, or NULL
	const struct match_generic *equivalent; // K_STANDIN_GENERIC: the type of this OS it is, whose
	                        // metadata its access function returns (mklayer_equiv.c)
	uint64_t tramp_addr;    // K_STANDIN_GENERIC: its instantiation function in __TEXT; K_FWD,
	                        // K_CONSTRUCT, K_DROP, K_REGFORM and an orphaned K_TU: the stub that
	                        // names it
	uint64_t accessor_addr; // K_STANDIN, K_STANDIN_GENERIC: its metadata access function in __TEXT
	uint64_t pattern_addr;  // K_STANDIN_GENERIC: the 16-byte metadata pattern
	uint64_t cache_addr;    // K_STANDIN_GENERIC: the 128-byte instantiation cache
	unsigned char *frozen;  // K_STANDIN, K_STANDIN_GENERIC: its frozen field table, or NULL
	uint32_t frozen_len;    //   (shim/frozen_layout.h, encoded from frozen-layouts.txt), its
	uint32_t frozen_fields; //   length, the fields its field offset vector holds and, for an
	uint32_t frozen_cases;  //   enum without payloads, its cases
	uint64_t frozen_at;     //   where the table is in __DATA
	uint64_t complete_addr; // K_STANDIN_GENERIC with a table: its completion trampoline
	enum fwd fwd;           // K_FWD: shuffle or rotate; its target is `target`
	int fwd_first;          // K_FWD: the isolated parameter's first register, or the error buffer's
	int fwd_count;          // K_FWD shuffle: how many registers after it move down by two
	const char *fwd_lib;    // K_FWD: where dladdr found the target, which the bind checks again
	uint64_t unit_addr;     // K_FWD: its FWD_UNIT in __DATA
	unsigned entry;         // K_FWD_TU: the index of its K_FWD; K_TU, not orphaned: of its stub;
	                        // K_CONFORM, K_CONFORM_WP: of its record in the conformance unit;
	                        // K_OPAQUE, K_OPAQUE_FN: of its descriptor, or for a member the app
	                        // calls without one of itself, in the opaque unit; K_CONSTRUCT: of its
	                        // plan; K_EQUIV: of its equivalence; K_DROP: of its forwarder;
	                        // K_REGFORM: of its form; K_ENUM_TAG: the case's tag
	int hidden;             // added for the layer's own use and not exported (a K_FWD whose Tu
	                        // record's entry is not in the gap)
};

extern struct sym *syms;
extern unsigned nsyms;

// How an alias was found when it is not a table row or a spelling rewrite.
#define ALIAS_VIA_EQUIVALENT 1  // the same text once the SDK's renames and equivalences are applied
#define ALIAS_VIA_CONCRETE   2  // the older sibling returning a concrete type where this is opaque

// mklayer_stubs.c
extern const struct kind kind_code, kind_data, kind_tu, kind_null, kind_objc, kind_skip;
#define K_CODE (&kind_code)
#define K_DATA (&kind_data)
#define K_TU   (&kind_tu)
#define K_NULL (&kind_null)
#define K_OBJC (&kind_objc)
#define K_SKIP (&kind_skip)
// mklayer_alias.c
extern const struct kind kind_alias;
#define K_ALIAS (&kind_alias)
// mklayer_forward.c
extern const struct kind kind_fwd, kind_fwd_tu;
#define K_FWD    (&kind_fwd)
#define K_FWD_TU (&kind_fwd_tu)
// mklayer_standin.c
extern const struct kind kind_standin, kind_standin_generic, kind_standin_class, kind_accessor,
                         kind_standin_metadata;
#define K_STANDIN          (&kind_standin)
#define K_STANDIN_GENERIC  (&kind_standin_generic)
#define K_STANDIN_CLASS    (&kind_standin_class)
#define K_ACCESSOR         (&kind_accessor)
#define K_STANDIN_METADATA (&kind_standin_metadata)
// mklayer_proto.c
extern const struct kind kind_proto, kind_proto_req, kind_proto_tl;
#define K_PROTO     (&kind_proto)
#define K_PROTO_REQ (&kind_proto_req)
#define K_PROTO_TL  (&kind_proto_tl)
// mklayer_opaque.c
extern const struct kind kind_opaque, kind_opaque_fn;
#define K_OPAQUE    (&kind_opaque)
#define K_OPAQUE_FN (&kind_opaque_fn)
// mklayer_donor.c
extern const struct kind kind_opaque_donor;
#define K_OPAQUE_DONOR (&kind_opaque_donor)
// mklayer_conform.c
extern const struct kind kind_conform, kind_conform_wp;
#define K_CONFORM    (&kind_conform)
#define K_CONFORM_WP (&kind_conform_wp)
// mklayer_construct.c
extern const struct kind kind_construct;
#define K_CONSTRUCT (&kind_construct)
// mklayer_equiv.c
extern const struct kind kind_equiv;
#define K_EQUIV (&kind_equiv)
// mklayer_drop.c
extern const struct kind kind_drop;
#define K_DROP (&kind_drop)
// mklayer_regform.c
extern const struct kind kind_regform;
#define K_REGFORM (&kind_regform)
// mklayer_cvar.c
extern const struct kind kind_cvar;
#define K_CVAR (&kind_cvar)
// mklayer_throw.c
extern const struct kind kind_throw;
#define K_THROW (&kind_throw)
// mklayer_enumtag.c
extern const struct kind kind_enum_tag;
#define K_ENUM_TAG (&kind_enum_tag)

// What a rewrite may replace: a definition that only keeps the image loading.
static inline int fallback_kind(const struct kind *k) {
	return k == K_CODE || k == K_DATA || k == K_TU;
}

// ---- the gap and the OS it is read against (mklayer.c) ----

int ends(const char *s, const char *suf);
int any_ends(const char *s, const char **list);

// FNV-1a, which every table of names here hashes with; a byte at a time, so a prefix's hash is a
// step on from the one before it.
#define FNV_BASIS 0xcbf29ce484222325ull
static inline uint64_t fnv_step(uint64_t h, char c) {
	return (h ^ (unsigned char)c) * 0x100000001b3ull;
}
static inline uint64_t fnv_bytes(const char *s, size_t n) {
	uint64_t h = FNV_BASIS;
	while (n--) h = fnv_step(h, *s++);
	return h;
}

// The first symbol of that name, or -1; add_sym keeps the names it looks in up to date, and a
// unit that removes or moves symbols calls reindex_syms() after.
int find_sym(const char *name);
unsigned add_sym(const char *name);
void reindex_syms(void);
// Counts the reindexes, so a table of indices into syms knows when to read them again: a unit that
// moves symbols calls reindex_syms(), and so does add_sym when the names outgrow their hash.
extern unsigned syms_epoch;
// Every symbol's index, in name order, malloc'd.
unsigned *syms_by_name(void);

// Strings to pointers, for a cache a gap of the whole SDK fills with thousands of keys. The slot
// for the `len` bytes at `key`, made empty (*fresh set) the first time they are asked for.
struct strmap {
	struct strmap_slot { char *key; void *value; } *slot;
	size_t slots, n;
};
void **strmap_slot(struct strmap *m, const char *key, size_t len, int *fresh);
// Empties the map, its keys freed; the values are the caller's to free first.
void strmap_clear(struct strmap *m);

int load_demangler(void);
char *demangle_one(const char *sym);
char *demangle_sym(const char *sym);

// Names loaded images export, as 64-bit hashes, so that dlsym is asked only about a name some image
// it searches exports (mklayer.c). export_set_of reads every loaded image's exports, or with an
// image's name that image's alone, and returns 0 where it could not read them all.
struct export_set {
	uint64_t *slot;         // a name's hash with the low bit set; 0 is an empty slot
	size_t slots, n;
};
int export_set_of(struct export_set *s, const char *image);
// Whether `name`, as the gap spells it, is one of them.
int export_set_has(const struct export_set *s, const char *name);
// dlsym(RTLD_DEFAULT, name), each answer kept and a name no loaded image exports not searched for.
void *os_sym(const char *name);

// The pack, when there is one: its handle, and its path as dyld records it.
extern void *pack_handle;
extern const char *pack_image;
int pack_stub(const void *p);

// The libraries the app links, as --libs lists them and as dladdr names them.
extern const char **app_libs;
extern unsigned n_app_libs;

void phase(const char *name);

// What the summary says, counted where it happens.
struct stats {
	unsigned n_pack_stubs, n_suppress_hit;
	unsigned n_alias, alias_absent, n_protected;
	unsigned n_shuffle, n_rotate, n_fwd_alias, n_fwd_refused;
	unsigned n_proto, n_proto_req;
	unsigned n_async, n_orphan, n_typed, n_async_typed;
	unsigned n_standin, n_generic, n_class, standin_class, standin_pack, n_unmeasured;
	unsigned n_generic_reqs, n_generic_unknown;
	unsigned n_frozen, n_frozen_enum, n_frozen_refused;
	unsigned n_opaques, n_opaque_fn, n_opaque_concrete, n_opaque_typed;
	unsigned n_donors, n_donor_none, n_donor_unread, n_donor_unfit, n_donor_wrong;
	unsigned n_conforms, n_conform_synth, n_conform_built, n_conform_inferred;
	unsigned n_construct, n_equivalent, n_equiv_types, n_standin_ret, n_drop, n_insert;
	unsigned n_built;
	unsigned n_throw, n_throw_async, n_throw_orphans, n_throw_refused, n_throw_over_typed;
};
extern struct stats stats;

// A name as a JSON string, for a kind's own fields in the report.
void put_json_string(FILE *f, const char *s);

// ---- planning: what each symbol becomes, in the order main() calls these ----

const struct kind *stub_classify(const char *s);
int alias_plan_tables(const char *const *files, const int *renamed, unsigned n);
void alias_plan_rewrites(void);
void alias_plan_protect(const char *importsfile, const char *overridesfile);
void fwd_plan(void);
void proto_plan(void);
void stub_plan_async(void);
void stub_plan_returns(void);
int standin_plan(int derive, const char *dumpfile, const char *tablefile);
void standin_plan_accessors(void);
void equiv_plan_aliases(void);
void equiv_plan(void);
void drop_plan(void);
void regform_plan(void);
void cvar_plan(void);
void enumtag_plan(void);
void construct_plan(void);
void stub_plan_standin_returns(void);
void stub_plan_built_returns(const char *importsfile);
void opaque_plan(void);
void donor_plan(void);
void throw_plan(void);
void conform_plan_sdk(void);
void conform_plan(void);

// What a unit takes from the arguments besides its plan step: the tables --opaque-self,
// --opaque-protocols, --requirements, --frozen-layouts, --frozen-types, --enum-tags, --equivalents,
// --families, --c-variables and --sdk-conformances name, read as the arguments are, and --zero, which only
// matters while the reporter slot is empty (main() says why).
int opaque_read_table(const char *path);
int donor_read_table(const char *path);
// The protocol descriptors --opaque-protocols names for an opaque type descriptor's result, and
// how many; NULL where it has no row (mklayer_donor.c).
const char *const *donor_result_protocols(const char *sym, unsigned *n);
int standin_read_requirements(const char *path);
int standin_read_frozen(const char *path);
unsigned standin_frozen_rows(void);
const char *standin_frozen_row(unsigned i, const char **line);
int match_read_equivalents(const char *path);
// Whether equivalents.txt lets a parameter of `member` with this label and type be left out of a
// call to the older function (mklayer_drop.c).
int match_droppable(const char *member, const char *label, size_t ln, const char *type, size_t tn);
// An `insert` row of equivalents.txt: a parameter of `type` labelled `label` this OS's `member`
// requires first and the newer SDK lets the app leave out, given the type's empty string literal --
// its metadata `accessor` and its init(stringLiteral:) `literal`, mangled names without a leading
// underscore. `checked` is 1 once both are held to the type on this OS, -1 where they are not.
struct match_insert { char *member, *label, *type, *accessor, *literal; int checked; };
const struct match_insert *match_insertion(const char *path);
void match_member_path(const char *t, size_t open, char *out, size_t cap);
int match_read_families(const char *path);
int cvar_read_table(const char *path);
int enumtag_read_table(const char *path);
int stub_read_frozen_types(const char *path);
// --sdk-conformances: the SDK's conformances by conforming type, gzipped (mklayer_conform.c).
int conform_read_sdk_table(const char *path);
// The table's path where --sdk-conformances gave one, or NULL: its protocol lines are each
// protocol's base protocols (mklayer_proto.c).
const char *conform_sdk_table(void);
extern int stub_zero_ret;

// ---- meaning: this OS's names for what a gap symbol is (mklayer_match.c) ----

// Every row of every --alias table, kept whole as alias_plan_tables reads them.
void match_add_alias_row(const char *name, const char *target);
// Learns the renames from those rows and reads the equivalences' types: once the demangler is up.
void match_prepare(void);
// A demangled text with the renames and equivalences applied, malloc'd; *used says whether an
// equivalence was.
char *match_transform(const char *text, int *used);
const char *match_rename(const char *ident, size_t n);
// The older type a newer one is equivalent to, both mangled without $s, or NULL.
const char *match_equivalent_of(const char *newer);
// An equivalence whose older type is a generic nominal applied to the newer type's parameters:
// TabSection<A, B, C, D> is Group<B>.
#define MATCH_GENERIC_ARGS 8
struct match_generic {
	char *nominal;                      // the older nominal, mangled without $s: 7SwiftUI5GroupV
	char *text;                         // as this OS's demangler prints it: SwiftUI.Group
	unsigned nargs;
	unsigned args[MATCH_GENERIC_ARGS];  // the newer type's parameter each argument is
};
const struct match_generic *match_equivalent_generic(const char *newer);
const struct match_generic *match_generic_of_text(const char *text, size_t n);
void match_block_equivalent(const char *newer);
const char *match_equivalent_newer(unsigned i);
// The app's imports, read once for what it passes by address (mklayer_stubs.c): a struct or enum
// it reaches through its metadata accessor, whose size it does not know, or an Optional of one; and
// whether a type's text names a class, one pointer passed and returned in a register.
void stub_read_imports(const char *importsfile);
int stub_by_address(const char *t, size_t n);
// The type t's own literal initialiser, which a stub or a witness builds a value of it with: its
// symbol, the type's descriptor and which literal (LIT_* in mklayer_stubs.c); 0 where it has none.
int stub_literal_init(const char *t, char **init, char **desc, uint8_t *literal);
// Which literal: "", nil (no argument), 0, false, 0.0.
enum { LIT_NONE, LIT_STRING, LIT_NIL, LIT_INT, LIT_BOOL, LIT_DOUBLE };
// The instructions that put a literal's argument in place, into `ins`; how many (at most 2).
unsigned literal_argument(uint8_t literal, uint32_t *ins);
// A concrete result's class as a stub of a function returning it would have it, into `out`'s return
// fields; 0 where no plain stub gives a value of it. Then the stub's size in instructions, and its
// instructions, the label for the report at `label_at` (mklayer_conform.c's W_VALUE).
int stub_value_class(const char *t, struct sym *out);
unsigned stub_value_words(const struct sym *s);
const char *stub_value_word(const struct sym *s);
unsigned stub_value_code(const struct sym *s, int64_t pc, uint64_t label_at, uint32_t *ins);
// A static String requirement's value as its own label, an immortal String: whether the label can
// be one, then its instructions, NAMED_STRING_WORDS of them, with the label at `label_at`.
#define NAMED_STRING_WORDS 7
int stub_named_string(const char *label);
unsigned stub_named_string_code(int64_t pc, uint64_t label_at, size_t count, uint32_t *ins);
int stub_names_class(const char *t, size_t n);
// A simple type's mangling without substitutions, checked by demangling it back, malloc'd or NULL.
char *match_mangle_type(const char *text);
// The descriptor symbol this OS has for a dotted type or protocol name, malloc'd or NULL.
char *match_descriptor(const char *dotted, int protocol);
// Whether a failed dlsym of a symbol of `module` says this OS lacks it: the module's library is
// open here, or this OS has none.
int match_os_lacks(const char *module, size_t n);
// This OS's exports below a mangled context prefix, with their demangled texts.
struct export_list {
	char **names, **texts;
	unsigned n, cap;
	const char *library;
};
const struct export_list *match_exports(const char *prefix);
// The mangled prefix ("_$s7SwiftUI3Tab") of the context a gap symbol is in, renamed.
int match_context_prefix(const char *sym, char *out, size_t cap);
// A demangled signature's parameter list and result, and the top-level items of a bracket.
size_t match_open(const char *s, size_t close);
int match_split(const char *s, size_t from, size_t to, size_t *st, size_t *en, int max);
// The integer registers the formal parameters of a demangled function text take, its parameter
// list between `open` and `close`, as the drop forwarders count them; -1 where one is a type they
// do not count (mklayer_drop.c).
int drop_params_registers(const char *t, size_t open, size_t close);
int match_signature(const char *d, size_t *open, size_t *close, const char **result);
// Whether a type's text names a stand-in this layer writes (mklayer_construct.c).
bool standin_type(const char *t, size_t n);
// The first symbol in the table that is a plain or generic stand-in whose type name is the n bytes
// at t, or -1 (mklayer_standin.c).
int standin_named(const char *t, size_t n);
int class_standin_named(const char *t, size_t n);
// A generic stand-in's key arguments: its parameters, a pack's shape class, a witness table per
// declared requirement (mklayer_standin.c).
unsigned standin_key_args(const struct sym *s);
// The descriptor symbol of the type a conformance symbol (Mc or WP) is for, as the demangler reads
// it, into `mn`, where this OS lacks the type; 0 otherwise (mklayer_conform.c).
int conform_type_descriptor(const char *sym, char *mn, size_t cap);
// The layer's own descriptor for a protocol this OS does not declare, by the demangler's text for
// it, written with no requirements where nothing promoted any; its symbol's index, or -1
// (mklayer_proto.c). It may add a symbol, so a pointer into syms does not outlive the call.
int proto_written(const char *text, const char *sym);

// What a direct 32-bit relative pointer in this OS's records points at, NULL for a zero one.
static inline const void *relative(const void *field) {
	int32_t o = *(const int32_t *)field;
	return o ? (const char *)field + o : NULL;
}

// ---- placing and emitting (mklayer_layout.c) ----

// One unit's records in one section. place() reserves each record with reserve() and returns
// where the piece ends; emit() writes them in the same order, each starting with emit_at().
struct piece {
	const char *what;
	enum sect sect;
	uint64_t (*place)(uint64_t at);
	void (*emit)(void);
};

// Reserves `size` bytes on the next `align` boundary from *at for the piece being placed, moves
// *at past them, and returns where they start.
uint64_t reserve(uint64_t *at, uint64_t align, uint64_t size);
// Starts the next record of the piece being emitted, which must be the one reserved at `addr`;
// the record before it must have been exactly as long as it was reserved.
void emit_at(uint64_t addr);

// The binds: the table's format and kinds are shim/layer_plan.h's, shared with what fills it.
// In place(): the binds and string bytes this piece's emit() will add, at most.
void bind_reserve(unsigned n, size_t strs);
// In emit(): a name for a bind to point at, and the bind.
uint32_t bind_str(const char *s);
void add_bind(uint64_t slot, uint32_t kind, uint32_t arg);
// The empty tuple's value witnesses, which every stand-in binds: the table counts room for the
// name itself, and the module descriptor's piece writes it.
#define VWT_NAME "$sytWV"
uint32_t bind_vwt_name(void);
// An enum stand-in's, which have the enum witnesses as well: the pack's (shim/forwards/
// standin_enum.c), bound after the empty tuple's, which a pack without them leaves in the word.
#define ENUM_VWT_NAME "oslift_standin_enum_witnesses"
extern unsigned n_binds;

// The pieces, defined in their units and listed in file order by mklayer_layout.c.
extern const struct piece stub_code, stub_orphans, stub_tails, stub_tu_records, stub_names,
                          stub_zero_words, stub_slots, stub_built_plans;
extern const struct piece fwd_code, fwd_units;
extern const struct piece standin_accessors, generic_code, standin_module, standin_plain,
                          standin_classes, standin_generics;
extern const struct piece proto_records;
extern const struct piece opaque_code, opaque_names, opaque_records;
extern const struct piece conform_list, conform_records, conform_code;
extern const struct piece construct_code, construct_plans;
extern const struct piece equiv_code, equiv_records;
extern const struct piece drop_code, drop_slots;
extern const struct piece regform_code, regform_slots;
extern const struct piece cvar_chars, cvar_records;
extern const struct piece enumtag_words;
extern const struct piece throw_code, throw_slots;
extern const struct piece bind_table;

// Where the shared async abort tail is, and the plain one that reports and returns, for a stub of
// another unit that ends on one; and the reporters' two slots, oslift_missing's and then
// oslift_missing_async's, for a tail of another unit that reports as they do.
extern uint64_t stub_abort_tail, stub_ret_tail, stub_reporter_slots;
// The async tail that throws, for an orphaned Tu record whose function throws (mklayer_throw.c).
extern uint64_t throw_async_tail;
// The layer's module descriptor, every record's parent; 0 when nothing needs one.
extern uint64_t module_at;

// What layout_write() measured, for the summary.
struct written {
	unsigned exported;      // entries handed to the export trie, re-exports and the table included
	size_t trie_len;
	char cdhash[OSLIFT_CS_CDHASH_HEX];
};

// Places every piece, writes the Mach-O around them and signs it; 0 on success, having said why
// on stderr otherwise.
int layout_write(struct written *w);

// ---- the Mach-O (mklayer_macho.c) ----

extern unsigned char *buf;
extern size_t len;
void put(const void *p, size_t n);
void pad(size_t to);

// The libraries an alias target was found in, in the order they become LC_LOAD_DYLIBs. libSystem
// is ordinal 1, so these start at 2.
extern const char *alias_libs[64];
extern unsigned n_alias_libs;
unsigned lib_ordinal(const char *path);

// An export is either an address in this image or a re-export: "this symbol is that symbol in
// library N", which dyld resolves at load. The second form needs no code, no slot and no fixup,
// which is what makes an alias pure data.
// Not `entry`: <search.h> has a struct of that name, which theos's prefix header pulls in.
struct trie_entry {
	char *name;
	uint64_t addr;
	unsigned ordinal;       // non-zero for a re-export
	const char *imported;   // the name over there, empty for the same name
};
unsigned char *export_trie(struct trie_entry *e, unsigned n, size_t *out_len);

// An nlist entry: every symbol here is an external definition.
struct symtab_entry {
	const char *name;
	enum sect sect;
	uint64_t value;
};

// The file's shape, once everything in it is placed.
struct image {
	uint64_t sect_at[N_SECTS + 1];  // where each section starts; [N_SECTS] is the end of __TEXT's
	uint64_t text_vm, data_at, data_end, data_vm;
	uint64_t le_off, trie_off, sym_off, str_off, sig_off, le_end, le_vm;
	size_t trie_len, str_len, sig_size;
	unsigned nsyms;
	unsigned char uuid[16];
};

size_t macho_header_size(void);
void macho_linkedit(struct image *im, size_t trie_len, const struct symtab_entry *st, unsigned n);
void macho_header(const struct image *im);
void macho_symtab(const struct image *im, const struct symtab_entry *st, unsigned n);
int macho_sign(const struct image *im, char cdhash[OSLIFT_CS_CDHASH_HEX]);

#endif

// Conformances of stand-ins: witnessed by a neutral type, built from the protocol's requirements,
// or, for a stand-in that is another type, filled from that type's.
//
// A stand-in is a type with no conformances, and an app built for the newer OS uses some of them
// as views: SubviewsCollection in a _ConditionalContent, whose requirement that each branch be a
// View the runtime checks when it resolves the body type -- with no conformance on record, the
// whole body fails, and it took ChatGPT's conversation screen with it. A stand-in has no storage
// (its value witnesses are the empty tuple's), so the conformance can be the one a type with no
// storage and nothing to draw has on this OS: EmptyView's for View, EmptyModifier's for
// ViewModifier, ForegroundStyle's for ShapeStyle. The view then draws nothing, or the plainest
// thing its protocol allows, which is what this OS can show of it. The witness table is copied from
// the donor's at load (BIND_WITNESS_TABLE, in shim/layer_binds.c) -- its size is the protocol's on
// this OS, read there -- and the record is listed in __swift5_proto, where the runtime looks for
// conformances.
//
// A protocol with no such donor gets a witness table built from its requirements instead, where
// every requirement has an answer -- a stand-in conforming to TabContent, 17.0's SelectableTabs,
// where no equivalence says what the type is, or to Equatable. Read off this OS's protocol
// descriptor, each requirement is answered as a type with nothing in it, or nothing but its bytes,
// would answer it:
//
//   base protocol          the stand-in's own conformance to it, built the same way
//   associated type        constrained to View, ViewModifier or WidgetConfiguration: that
//                          protocol's empty type (EMPTY_TYPES). Constrained to the protocol
//                          itself, as a Body is: the conforming type. Collection's SubSequence: the conforming
//                          type, an empty collection being its own slice, and its Indices
//                          Range<Int> where its Index is Int (RANGE_OF_INT). Otherwise the type
//                          parameter the conformance's own requirements equate to the same-named
//                          associated type
//                          of another (TabSection's `D == B.TabValue` would make its TabValue D);
//                          what the stand-in's own members say, as swiftc infers it -- a member of
//                          a requirement's name and labels read beside the requirement's text,
//                          A.<name> standing for a type there (read_members) -- where it conforms
//                          to what the associated type is constrained to; the protocol's default;
//                          or the conforming type, where it conforms to everything the associated
//                          type is constrained to (Identifiable's ID). A same-type requirement of
//                          the protocol's then gives an answer that was the conforming type for
//                          want of any other the type the other side has (Sequence's Element its
//                          Iterator's), and refuses two answers it does not equate
//   associated conformance the runtime's lookup of the associated type's conformance -- of a base
//                          protocol's associated type too, as the stand-in's table of that base
//                          answers it (BidirectionalCollection's on Collection's SubSequence)
//   getter                 of an associated type answered with an empty type: nothing to
//                          write; of one answered with the conforming type: `self`, copied
//   a result that is Self  without a default: a value of the type, written through x8, where
//     or an associated     every caller takes it (built_answer): "" for String, zeros, the empty
//     type, or nil of its  collections, nothing for a stand-in without storage, nil of an Optional,
//     Optional             or what the pack's oslift_default_value builds from the type's metadata
//                          (W_BUILT); the parameters borrowed and left alone. An async one's
//                          entry writes the same through the buffer x0 holds and resumes its
//                          caller (AsyncIteratorProtocol.next(): nil); a read coroutine yields the
//                          caller's buffer holding it (W_READ, Collection.subscript.read)
//   the standard library's == and <, hash(into:) and hashValue, encode(to:) and init(from:),
//                          description and debugDescription, allCases: for a value that is its
//                          bytes (BYTEWISE below)
//   RawRepresentable       RawValue the type the gap's own rawValue getter or init(rawValue:)
//                          names; rawValue its zeros or "", init?(rawValue:) nil -- or, for an
//                          option set, its raw value's bytes both ways (SPECIAL, raw_fact_of)
//   OptionSet, SetAlgebra, an option set's, where the gap has its OptionSet conformance: Element
//     ExpressibleByArrayLiteral   itself, and the algebra OptionSet's own on its bits
//   customMirror           Mirror(self, children: [:]), as a type without one gets
//   anything else          the protocol's default implementation, where it has one
//
// and a requirement with none of these leaves the conformance a zero word -- as does a body
// answered with the conforming type where a default of the protocol's would build it, which it
// would do for ever -- with the reason in the log; so does a conformance with no stand-in to be
// one of (why_no_standin). What a refused one's associated types needed is withdrawn with it
// (withdraw). One refused after its associated types were read off the members is planned again
// without them, as it was before they were read (synthesise). A protocol this OS does not
// declare, whose descriptor the layer writes (mklayer_proto.c), takes a table of its requirements
// (synthesise_layer has the rules), or of the record alone where it has none. The table is a
// generic witness table, instantiated per conforming type by the runtime, since an associated type
// answered with the conforming type or one of its parameters differs per instantiation and the
// runtime caches what it resolves in the table. It says it has resilient witnesses, none of them
// listed, which is what has the runtime fill each empty word with the protocol's default and
// realise each base protocol's table when it instantiates one (swift_getWitnessTable).
//
// A generic stand-in that is another type of this OS (mklayer_equiv.c) has no conformance of its
// own to give: its metadata is the other type's, and the table the app gets has to be that type's.
// Its record names the other type and has a generic witness table with an empty pattern, room for
// eight private words, and an instantiation function that hands the runtime's new table to the
// pack's oslift_equivalent_witness, which fills it from the runtime's lookup of the other type's
// conformance (shim/layer_helpers.c). TabSection's TabContent table is Group's SelectableTabs
// table, conditional on its content's. No such record is listed in __swift5_proto, where it would
// compete with the other type's own for the runtime's lookups.
#include "mklayer.h"
#include "mklayer_arm64.h"
#include "../frozen_layout.h"
#include "../layer_plan.h"

#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

// Room for a witness table: the header word and every requirement. The filler holds a donor's
// protocol to the same room (shim/layer_plan.h).
#define WT_WORDS OSLIFT_WITNESS_TABLE_WORDS
// A table built here is the runtime's to instantiate, not the filler's to copy, so it has room of
// its own: SetAlgebra has 21 requirements.
#define SYNTH_WORDS 32

// Conformances that build on each other -- Hashable on Equatable, Identifiable's ID on Hashable --
// go no deeper than this.
#define MAX_DEPTH 4

// Range<Int>, as a table's word spells it.
#define RANGE_OF_INT "SnySiG"

static const struct {
	const char *descriptor; // the protocol's descriptor
	const char *donor;      // the neutral type's witness table for it
	const char *type;       // the neutral type's metadata accessor, whose value has no storage
} NEUTRAL[] = {
	{ "$s7SwiftUI4ViewMp", "$s7SwiftUI9EmptyViewVAA0D0AAWP", "$s7SwiftUI9EmptyViewVMa" },
	{ "$s7SwiftUI12ViewModifierMp", "$s7SwiftUI13EmptyModifierVAA04ViewD0AAWP",
	  "$s7SwiftUI13EmptyModifierVMa" },
	// An empty struct, whose witnesses read nothing of self: a shape style that is the foreground.
	{ "$s7SwiftUI10ShapeStyleMp", "$s7SwiftUI15ForegroundStyleVAA05ShapeD0AAWP",
	  "$s7SwiftUI15ForegroundStyleVMa" },
	// What a scene, a menu's commands and a chart's content are where there is nothing in them:
	// the scene builder's empty scene, EmptyCommands, and the chart builders' BuilderEmpty -- the
	// iOS 26 scene a document group launches with, an iOS 18 vectorized plot, a toolbar's
	// commands behind an availability check. None has a base protocol, so 17.0's exported table is
	// whole (complete_donor).
	{ "$s7SwiftUI5SceneMp", "$s7SwiftUI11_EmptySceneVAA0D0AAWP", "$s7SwiftUI11_EmptySceneVMa" },
	{ "$s7SwiftUI8CommandsMp", "$s7SwiftUI13EmptyCommandsVAA0D0AAWP",
	  "$s7SwiftUI13EmptyCommandsVMa" },
	{ "$s6Charts12ChartContentMp", "$s6Charts12BuilderEmptyVAA12ChartContentAAWP",
	  "$s6Charts12BuilderEmptyVMa" },
	{ "$s6Charts11AxisContentMp", "$s6Charts12BuilderEmptyVAA11AxisContentAAWP",
	  "$s6Charts12BuilderEmptyVMa" },
	// Not Shape, from Rectangle: what 17.0 exports as its table is the pattern its conformance
	// is instantiated from, with the word for its Animatable base left for the runtime to fill, and
	// a copy of it would hand that zero to whatever asks a stand-in for its Animatable table.
	// Not TabViewStyle, from DefaultTabViewStyle: its _makeView builds attributes typed for
	// _TabViewValue<DefaultTabViewStyle, _>, and AttributeGraph aborts the first update that hands
	// them a SidebarAdaptableTabViewStyle's (tools/tabprobe, render-styled). A style is answered as
	// the type it is on this OS instead, by an equivalence (equivalents.txt).
};

// For an associated type constrained to one of these protocols, the type this OS has with no
// storage and nothing in it -- a view that draws nothing, a modifier that changes nothing, a widget
// configuration that makes no widget. It answers the associated type, and a getter of it has
// nothing to write. Each is @frozen with no stored properties in every SDK, so it is empty however
// the app was compiled, and each is on 15.0. A widget bundle names an iOS 18 control as
// SwiftUI._ControlWidgetAdaptor, whose Widget conformance takes its Body from here: control widgets
// do not exist before 18, and the bundle's other widgets are described without it.
static const struct {
	const char *protocol;   // the protocol's descriptor
	const char *type;       // the empty type, as a name in a witness table spells it
} EMPTY_TYPES[] = {
	{ "$s7SwiftUI4ViewMp", "7SwiftUI9EmptyViewV" },
	{ "$s7SwiftUI12ViewModifierMp", "7SwiftUI13EmptyModifierV" },
	{ "$s7SwiftUI19WidgetConfigurationMp", "7SwiftUI24EmptyWidgetConfigurationV" },
};
#define N_EMPTY_TYPES (sizeof EMPTY_TYPES / sizeof *EMPTY_TYPES)

// The empty type for the protocol whose descriptor symbol is `psym`, or NULL.
static const char *empty_type_named(const char *psym) {
	for (size_t k = 0; psym && k < N_EMPTY_TYPES; k++)
		if (!strcmp(psym, EMPTY_TYPES[k].protocol)) return EMPTY_TYPES[k].type;
	return NULL;
}

// The same for this OS's descriptor `q`.
static const char *empty_type_of(const void *q) {
	static const void *descriptors[N_EMPTY_TYPES];
	static int looked;
	if (!looked) {
		for (size_t k = 0; k < N_EMPTY_TYPES; k++) descriptors[k] = os_sym(EMPTY_TYPES[k].protocol);
		looked = 1;
	}
	for (size_t k = 0; q && k < N_EMPTY_TYPES; k++)
		if (q == descriptors[k]) return EMPTY_TYPES[k].type;
	return NULL;
}

static int is_empty_type(const char *mangled) {
	for (size_t k = 0; k < N_EMPTY_TYPES; k++)
		if (!strcmp(mangled, EMPTY_TYPES[k].type)) return 1;
	return 0;
}

// ---- a witness table built from the requirements ----

enum witness {
	W_DEFAULT,              // nothing in the pattern: the protocol's default, filled in by the runtime
	W_NAME,                 // an associated type: a mangled name, in the conforming type's context
	W_SELF_NAME,            //   the same in the protocol's context, where `x` is the conforming type
	W_CONFORMANCE,          // a base protocol or an associated conformance: an accessor asking the
	                        // runtime
	W_NOTHING,              // a getter whose result has no storage; encode(to:), which encodes nothing
	W_COPY_SELF,            // a getter returning the conforming type: self, copied
	W_EQUAL,                // ==: the two values' bytes are the same
	W_LESS,                 // <: the first byte that differs is the lower
	W_HASH_INTO,            // hash(into:): the value's bytes into the hasher
	W_HASH_VALUE,           // hashValue: _hashValue(for:), which hashes into a hasher of its own
	W_DECODE,               // init(from:): a value of zeros, and the decoder destroyed
	W_EMPTY_STRING,         // description, debugDescription: ""
	W_EMPTY_ARRAY,          // allCases: []; a result that is an Array: the same, through x8
	W_EMPTY_SET,            // a result that is a Set or a Dictionary: the runtime's empty one, through
	W_EMPTY_DICT,           //   x8
	W_BUILT,                // a result built through x8 by the pack's oslift_default_value, from a
	                        // plan of its type (built_answer)
	W_NIL_TAG,              // nil of an Optional of a stand-in without storage: its tag byte, 1
	W_INIT,                 // a result of a concrete type of this OS's: the type's own literal
	                        // initialiser -- "", nil, 0, false -- tail-called with the caller's x8
	                        // (stub_literal_init)
	W_VALUE,                // a result of another concrete type: what a stub of a function returning
	                        // it gives, the same instructions and tail (stub_value_class)
	W_THUNK,                // a requirement of a protocol the layer writes: the layer's own
	                        // dispatch thunk for it, which has the witness's convention -- its
	                        // async function pointer for an async one -- or a stub that reports
	W_READ,                 // a read coroutine: the caller's buffer zeroed, a value of the yielded
	                        // type written there as a built result is (built_what, plan), yielded,
	                        // and a continuation with nothing to release
	// From here on a witness reads nothing of its conformance -- Self's size and witnesses come
	// from the metadata it is handed -- so one copy of its code serves every table (shared_code).
	W_RAW_ZERO,             // rawValue: `param` bytes of zeros, an integer's or a float's zero
	W_RAW_STRING,           // rawValue: ""
	W_RAW_NIL,              // init?(rawValue:): nil
	W_RAW_NIL_STRING,       //   the same, the String handed over released
	W_RAW_SOME,             // init?(rawValue:) of an option set: the raw value's bytes as Self's
	W_OPTION_INIT,          // OptionSet.init(rawValue:): the same, not optional
	W_SET_EMPTY,            // SetAlgebra.init(): no bits
	W_SET_CONTAINS,         // contains: every bit of the member is in self
	W_SET_UNION,            // union, intersection, symmetricDifference: or, and, xor into a new value
	W_SET_INTERSECTION,
	W_SET_XOR,
	W_SET_FORM_UNION,       // formUnion, formIntersection, formSymmetricDifference: the same in place
	W_SET_FORM_INTERSECTION,
	W_SET_FORM_XOR,
	W_SET_INSERT,           // insert: the member's bits added, whether any were new, the member
	W_SET_REMOVE,           // remove: the bits in common taken out and handed back, or nil
	W_SET_UPDATE,           // update(with:): the member added, the bits it had in common or nil
	W_ARRAY_LITERAL,        // init(arrayLiteral:) of an option set: its elements' bits together
	W_MIRROR,               // customMirror: Mirror(self, children: [:]), as for a type with none
	N_WITNESS,
};

// Requirements whose answer depends on what the stand-in is -- an option set, a type with a raw
// value the gap names -- rather than only on its bytes; special_answer() decides each.
static const struct {
	const char *requirement; // its descriptor on this OS
	enum witness how;        // the kind of answer, refined per stand-in
} SPECIAL[] = {
	{ "$sSY8rawValue03RawB0QzvgTq", W_RAW_ZERO },
	{ "$sSY8rawValuexSg03RawB0Qz_tcfCTq", W_RAW_NIL },
	{ "$ss9OptionSetP8rawValuex03RawD0Qz_tcfCTq", W_OPTION_INIT },
	{ "$ss10SetAlgebraPxycfCTq", W_SET_EMPTY },
	{ "$ss10SetAlgebraP8containsySb7ElementQzFTq", W_SET_CONTAINS },
	{ "$ss10SetAlgebraP5unionyxxnFTq", W_SET_UNION },
	{ "$ss10SetAlgebraP12intersectionyxxFTq", W_SET_INTERSECTION },
	{ "$ss10SetAlgebraP19symmetricDifferenceyxxnFTq", W_SET_XOR },
	{ "$ss10SetAlgebraP9formUnionyyxnFTq", W_SET_FORM_UNION },
	{ "$ss10SetAlgebraP16formIntersectionyyxFTq", W_SET_FORM_INTERSECTION },
	{ "$ss10SetAlgebraP23formSymmetricDifferenceyyxnFTq", W_SET_FORM_XOR },
	{ "$ss10SetAlgebraP6insertySb8inserted_7ElementQz17memberAfterInserttAFnFTq", W_SET_INSERT },
	{ "$ss10SetAlgebraP6removey7ElementQzSgAEFTq", W_SET_REMOVE },
	{ "$ss10SetAlgebraP6update4with7ElementQzSgAFn_tFTq", W_SET_UPDATE },
	{ "$ss25ExpressibleByArrayLiteralP05arrayD0x0cD7ElementQzd_tcfCTq", W_ARRAY_LITERAL },
	{ "$ss17CustomReflectableP12customMirrors0D0VvgTq", W_MIRROR },
};
enum { N_SPECIAL = sizeof SPECIAL / sizeof *SPECIAL };

// The standard library's requirements with an answer for a value that is its bytes, or has none:
// equal to and ordered against another of its type by them, hashed by them, encoded as nothing
// and decoded as zeros, described by the empty string, and with no cases to list. Bytes are what
// the type's own layout puts there, padding included, so two values the real type calls equal can
// compare unequal here; nothing compares equal that is not. A decoded value is zeros only for a
// type whose every byte is plain data (plain_bytes), where zeros are one of its values.
static const struct {
	const char *requirement; // its descriptor on this OS
	enum witness how;
} BYTEWISE[] = {
	{ "$sSQ2eeoiySbx_xtFZTq", W_EQUAL },
	{ "$sSL1loiySbx_xtFZTq", W_LESS },
	{ "$sSH4hash4intoys6HasherVz_tFTq", W_HASH_INTO },
	{ "$sSH9hashValueSivgTq", W_HASH_VALUE },
	{ "$sSE6encode2toys7Encoder_p_tKFTq", W_NOTHING },
	{ "$sSe4fromxs7Decoder_p_tKcfCTq", W_DECODE },
	{ "$ss23CustomStringConvertibleP11descriptionSSvgTq", W_EMPTY_STRING },
	{ "$ss28CustomDebugStringConvertibleP16debugDescriptionSSvgTq", W_EMPTY_STRING },
	{ "$ss12CaseIterableP8allCases03AllD0QzvgZTq", W_EMPTY_ARRAY },
};
enum { N_BYTEWISE = sizeof BYTEWISE / sizeof *BYTEWISE };

// What the layer's code calls, each through one slot however many witnesses use it. Every name is
// one 15.0's, 16.5's and 17.0's libraries export (tools/oscheck.py), but the pack's two helpers,
// which a layer loaded without the pack leaves empty and its code branches round.
enum runtime { RT_CONFORMS, RT_EQUIVALENT, RT_MEMCMP, RT_MEMSET, RT_COMBINE_BYTES, RT_HASH_VALUE,
               RT_EMPTY_ARRAY, RT_RELEASE, RT_MEMCPY, RT_BRIDGE_RELEASE, RT_DISPLAY_STYLE,
               RT_ANCESTOR, RT_ANCESTOR_GENERATED, RT_MIRROR_INIT, RT_EMPTY_SET, RT_EMPTY_DICT,
               RT_DEFAULT_VALUE, N_RT };
static const char *const RUNTIME[N_RT] = {
	"swift_conformsToProtocol", "oslift_equivalent_witness", "memcmp", "memset",
	"$ss6HasherV7combine5bytesySW_tF",          // Hasher.combine(bytes:)
	"$ss10_hashValue3forSix_tSHRzlF",           // _hashValue(for:)
	"_swiftEmptyArrayStorage", "swift_release", "memcpy", "swift_bridgeObjectRelease",
	"$ss6MirrorV12DisplayStyleOMa",             // Mirror.DisplayStyle's metadata accessor
	"$ss6MirrorV22AncestorRepresentationOMa",   // Mirror.AncestorRepresentation's
	"$ss6MirrorV22AncestorRepresentationO9generatedyA2DmFWC", // .generated's case tag, a word
	// Mirror.init(_:children: KeyValuePairs, displayStyle:ancestorRepresentation:)
	("$ss6MirrorV_8children12displayStyle22ancestorRepresentationABx_s13KeyValuePairsVySSypGAB07"
	 "DisplayD0OSgAB08AncestorF0OtclufC"),
	"_swiftEmptySetSingleton", "_swiftEmptyDictionarySingleton", "oslift_default_value" };
static int rt_used[N_RT];
static uint64_t rt_slot[N_RT];

// Marks the runtime entry points a witness's code calls: a read coroutine's those of the witness
// whose value it yields (its `param`).
static void use_runtime(enum witness how, unsigned param) {
	static const enum runtime none = N_RT;
	enum runtime one = none;
	if (how == W_READ) how = (enum witness)param;
	switch (how) {
	case W_CONFORMANCE: one = RT_CONFORMS; break;
	case W_EQUAL: case W_LESS: one = RT_MEMCMP; break;
	case W_HASH_INTO: one = RT_COMBINE_BYTES; break;
	case W_HASH_VALUE: one = RT_HASH_VALUE; break;
	case W_DECODE: rt_used[RT_MEMSET] = rt_used[RT_RELEASE] = 1; break;
	case W_EMPTY_ARRAY: one = RT_EMPTY_ARRAY; break;
	case W_EMPTY_SET: one = RT_EMPTY_SET; break;
	case W_EMPTY_DICT: one = RT_EMPTY_DICT; break;
	case W_BUILT: one = RT_DEFAULT_VALUE; break;
	case W_RAW_NIL_STRING: case W_ARRAY_LITERAL: one = RT_BRIDGE_RELEASE; break;
	case W_RAW_SOME: case W_OPTION_INIT: one = RT_MEMCPY; break;
	case W_SET_EMPTY: one = RT_MEMSET; break;
	case W_MIRROR:
		rt_used[RT_DISPLAY_STYLE] = rt_used[RT_ANCESTOR] = rt_used[RT_ANCESTOR_GENERATED] = 1;
		rt_used[RT_EMPTY_ARRAY] = rt_used[RT_MIRROR_INIT] = 1;
		break;
	default: break;
	}
	if (one != none) rt_used[one] = 1;
}

// A result built through x8 by the pack's helper: its plan's type -- a descriptor of this OS's,
// bound by name, or a stand-in's own -- and flags, and the name the helper reports the call by.
struct built_plan {
	char *descriptor;       // the type's descriptor symbol, without its underscore; or NULL and
	unsigned standin;       //   the stand-in's
	uint32_t flags;         // OSLIFT_DEFAULT_OPTIONAL
	char *label;            // "<type>: <requirement>"
	uint64_t plan_at, label_at;
};

struct witness_req {
	enum witness how;
	unsigned param;         // W_RAW_ZERO: how many bytes
	int base;               // W_CONFORMANCE: for a base protocol rather than an associated type
	char name[64];          // W_NAME, W_SELF_NAME: the mangled type, "#<k>;" where stand-in k is
	                        // referred to symbolically; W_CONFORMANCE: none
	char *protocol;         // W_CONFORMANCE: the protocol's descriptor symbol, for its slot
	struct built_plan *plan;        // W_BUILT, W_READ
	// A requirement whose result is built (built_answer), for the report and trylayer: which
	// associated type's word the value is of -- 0 for Self -- and what it is (BUILT_WHAT); for an
	// associated type of a base protocol, built_base is the base's word in this table and
	// built_of the associated type's in the base's.
	unsigned char built_of, built_what, built_base;
	// An async requirement's: the value written as the sync witness writes it, by an entry that
	// hands it x0 as x8 and resumes its caller, which the table reaches through its async
	// function pointer.
	unsigned char async;
	int proto_layer;        // W_CONFORMANCE to a protocol the layer writes: its descriptor's
	                        // symbol plus one, bound in place rather than by name; 0 for none
	int thunk;              // W_THUNK: the dispatch thunk's symbol plus one, a stub of the layer's
	                        // or, where `by_name`, the pack's, bound by its name
	unsigned char by_name;
	unsigned char literal;  // W_INIT: which literal (LIT_*), and the initialiser, bound into init_at
	char *init, *init_type; //   by name; init_type the type's descriptor, for the report
	struct sym *value;      // W_VALUE: the stub it is, and the label its report names, at label_at;
	char *value_label;      //   `named`, a static String's: the label is the value too
	unsigned char named;
	uint64_t name_at, code_at, slot_at, async_at, afp_at, init_at, label_at;
};

// What a built result is, as the report says it: the value of the type, or nil of its Optional.
enum { BUILT_NONE, BUILT_STRING, BUILT_ZERO, BUILT_ARRAY, BUILT_SET, BUILT_DICT, BUILT_NOTHING,
       BUILT_NIL, BUILT_CASE, BUILT_FIELDS };
static const char *const BUILT_WHAT[] = { "", "string", "zero", "array", "set", "dict", "nothing",
                                          "nil", "case", "fields" };

// An associated type's answer, kept with the table for the same-type requirements of the
// conformances built on it: its name and the type as answer_type() spells it, "" where nothing
// says what it is.
struct answered { char *name, *type; unsigned word; };

struct synth {
	char *protocol;         // the protocol's descriptor symbol on this OS, or the layer's
	int layer;              // the layer's own protocol (proto_written), or -1 for this OS's
	unsigned nreq;
	uint64_t cache_at;
	unsigned nanswered, ninferred;
	struct answered *answered;
	// As many as the protocol has: a gap of the whole SDK plans 22,000 tables, and room for
	// SYNTH_WORDS in each was most of a phone's run's memory growth.
	struct witness_req req[];
};

// A conformance filled from the other type's, for a generic equivalent.
struct fill {
	char *protocol;         // the protocol's descriptor symbol on this OS
	char *type;             // the other type's descriptor symbol
	unsigned nreq;
	uint64_t code_at, plan_at, cache_at, type_slot_at;
};
#define FILL_PRIVATE_WORDS 8

struct conform {
	unsigned standin;       // the stand-in's descriptor symbol
	unsigned neutral;       // which NEUTRAL row, when synth and fill are NULL
	struct synth *synth;
	struct fill *fill;
	int next;               // the stand-in's next conformance, or -1
	int dead;               // withdrawn (withdraw): no record is written, and no lookup finds it
	uint64_t desc_at, table_at, slot_at, record_at;
};
static struct conform *conforms;
static unsigned n_conforms, conforms_cap;
static int *first_of;       // per symbol: its first conformance, or -1

// ---- which stand-in a conformance is for ----

// The conforming type in a conformance's demangled text -- "protocol conformance descriptor for"
// or "protocol witness table for", a conditional conformance's signature, the type, " : " and the
// protocol -- as its nominal type descriptor names it: the extension it is declared in kept, its
// generic arguments, at every level of it, left out. 0 for any other text.
static int conform_type_text(const char *text, char *out, size_t cap) {
	static const char *const pfx[] = { "protocol conformance descriptor for ",
	                                   "protocol witness table for " };
	const char *p = NULL;
	for (unsigned k = 0; k < 2 && !p; k++)
		if (!strncmp(text, pfx[k], strlen(pfx[k]))) p = text + strlen(pfx[k]);
	if (!p) return 0;
	int depth = 0;
	if (*p == '<') {
		for (; *p; p++) {
			if (*p == '<') depth++;
			else if (*p == '>' && p[-1] != '-' && !--depth) break;
		}
		if (*p != '>' || p[1] != ' ') return 0;
		p += 2;
	}
	size_t o = 0;
	for (depth = 0; *p && (depth || strncmp(p, " : ", 3)); p++) {
		if (*p == '<') depth++;
		else if (*p == '>' && p[-1] != '-') depth--;
		else if (!depth && o + 1 < cap) out[o++] = *p;
	}
	out[o] = 0;
	return *p && o;
}

// A dotted type name without the "(extension in M):" it may start with, as a stand-in's name is.
static const char *without_extension(const char *t) {
	const char *close = !strncmp(t, "(extension in ", 14) ? strstr(t, "):") : NULL;
	return close ? close + 2 : t;
}

// What the unit says of each conformance, built or refused -- every refusal with its reason --
// collected while it plans and written in one go at the end: in a gap of the whole SDK that is
// 42,000 entries, 19,000 of them refusals, and written one at a time to a stderr that ssh carries
// they took the phase from 0.75 s to 4.3 on the phone.
static FILE *plan_log;

// The stand-ins by name, sorted: the conforming type a conformance names is looked up here.
struct named { const char *name; unsigned sym; };
static struct named *standins;
static unsigned n_standins;

static int cmp_named(const void *a, const void *b) {
	return strcmp(((const struct named *)a)->name, ((const struct named *)b)->name);
}

// A class stand-in counts where it is written with metadata: not a generic one's descriptor alone.
static int is_standin(const struct sym *s) {
	return s->kind == K_STANDIN || s->kind == K_STANDIN_GENERIC ||
	       (s->kind == K_STANDIN_CLASS && !s->params);
}

static void index_standins(void) {
	standins = calloc(nsyms ? nsyms : 1, sizeof *standins);
	n_standins = 0;
	for (unsigned i = 0; i < nsyms; i++)
		if (is_standin(&syms[i]) && syms[i].type_name)
			standins[n_standins++] = (struct named){ syms[i].type_name, i };
	qsort(standins, n_standins, sizeof *standins, cmp_named);
}

// The stand-in a conformance symbol (Mc or WP) is for, by the type its demangled text `d` names.
// -1 for none.
static int standin_of(const char *d) {
	char type[1024];
	if (!d || !conform_type_text(d, type, sizeof type)) return -1;
	struct named key = { without_extension(type), 0 };
	const struct named *n = bsearch(&key, standins, n_standins, sizeof *standins, cmp_named);
	return n ? (int)n->sym : -1;
}

// The descriptor a conformance symbol's conforming type would have -- its mangling up to the kind
// letter that ends a nominal type, followed by Mn -- where the demangler agrees that is the type
// and this OS lacks it, into `mn`. How mklayer_standin.c finds the type of a conformance the app
// imports without the type's own descriptor, to write it a stand-in: the conformance alone is
// missing where the type is this OS's, and a stand-in for it would be a second one. 0 where the
// symbol is not a conformance, no prefix of it names the type, or this OS may have the type.
int conform_type_descriptor(const char *sym, char *mn, size_t cap) {
	char *d = demangle_sym(sym);
	char type[1024];
	int ok = d && conform_type_text(d, type, sizeof type);
	free(d);
	if (!ok) return 0;
	// Its module: the extension's it is declared in, or its own.
	const char *module = type, *close = strstr(type, "):");
	if (!strncmp(type, "(extension in ", 14) && close) module = type + 14;
	if (!match_os_lacks(module, strcspn(module, ".)"))) return 0;
	char want[1100];
	snprintf(want, sizeof want, "nominal type descriptor for %s", type);
	const char *body = sym + (sym[0] == '_') + 2;
	for (const char *k = body; *k; k++) {
		if (*k != 'V' && *k != 'O' && *k != 'C') continue;
		if (snprintf(mn, cap, "%.*s%.*sMn", (int)(body - sym), sym, (int)(k - body + 1), body) >=
		    (int)cap)
			return 0;
		char *t = demangle_sym(mn);
		int same = t && !strcmp(t, want);
		free(t);
		if (same) return !os_sym(mn + (mn[0] == '_'));
	}
	return 0;
}

// ---- reading this OS's protocols ----

// A protocol reference in a generic requirement: indirect when the low bit is set, the next bit
// says Objective-C.
static const void *protocol_ref(const void *field) {
	int32_t o = *(const int32_t *)field;
	if (!o) return NULL;
	const char *p = (const char *)field + (o & ~3);
	return (o & 1) ? *(const void *const *)p : p;
}

// The mangling of a depth-0 parameter the demangler names "A" to "Z".
static int param_mangling(const char *t, size_t n, char *out, size_t cap) {
	if (n != 1 || t[0] < 'A' || t[0] > 'Z') return 0;
	unsigned i = (unsigned)(t[0] - 'A');
	if (!i) snprintf(out, cap, "x");
	else if (i == 1) snprintf(out, cap, "q_");
	else snprintf(out, cap, "q%u_", i - 2);
	return 1;
}

// For an associated type with no neutral type: the parameter the conformance's where-clause
// equates to `<another parameter>.<name>` -- "D == B.TabIdentifier" for TabIdentifier -- mangled.
static int equated_param(const char *where, const char *name, char *out, size_t cap) {
	if (!where) return 0;
	char want[96];
	snprintf(want, sizeof want, ".%s", name);
	for (const char *p = strstr(where, " == "); p; p = strstr(p + 4, " == ")) {
		const char *rhs = p + 4;
		size_t rl = strcspn(rhs, ",>");
		if (rl < strlen(want) + 1 || strncmp(rhs + rl - strlen(want), want, strlen(want))) continue;
		const char *lhs = p;
		while (lhs > where && lhs[-1] != ' ' && lhs[-1] != '<') lhs--;
		if (param_mangling(lhs, (size_t)(p - lhs), out, cap)) return 1;
	}
	return 0;
}

// The method a requirement is, by the method descriptor this OS exports at its address: what the
// demangler prints for it, "method descriptor for SwiftUI.SelectableTabs.body.getter : A.Body".
// dladdr names the standard library's; SwiftUI's part of the shared cache it does not, so those
// are found among the library's exports below the protocol. Kept by the requirement's address,
// which is one protocol's: a protocol is read again for every stand-in conforming to it.
static char *requirement_text_of(const char *proto_sym, const void *req);

static char *requirement_text(const char *proto_sym, const void *req) {
	static struct strmap kept;
	static char none;
	char key[32];
	int kl = snprintf(key, sizeof key, "%p", req);
	int fresh;
	void **slot = strmap_slot(&kept, key, (size_t)kl, &fresh);
	if (fresh) {
		char *text = requirement_text_of(proto_sym, req);
		*slot = text ? (void *)text : &none;
	}
	return *slot == &none ? NULL : strdup(*slot);
}

static char *requirement_text_of(const char *proto_sym, const void *req) {
	Dl_info di;
	char *named = dladdr(req, &di) && di.dli_sname && di.dli_saddr == req
	              ? demangle_sym(di.dli_sname) : NULL;
	if (named) return named;
	char prefix[512];
	snprintf(prefix, sizeof prefix, "_%.*sP", (int)(strlen(proto_sym) - 2), proto_sym);
	const struct export_list *list = match_exports(prefix);
	for (unsigned k = 0; list && k < list->n; k++) {
		if (!ends(list->names[k], "Tq")) continue;
		if (os_sym(list->names[k] + 1) == req && list->texts[k])
			return strdup(list->texts[k]);
	}
	return NULL;
}

// The dotted name a context descriptor gives itself, its parents' names before its own up to its
// module, into `out`: "AppIntents.CaseDisplayRepresentable". 0 where a parent is not a module or
// a nominal type, or the name does not fit.
static int context_path(const uint32_t *c, char *out, size_t cap) {
	char parts[8][128];
	unsigned n = 0;
	while (c && n < 8) {
		unsigned kind = c[0] & 0x1f;
		const char *name = relative(c + 2);
		if (!name || (kind != 0 && kind != 3 && kind < 16)) return 0;
		snprintf(parts[n++], sizeof parts[0], "%s", name);
		if (kind == 0) break;
		int32_t o = (int32_t)c[1];
		const char *p = o ? (const char *)(c + 1) + (o & ~1) : NULL;
		c = p && (o & 1) ? *(const uint32_t *const *)p : (const uint32_t *)p;
	}
	if (!c || !n || (c[0] & 0x1f) != 0) return 0;
	size_t at = 0;
	out[0] = 0;
	while (n--) {
		int w = snprintf(out + at, cap - at, "%s%s", at ? "." : "", parts[n]);
		if (w < 0 || (size_t)w >= cap - at) return 0;
		at += (size_t)w;
	}
	return 1;
}

// The descriptor symbol of a protocol this OS has, for a reference to it in a requirement
// signature: the protocol itself or View, which dladdr does not name in SwiftUI's part of the
// shared cache, or whatever dladdr says it is. Where it says nothing -- AppIntents'
// StaticDisplayRepresentable refines CaseDisplayRepresentable and TypeDisplayRepresentable,
// both exported, neither named by dladdr on 17.0 -- the descriptor's own name, its module's
// before it, mangled as this OS exports it and held to the same address.
static char *protocol_name(const void *q, const char *self_sym, const void *self) {
	static const void *view;
	if (!view) view = os_sym("$s7SwiftUI4ViewMp");
	Dl_info di;
	const char *name = q == self ? self_sym : q && q == view ? "$s7SwiftUI4ViewMp"
	                 : q && dladdr(q, &di) && di.dli_sname && di.dli_saddr == q ? di.dli_sname
	                 : NULL;
	if (name) return strdup(name[0] == '_' ? name + 1 : name);
	char dotted[512];
	if (!q || ((const uint32_t *)q)[0] % 32 != 3 || !context_path(q, dotted, sizeof dotted))
		return NULL;
	char *psym = match_descriptor(dotted, 1);
	if (psym && os_sym(psym) != q) {
		free(psym);
		psym = NULL;
	}
	return psym;
}

// Which BYTEWISE answer a requirement has, by its descriptor's address; W_DEFAULT for none.
static enum witness bytewise(const void *req) {
	static const void *at[N_BYTEWISE];
	static int looked;
	if (!looked) {
		for (unsigned k = 0; k < N_BYTEWISE; k++) at[k] = os_sym(BYTEWISE[k].requirement);
		looked = 1;
	}
	for (unsigned k = 0; k < N_BYTEWISE; k++)
		if (at[k] && at[k] == req) return BYTEWISE[k].how;
	return W_DEFAULT;
}

// Whether every byte of a stand-in's value is plain data, so that zeros are a value of it: one
// with no storage, or a frozen one of plain data, enums without payloads and structs of those.
static int plain_bytes(const struct sym *s) {
	if (s->kind == K_STANDIN_CLASS) return 0;
	if (!s->frozen) return 1;
	const struct frozen_table *t = (const void *)s->frozen;
	for (uint32_t k = 0; k < t->records; k++) {
		uint32_t kind = t->field[k].kind;
		if (kind != FROZEN_POD && kind != FROZEN_STRUCT && kind != FROZEN_ENUM) return 0;
	}
	return 1;
}

// ---- what the gap says a stand-in is ----
//
// Some requirements have no answer a value's bytes give: what a type's RawValue is, whether a set
// type's Element is itself. Making one up is worse than the zero word -- generic code constrained
// to `RawValue == String` (an AppStorage of the type, a Codable default) reads the raw value as a
// String whatever the table says, and a set whose Element is wrongly itself hands back members
// of the wrong size. So these are answered only where the gap's own symbols say:
//
//   RawValue      the type's rawValue getter or init(rawValue:), whose types are RawValue by
//                 definition -- the result of the one, the parameter of the other
//   Element       Self, where the gap has the type's conformance to OptionSet, whose Element is
//                 Self; 204 of the 27.0 SDK's 209 SetAlgebra types are option sets, and the
//                 five that are not have elements of their own
//
// and the stand-in's layout decides the rest. An option set's whole value is its raw value, so
// the set algebra is the raw value's bits, done on the stand-in's bytes: none for a stand-in
// without storage, whose one value is the empty set, and the one field of a frozen layout that is
// a single integer of the raw value's size (frozen-layouts.txt), which is that raw value.

static struct strmap raw_values;    // a type's name -> the text of its RawValue, or &raw_unclear
static char raw_unclear;
static unsigned char *option_set;   // per symbol: the gap has the stand-in's OptionSet conformance

// The type and parameter of "T.init(rawValue: R) -> T" or "-> T?", or the type and result of
// "T.rawValue.getter : R" (an instance's: a static one is not RawValue), recorded under T.
static void read_raw_value(const char *d) {
	const char *at, *r, *end;
	if (!strncmp(d, "static ", 7)) return;
	if ((at = strstr(d, ".rawValue.getter : "))) {
		r = at + 19;
		end = r + strlen(r);
	} else if ((at = strstr(d, ".init(rawValue: ")) && (end = strstr(at, ") -> "))) {
		r = at + 16;
		size_t tl = (size_t)(at - d);
		const char *res = end + 5;
		if (strncmp(res, d, tl) || (res[tl] && strcmp(res + tl, "?"))) return;
	} else {
		return;
	}
	if (at == d || memchr(d, '<', (size_t)(at - d)) || end == r) return;
	const char *type = without_extension(d);
	if (type >= at) return;
	int fresh;
	void **slot = strmap_slot(&raw_values, type, (size_t)(at - type), &fresh);
	char *text = strndup(r, (size_t)(end - r));
	if (fresh) {
		*slot = text;
		return;
	}
	if (*slot != &raw_unclear && strcmp(*slot, text)) {
		free(*slot);
		*slot = &raw_unclear;
	}
	free(text);
}

static void read_raw_values(void) {
	for (unsigned i = 0; i < nsyms; i++) {
		const char *n = syms[i].name;
		if (!strstr(n, "8rawValue") || !(ends(n, "vg") || ends(n, "fC"))) continue;
		char *d = demangle_sym(n);
		if (d) read_raw_value(d);
		free(d);
	}
}

// The raw value types there is a value of to give, each its zeros but String: what a rawValue
// getter answers where the stand-in has no raw value of its own to copy. The standard library's
// are spelled as swiftc spells them -- String is SS, whose descriptor is $sSSMn, not a name
// match_mangle_type could build -- and CGFloat, renamed to the module this OS keeps it in, is
// mangled as any other type.
static const struct { const char *text, *mangled; unsigned size; } RAW_DEFAULTS[] = {
	{ "Swift.String", "SS", 0 },
	{ "Swift.Int", "Si", 8 }, { "Swift.UInt", "Su", 8 },
	{ "Swift.Int64", "s5Int64V", 8 }, { "Swift.UInt64", "s6UInt64V", 8 },
	{ "Swift.Int32", "s5Int32V", 4 }, { "Swift.UInt32", "s6UInt32V", 4 },
	{ "Swift.Int16", "s5Int16V", 2 }, { "Swift.UInt16", "s6UInt16V", 2 },
	{ "Swift.Int8", "s4Int8V", 1 }, { "Swift.UInt8", "s5UInt8V", 1 }, { "Swift.Bool", "Sb", 1 },
	{ "Swift.Double", "Sd", 8 }, { "Swift.Float", "Sf", 4 },
	{ "CoreGraphics.CGFloat", NULL, 8 }, { "CoreFoundation.CGFloat", NULL, 8 },
};

struct raw_fact {
	int ok;
	char why[200];          // !ok: why there is no RawValue to give
	char mangled[64];       // the RawValue's mangling, for the associated type's word
	int string;             // it is String
	unsigned size;          // otherwise its size: its zeros are a value of it
};

// A stand-in's RawValue, as the gap names it.
static void raw_fact_of(unsigned standin, struct raw_fact *f) {
	memset(f, 0, sizeof *f);
	const char *type = syms[standin].type_name;
	int fresh;
	void **slot = type ? strmap_slot(&raw_values, type, strlen(type), &fresh) : NULL;
	if (!slot || !*slot) {
		snprintf(f->why, sizeof f->why, "RawValue: the gap has neither %s's rawValue getter nor "
		         "its init(rawValue:)", type ? type : "the type");
		return;
	}
	if (*slot == &raw_unclear) {
		snprintf(f->why, sizeof f->why, "RawValue: %s's rawValue and init(rawValue:) name "
		         "different types", type);
		return;
	}
	char *text = match_transform(*slot, NULL);
	const char *t = text ? text : *slot;
	unsigned k = 0, nk = sizeof RAW_DEFAULTS / sizeof *RAW_DEFAULTS;
	while (k < nk && strcmp(RAW_DEFAULTS[k].text, t)) k++;
	char *m = k == nk ? NULL : RAW_DEFAULTS[k].mangled ? strdup(RAW_DEFAULTS[k].mangled)
	                                                   : match_mangle_type(t);
	// The runtime resolves the word by finding the type's descriptor: it has to be this OS's.
	char mn[96];
	if (m) snprintf(mn, sizeof mn, "$s%sMn", m);
	if (k == nk)
		snprintf(f->why, sizeof f->why, "RawValue %s: a type the layer has no value of", t);
	else if (!m || strlen(m) >= sizeof f->mangled || !os_sym(mn))
		snprintf(f->why, sizeof f->why, "RawValue %s: no descriptor of it on this OS", t);
	else {
		f->ok = 1;
		snprintf(f->mangled, sizeof f->mangled, "%s", m);
		f->string = !RAW_DEFAULTS[k].size;
		f->size = RAW_DEFAULTS[k].size;
	}
	free(m);
	free(text);
}

// The bytes an option set stand-in has, into *size: none, or the one plain integer field of its
// frozen layout. 0 for any other layout, whose bytes are not its raw value.
static int option_bytes(const struct sym *s, unsigned *size) {
	if (s->kind != K_STANDIN) return 0;
	if (!s->frozen) {
		*size = 0;
		return 1;
	}
	const struct frozen_table *t = (const void *)s->frozen;
	unsigned n = t->field[0].size;
	if (t->records != 1 || t->field[0].kind != FROZEN_POD || t->field[0].align != n ||
	    (n != 1 && n != 2 && n != 4 && n != 8))
		return 0;
	*size = n;
	return 1;
}

// Whether a stand-in's Element is itself and its bytes are its raw value, as an option set's.
static int option_set_ok(unsigned standin, char *why, size_t whylen) {
	unsigned size;
	if (!option_set || !option_set[standin]) {
		snprintf(why, whylen, "Element: the gap does not say %s is an OptionSet, whose Element is "
		         "itself", syms[standin].type_name ? syms[standin].type_name : "the type");
		return 0;
	}
	if (!option_bytes(&syms[standin], &size)) {
		snprintf(why, whylen, "an option set whose layout is not one integer, its raw value");
		return 0;
	}
	return 1;
}

// Which SPECIAL requirement a descriptor is; W_DEFAULT for none.
static enum witness special_of(const void *req) {
	static const void *at[N_SPECIAL];
	static int looked;
	if (!looked) {
		for (unsigned k = 0; k < N_SPECIAL; k++) at[k] = os_sym(SPECIAL[k].requirement);
		looked = 1;
	}
	for (unsigned k = 0; k < N_SPECIAL; k++)
		if (at[k] && at[k] == req) return SPECIAL[k].how;
	return W_DEFAULT;
}

// A SPECIAL requirement's answer for this stand-in, into `w`; 0 with `why` set where it has none.
static int special_answer(enum witness how, unsigned standin, struct witness_req *w, char *why,
                          size_t whylen) {
	const struct sym *s = &syms[standin];
	struct raw_fact raw;
	unsigned size = 0;
	int option = option_set && option_set[standin] && option_bytes(s, &size);
	switch (how) {
	case W_RAW_ZERO:
	case W_RAW_NIL:
		raw_fact_of(standin, &raw);
		if (!raw.ok) {
			snprintf(why, whylen, "%s", raw.why);
			return 0;
		}
		if (option && size && (raw.string || raw.size != size)) {
			snprintf(why, whylen, "an option set of %u bytes whose raw value is not", size);
			return 0;
		}
		if (how == W_RAW_NIL) {
			// An option set is made from any raw value; another type's own cases are not this
			// OS's to name, so no raw value makes one.
			w->how = raw.string ? W_RAW_NIL_STRING : option ? W_RAW_SOME : W_RAW_NIL;
		} else if (option && size) {
			w->how = W_COPY_SELF;
		} else {
			w->how = raw.string ? W_RAW_STRING : W_RAW_ZERO;
			w->param = raw.size;
		}
		return 1;
	case W_MIRROR:
		// The mirror's subject is self, handed over as the initialiser's own: plain data only.
		if (!plain_bytes(s)) {
			snprintf(why, whylen, "customMirror of a value that is not plain data");
			return 0;
		}
		w->how = W_MIRROR;
		return 1;
	default:
		// The option set's own requirements and the set algebra on its bits.
		if (!option_set_ok(standin, why, whylen)) return 0;
		w->how = how;
		return 1;
	}
}

// ---- what a stand-in's own members say its associated types are ----
//
// swiftc infers an associated type nothing names from the witnesses it finds: FormatStyle's
// format(A.FormatInput) -> A.FormatOutput, witnessed by AnchoredRelativeFormatStyle's
// format(Foundation.Date) -> Swift.String, makes FormatInput Date and FormatOutput String. A
// stand-in's members the app imports are the gap's symbols below its descriptor's name, so where
// one has the name of a requirement that mentions A.<name>, the two texts are read side by side
// -- the same text but where the requirement has A, which is the type's own name, and A.<name>,
// which stands for one type -- and that type is the answer. Every member that matches has to say
// the same. The conforming type itself, which a protocol without such a member is still answered
// with, is no answer to generic code constrained to the real type: the Claude app's
// LaterOnlyFormatStyle<F> requires F.FormatOutput == String, and does not form with
// AnchoredRelativeFormatStyle unless its FormatOutput is String.

static unsigned *by_name;           // the gap's symbols in name order, for a type's members
static unsigned n_by_name;

// The first in by_name whose name is not below `prefix`.
static unsigned first_not_below(const char *prefix) {
	unsigned lo = 0, hi = n_by_name;
	while (lo < hi) {
		unsigned mid = lo + (hi - lo) / 2;
		if (strcmp(syms[by_name[mid]].name, prefix) < 0) lo = mid + 1;
		else hi = mid;
	}
	return lo;
}

static int ident_char(char c) {
	return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
}

// Where the type that starts at m[j] ends: before `stop` at its own depth, or before a bracket
// that closes one it is inside; the end of the text where `stop` is 0. -1 where it does not end.
static size_t type_end(const char *m, size_t j, char stop) {
	int depth = 0;
	for (size_t k = j; m[k]; k++) {
		char c = m[k];
		int arrow = c == '>' && k && m[k - 1] == '-';
		if (!depth && k > j && c == stop && !arrow) return k;
		if (c == '(' || c == '[' || (c == '<' && !arrow)) depth++;
		else if (c == ')' || c == ']' || (c == '>' && !arrow)) {
			if (!depth) return stop ? (size_t)-1 : k;
			depth--;
		}
	}
	return stop ? (size_t)-1 : strlen(m);
}

// One A.<name> of a requirement's text and the type it stood for in a member's.
struct slot { char name[64]; const char *at; size_t n; };
#define MAX_SLOTS 8

// Reads a requirement's text after "<protocol>." and a member's after "<type>." side by side: the
// same characters, but where the requirement has A (Self) the member has `self`, and where it has
// A.<name> the member has a type, recorded in `slots`. 1 where they match to the end. A
// requirement that names another generic parameter or a member of an associated type has
// nothing a member's text can be read against.
static int side_by_side(const char *r, const char *m, const char *self, struct slot *slots,
                        unsigned *nslots) {
	size_t i = 0, j = 0;
	*nslots = 0;
	while (r[i]) {
		int token = r[i] == 'A' && (!i || (!ident_char(r[i - 1]) && r[i - 1] != '.'));
		if (token && !ident_char(r[i + 1]) && r[i + 1] != '.') {
			size_t e = type_end(m, j, r[i + 1]);
			if (e == (size_t)-1 || e - j != strlen(self) || strncmp(m + j, self, e - j)) return 0;
			i++, j = e;
			continue;
		}
		if (token && r[i + 1] == '.' && ident_char(r[i + 2])) {
			size_t n = 0;
			while (ident_char(r[i + 2 + n])) n++;
			char after = r[i + 2 + n];
			if (after == '.' || after == '<' || n >= sizeof slots[0].name || *nslots == MAX_SLOTS)
				return 0;
			size_t e = type_end(m, j, after);
			if (e == (size_t)-1 || e == j) return 0;
			struct slot *s = &slots[(*nslots)++];
			snprintf(s->name, sizeof s->name, "%.*s", (int)n, r + i + 2);
			s->at = m + j;
			s->n = e - j;
			i += 2 + n, j = e;
			continue;
		}
		if (r[i] != m[j]) return 0;
		i++, j++;
	}
	return !m[j];
}

// The protocol's dotted name, as its descriptor's text gives it, kept per descriptor symbol.
static const char *protocol_text(const char *proto_sym) {
	static struct strmap kept;
	int fresh;
	void **slot = strmap_slot(&kept, proto_sym, strlen(proto_sym), &fresh);
	if (fresh) {
		static const char pfx[] = "protocol descriptor for ";
		char *d = demangle_sym(proto_sym);
		*slot = d && !strncmp(d, pfx, sizeof pfx - 1) ? strdup(d + sizeof pfx - 1) : NULL;
		free(d);
	}
	return *slot;
}

// A requirement's text after "<protocol>.", and whether it is static; NULL for one this OS's
// demangler does not name, or of another protocol (an inherited one is named for its own).
static const char *requirement_rest(const char *text, const char *proto, int *is_static) {
	static const char pfx[] = "method descriptor for ";
	if (!text || !proto || strncmp(text, pfx, sizeof pfx - 1)) return NULL;
	const char *t = text + sizeof pfx - 1;
	*is_static = !strncmp(t, "static ", 7);
	if (*is_static) t += 7;
	size_t pl = strlen(proto);
	return !strncmp(t, proto, pl) && t[pl] == '.' ? t + pl + 1 : NULL;
}

// The member name a requirement's text starts with, where it is an identifier: "format",
// "defaultValue", "init". 0 for an operator or a subscript, which a member's mangling does not
// spell as one.
static size_t member_name(const char *rest) {
	size_t n = 0;
	while (ident_char(rest[n])) n++;
	return n && (rest[n] == '(' || rest[n] == '.' || rest[n] == '<') &&
	       strncmp(rest, "subscript", n) ? n : 0;
}

// The types the stand-in's own members named like a requirement say its A.<name>s are, added to
// `found` (a name's type text, renamed to this OS's names, or "\1" where two disagree).
static void read_members(unsigned standin, const char *rest, int is_static, struct strmap *found) {
	size_t nl = member_name(rest);
	const struct sym *s = &syms[standin];
	if (!nl || !s->type_name || !ends(s->name, "Mn")) return;
	int init = nl == 4 && !strncmp(rest, "init", 4);
	char prefix[1024], ident[96];
	size_t pl = strlen(s->name) - 2;
	if (pl >= sizeof prefix) return;
	snprintf(prefix, sizeof prefix, "%.*s", (int)pl, s->name);
	snprintf(ident, sizeof ident, "%zu%.*s", nl, (int)nl, rest);
	static const char *fn[] = { "F", "FZ", "vg", "vgZ", NULL }, *init_fn[] = { "fC", NULL };
	size_t tl = strlen(s->type_name);
	for (unsigned k = first_not_below(prefix); k < n_by_name; k++) {
		const char *name = syms[by_name[k]].name;
		if (strncmp(name, prefix, pl)) break;
		// Its own member, or one an extension declares: the identifier soon after the type's.
		if (!any_ends(name, init ? init_fn : fn)) continue;
		if (!init) {
			const char *at = strstr(name + pl, ident);
			if (!at || at - (name + pl) > 40) continue;
		}
		char *d = demangle_sym(name);
		const char *t = d;
		int st = t && !strncmp(t, "static ", 7);
		if (st) t += 7;
		if (t) t = without_extension(t);
		struct slot slots[MAX_SLOTS];
		unsigned n;
		if (t && st == is_static && !strncmp(t, s->type_name, tl) && t[tl] == '.' &&
		    side_by_side(rest, t + tl + 1, s->type_name, slots, &n)) {
			for (unsigned k2 = 0; k2 < n; k2++) {
				char text[512];
				snprintf(text, sizeof text, "%.*s", (int)slots[k2].n, slots[k2].at);
				char *renamed = match_transform(text, NULL);
				const char *v = renamed ? renamed : text;
				int fresh;
				void **slot = strmap_slot(found, slots[k2].name, strlen(slots[k2].name), &fresh);
				if (fresh) *slot = strdup(v);
				else if (strcmp(*slot, "\1") && strcmp(*slot, v)) {
					free(*slot);
					*slot = strdup("\1");
				}
				free(renamed);
			}
		}
		free(d);
	}
}

// ---- types as the table's words spell them ----
//
// An inferred type is a demangled text, which the table's word has to be the mangling of. The
// standard library's own are its substitutions -- String is SS, whose descriptor is $sSSMn, not
// one a name spells -- Optional, Array and Dictionary the sugar's, and any other a dotted path
// whose kind letter at each level is the one this OS's descriptor or the gap's stand-in has.
// Each is checked by demangling it back to the text it came from. A stand-in is written as a
// symbolic reference to its descriptor, which the runtime resolves where it could not look the
// layer's type up by name: spelled "#<k>;" here for symbol k, until its word is emitted. Such a
// type is the canonical form a same-type requirement compares, as well.

static const struct { const char *text, *mangled; } STD_TYPES[] = {
	{ "Swift.String", "SS" }, { "Swift.Int", "Si" }, { "Swift.UInt", "Su" }, { "Swift.Bool", "Sb" },
	{ "Swift.Double", "Sd" }, { "Swift.Float", "Sf" }, { "Swift.Character", "SJ" },
	{ "Swift.Substring", "Ss" }, { "Swift.Unicode.Scalar", "Sc" },
	{ "Swift.ObjectIdentifier", "SO" }, { "Swift.UnsafeRawPointer", "SV" },
	{ "Swift.UnsafeMutableRawPointer", "Sv" }, { "Swift.UnsafeRawBufferPointer", "SW" },
	{ "Swift.UnsafeMutableRawBufferPointer", "Sw" },
};
// The generic ones, before their arguments, and what they require of their first: nothing,
// Hashable -- which a stand-in there is then made -- or more than a stand-in is answered with
// here (Comparable), so none is taken.
enum { NEEDS_NOTHING, NEEDS_HASHABLE, NEEDS_MORE };
static const struct { const char *text, *mangled; int needs; } STD_GENERICS[] = {
	{ "Swift.Array", "Sa", NEEDS_NOTHING }, { "Swift.Dictionary", "SD", NEEDS_HASHABLE },
	{ "Swift.Set", "Sh", NEEDS_HASHABLE }, { "Swift.Optional", "Sq", NEEDS_NOTHING },
	{ "Swift.Range", "Sn", NEEDS_MORE }, { "Swift.ClosedRange", "SN", NEEDS_MORE },
	{ "Swift.UnsafePointer", "SP", NEEDS_NOTHING }, { "Swift.UnsafeMutablePointer", "Sp", NEEDS_NOTHING },
	{ "Swift.UnsafeBufferPointer", "SR", NEEDS_NOTHING },
	{ "Swift.UnsafeMutableBufferPointer", "Sr", NEEDS_NOTHING },
};

struct mangled {
	char s[256];
	size_t n;
	int refs;               // stand-ins referred to
	unsigned hashable[4];   // stand-ins a Set's element or a Dictionary's key, which must be
	unsigned nhashable;     //   Hashable for the type to form
};

static int put_m(struct mangled *m, const char *s, size_t n) {
	if (m->n + n + 1 > sizeof m->s) return 0;
	memcpy(m->s + m->n, s, n);
	m->n += n;
	m->s[m->n] = 0;
	return 1;
}

static int put_ref(struct mangled *m, unsigned k) {
	char ref[16];
	int n = snprintf(ref, sizeof ref, "#%u;", k);
	m->refs++;
	return put_m(m, ref, (size_t)n);
}

// A stand-in's descriptor's mangling, spelled out: its symbol less "_$s" and "Mn".
static int spelled(unsigned k, char *out, size_t cap) {
	const char *n = syms[k].name;
	size_t l = strlen(n);
	return l > 5 && !strncmp(n, "_$s", 3) && ends(n, "Mn") &&
	       snprintf(out, cap, "%.*s", (int)(l - 5), n + 3) < (int)cap;
}

// A dotted path's mangling, a module and the nominal types in it, each nominal's kind letter the
// one a descriptor of this OS's or the gap's has, into `m`: spelled out for this OS's type or the
// pack's, a reference for a stand-in. 0 for any other path.
static int mangle_path(const char *t, size_t n, struct mangled *m) {
	// A stand-in by the name its descriptor carries, which its own mangling spells whatever its
	// parents are -- IKRig.Joint's parent IKRig may be in no gap at all.
	int named = standin_named(t, n);
	if (named < 0) named = class_standin_named(t, n);
	if (named >= 0 && is_standin(&syms[named]))
		return syms[named].kind != K_STANDIN_GENERIC && put_ref(m, (unsigned)named);
	char out[512];
	size_t o = 0, at = 0;
	int level = 0, standin = -1;
	while (at < n) {
		size_t e = at;
		while (e < n && t[e] != '.') e++;
		if (e == at || e - at > 200) return 0;
		for (size_t k = at; k < e; k++) if (!ident_char(t[k])) return 0;
		int w;
		if (!level && e - at == 5 && !strncmp(t + at, "Swift", 5)) w = snprintf(out + o, sizeof out - o, "s");
		else if (!level && e - at == 3 && !strncmp(t + at, "__C", 3)) w = snprintf(out + o, sizeof out - o, "So");
		else w = snprintf(out + o, sizeof out - o, "%zu%.*s", e - at, (int)(e - at), t + at);
		if (w < 0 || (size_t)w >= sizeof out - o - 4) return 0;
		o += (size_t)w;
		if (level) {
			static const char kinds[] = "VOC";
			int found = 0;
			standin = -1;
			for (unsigned k = 0; k < 3 && !found; k++) {
				char sym[600];
				snprintf(sym, sizeof sym, "_$s%.*s%cMn", (int)o, out, kinds[k]);
				int g = find_sym(sym);
				if (g >= 0 && is_standin(&syms[g])) {
					standin = g;
					found = 1;
				} else if ((g >= 0 && syms[g].kind == K_SKIP) || os_sym(sym + 1)) {
					found = 1;
				}
				if (found) out[o++] = kinds[k], out[o] = 0;
			}
			if (!found) return 0;
		}
		level++;
		at = e + 1;
	}
	if (level < 2) return 0;
	if (standin >= 0) {
		// A generic stand-in is no type without its arguments, and a reference to one with them
		// would ask the runtime to instantiate it.
		if (syms[standin].kind == K_STANDIN_GENERIC) return 0;
		return put_ref(m, (unsigned)standin);
	}
	return put_m(m, out, o);
}

static int mangle_text(const char *t, size_t n, struct mangled *m);

static int answer_standin(const char *type);

// A generic argument, appended to `m`: anything of this OS's; a stand-in only where the type asks
// nothing of it, or asks Hashable of its first argument and the argument is the stand-in whole,
// which the stand-in's own conformance is then planned for.
static int mangle_argument(const char *t, size_t n, int first, int needs, struct mangled *m) {
	size_t at = m->n;
	int refs = m->refs;
	if (!mangle_text(t, n, m)) return 0;
	if (m->refs == refs || needs == NEEDS_NOTHING) return 1;
	int k = answer_standin(m->s + at);
	if (needs != NEEDS_HASHABLE || !first || k < 0 || m->nhashable == 4) return 0;
	m->hashable[m->nhashable++] = (unsigned)k;
	return 1;
}

// The mangling of the type a demangled text names, appended to `m`, or 0.
static int mangle_text(const char *t, size_t n, struct mangled *m) {
	if (!n) return 0;
	if (t[n - 1] == '?') return mangle_text(t, n - 1, m) && put_m(m, "Sg", 2);
	if (n == 2 && !strncmp(t, "()", 2)) return put_m(m, "yt", 2);
	if (t[0] == '[' && t[n - 1] == ']') {
		if (match_open(t, n - 1) != 0) return 0;
		// [K : V] has a colon outside every bracket inside its own.
		int depth = 0;
		size_t colon = 0;
		for (size_t k = 1; k + 1 < n && !colon; k++) {
			if (t[k] == '(' || t[k] == '[' || t[k] == '<') depth++;
			else if (t[k] == ')' || t[k] == ']' || (t[k] == '>' && t[k - 1] != '-')) depth--;
			else if (!depth && !strncmp(t + k, " : ", 3)) colon = k;
		}
		if (!colon)
			return put_m(m, "Say", 3) && mangle_argument(t + 1, n - 2, 1, NEEDS_NOTHING, m) &&
			       put_m(m, "G", 1);
		return put_m(m, "SDy", 3) && mangle_argument(t + 1, colon - 1, 1, NEEDS_HASHABLE, m) &&
		       mangle_argument(t + colon + 3, n - colon - 4, 0, NEEDS_HASHABLE, m) &&
		       put_m(m, "G", 1);
	}
	size_t lt = 0;
	while (lt < n && t[lt] != '<') lt++;
	if (lt < n) {
		// A generic nominal: the standard library's own, whose requirements are known, or another
		// of this OS's with arguments of this OS's, whose requirements the runtime checks when the
		// word is resolved (answer_metadata).
		if (t[n - 1] != '>' || match_open(t, n - 1) != lt) return 0;
		int needs = NEEDS_MORE, std = 0;
		for (unsigned k = 0; k < sizeof STD_GENERICS / sizeof *STD_GENERICS && !std; k++)
			if (strlen(STD_GENERICS[k].text) == lt && !strncmp(t, STD_GENERICS[k].text, lt)) {
				if (!put_m(m, STD_GENERICS[k].mangled, 2)) return 0;
				needs = STD_GENERICS[k].needs;
				std = 1;
			}
		int refs = m->refs;
		if (!std && (!mangle_path(t, lt, m) || m->refs != refs)) return 0;
		size_t st[8], en[8];
		int na = match_split(t, lt + 1, n - 1, st, en, 8);
		if (na <= 0 || !put_m(m, "y", 1)) return 0;
		for (int a = 0; a < na; a++)
			if (!mangle_argument(t + st[a], en[a] - st[a], !a, needs, m)) return 0;
		return put_m(m, "G", 1);
	}
	for (unsigned k = 0; k < sizeof STD_TYPES / sizeof *STD_TYPES; k++)
		if (strlen(STD_TYPES[k].text) == n && !strncmp(t, STD_TYPES[k].text, n))
			return put_m(m, STD_TYPES[k].mangled, strlen(STD_TYPES[k].mangled));
	return mangle_path(t, n, m);
}

// The mangling with every stand-in spelled out, which the demangler can read back.
static int spelled_out(const char *mangled, char *out, size_t cap) {
	size_t o = 0;
	for (const char *p = mangled; *p; p++) {
		if (*p != '#') {
			if (o + 2 > cap) return 0;
			out[o++] = *p;
			continue;
		}
		char name[600];
		if (!spelled((unsigned)strtoul(p + 1, (char **)&p, 10), name, sizeof name) ||
		    o + strlen(name) + 1 > cap)
			return 0;
		memcpy(out + o, name, strlen(name));
		o += strlen(name);
	}
	out[o] = 0;
	return 1;
}

// The answer type for a type's text -- "#<k>;" for stand-in k, Self's own included -- checked by
// demangling it back, into `m`. 0 where it has none.
static int answer_type(const char *text, struct mangled *m) {
	memset(m, 0, sizeof *m);
	if (!mangle_text(text, strlen(text), m)) return 0;
	char spelt[1024], check[1100];
	if (!spelled_out(m->s, spelt, sizeof spelt)) return 0;
	snprintf(check, sizeof check, "$s%sD", spelt);
	char *back = demangle_one(check);
	int same = back && !strcmp(back, text);
	free(back);
	return same;
}

// An answer type for the log: its mangling, each stand-in in it by its name.
static const char *shown(const char *type, char *out, size_t cap) {
	size_t o = 0;
	for (const char *c = type; *c && o + 1 < cap; c++) {
		if (*c != '#') {
			out[o++] = *c;
			continue;
		}
		unsigned k = (unsigned)strtoul(c + 1, (char **)&c, 10);
		int w = snprintf(out + o, cap - o, "{%s}", syms[k].type_name ? syms[k].type_name : "?");
		o = w > 0 && (size_t)w < cap - o ? o + (size_t)w : cap - 1;
	}
	out[o] = 0;
	return out;
}

// The stand-in an answer type is, whole, or -1.
static int answer_standin(const char *type) {
	if (type[0] != '#') return -1;
	char *end;
	unsigned long k = strtoul(type + 1, &end, 10);
	return end[0] == ';' && !end[1] ? (int)k : -1;
}

// This OS's metadata for an answer type that names no stand-in, asked of the runtime as the
// table's word would be: NULL where it does not resolve, or a generic type's requirements fail.
static const void *answer_metadata(const char *type) {
	typedef const void *(*by_name_fn)(const char *, size_t, const void *, const void *const *);
	by_name_fn by_name_of = (by_name_fn)os_sym("swift_getTypeByMangledNameInContext");
	return by_name_of && !strchr(type, '#') ? by_name_of(type, strlen(type), NULL, NULL) : NULL;
}

// ---- a result built through x8 ----
//
// A requirement whose result is Self or one of its associated types -- swiftc returns either
// through x8 to any caller, the result being abstract to it, whatever the type (measured with
// swiftc -emit-ir and -S against the 27.0 SDK at a 17.0 target: format(_:) of a type whose
// FormatOutput is String or Int, next() of an Iterator of Int, Date or itself, a key's static
// defaultValue of Bool, String or Date, AdditiveArithmetic's zero and +, ParseStrategy's parse;
// a protocol's own concrete result, CustomStringConvertible's description, comes back in x0 and
// x1 instead) -- gets a value of the type its table answers it with, written there:
//
//   String              the empty string's two words (W_RAW_STRING)
//   an integer, Bool, a float   its zeros (W_RAW_ZERO)
//   an Array, a Set, a Dictionary   the runtime's empty one, its storage word (W_EMPTY_*); nil of
//                       its Optional is the null word
//   a stand-in without storage, an empty type, ()   nothing to write (W_NOTHING)
//   any other           what the pack's oslift_default_value builds from the type's metadata
//                       (W_BUILT, shim/layer_helpers.c), the same call a built result's stub
//                       makes: a plan per witness naming the type's descriptor -- this OS's by
//                       name, which oslift_default_check here says it builds a value of, or a
//                       stand-in's own, which it does where its bytes are plain data (zeros) or
//                       it is a frozen enum (its first case) -- and nil of an Optional of either
//
// Its parameters are borrowed and left alone, as a witness that reads none of them may: swiftc
// passes every parameter guaranteed but one it marks __owned or consuming, which the requirement's
// text says, and which is refused rather than leaked. Self, which a __consuming method takes
// owned without the text saying so (Sequence.makeIterator), is left alone only where it is plain
// data, with nothing to release. An async or typed-throws requirement is not answered here; an
// untyped throw is never made, x21 coming back as the caller zeroed it.

typedef int (*default_check_fn)(const void *descriptor, uint32_t flags, char *why, size_t cap);

static default_check_fn default_check(void) {
	static default_check_fn check;
	static int looked;
	if (!looked) {
		check = pack_handle ? (default_check_fn)dlsym(pack_handle, "oslift_default_check") : NULL;
		looked = 1;
	}
	return check;
}

// Whether a requirement's result is Self, one of its associated types or the Optional of either,
// with nothing in its text a witness that reads none of its parameters cannot answer: `assoc` the
// associated type ("" for Self), *async whether it is an async function's. 0 with `why` set
// otherwise. A subscript's read coroutine, "subscript.read : (A.Index) -> A.Element", reads as a
// function of its index.
static int buildable_result(const char *rest, char *assoc, size_t cap, int *optional, int *async,
                            char *concrete, size_t concrete_cap, char *why, size_t whylen) {
	if (concrete_cap) concrete[0] = 0;
	const char *res = strstr(rest, ".getter : ");
	*async = 0;
	if (res && member_name(rest) && rest + member_name(rest) == res) {
		res += 10;
	} else {
		// The parameter list, the first bracket outside a generic signature, and after it the
		// effects and the arrow: "parse(A.ParseInput) throws -> A.ParseOutput".
		size_t open = 0, close = 0;         // open is the bracket's place plus one
		int depth = 0;
		for (size_t k = 0; rest[k] && !close; k++) {
			char c = rest[k];
			if (c == '(' && !depth && !open) open = k + 1;
			if (c == '(' || c == '[' || c == '<') depth++;
			else if (c == ')' || c == ']' || (c == '>' && k && rest[k - 1] != '-'))
				if (!--depth && open && c == ')') close = k;
		}
		const char *arrow = close ? strstr(rest + close, " -> ") : NULL;
		if (!arrow) {
			snprintf(why, whylen, "no result in its text");
			return 0;
		}
		res = arrow + 4;
		char effects[256];
		snprintf(effects, sizeof effects, "%.*s", (int)(arrow - rest - close - 1),
		         rest + close + 1);
		*async = strstr(effects, "async") != NULL;
		if (strstr(effects, "throws(")) {
			snprintf(why, whylen, "a typed throw, whose error comes back otherwise");
			return 0;
		}
		char params[2048];
		snprintf(params, sizeof params, "%.*s", (int)(close - open + 1), rest + open - 1);
		if (strstr(params, "__owned") || strstr(params, "consuming")) {
			snprintf(why, whylen, "a parameter it takes owned, which it would have to release");
			return 0;
		}
	}
	size_t n = strlen(res);
	*optional = n > 1 && res[n - 1] == '?';
	n -= (size_t)*optional;
	if (n == 1 && res[0] == 'A') {
		assoc[0] = 0;
		return 1;
	}
	if (n > 2 && !strncmp(res, "A.", 2) && n - 2 < cap) {
		for (size_t k = 2; k < n; k++)
			if (!ident_char(res[k])) goto other;
		snprintf(assoc, cap, "%.*s", (int)(n - 2), res + 2);
		return 1;
	}
other:
	// Some other type: what it is, for a caller that can build one of its own (W_INIT).
	if (concrete_cap && n < concrete_cap) snprintf(concrete, concrete_cap, "%.*s", (int)n, res);
	snprintf(why, whylen, "a result that is neither Self nor one of its associated types");
	return 0;
}

// How a value of answer type `type` -- or nil of its Optional -- is written through x8, into `w`;
// 0 with `why` set where nothing is. `label` is what the pack's helper reports the call as.
static int built_answer(const char *type, int optional, const char *label, struct witness_req *w,
                        char *why, size_t whylen) {
	int k = answer_standin(type);
	default_check_fn check = default_check();
	uint32_t flags = optional ? OSLIFT_DEFAULT_OPTIONAL : 0;
	const char *descriptor = NULL;
	char desc[300];
	w->built_what = optional ? BUILT_NIL : BUILT_ZERO;
	if (k >= 0) {
		const struct sym *s = &syms[k];
		// Without a frozen layout a stand-in, struct or enum, generic or not, is the empty tuple's
		// bytes: none, and nil of its Optional the Optional's own tag byte, 1, as the stubs give
		// them (standin_ret in mklayer_stubs.c).
		if ((s->kind == K_STANDIN || s->kind == K_STANDIN_GENERIC) && !s->frozen) {
			w->how = optional ? W_NIL_TAG : W_NOTHING;
			w->built_what = optional ? BUILT_NIL : BUILT_NOTHING;
			return 1;
		}
		if (s->kind != K_STANDIN) {
			snprintf(why, whylen, "%s: a class, or a generic stand-in laid out from a table, of "
			         "which no value comes back through x8", s->type_name ? s->type_name : s->name);
			return 0;
		}
		if (!optional && !(s->nominal == 'V' && plain_bytes(s)) &&
		    !(s->nominal == 'O' && s->frozen_cases)) {
			snprintf(why, whylen, "%s: a stand-in whose value is not plain data or a case",
			         s->type_name ? s->type_name : s->name);
			return 0;
		}
		if (!optional && s->nominal == 'O') w->built_what = BUILT_CASE;
	} else if (!strncmp(type, "Say", 3) || !strncmp(type, "Shy", 3) || !strncmp(type, "SDy", 3)) {
		// The runtime's empty one whatever its elements are.
		if (optional) {
			w->how = W_RAW_ZERO;
			w->param = 8;
		} else {
			w->how = type[1] == 'a' ? W_EMPTY_ARRAY : type[1] == 'h' ? W_EMPTY_SET : W_EMPTY_DICT;
			w->built_what = type[1] == 'a' ? BUILT_ARRAY : type[1] == 'h' ? BUILT_SET : BUILT_DICT;
		}
		return 1;
	} else if (strchr(type, '#')) {
		snprintf(why, whylen, "a type with a stand-in among its arguments");
		return 0;
	} else if (is_empty_type(type) || !strcmp(type, "yt")) {
		if (optional) {
			snprintf(why, whylen, "an Optional of a type with no storage");
			return 0;
		}
		w->how = W_NOTHING;
		w->built_what = BUILT_NOTHING;
		return 1;
	} else {
		if (!optional && !strcmp(type, "SS")) {
			w->how = W_RAW_STRING;
			w->built_what = BUILT_STRING;
			return 1;
		}
		// The empty Range<Int>, 0..<0: two words of zero.
		if (!optional && !strcmp(type, RANGE_OF_INT)) {
			w->how = W_RAW_ZERO;
			w->param = 16;
			return 1;
		}
		for (unsigned r = 0; !optional && r < sizeof RAW_DEFAULTS / sizeof *RAW_DEFAULTS; r++)
			if (RAW_DEFAULTS[r].mangled && RAW_DEFAULTS[r].size &&
			    !strcmp(RAW_DEFAULTS[r].mangled, type)) {
				w->how = W_RAW_ZERO;
				w->param = RAW_DEFAULTS[r].size;
				return 1;
			}
		// A nominal type of this OS's, or the pack's, not generic: its descriptor.
		size_t tl = strlen(type);
		if (!tl || type[tl - 1] == 'G' || snprintf(desc, sizeof desc, "$s%sMn", type) >= (int)sizeof desc) {
			snprintf(why, whylen, "a generic type, which a plan holds no arguments of");
			return 0;
		}
		char under[310];
		snprintf(under, sizeof under, "_%s", desc);
		int g = find_sym(under);
		const uint32_t *td = g >= 0 && syms[g].kind == K_SKIP && pack_handle
		                     ? dlsym(pack_handle, desc) : g < 0 ? os_sym(desc) : NULL;
		if (!td) {
			snprintf(why, whylen, "no descriptor %s on this OS", desc);
			return 0;
		}
		if ((td[0] & 0x1f) == 16) {
			snprintf(why, whylen, "a class, whose instance the pack's helper hands back in x0");
			return 0;
		}
		char check_why[256] = "";
		int how = check ? check(td, flags, check_why, sizeof check_why) : OSLIFT_DEFAULT_NONE;
		if (!how) {
			snprintf(why, whylen, "no value built from the metadata of %s: %s", desc,
			         check ? check_why : "no pack to ask");
			return 0;
		}
		w->built_what = how == OSLIFT_DEFAULT_NIL ? BUILT_NIL : how == OSLIFT_DEFAULT_CASE
		                ? BUILT_CASE : how == OSLIFT_DEFAULT_FIELDS ? BUILT_FIELDS : BUILT_ZERO;
		descriptor = desc;
	}
	if (!check) {
		snprintf(why, whylen, "no pack whose oslift_default_value would build it");
		return 0;
	}
	w->how = W_BUILT;
	w->plan = calloc(1, sizeof *w->plan);
	w->plan->descriptor = descriptor ? strdup(descriptor) : NULL;
	w->plan->standin = k >= 0 ? (unsigned)k : 0;
	w->plan->flags = flags;
	w->plan->label = strdup(label);
	return 1;
}

// ---- same-type requirements ----
//
// A protocol's requirement signature can equate an associated type with another's, or with one of
// its own: Sequence's Element is its Iterator's Element. Generic code takes that for granted --
// for x in s allocates for s.Element and has the Iterator write an Optional of its own Element
// into it -- so a table whose answers disagree with it writes past what its caller made room for.
// Where Element was answered with the type itself for want of anything better, it is answered
// with what Iterator's conformance says instead, as swiftc infers it; where both were answered by
// something, they have to agree. A term is read off its mangled name: Self, Self's associated
// type, one of that type's own, or a type this OS has.

enum { T_UNREAD, T_SELF, T_MEMBER, T_NESTED, T_TYPE };
struct term { int kind; char a[64], b[64]; struct mangled type; };

// The length of a mangled name in a protocol's records, its symbolic references -- a byte 1 to
// 0x17 and four bytes, 0x18 to 0x1f and eight, which 17.0's descriptors spell a protocol with
// (Identifiable's `2ID<ref>Qz`) -- read over rather than taken for its end; *refs whether it has
// any.
static size_t mangled_len(const char *m, int *refs) {
	size_t n = 0;
	*refs = 0;
	while (m[n]) {
		unsigned char c = (unsigned char)m[n];
		if (c > 0x1f) { n++; continue; }
		*refs = 1;
		n += c <= 0x17 ? 5 : 9;
	}
	return n;
}

// The first '_' of m[from, to) outside a symbolic reference, or NULL.
static const char *underscore(const char *m, size_t from, size_t to) {
	for (size_t k = from; k < to;) {
		unsigned char c = (unsigned char)m[k];
		if (c == '_') return m + k;
		k += c > 0x1f ? 1 : c <= 0x17 ? 5 : 9;
	}
	return NULL;
}

// Whether a requirement signature's parameter is Self's own associated type, "<name><protocol>Qz",
// rather than a member of one.
static int own_member(const char *param) {
	int refs;
	size_t n = mangled_len(param, &refs);
	char *end;
	unsigned long nl = strtoul(param, &end, 10);
	return n > 2 && !strncmp(param + n - 2, "Qz", 2) && nl && (size_t)(end - param) + nl <= n &&
	       !underscore(param, (size_t)(end - param) + nl, n - 2);
}

// "<length><identifier>" at *m, into out; the length is read past.
static int read_ident(const char **m, char *out, size_t cap) {
	char *end;
	unsigned long n = strtoul(*m, &end, 10);
	if (end == *m || !n || n >= cap || strnlen(end, n) < n) return 0;
	snprintf(out, cap, "%.*s", (int)n, end);
	*m = end + n;
	return 1;
}

static void read_term(const char *m, struct term *t) {
	memset(t, 0, sizeof *t);
	if (!m) return;
	int refs;
	size_t n = mangled_len(m, &refs);
	if (n == 1 && m[0] == 'x') {
		t->kind = T_SELF;
		return;
	}
	// <name><protocol>Qz, Self's associated type; <name><protocol>_<name><protocol>QZ, one of its
	// own. The protocols, which may be symbolic references, are passed over: a name is looked for
	// among the answers.
	const char *p = m;
	if (n > 2 && !strncmp(m + n - 2, "Qz", 2) && read_ident(&p, t->a, sizeof t->a) &&
	    (size_t)(p - m) <= n - 2 && !underscore(m, (size_t)(p - m), n - 2)) {
		t->kind = T_MEMBER;
		return;
	}
	p = m;
	if (n > 2 && !strncmp(m + n - 2, "QZ", 2) && read_ident(&p, t->a, sizeof t->a) &&
	    (size_t)(p - m) <= n - 2) {
		const char *q = underscore(m, (size_t)(p - m), n - 2);
		// The inner name may be the outer one again, spelled as the first substitution, AA:
		// Collection's `SubSequence == 11SubSequenceSl_AASlQZ`, SubSequence's own SubSequence.
		int again = q && q[1] == 'A' && q[2] == 'A';
		if (again) {
			snprintf(t->b, sizeof t->b, "%s", t->a);
			q += 3;
		}
		if (q && (again || (q++, read_ident(&q, t->b, sizeof t->b))) && (size_t)(q - m) <= n - 2 &&
		    !underscore(m, (size_t)(q - m), n - 2))
			t->kind = T_NESTED;
		return;
	}
	if (refs) return;
	char check[300];
	snprintf(check, sizeof check, "$s%sD", m);
	char *text = demangle_one(check);
	if (text && answer_type(text, &t->type) && !strchr(t->type.s, '#')) t->kind = T_TYPE;
	free(text);
}

// The answer `name` has in any other table of stand-in k: "" where none says, or two disagree.
static const char *answer_in(unsigned k, const char *name) {
	const char *found = NULL;
	for (int c = first_of[k]; c >= 0; c = conforms[c].next) {
		const struct synth *s = conforms[c].synth;
		if (conforms[c].dead || !s) continue;
		for (unsigned a = 0; a < s->nanswered; a++) {
			if (strcmp(s->answered[a].name, name) || !*s->answered[a].type) continue;
			if (found && strcmp(found, s->answered[a].type)) return "";
			found = s->answered[a].type;
		}
	}
	return found ? found : "";
}

// ---- planning ----

static int conformance_of(unsigned standin, const char *protocol, const char *where,
                          unsigned depth, char *why, size_t whylen);
static void withdraw(unsigned from, unsigned to);

static unsigned add_conform(unsigned standin) {
	if (n_conforms == conforms_cap) {
		conforms_cap = conforms_cap ? conforms_cap * 2 : 64;
		conforms = realloc(conforms, conforms_cap * sizeof *conforms);
	}
	unsigned k = n_conforms++;
	memset(&conforms[k], 0, sizeof conforms[k]);
	conforms[k].standin = standin;
	conforms[k].next = first_of[standin];
	first_of[standin] = (int)k;
	stats.n_conforms++;
	return k;
}

// The protocol a conformance is to, as its descriptor symbol.
static const char *protocol_sym(const struct conform *c) {
	return c->fill ? c->fill->protocol : c->synth ? c->synth->protocol
	                                   : NEUTRAL[c->neutral].descriptor;
}

// Whether a donor's exported table is one as it stands, which the binder can copy: every word of
// it filled, a requirement or a name the runtime resolves in place. A pattern the runtime
// completes when it instantiates the conformance has a zero where a base protocol goes. And
// whether the donor, as this OS lays it out, has no storage, as the stand-in has none: its
// witnesses then read nothing of a self that is not there.
static int complete_donor(unsigned row) {
	void *const *wt = os_sym(NEUTRAL[row].donor);
	const uint32_t *p = os_sym(NEUTRAL[row].descriptor);
	struct { const void *md; uintptr_t state; } (*access)(uintptr_t) = os_sym(NEUTRAL[row].type);
	if (!wt || !p || !access || p[4] + 1 > WT_WORDS) return 0;
	const void *md = access(0).md;
	if (!md || ((const uint64_t *const *)md)[-1][8] != 0) return 0;
	for (uint32_t k = 0; k <= p[4]; k++)
		if (!wt[k]) return 0;
	return 1;
}

// What each associated type was answered with: an empty type (EMPTY_TYPES), the conforming
// type, a parameter of it, the protocol's default, the raw value the gap names, or a type the
// stand-in's own members say it is.
enum answer { ANS_EMPTY = 1, ANS_SELF, ANS_PARAM, ANS_DEFAULT, ANS_RAW, ANS_TYPE };

// An associated type while its table is planned.
struct assoc {
	char name[64];
	enum answer a;
	char type[64];          // as answer_type() spells it -- "#<k>;" for the conforming type too --
	                        // or "" where nothing says (a default, a parameter)
	char param[16];         // ANS_PARAM: the parameter's mangling
	int fallback;           // the conforming type, for want of anything else
	int inferred;           // read off the stand-in's members, or a same-type requirement
	unsigned word;          // its word in the table
	const uint32_t *req;    // its requirement, whose default the inferred type is preferred to
	unsigned hashable[4], nhashable;    // stand-ins its type requires to be Hashable
};

// A requirement signature's conformance requirement on an associated type, `Self.Name: Q`, or on a
// member of one, which `nested` says (the name is the outer one's).
struct constraint { char name[64]; const void *proto; int nested; };

static void self_ref(unsigned standin, char *out, size_t cap) {
	snprintf(out, cap, "#%u;", standin);
}

// What every member of the stand-in named like a requirement mentioning one of the associated
// types says (read_members), read once per table.
static void read_all_members(unsigned standin, const char *proto_sym, const uint32_t *reqs,
                             unsigned nreq, struct strmap *found) {
	const char *proto = protocol_text(proto_sym);
	for (unsigned i = 0; proto && i < nreq; i++) {
		unsigned kind = reqs[2 * i] & 0xf;
		if (kind != 1 && kind != 2 && kind != 3) continue;
		char *text = requirement_text(proto_sym, reqs + 2 * i);
		int is_static;
		const char *rest = requirement_rest(text, proto, &is_static);
		if (rest && strstr(rest, "A.")) read_members(standin, rest, is_static, found);
		free(text);
	}
}

static void free_found(struct strmap *found) {
	for (size_t k = 0; k < found->slots; k++)
		if (found->slot[k].key) free(found->slot[k].value);
	strmap_clear(found);
}

// Whether the answer `x` meets each protocol the requirement signature constrains its associated
// type to, planning what a stand-in needs for it: the conforming type's own conformances, built
// here if they have to be, as today's answer for want of any other always was; another stand-in's
// the same way; for a type of this OS the runtime's lookup, which has to resolve the type in the
// first place, as the table's word will be. A type with a stand-in among its arguments cannot be
// resolved before the layer is loaded: it is taken where nothing is asked of it but what its own
// generic requirements ask, which mangle_text took only of the standard library's own -- a Set's
// element or a Dictionary's key, made Hashable here. 0 with `why` set where one is not met.
static int meets_constraints(unsigned standin, const struct assoc *x, const struct constraint *cons,
                             unsigned ncons, const char *proto_sym, const void *p, unsigned depth,
                             char *why, size_t whylen) {
	int k = answer_standin(x->type), constrained = 0;
	for (unsigned c = 0; c < ncons; c++)
		constrained |= !strcmp(cons[c].name, x->name) && !(cons[c].nested && k != (int)standin);
	int refs = strchr(x->type, '#') != NULL;
	const void *md = refs ? NULL : answer_metadata(x->type);
	if (k < 0 && (refs ? constrained : !md)) {
		snprintf(why, whylen, refs ? "%s: a type with a stand-in among its arguments, which cannot "
		         "be asked what it conforms to" : "%s: no metadata on this OS for its type",
		         x->name);
		return 0;
	}
	typedef const void *(*conforms_fn)(const void *, const void *);
	conforms_fn conforms_to = (conforms_fn)os_sym("swift_conformsToProtocol");
	for (unsigned c = 0; c < ncons; c++) {
		if (strcmp(cons[c].name, x->name)) continue;
		// A constraint on a member of the type is the conformance of that type's to say; the
		// conforming type's own answer is held to every one, as it always was.
		if (cons[c].nested && k != (int)standin) continue;
		if (k < 0) {
			if (!cons[c].proto || !conforms_to || !conforms_to(md, cons[c].proto)) {
				snprintf(why, whylen, "%s: its type does not conform to what the protocol asks of it "
				         "on this OS", x->name);
				return 0;
			}
			continue;
		}
		char *qname = protocol_name(cons[c].proto, proto_sym, p);
		int ok = qname && ((cons[c].proto == p && k == (int)standin) ||
		                   conformance_of((unsigned)k, qname, NULL, depth + 1, why, whylen) >= 0);
		free(qname);
		if (!ok) {
			if (!*why) snprintf(why, whylen, "no neutral type for %s", x->name);
			return 0;
		}
	}
	for (unsigned h = 0; h < x->nhashable; h++)
		if (conformance_of(x->hashable[h], "$sSHMp", NULL, depth + 1, why, whylen) < 0) return 0;
	return 1;
}

// A same-type requirement's term as an answer type, into `out`: "" where nothing says what it is.
// What Range<Int>, the Indices an empty collection indexed by Int is given (synthesise_with),
// answers Collection's associated types with: Int, and itself; "" for anything else.
static const char *range_member(const char *type, const char *name) {
	if (strcmp(type, RANGE_OF_INT)) return "";
	return !strcmp(name, "Element") || !strcmp(name, "Index") ? "Si"
	     : !strcmp(name, "SubSequence") || !strcmp(name, "Indices") ? RANGE_OF_INT : "";
}

static void term_type(const struct term *t, unsigned standin, const struct assoc *ans,
                      unsigned nassoc, char *out, size_t cap) {
	out[0] = 0;
	const char *v = "";
	char self[16];
	self_ref(standin, self, sizeof self);
	if (t->kind == T_SELF) v = self;
	else if (t->kind == T_TYPE) v = t->type.s;
	else if (t->kind == T_MEMBER || t->kind == T_NESTED) {
		// This table's own answer, or -- an associated type of a base protocol -- the one the
		// stand-in's other tables give.
		const struct assoc *x = NULL;
		for (unsigned k = 0; k < nassoc && !x; k++) if (!strcmp(ans[k].name, t->a)) x = &ans[k];
		v = x ? x->type : answer_in(standin, t->a);
		if (t->kind == T_NESTED) {
			// A member of the conforming type's own is this table's answer first.
			int k = answer_standin(v);
			const struct assoc *y = NULL;
			for (unsigned j = 0; k == (int)standin && j < nassoc && !y; j++)
				if (!strcmp(ans[j].name, t->b)) y = &ans[j];
			v = y ? y->type : k >= 0 ? answer_in((unsigned)k, t->b) : range_member(v, t->b);
		}
	}
	snprintf(out, cap, "%s", v);
}

// The associated type of this table a term names, where its answer is the conforming type for
// want of anything else, which a same-type requirement may then say; NULL otherwise.
static struct assoc *settable(const struct term *t, struct assoc *ans, unsigned nassoc) {
	for (unsigned k = 0; t->kind == T_MEMBER && k < nassoc; k++)
		if (!strcmp(ans[k].name, t->a)) return ans[k].fallback ? &ans[k] : NULL;
	return NULL;
}

// Whether the value a read coroutine yields fits the 32 bytes its caller hands it, the coroutine
// having no other memory to put it in. Every value built_answer gives owns nothing -- no storage,
// the runtime's empty collections, which are immortal, plain data, or what the pack's helper
// builds, which refuses a type with a reference in it -- so the continuation has nothing to
// release; all but the helper's are 16 bytes at most.
static int read_fits(const char *type, int optional, const struct witness_req *w, char *why,
                     size_t whylen) {
	if (w->how != W_BUILT) return 1;
	int k = answer_standin(type);
	size_t size = (size_t)-1;
	if (k >= 0) {
		const struct frozen_table *t = (const void *)syms[k].frozen;
		if (t && t->size != FROZEN_ANY) size = t->size + (optional ? 1u : 0u);
	} else {
		char opt[80];
		snprintf(opt, sizeof opt, "%s%s", type, optional ? "Sg" : "");
		const void *md = answer_metadata(opt);
		if (md) size = (size_t)((const uint64_t *const *)md)[-1][8];
	}
	if (size <= 32) return 1;
	snprintf(why, whylen, size == (size_t)-1 ? "a value whose size is not known here, which a read "
	         "coroutine yields from its caller's 32 bytes" : "a value of %zu bytes, more than the "
	         "32 a read coroutine's caller hands it", size);
	return 0;
}

// A requirement with no default whose result is built (built_answer), into `w`; 0 with `why` set
// where it is not. An async function's is written by an entry that resumes its caller (`async`);
// a read coroutine yields its caller's buffer holding it (W_READ, `param` the witness that would
// have written it through x8), self borrowed as a read coroutine always takes it.
// The requirements whose self a witness is handed inout, so that it need not be plain data for a
// witness that leaves it alone: IteratorProtocol's and AsyncIteratorProtocol's `mutating func
// next()`, which the text does not tell apart from a __consuming method's.
static const char *const INOUT_SELF[] = { "$sSt4next7ElementQzSgyFTq",
                                          "$sScI4next7ElementQzSgyYaKFTq" };

static int inout_self(const uint32_t *r) {
	for (unsigned k = 0; k < sizeof INOUT_SELF / sizeof *INOUT_SELF; k++)
		if (os_sym(INOUT_SELF[k]) == (const void *)r) return 1;
	return 0;
}

// The answer a direct base protocol's table gives an associated type that is not this table's own
// -- Collection's Element is Sequence's -- into `type`, with the base's word in this table and the
// associated type's in the base's; 0 where no base's table answers it.
static int base_answer(unsigned standin, const struct synth *s, const char *name, char *type,
                       size_t cap, unsigned *base_word, unsigned *of) {
	for (unsigned i = 0; s && i < s->nreq; i++) {
		const struct witness_req *b = &s->req[i];
		if (b->how != W_CONFORMANCE || !b->base || !b->protocol) continue;
		for (int c = first_of[standin]; c >= 0; c = conforms[c].next) {
			const struct synth *bs = conforms[c].synth;
			if (conforms[c].dead || !bs || strcmp(protocol_sym(&conforms[c]), b->protocol))
				continue;
			for (unsigned a = 0; a < bs->nanswered; a++) {
				if (strcmp(bs->answered[a].name, name) || !*bs->answered[a].type) continue;
				snprintf(type, cap, "%s", bs->answered[a].type);
				*base_word = i + 1;
				*of = bs->answered[a].word;
				return 1;
			}
		}
	}
	return 0;
}

static int build_result(unsigned standin, const uint32_t *r, const char *proto_sym,
                        const char *text, const struct assoc *ans, unsigned nassoc,
                        const struct synth *s, struct witness_req *w, char *why, size_t whylen) {
	unsigned kind = r[0] & 0xf;
	int is_static;
	const char *rest = requirement_rest(text, protocol_text(proto_sym), &is_static);
	char assoc[64];
	int optional, async;
	// An initialiser is a static method that returns Self through x8, as far as its witness goes:
	// Widget's init(), which SwiftUI calls to make each widget of a bundle.
	if ((kind != 1 && kind != 2 && kind != 3 && kind != 5) || !rest) return 0;
	char cause[256] = "", concrete[512];
	if (!buildable_result(rest, assoc, sizeof assoc, &optional, &async, concrete, sizeof concrete,
	                      cause, sizeof cause)) {
		// A concrete type of this OS's, written as a literal: the type's own literal of it, as a
		// stub's result is (literal_ret), where the witness takes nothing owned it would have to
		// release and is not async. Its parameters are borrowed, and the initialiser reads none.
		char *init, *type;
		uint8_t literal;
		int answerable = *concrete && kind != 5 && !async && !(r[0] & 0x20) &&
		                 ((r[0] & 0x10) == 0 || inout_self(r) || plain_bytes(&syms[standin]));
		const char *plain = answerable ? without_extension(concrete) : NULL;
		if (plain && stub_literal_init(plain, &init, &type, &literal)) {
			w->how = W_INIT;
			w->init = init;
			w->init_type = type;
			w->literal = literal;
			return 1;
		}
		// Nothing: a method that returns nothing, whose parameters are borrowed, does nothing.
		if (plain && !strcmp(plain, "()")) {
			w->how = W_NOTHING;
			return 1;
		}
		// Any other type a stub of a function returning it gives a value of.
		struct sym value;
		if (plain && stub_value_class(plain, &value)) {
			w->how = W_VALUE;
			w->value = malloc(sizeof value);
			*w->value = value;
			char label[1024];
			snprintf(label, sizeof label, "%s: %s", syms[standin].type_name
			         ? syms[standin].type_name : syms[standin].name,
			         text + strlen("method descriptor for "));
			w->value_label = strdup(label);
			w->named = is_static && value.ret == RET_STRING && stub_named_string(label);
			return 1;
		}
		snprintf(why, whylen, "%s: %s", cause, text);
		return 0;
	}
	if ((async || (r[0] & 0x20)) && kind != 1) {
		snprintf(why, whylen, "an async accessor: %s", text);
		return 0;
	}
	async |= (r[0] & 0x20) != 0;
	if (kind != 5 && (r[0] & 0x10) && !inout_self(r) && !plain_bytes(&syms[standin])) {
		snprintf(why, whylen, "self is not plain data, and a method may take it owned: %s", text);
		return 0;
	}
	char type[64] = "";
	unsigned of = 0, base_word = 0;
	if (!assoc[0]) {
		self_ref(standin, type, sizeof type);
	} else {
		const struct assoc *x = NULL;
		for (unsigned k = 0; k < nassoc && !x; k++) if (!strcmp(ans[k].name, assoc)) x = &ans[k];
		if (!x && base_answer(standin, s, assoc, type, sizeof type, &base_word, &of)) {
			// A base protocol's associated type, as the stand-in's table of it answers it.
		} else if (!x || !x->type[0]) {
			snprintf(why, whylen, "%s, %s: %s", assoc, !x ? "another protocol's associated type, "
			         "which no base protocol's table answers" : x->a == ANS_DEFAULT
			         ? "left to the protocol's default" : "a parameter of the type", text);
			return 0;
		} else {
			snprintf(type, sizeof type, "%s", x->type);
			of = x->word;
		}
	}
	char label[1024];
	snprintf(label, sizeof label, "%s: %s", syms[standin].type_name ? syms[standin].type_name
	         : syms[standin].name, text + strlen("method descriptor for "));
	if (!built_answer(type, optional, label, w, cause, sizeof cause) ||
	    (kind == 5 && !read_fits(type, optional, w, cause, sizeof cause))) {
		snprintf(why, whylen, "%s: %s", cause, text);
		return 0;
	}
	if (kind == 5) {
		w->param = w->how;
		w->how = W_READ;
	}
	w->built_of = (unsigned char)of;
	w->built_base = (unsigned char)base_word;
	w->async = (unsigned char)async;
	return 1;
}

// A witness table for `standin` conforming to the protocol `proto_sym` names, or NULL with `why`
// set. `where` is the conformance's where-clause as the demangler printed it, renamed, or NULL for
// a conformance the app does not import itself -- a base protocol's. `infer` says whether the
// stand-in's members are read for its associated types; *inferred whether any answer was.
static struct synth *synthesise_with(unsigned standin, const char *proto_sym, const char *where,
                                     unsigned depth, int infer, int *inferred_any, char *why,
                                     size_t whylen);

// The table as the stand-in's members say it is or, where that is refused -- a value of the type
// they name that nothing builds, a same-type requirement it does not meet -- as it would be
// without them, which is all a table was before they were read.
static struct synth *synthesise(unsigned standin, const char *proto_sym, const char *where,
                                unsigned depth, char *why, size_t whylen) {
	int inferred = 0;
	struct synth *s = synthesise_with(standin, proto_sym, where, depth, 1, &inferred, why, whylen);
	if (s || !inferred) return s;
	fprintf(plan_log, "   %s answered without what the type's members say: %s: %s\n", proto_sym,
	        why, syms[standin].name);
	why[0] = 0;
	return synthesise_with(standin, proto_sym, where, depth, 0, &inferred, why, whylen);
}

static struct synth *synthesise_with(unsigned standin, const char *proto_sym, const char *where,
                                     unsigned depth, int infer, int *inferred_any, char *why,
                                     size_t whylen) {
	const uint32_t *p = os_sym(proto_sym);
	if (!p) { snprintf(why, whylen, "no %s on this OS", proto_sym); return NULL; }
	unsigned nsig = p[3], nreq = p[4];
	if (nreq > SYNTH_WORDS - 1) { snprintf(why, whylen, "%u requirements", nreq); return NULL; }
	const char *assoc = relative(p + 5);
	struct synth *s = calloc(1, sizeof *s + nreq * sizeof *s->req);
	s->protocol = strdup(proto_sym);
	s->layer = -1;
	s->nreq = nreq;
	// The requirement signature: the base protocols, each `Self: Q`, the associated types'
	// constraints, each `Self.Name: Q` (or on a member of one), in its order, and the same-type
	// requirements.
	struct constraint cons[16];
	const void *bases[8];
	unsigned same[16];
	unsigned ncons = 0, nbases = 0, nsame = 0;
	const uint32_t *g = p + 6;
	for (unsigned i = 0; i < nsig; i++, g += 3) {
		const char *param = relative(g + 1);
		if ((g[0] & 0x1f) == 1 && nsame < 16) same[nsame++] = i;
		if ((g[0] & 0x1f) != 0 || !param) continue;
		if (!strcmp(param, "x")) {
			if (nbases < 8) bases[nbases++] = protocol_ref(g + 2);
			continue;
		}
		char *end;
		unsigned long nl = strtoul(param, &end, 10);
		if (!nl || nl >= sizeof cons[0].name || strnlen(end, nl) < nl || ncons == 16) continue;
		snprintf(cons[ncons].name, sizeof cons[0].name, "%.*s", (int)nl, end);
		cons[ncons].proto = protocol_ref(g + 2);
		cons[ncons].nested = !own_member(param);
		ncons++;
	}
	// The associated types the gap has to say (raw_fact_of, option_set_ok), by protocol and name.
	const void *raw_rep = os_sym("$sSYMp"), *set_algebra = os_sym("$ss10SetAlgebraMp"),
	           *array_literal = os_sym("$ss25ExpressibleByArrayLiteralMp");
	struct assoc ans[16];
	memset(ans, 0, sizeof ans);
	unsigned nassoc = 0;
	int body_self = 0;          // an associated type constrained to the protocol is the type itself
	const void *collection = os_sym("$sSlMp");
	struct assoc *indices = NULL;
	char self[16];
	self_ref(standin, self, sizeof self);
	// What the stand-in's members say, for a type not generic, whose members' texts name it alone.
	struct strmap found = { 0 };
	int read_found = 0, can_infer = infer && by_name && (syms[standin].kind == K_STANDIN ||
	                                                     syms[standin].kind == K_STANDIN_CLASS);
	const char *next = assoc;
	// The associated types first, in the requirements' order, which is their names' order: the
	// conformances to them come before them in the table and depend on what they were answered by.
	// What they add is taken back if this is refused (withdraw).
	unsigned assoc_from = n_conforms, assoc_to = 0, same_from = 0;
	int assoc_done = 0, same_started = 0;
	const uint32_t *r = g;
	for (unsigned i = 0; i < nreq; i++, r += 2) {
		if ((r[0] & 0xf) != 7) continue;
		if (!next || !*next || nassoc == 16) {
			snprintf(why, whylen, "unnamed associated type");
			goto refuse;
		}
		size_t nl = strcspn(next, " ");
		struct assoc *x = &ans[nassoc++];
		snprintf(x->name, sizeof x->name, "%.*s", (int)nl, next);
		next += nl + (next[nl] == ' ');
		x->word = 1 + i;
		x->req = r;
		const void *q = NULL;
		for (unsigned c = 0; c < ncons; c++) if (!strcmp(cons[c].name, x->name)) q = cons[c].proto;
		struct raw_fact raw;
		struct mangled m;
		if ((const void *)p == raw_rep && !strcmp(x->name, "RawValue")) {
			raw_fact_of(standin, &raw);
			if (!raw.ok) {
				snprintf(why, whylen, "%s", raw.why);
				goto refuse;
			}
			x->a = ANS_RAW;
			snprintf(x->type, sizeof x->type, "%s", raw.mangled);
		} else if (((const void *)p == set_algebra && !strcmp(x->name, "Element")) ||
		           ((const void *)p == array_literal && !strcmp(x->name, "ArrayLiteralElement"))) {
			if (!option_set_ok(standin, why, whylen)) goto refuse;
			x->a = ANS_SELF;
			snprintf(x->type, sizeof x->type, "%s", self);
		} else if (empty_type_of(q)) {
			x->a = ANS_EMPTY;
			snprintf(x->type, sizeof x->type, "%s", empty_type_of(q));
		} else if ((const void *)p == collection && !strcmp(x->name, "SubSequence")) {
			// An empty collection is its own slice: Self meets every requirement of Collection's
			// on SubSequence, as Substring and ArraySlice are their own, and no default needs it to
			// be anything else.
			x->a = ANS_SELF;
			snprintf(x->type, sizeof x->type, "%s", self);
		} else if ((const void *)p == collection && !strcmp(x->name, "Indices")) {
			// Range<Int> where the Index is Int, as Array's; read once every answer is in.
			indices = x;
			x->a = ANS_DEFAULT;
		} else if (q && q == (const void *)p) {
			x->a = ANS_SELF;
			snprintf(x->type, sizeof x->type, "%s", self);
			body_self = 1;
		} else if (q && equated_param(where, x->name, x->param, sizeof x->param)) {
			x->a = ANS_PARAM;
		} else {
			// What the stand-in's own members say, as swiftc infers it, over the protocol's
			// default; else the default; else the conforming type.
			const char *v = NULL;
			if (can_infer && !read_found) {
				read_all_members(standin, proto_sym, g, nreq, &found);
				read_found = 1;
			}
			if (read_found) {
				int fresh;
				void **slot = strmap_slot(&found, x->name, strlen(x->name), &fresh);
				v = fresh ? NULL : *slot;
				if (v && !strcmp(v, "\1")) {
					fprintf(plan_log, "   %s's members say different things of %s: %s\n",
					        syms[standin].type_name, x->name, proto_sym);
					v = NULL;
				}
			}
			if (v && (!answer_type(v, &m) || m.n >= sizeof x->type)) {
				fprintf(plan_log, "   %s of %s is %s by its members, which has no mangling here: %s\n",
				        x->name, proto_sym, v, syms[standin].name);
				v = NULL;
			}
			if (v) {
				snprintf(x->type, sizeof x->type, "%s", m.s);
				x->a = strcmp(x->type, self) ? ANS_TYPE : ANS_SELF;
				x->inferred = *inferred_any = 1;
				memcpy(x->hashable, m.hashable, sizeof m.hashable);
				x->nhashable = m.nhashable;
			} else if (r[1]) {
				x->a = ANS_DEFAULT;
			} else {
				x->a = ANS_SELF;
				x->fallback = 1;
				snprintf(x->type, sizeof x->type, "%s", self);
			}
		}
	}
	free_found(&found);
	// A collection's Indices: Range<Int> where its Index is Int -- the empty range, from the same
	// zero startIndex and endIndex are -- whose Element and Index are the Index, its SubSequence
	// itself (range_member), every same-type requirement of Collection's on Indices met. Any other
	// Index leaves it to DefaultIndices<Self>, whose `indices` the protocol builds only in an
	// extension constrained to it, which no table here reaches, so the table is refused.
	for (unsigned k = 0; indices && k < nassoc; k++) {
		if (strcmp(ans[k].name, "Index") || strcmp(ans[k].type, "Si")) continue;
		indices->a = ANS_TYPE;
		snprintf(indices->type, sizeof indices->type, "%s", RANGE_OF_INT);
		char cause[256] = "";
		if (!meets_constraints(standin, indices, cons, ncons, proto_sym, p, depth, cause,
		                       sizeof cause)) {
			indices->a = ANS_DEFAULT;
			indices->type[0] = 0;
		}
	}
	// Then what each answer needs: an inferred type that does not meet its constraints gives way
	// to what the associated type would have had without it.
	for (unsigned k = 0; k < nassoc; k++) {
		struct assoc *x = &ans[k];
		if (x->inferred) {
			unsigned from = n_conforms;
			char cause[256] = "";
			if (meets_constraints(standin, x, cons, ncons, proto_sym, p, depth, cause,
			                      sizeof cause)) {
				char text[512];
				fprintf(plan_log, "   %s of %s is %s, as the type's own members say: %s\n", x->name,
				        proto_sym, shown(x->type, text, sizeof text), syms[standin].name);
				continue;
			}
			withdraw(from, n_conforms);
			fprintf(plan_log, "   %s of %s answered without what the type's members say: %s: %s\n",
			        x->name, proto_sym, cause, syms[standin].name);
			x->inferred = 0;
			x->nhashable = 0;
			x->a = x->req[1] ? ANS_DEFAULT : ANS_SELF;
			x->fallback = !x->req[1];
			snprintf(x->type, sizeof x->type, "%s", x->req[1] ? "" : self);
		}
		// The conforming type, if it conforms to each protocol the associated type is constrained
		// to, every one of which this builds for it if it has to.
		if (x->fallback && !meets_constraints(standin, x, cons, ncons, proto_sym, p, depth, why,
		                                      whylen))
			goto refuse;
	}
	assoc_to = n_conforms;
	assoc_done = 1;
	// The base protocols: the stand-in's own conformance to each, which the runtime realises into
	// its word when it instantiates the table.
	unsigned nbase = 0;
	r = g;
	for (unsigned i = 0; i < nreq; i++, r += 2) {
		if ((r[0] & 0xf) != 0) continue;
		struct witness_req *w = &s->req[i];
		char *qname = nbase < nbases ? protocol_name(bases[nbase], proto_sym, p) : NULL;
		nbase++;
		if (!qname || conformance_of(standin, qname, NULL, depth + 1, why, whylen) < 0) {
			if (!*why) snprintf(why, whylen, "a base protocol with no name");
			free(qname);
			goto refuse;
		}
		w->how = W_CONFORMANCE;
		w->base = 1;
		w->protocol = qname;
	}
	// The same-type requirements, until they say nothing more: an answer for want of anything
	// else takes the type the other side has; two answers that are something have to agree; one
	// that cannot be read is no check of answers read off the members, which are refused with it.
	same_from = n_conforms;
	same_started = 1;
	int inferred = 0;
	for (unsigned k = 0; k < nassoc; k++) inferred |= ans[k].inferred;
	for (unsigned round = 0, changed = 1; nsame && changed && round < 4; round++) {
		changed = 0;
		for (unsigned k = 0; k < nsame; k++) {
			const uint32_t *gs = p + 6 + 3 * same[k];
			struct term lhs, rhs;
			read_term(relative(gs + 1), &lhs);
			read_term(relative(gs + 2), &rhs);
			char lt[64], rt[64];
			term_type(&lhs, standin, ans, nassoc, lt, sizeof lt);
			term_type(&rhs, standin, ans, nassoc, rt, sizeof rt);
			if (*lt && *rt && !strcmp(lt, rt)) continue;
			struct assoc *to = *rt && settable(&lhs, ans, nassoc) ? settable(&lhs, ans, nassoc)
			                 : *lt && settable(&rhs, ans, nassoc) ? settable(&rhs, ans, nassoc) : NULL;
			if (to) {
				const char *v = to == settable(&lhs, ans, nassoc) ? rt : lt;
				snprintf(to->type, sizeof to->type, "%s", v);
				to->a = strcmp(v, self) ? ANS_TYPE : ANS_SELF;
				to->fallback = 0;
				to->inferred = inferred = changed = *inferred_any = 1;
				if (!meets_constraints(standin, to, cons, ncons, proto_sym, p, depth, why, whylen))
					goto refuse;
				char text[512];
				fprintf(plan_log, "   %s of %s is %s, as a same-type requirement says: %s\n",
				        to->name, proto_sym, shown(v, text, sizeof text), syms[standin].name);
				continue;
			}
			if (*lt && *rt) {
				char lx[256], rx[256];
				snprintf(why, whylen, "a same-type requirement its answers do not meet: %s is %s "
				         "and %s", lhs.kind == T_SELF ? "Self" : lhs.a, shown(lt, lx, sizeof lx),
				         shown(rt, rx, sizeof rx));
				goto refuse;
			}
			if (inferred) {
				snprintf(why, whylen, "a same-type requirement that cannot be read, which "
				         "answers read off the type's members have to meet: %s%s%s == %s%s%s",
				         lhs.kind == T_SELF ? "Self" : lhs.a, lhs.kind == T_NESTED ? "." : "",
				         lhs.kind == T_NESTED ? lhs.b : "", rhs.kind == T_SELF ? "Self" : rhs.a,
				         rhs.kind == T_NESTED ? "." : "", rhs.kind == T_NESTED ? rhs.b : "");
				goto refuse;
			}
		}
	}
	// The words: each associated type's name, each associated conformance's lookup.
	unsigned nconf = 0;
	r = g;
	for (unsigned i = 0, a = 0; i < nreq; i++, r += 2) {
		struct witness_req *w = &s->req[i];
		unsigned kind = r[0] & 0xf;
		if (kind == 7) {
			const struct assoc *x = &ans[a++];
			w->how = x->a == ANS_DEFAULT ? W_DEFAULT : x->a == ANS_SELF ? W_SELF_NAME : W_NAME;
			snprintf(w->name, sizeof w->name, "%s", x->a == ANS_SELF ? "x"
			         : x->a == ANS_PARAM ? x->param : x->type);
			continue;
		}
		if (kind != 8) continue;
		// In the requirement signature's order, as swiftc lays them out; the conformance of
		// an associated type left to its default is the default's too.
		const char *name = nconf < ncons ? cons[nconf].name : "";
		const void *q = nconf < ncons ? cons[nconf].proto : NULL;
		nconf++;
		enum answer an = 0;
		for (unsigned k = 0; k < nassoc; k++) if (!strcmp(ans[k].name, name)) an = ans[k].a;
		if (an == ANS_DEFAULT && r[1]) {
			w->how = W_DEFAULT;
			continue;
		}
		// An associated type of a base protocol's -- BidirectionalCollection asks Collection's
		// SubSequence and Indices to be bidirectional -- is the type the stand-in's table of that
		// protocol answers it with, which has to conform here, or be this table's own type.
		const char *other = !an ? answer_in(standin, name) : "";
		char *qname = (an && an != ANS_DEFAULT) || *other ? protocol_name(q, proto_sym, p) : NULL;
		if (!qname) {
			snprintf(why, whylen, "an associated conformance whose protocol has no name%s",
			         an ? "" : ", or of an associated type no table of the type's answers");
			goto refuse;
		}
		if (*other && !(q == (const void *)p && !strcmp(other, self))) {
			int k = answer_standin(other);
			typedef const void *(*conforms_fn)(const void *, const void *);
			conforms_fn conforms_to = (conforms_fn)os_sym("swift_conformsToProtocol");
			const void *md = k < 0 && !strchr(other, '#') ? answer_metadata(other) : NULL;
			char cause[256] = "";
			int ok = k >= 0 ? conformance_of((unsigned)k, qname, NULL, depth + 1, cause,
			                                 sizeof cause) >= 0
			              : md && conforms_to && conforms_to(md, q);
			if (!ok) {
				snprintf(why, whylen, "%s, a base protocol's associated type, does not conform to "
				         "%s%s%s", name, qname, *cause ? ": " : "", cause);
				free(qname);
				goto refuse;
			}
		}
		w->how = W_CONFORMANCE;
		w->protocol = qname;
	}
	r = g;
	for (unsigned i = 0; i < nreq; i++, r += 2) {
		struct witness_req *w = &s->req[i];
		unsigned kind = r[0] & 0xf;
		int has_default = r[1] != 0;
		enum witness table = bytewise(r), special = special_of(r);
		if (kind == 7 || kind == 8 || kind == 0) {
			continue;
		} else if (special != W_DEFAULT) {
			if (!special_answer(special, standin, w, why, whylen)) goto refuse;
		} else if (table != W_DEFAULT && (table != W_DECODE || plain_bytes(&syms[standin]))) {
			w->how = table;
		} else if (kind == 3 && (r[0] & 0x10)) {
			// A getter of one of the associated types answered above.
			char *text = requirement_text(proto_sym, r);
			const char *res = text ? strstr(text, ".getter : A.") : NULL;
			w->how = W_DEFAULT;
			// An empty type has nothing to write and self is copied; any other a value is built of.
			for (unsigned a = 0; res && a < nassoc; a++)
				if (!strcmp(res + 12, ans[a].name))
					w->how = ans[a].a == ANS_SELF ? W_COPY_SELF
					       : ans[a].a == ANS_EMPTY ? W_NOTHING : W_DEFAULT;
			char cause[512] = "";
			if (w->how == W_DEFAULT && !has_default &&
			    !build_result(standin, r, proto_sym, text, ans, nassoc, s, w, cause, sizeof cause)) {
				snprintf(why, whylen, "a getter with no neutral result: %s",
				         *cause ? cause : text ? text : "?");
				free(text);
				goto refuse;
			}
			free(text);
		} else if (has_default) {
			w->how = W_DEFAULT;
		} else {
			char *text = requirement_text(proto_sym, r);
			char cause[512] = "";
			if (!text || !build_result(standin, r, proto_sym, text, ans, nassoc, s, w, cause,
			                           sizeof cause)) {
				snprintf(why, whylen, "a requirement of kind %u with no neutral answer: %s", kind,
				         *cause ? cause : text ? text : "?");
				free(text);
				goto refuse;
			}
			free(text);
		}
	}
	// A body that is the conforming type itself is only an answer where nothing builds it: a
	// default of the protocol's -- ToolbarContent's _makeToolbar -- makes the body's content in turn,
	// which here is the same type again, for ever.
	for (unsigned i = 0; body_self && i < nreq; i++) {
		unsigned kind = g[2 * i] & 0xf;
		if (kind == 7 || kind == 8 || s->req[i].how != W_DEFAULT) continue;
		char *text = requirement_text(proto_sym, g + 2 * i);
		snprintf(why, whylen, "a body that is the type itself, which a default builds: %s",
		         text ? text : "?");
		free(text);
		goto refuse;
	}
	if (nassoc) {
		s->answered = calloc(nassoc, sizeof *s->answered);
		s->nanswered = nassoc;
		for (unsigned k = 0; k < nassoc; k++) {
			s->answered[k].name = strdup(ans[k].name);
			s->answered[k].type = strdup(ans[k].type);
			s->answered[k].word = ans[k].word;
			s->ninferred += (unsigned)ans[k].inferred;
		}
	}
	return s;
refuse:
	free_found(&found);
	withdraw(assoc_from, assoc_done ? assoc_to : n_conforms);
	if (same_started) withdraw(same_from, n_conforms);
	for (unsigned i = 0; i < nreq; i++) {
		free(s->req[i].protocol);
		if (s->req[i].plan) {
			free(s->req[i].plan->descriptor);
			free(s->req[i].plan->label);
			free(s->req[i].plan);
		}
	}
	free(s->protocol);
	free(s);
	return NULL;
}

// Takes back the conformances planned in [from, to): the ones an associated type answered with
// the conforming type needed -- Identifiable's ID is the type, so the type is Hashable -- where
// the conformance that answered it was then refused. Nothing else asked for them, and the type
// need not have them: RangeSet.Ranges is not Comparable, although the Collection conformance it
// was refused would have made it its own Index. A base protocol's conformance is kept, as it
// always was: the SDK declares the refined protocol, so the type has the base. A withdrawn one
// stays in the table, marked, so the indices after it hold; the entry points the tables use are
// counted at layout (place_records), from what is left.
static void withdraw(unsigned from, unsigned to) {
	for (unsigned k = from; k < to; k++) {
		struct conform *c = &conforms[k];
		if (c->dead) continue;
		c->dead = 1;
		stats.n_conforms--;
		if (!c->synth) continue;
		stats.n_conform_synth--;
		fprintf(plan_log, "   withdrawn with the conformance that needed it, %u requirement(s) of "
		        "%s: %s\n", c->synth->nreq, c->synth->protocol, syms[c->standin].name);
	}
}

// The stand-in's conformance to a protocol of this OS, planned once however many symbols of it the
// app imports and however many others build on it: the neutral donor's table where there is one,
// else one built from the requirements. `where` is the where-clause of the conformance the app
// imports, renamed, or NULL for one only another builds on -- a base protocol's. Its index, or -1
// with `why` set.
static int conformance_of(unsigned standin, const char *protocol, const char *where,
                          unsigned depth, char *why, size_t whylen) {
	for (int k = first_of[standin]; k >= 0; k = conforms[k].next)
		if (!conforms[k].dead && !strcmp(protocol_sym(&conforms[k]), protocol)) return k;
	if (depth > MAX_DEPTH) {
		snprintf(why, whylen, "conformances %u deep", depth);
		return -1;
	}
	for (unsigned row = 0; row < sizeof NEUTRAL / sizeof *NEUTRAL; row++) {
		if (strcmp(NEUTRAL[row].descriptor, protocol) || !complete_donor(row)) continue;
		unsigned k = add_conform(standin);
		conforms[k].neutral = row;
		return (int)k;
	}
	struct synth *synth = synthesise(standin, protocol, where, depth, why, whylen);
	if (!synth) return -1;
	unsigned k = add_conform(standin);
	conforms[k].synth = synth;
	stats.n_conform_synth++;
	fprintf(plan_log, "   neutral witness table, %u requirement(s) of %s: %s\n", synth->nreq,
	        synth->protocol, syms[standin].name);
	return (int)k;
}

// The descriptor symbol of the protocol this OS has for a conformance symbol's, by its demangled
// text `d`, renamed, or NULL; the renamed text, where-clause and all, in *text, and the protocol's
// dotted name in `proto`.
static char *protocol_of(const char *d, char **text, char *proto, size_t cap) {
	char *t = d ? match_transform(d, NULL) : NULL;
	const char *colon = t ? strstr(t, " : ") : NULL, *in = colon ? strstr(colon, " in ") : NULL;
	char *psym = NULL;
	proto[0] = 0;
	if (in && (size_t)(in - colon - 3) < cap) {
		snprintf(proto, cap, "%.*s", (int)(in - colon - 3), colon + 3);
		psym = match_descriptor(proto, 1);
	}
	*text = t;
	return psym;
}

// The layer's own descriptor for a protocol this OS does not declare (proto_written), by its dotted
// name; -1 for none. Where the app does not import the descriptor its symbol is the protocol's name
// spelled out, which the demangler reads back as the same protocol.
static int layer_protocol(const char *proto) {
	const char *dot = strchr(proto, '.');
	if (!dot || strchr(dot + 1, '.')) return -1;
	char want[300], spelled[300];
	snprintf(want, sizeof want, "protocol descriptor for %s", proto);
	snprintf(spelled, sizeof spelled, "$s%zu%.*s%zu%sMp", (size_t)(dot - proto), (int)(dot - proto),
	         proto, strlen(dot + 1), dot + 1);
	return proto_written(want, spelled);
}

// A generic equivalent's conformance descriptor, filled from the other type's: one record per
// stand-in and protocol. The table's length is the protocol's requirement count on this OS.
static void plan_fill(unsigned i, unsigned standin, const char *d) {
	char *text, proto[256];
	char *psym = protocol_of(d, &text, proto, sizeof proto);
	free(text);
	const uint32_t *p = psym ? os_sym(psym) : NULL;
	if (!p) {
		fprintf(plan_log, "   no protocol on this OS for %s\n", syms[i].name);
		free(psym);
		return;
	}
	int k = first_of[standin];
	while (k >= 0 && !(conforms[k].fill && !strcmp(conforms[k].fill->protocol, psym)))
		k = conforms[k].next;
	if (k < 0) {
		struct fill *f = calloc(1, sizeof *f);
		char type[512];
		snprintf(type, sizeof type, "$s%sMn", syms[standin].equivalent->nominal);
		f->protocol = psym;
		f->type = strdup(type);
		f->nreq = p[4];
		k = (int)add_conform(standin);
		conforms[k].fill = f;
		fprintf(plan_log, "   conformance filled from %s's, %u requirement(s) of %s: %s\n",
		        syms[standin].equivalent->text, f->nreq, psym, syms[i].name);
	} else {
		free(psym);
	}
	syms[i].kind = K_CONFORM;
	syms[i].entry = (unsigned)k;
}

// ---- a protocol the layer writes ----
//
// A protocol this OS does not declare has the descriptor the layer writes from the requirements
// the gap names (mklayer_proto.c), and a stand-in's table of it follows that descriptor word for
// word. The record is what the runtime has to find, for `as? any P` and for a generic type
// constrained to P (the Claude app's LaterOnlyFormatStyle over Date.AnchoredRelativeFormatStyle,
// constrained to DiscreteFormatStyle). Nothing of this OS's reads the table -- the protocol is
// unknown to it -- and the app reaches a method of it through its dispatch thunk, which the layer
// answers itself and which does not read the table either. What is read are the base protocols'
// words, which generic code constrained to the protocol loads at their place (mklayer_proto.c says
// where it is), the associated types, through swift_getAssociatedTypeWitness or a mangled name,
// and their conformances. So each word is:
//
//   base protocol          the stand-in's own conformance to it -- built as above where this OS
//                          declares it, written here in turn where the layer does
//   associated type        what the stand-in's members say, read beside the requirements' texts
//                          as for this OS's protocols, where it meets what the protocol's
//                          associated conformances ask of it; an empty type where one asks a
//                          protocol EMPTY_TYPES has one for;
//                          the conforming type where one asks the protocol itself, as a Body; and
//                          otherwise the conforming type
//   associated conformance the runtime's lookup, as for this OS's protocols, where the type it is
//                          for is known here and conforms -- of Self's own associated types, or of
//                          a base protocol's as the stand-in's table of that protocol answers it
//   anything else          the layer's dispatch thunk for the requirement (W_THUNK), which has the
//                          witness's convention and gives what the app's own call gets: a typed
//                          default, a thrown error, its async function pointer for an async one;
//                          the pack's, bound by name, where the pack answers it; and where the gap
//                          has none, so that nothing calls the requirement at all, a stub the
//                          layer adds for it that reports and returns zero (sync), or a zero word
//                          (async, whose record would lead to a stub that aborts)
//
// The protocol's descriptor has no default implementations and no requirement signature, so the
// runtime adds nothing to the table and checks nothing of it.

static int layer_conformance_of(unsigned standin, int layer, unsigned depth, char *why,
                                size_t whylen);

// The descriptor symbol of the protocol a dotted name is: this OS's, malloc'd, with *layer -1; or
// the layer's own, its name without the underscore, malloc'd, with *layer its symbol; or NULL.
static char *protocol_named(const char *dotted, int *layer) {
	*layer = -1;
	char *psym = match_descriptor(dotted, 1);
	if (psym) return psym;
	*layer = layer_protocol(dotted);
	return *layer >= 0 ? strdup(syms[*layer].name + (syms[*layer].name[0] == '_')) : NULL;
}

// Stand-in k's conformance to the protocol protocol_named gave: its index, or -1 with `why` set.
static int conformance_to(unsigned k, const char *psym, int layer, unsigned depth, char *why,
                          size_t whylen) {
	return layer >= 0 ? layer_conformance_of(k, layer, depth, why, whylen)
	                  : conformance_of(k, psym, NULL, depth, why, whylen);
}

// Whether an answer type conforms to that protocol, planning a stand-in's conformance as the
// conforming type's own: a type of this OS's by the runtime's lookup, which conforms to no protocol
// the layer writes.
static int answer_conforms(const char *type, const char *psym, int layer, unsigned depth,
                           char *why, size_t whylen) {
	int k = answer_standin(type);
	if (k >= 0) return conformance_to((unsigned)k, psym, layer, depth, why, whylen) >= 0;
	if (strchr(type, '#')) {
		snprintf(why, whylen, "a type with a stand-in among its arguments, which cannot be asked "
		         "what it conforms to");
		return 0;
	}
	if (layer >= 0) {
		snprintf(why, whylen, "a type of this OS's, which conforms to no protocol the layer writes");
		return 0;
	}
	typedef const void *(*conforms_fn)(const void *, const void *);
	conforms_fn conforms_to = (conforms_fn)os_sym("swift_conformsToProtocol");
	const void *md = answer_metadata(type), *q = os_sym(psym);
	if (!md || !q || !conforms_to || !conforms_to(md, q)) {
		snprintf(why, whylen, "%s does not conform to %s on this OS", type, psym);
		return 0;
	}
	return 1;
}

// A requirement symbol's demangled text after its descriptor's own words and the protocol's dotted
// name and a '.' -- "Result" of "associated type descriptor for Vision.VisionRequest.Result" --
// malloc'd whole in *text, or NULL.
static const char *after_protocol(unsigned j, const char *ptext, char **text) {
	*text = demangle_sym(syms[j].name);
	const char *t = *text ? strstr(*text, " for ") : NULL;
	size_t pl = strlen(ptext);
	if (!t || strncmp(t + 5, ptext, pl) || t[5 + pl] != '.') return NULL;
	return t + 6 + pl;
}

// What a stand-in's own members say of a protocol the layer writes, as read_all_members reads
// this OS's: each method requirement's text beside the members named like it.
//
// An associated type is named by the requirements of the protocols that refine its own as well:
// VisionRequest declares Result and none of its requirements says it, and ImageProcessingRequest,
// which refines it, has `perform(on:orientation:) async throws -> A.Result`, which
// RecognizeTextRequest's own perform says is [RecognizedTextObservation]. So the requirements of
// each protocol the layer writes that names this one a base are read as well, by its own name.
static struct strmap refined_by;    // a protocol's dotted name -> struct refiners *, the layer's
static int refined_read;            // protocols with a base protocol requirement naming it
struct refiners { unsigned n, cap; int *at; };

static void read_refinements(void) {
	refined_read = 1;
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_PROTO) continue;
		for (unsigned r = 0; r < syms[i].nreqs; r++) {
			unsigned j = syms[i].reqs[r];
			if (!ends(syms[j].name, "Tb")) continue;
			char *d = demangle_sym(syms[j].name);
			const char *b = d ? strstr(d, ": ") : NULL;
			if (b) {
				int fresh;
				void **slot = strmap_slot(&refined_by, b + 2, strlen(b + 2), &fresh);
				struct refiners *l = *slot ? *slot : (*slot = calloc(1, sizeof *l));
				if (l->n == l->cap) {
					l->cap = l->cap ? l->cap * 2 : 4;
					l->at = realloc(l->at, l->cap * sizeof *l->at);
				}
				l->at[l->n++] = (int)i;
			}
			free(d);
		}
	}
}

static void read_protocol_members(unsigned standin, int layer, const char *ptext,
                                  struct strmap *found) {
	for (unsigned r = 0; r < syms[layer].nreqs; r++) {
		unsigned j = syms[layer].reqs[r];
		if (!ends(syms[j].name, "Tq")) continue;
		char *text = demangle_sym(syms[j].name);
		int is_static;
		const char *rest = requirement_rest(text, ptext, &is_static);
		if (rest && strstr(rest, "A.")) read_members(standin, rest, is_static, found);
		free(text);
	}
}

static void read_layer_members(unsigned standin, int layer, const char *ptext,
                               struct strmap *found) {
	read_protocol_members(standin, layer, ptext, found);
	if (!refined_read) read_refinements();
	int fresh;
	const struct refiners *l = *strmap_slot(&refined_by, ptext, strlen(ptext), &fresh);
	for (unsigned k = 0; l && k < l->n; k++) {
		char *qsym = strdup(syms[l->at[k]].name + (syms[l->at[k]].name[0] == '_'));
		const char *qtext = protocol_text(qsym);
		if (qtext) read_protocol_members(standin, l->at[k], qtext, found);
		free(qsym);
	}
}

// A requirement the rules for a protocol the layer writes leave to its dispatch thunk.
static void thunk_witness(unsigned req, struct witness_req *w) {
	const char *nm = syms[req].name;
	char *d = demangle_sym(nm);
	int async = d && (strstr(d, ") async ") || strstr(d, ") async -> "));
	free(d);
	char tj[4096];
	snprintf(tj, sizeof tj, "%.*sTj%s", (int)(strlen(nm) - 2), nm, async ? "Tu" : "");
	int j = find_sym(tj);
	w->how = W_THUNK;
	if (j >= 0 && syms[j].kind == K_SKIP) {
		w->thunk = j + 1;
		w->by_name = 1;
		return;
	}
	if (j >= 0 && (async ? syms[j].kind == K_TU || syms[j].kind == K_FWD_TU
	                     : syms[j].kind->export == EXPORT_ADDR && syms[j].kind->sect == IN_TEXT)) {
		w->thunk = j + 1;
		return;
	}
	if (j >= 0 || async) {
		fprintf(plan_log, "   %s: %s, its word zero\n", tj, j >= 0
		        ? "the dispatch thunk is answered as something no word can point at"
		        : "no async dispatch thunk in the gap, so nothing calls it");
		w->how = W_DEFAULT;
		return;
	}
	unsigned k = add_sym(tj);
	syms[k].kind = K_CODE;
	syms[k].synthetic = 1;
	syms[k].hidden = 1;
	w->thunk = (int)k + 1;
	fprintf(plan_log, "   %s: no dispatch thunk in the gap, so nothing calls it; a stub of its own "
	        "that reports\n", tj);
}

// The parts of an associated conformance's text after the protocol: "<owner>.<name>: <protocol>",
// the associated type's owner (the protocol itself, or a base) and name, and the protocol it is
// asked to conform to.
static int assoc_conformance(const char *rest, char *owner, size_t ocap, char *name, size_t ncap,
                             char *proto, size_t pcap) {
	const char *colon = rest ? strstr(rest, ": ") : NULL;
	const char *dot = colon ? colon : NULL;
	while (dot && dot > rest && dot[-1] != '.') dot--;
	if (!colon || !dot || dot == rest) return 0;
	snprintf(owner, ocap, "%.*s", (int)(dot - 1 - rest), rest);
	snprintf(name, ncap, "%.*s", (int)(colon - dot), dot);
	snprintf(proto, pcap, "%s", colon + 2);
	return 1;
}

static struct synth *synthesise_layer(unsigned standin, int layer, unsigned depth, char *why,
                                      size_t whylen) {
	unsigned nreq = syms[layer].nreqs;
	char *pname = strdup(syms[layer].name + (syms[layer].name[0] == '_'));
	const char *ptext = protocol_text(pname);
	if (nreq > SYNTH_WORDS - 1 || !ptext) {
		snprintf(why, whylen, ptext ? "%u requirements" : "a protocol the demangler does not name",
		         nreq);
		free(pname);
		return NULL;
	}
	struct synth *s = calloc(1, sizeof *s + nreq * sizeof *s->req);
	s->protocol = pname;
	s->layer = layer;
	s->nreq = nreq;
	char self[16], *text = NULL;
	self_ref(standin, self, sizeof self);
	// The base protocols first: the stand-in has them, as the SDK declares it, whatever becomes of
	// this table, as with this OS's protocols.
	for (unsigned r = 0; r < nreq; r++) {
		unsigned j = syms[layer].reqs[r];
		if (!ends(syms[j].name, "Tb")) continue;
		struct witness_req *w = &s->req[r];
		char *d = demangle_sym(syms[j].name);
		const char *b = d ? strstr(d, ": ") : NULL;
		int q_layer;
		char *qsym = b ? protocol_named(b + 2, &q_layer) : NULL;
		char cause[256] = "";
		if (!qsym || conformance_to(standin, qsym, q_layer, depth + 1, cause, sizeof cause) < 0) {
			snprintf(why, whylen, "base %s: %s", b ? b + 2 : "?",
			         qsym ? cause : "a protocol neither this OS nor the layer has");
			free(d);
			free(qsym);
			goto refuse;
		}
		free(d);
		w->how = W_CONFORMANCE;
		w->base = 1;
		w->protocol = qsym;
		w->proto_layer = q_layer + 1;
	}
	// The associated types, and what the associated conformances ask of Self's own; what they add is
	// taken back if this is refused.
	unsigned from = n_conforms;
	struct assoc ans[16];
	unsigned nassoc = 0;
	struct { char name[64], *psym; int layer; } cons[16];
	unsigned ncons = 0;
	for (unsigned r = 0; r < nreq && ncons < 16; r++) {
		unsigned j = syms[layer].reqs[r];
		if (!ends(syms[j].name, "Tn")) continue;
		char owner[256], name[64], q[256];
		if (assoc_conformance(after_protocol(j, ptext, &text), owner, sizeof owner, name,
		                      sizeof name, q, sizeof q) && !strcmp(owner, ptext)) {
			snprintf(cons[ncons].name, sizeof cons[0].name, "%s", name);
			cons[ncons].psym = protocol_named(q, &cons[ncons].layer);
			ncons++;
		}
		free(text);
	}
	struct strmap found = { 0 };
	int read_found = 0, can_infer = by_name && (syms[standin].kind == K_STANDIN ||
	                                            syms[standin].kind == K_STANDIN_CLASS);
	for (unsigned r = 0; r < nreq; r++) {
		unsigned j = syms[layer].reqs[r];
		if (!ends(syms[j].name, "Tl")) continue;
		const char *name = after_protocol(j, ptext, &text);
		if (!name || nassoc == 16 || strlen(name) >= sizeof ans[0].name) {
			snprintf(why, whylen, "an associated type the demangler does not name");
			free(text);
			goto refuse_all;
		}
		struct assoc *x = &ans[nassoc++];
		memset(x, 0, sizeof *x);
		snprintf(x->name, sizeof x->name, "%s", name);
		free(text);
		x->word = 1 + r;
		const char *empty = NULL;
		int itself = 0;
		for (unsigned c = 0; c < ncons; c++) {
			if (strcmp(cons[c].name, x->name) || !cons[c].psym) continue;
			if (!empty) empty = empty_type_named(cons[c].psym);
			itself |= cons[c].layer == layer;
		}
		const char *v = NULL;
		struct mangled m;
		if (!empty && !itself && can_infer) {
			if (!read_found) read_layer_members(standin, layer, ptext, &found);
			read_found = 1;
			int fresh;
			void **slot = strmap_slot(&found, x->name, strlen(x->name), &fresh);
			v = fresh || !strcmp(*slot, "\1") ? NULL : *slot;
			if (v && (!answer_type(v, &m) || m.n >= sizeof x->type)) v = NULL;
		}
		if (empty) {
			x->a = ANS_EMPTY;
			snprintf(x->type, sizeof x->type, "%s", empty);
		} else if (v) {
			snprintf(x->type, sizeof x->type, "%s", m.s);
			x->a = strcmp(x->type, self) ? ANS_TYPE : ANS_SELF;
			x->inferred = 1;
			memcpy(x->hashable, m.hashable, sizeof m.hashable);
			x->nhashable = m.nhashable;
		} else {
			x->a = ANS_SELF;
			x->fallback = !itself;
			snprintf(x->type, sizeof x->type, "%s", self);
		}
	}
	free_found(&found);
	// Each answer held to what is asked of it: one read off the members that is not gives way to
	// the conforming type, which has to be.
	for (unsigned k = 0; k < nassoc; k++) {
		struct assoc *x = &ans[k];
		for (int again = 1; again;) {
			again = 0;
			unsigned mark = n_conforms;
			char cause[256] = "";
			int ok = 1;
			// The conforming type asked to be the protocol itself is this table.
			for (unsigned c = 0; ok && c < ncons; c++)
				if (!strcmp(cons[c].name, x->name) &&
				    !(cons[c].layer == layer && !strcmp(x->type, self)))
					ok = cons[c].psym && answer_conforms(x->type, cons[c].psym, cons[c].layer,
					                                     depth + 1, cause, sizeof cause);
			for (unsigned h = 0; ok && h < x->nhashable; h++)
				ok = conformance_of(x->hashable[h], "$sSHMp", NULL, depth + 1, cause,
				                    sizeof cause) >= 0;
			if (ok) {
				if (x->inferred) {
					char shown_text[512];
					fprintf(plan_log, "   %s of %s is %s, as the type's own members say: %s\n",
					        x->name, pname, shown(x->type, shown_text, sizeof shown_text),
					        syms[standin].name);
				}
				break;
			}
			withdraw(mark, n_conforms);
			if (!x->inferred) {
				snprintf(why, whylen, "%s: %s", x->name, cause);
				goto refuse_all;
			}
			fprintf(plan_log, "   %s of %s answered without what the type's members say: %s: %s\n",
			        x->name, pname, cause, syms[standin].name);
			x->inferred = 0;
			x->nhashable = 0;
			x->a = ANS_SELF;
			x->fallback = 1;
			snprintf(x->type, sizeof x->type, "%s", self);
			again = 1;
		}
	}
	// The words left: associated types' names, associated conformances' lookups, dispatch thunks.
	for (unsigned r = 0; r < nreq; r++) {
		unsigned j = syms[layer].reqs[r];
		struct witness_req *w = &s->req[r];
		if (ends(syms[j].name, "Tb")) continue;
		if (ends(syms[j].name, "Tl")) {
			const struct assoc *x = NULL;
			for (unsigned k = 0; k < nassoc && !x; k++) if (ans[k].word == r + 1) x = &ans[k];
			w->how = x->a == ANS_SELF ? W_SELF_NAME : W_NAME;
			snprintf(w->name, sizeof w->name, "%s", x->a == ANS_SELF ? "x" : x->type);
			continue;
		}
		if (ends(syms[j].name, "Tn")) {
			char owner[256], name[64], q[256], cause[256] = "";
			int ok = assoc_conformance(after_protocol(j, ptext, &text), owner, sizeof owner, name,
			                           sizeof name, q, sizeof q);
			free(text);
			if (!ok) {
				snprintf(why, whylen, "an associated conformance the demangler does not name");
				goto refuse_all;
			}
			// Self's own associated type's answer, or the one the stand-in's table of the base
			// protocol it is of gives.
			const char *type = "";
			unsigned of = 0;
			if (!strcmp(owner, ptext)) {
				for (unsigned k = 0; k < nassoc; k++)
					if (!strcmp(ans[k].name, name)) type = ans[k].type, of = ans[k].word;
			} else if (!strchr(strchr(owner, '.') ? strchr(owner, '.') + 1 : "", '.')) {
				type = answer_in(standin, name);
			}
			int q_layer;
			char *qsym = protocol_named(q, &q_layer);
			int itself = q_layer == layer && !strcmp(type, self);
			if (!*type || !qsym ||
			    (!itself && !answer_conforms(type, qsym, q_layer, depth + 1, cause, sizeof cause))) {
				snprintf(why, whylen, "%s.%s: %s: %s", owner, name, q, !*type
				         ? "an associated type whose answer nothing here says"
				         : !qsym ? "a protocol neither this OS nor the layer has" : cause);
				free(qsym);
				goto refuse_all;
			}
			w->how = W_CONFORMANCE;
			w->protocol = qsym;
			w->proto_layer = q_layer + 1;
			w->built_of = (unsigned char)of;
			continue;
		}
		thunk_witness(j, w);
	}
	for (unsigned c = 0; c < ncons; c++) free(cons[c].psym);
	if (nassoc) {
		s->answered = calloc(nassoc, sizeof *s->answered);
		s->nanswered = nassoc;
		for (unsigned k = 0; k < nassoc; k++) {
			s->answered[k].name = strdup(ans[k].name);
			s->answered[k].type = strdup(ans[k].type);
			s->answered[k].word = ans[k].word;
			s->ninferred += (unsigned)ans[k].inferred;
		}
	}
	return s;
refuse_all:
	for (unsigned c = 0; c < ncons; c++) free(cons[c].psym);
	withdraw(from, n_conforms);
refuse:
	for (unsigned i = 0; i < nreq; i++) free(s->req[i].protocol);
	free(s->protocol);
	free(s);
	return NULL;
}

// The stand-in's conformance to a protocol this OS does not declare, which the layer writes: one
// record however many symbols of it the app imports. With no requirements the table is the
// record alone, which is all of it; with requirements, built from them as above.
static int layer_conformance_of(unsigned standin, int layer, unsigned depth, char *why,
                                size_t whylen) {
	const char *name = syms[layer].name + (syms[layer].name[0] == '_');
	for (int k = first_of[standin]; k >= 0; k = conforms[k].next)
		if (!conforms[k].dead && !strcmp(protocol_sym(&conforms[k]), name)) return k;
	if (depth > MAX_DEPTH) {
		snprintf(why, whylen, "conformances %u deep", depth);
		return -1;
	}
	// The record is planned before its words, so that one they need in turn -- an associated
	// type answered with the conforming type, asked to conform to a protocol whose own associated
	// type asks it back, as Assignables' Document and Page do -- finds it rather than planning it
	// again until the depth runs out. Refused, it is withdrawn with everything planned after it.
	unsigned k = add_conform(standin);
	struct synth *s = calloc(1, sizeof *s);
	s->protocol = strdup(name);
	s->layer = layer;
	conforms[k].synth = s;
	stats.n_conform_synth++;
	if (syms[layer].nreqs) {
		struct synth *full = synthesise_layer(standin, layer, depth, why, whylen);
		if (!full) {
			withdraw(k, n_conforms);
			return -1;
		}
		free(s->protocol);
		free(s);
		conforms[k].synth = s = full;
	}
	if (s->nreq)
		fprintf(plan_log, "   witness table of %u requirement(s) of %s, which the layer writes: %s\n",
		        s->nreq, name, syms[standin].name);
	else
		fprintf(plan_log, "   witness table of no requirements, of %s, which the layer writes: %s\n",
		        name, syms[standin].name);
	return (int)k;
}

// The stand-in's conformance to a protocol this OS does not declare, by its dotted name.
static int written_conformance(unsigned standin, const char *proto, unsigned depth, char *why,
                               size_t whylen) {
	int layer = proto[0] ? layer_protocol(proto) : -1;
	if (layer < 0) {
		snprintf(why, whylen, "no %s on this OS or in the layer", proto);
		return -1;
	}
	return layer_conformance_of(standin, layer, depth, why, whylen);
}

// Whether a built table's pattern is a table the app could use as it is, for a WP symbol: one the
// runtime need not fill in, with no default to copy and no base protocol to realise.
static int pattern_is_table(const struct synth *s) {
	for (unsigned r = 0; r < s->nreq; r++)
		if (s->req[r].how == W_DEFAULT || s->req[r].base) return 0;
	return 1;
}

// Conformances of stand-ins, one record per stand-in and protocol however many of its symbols --
// descriptor, witness table -- the app imports: to a protocol with a neutral donor, its table; to
// any other protocol of this OS, one built from its requirements where each has an answer; and for
// a stand-in that is another type, one filled from that type's.
// Why a conformance symbol has no stand-in to be one of, by what its conforming type's descriptor
// is: this OS's own, the pack's, a generic class's written alone, or one no stand-in was made of.
static void why_no_standin(const char *sym, const char *d, char *why, size_t whylen) {
	char type[1024], want[1100], mn[1200];
	if (!d) {
		snprintf(why, whylen, "the demangler cannot read it");
		return;
	}
	if (!conform_type_text(d, type, sizeof type)) {
		snprintf(why, whylen, "no conforming type in its text");
		return;
	}
	if (!strncmp(without_extension(type), "__C.", 4)) {
		snprintf(why, whylen, "%s is imported from C or Objective-C: no stand-in is written for it",
		         type);
		return;
	}
	// Its descriptor: the symbol's mangling up to a kind letter, as conform_type_descriptor reads it.
	snprintf(want, sizeof want, "nominal type descriptor for %s", type);
	const char *body = sym + (sym[0] == '_') + 2;
	int found = 0;
	for (const char *k = body; *k && !found; k++) {
		if (*k != 'V' && *k != 'O' && *k != 'C') continue;
		if (snprintf(mn, sizeof mn, "%.*s%.*sMn", (int)(body - sym), sym, (int)(k - body + 1),
		             body) >= (int)sizeof mn)
			break;
		char *t = demangle_sym(mn);
		found = t && !strcmp(t, want);
		free(t);
	}
	int at = found ? find_sym(mn) : -1;
	const char *module = !strncmp(type, "(extension in ", 14) ? type + 14 : type;
	if (!found)
		snprintf(why, whylen, "no stand-in for %s, and no prefix of the symbol is its descriptor",
		         type);
	else if (at >= 0 && syms[at].kind == K_SKIP)
		snprintf(why, whylen, "%s is the pack's, and its conformances with it", type);
	else if (at >= 0 && syms[at].kind == K_STANDIN_CLASS)
		snprintf(why, whylen, "%s is a generic class, written as its descriptor alone", type);
	else if (at >= 0 && syms[at].kind == K_DATA)
		snprintf(why, whylen, "%s's descriptor is a zero word: no stand-in of it was made", type);
	else if (at >= 0)
		snprintf(why, whylen, "%s is answered as %s, not a stand-in", type, syms[at].kind->name);
	else if (os_sym(mn + (mn[0] == '_')))
		snprintf(why, whylen, "%s is this OS's: only the conformance is new", type);
	else if (!match_os_lacks(module, strcspn(module, ".)")))
		snprintf(why, whylen, "%s's library is not open here, so this OS may have it", type);
	else
		snprintf(why, whylen, "%s's descriptor was dropped: a generic type whose requirements are "
		         "not certain, or one nothing measures", type);
}

// ---- the SDK's conformances the app does not import ----
//
// The runtime checks a generic type's requirements when it forms it, each `A: P` by looking the
// conformance up in __swift5_proto, and the layer lists a record only for what it plans: the
// conformances the app imports. The Claude app imports Date.AnchoredRelativeFormatStyle's
// FormatStyle conformance and not its DiscreteFormatStyle one, which its own
// LaterOnlyFormatStyle<F: DiscreteFormatStyle> needs found, so the type did not form and the app
// read a null metadata at launch. --sdk-conformances names every conformance the SDK declares
// that a supported OS lacks, under its conforming type (tools/mkshim.py writes it): each one of a
// stand-in this gap has is added here as a gap symbol, for conform_plan to build or refuse with
// its reason, as it does an imported one. The rows are matched by name -- a type's descriptor is
// _$s<type>Mn, a conformance _$s<type><rest>Mc -- with nothing demangled until conform_plan
// reads the ones that match; a conformance whose protocol neither this OS nor the gap has is not
// added, since nothing could ask for it. One added and refused is not written at all.

static const char *sdk_table;
static unsigned n_sdk_added, n_sdk_built;

int conform_read_sdk_table(const char *path) {
	gzFile f = gzopen(path, "rb");
	if (!f) return 0;
	gzclose(f);
	sdk_table = path;
	return 1;
}

const char *conform_sdk_table(void) {
	return sdk_table;
}

// Whether a stand-in has conformances of its own to be given: not a type that is another of this
// OS's (an equivalent), whose conformances are that type's.
static int own_standin(const struct sym *s) {
	return is_standin(s) && !s->equivalent;
}

void conform_plan_sdk(void) {
	if (!sdk_table) return;
	gzFile f = gzopen(sdk_table, "rb");
	if (!f) return;
	gzbuffer(f, 1 << 16);
	char line[4096], type[2048] = "", name[4096];
	int matched = 0;
	unsigned types = 0, standins_seen = 0, rows = 0, imported = 0, unknown = 0;
	while (gzgets(f, line, sizeof line)) {
		line[strcspn(line, "\r\n")] = 0;
		if (!line[0] || line[0] == '#') continue;
		if (line[0] != '\t') {
			// A type: its rows are this stand-in's, or nothing's here.
			types++;
			matched = snprintf(type, sizeof type, "%s", line) < (int)sizeof type &&
			          snprintf(name, sizeof name, "_$s%sMn", type) < (int)sizeof name;
			int at = matched ? find_sym(name) : -1;
			matched = at >= 0 && own_standin(&syms[at]);
			standins_seen += (unsigned)matched;
			continue;
		}
		if (!matched) continue;
		char *rest = line + 1, *tab = strchr(rest, '\t');
		if (!tab) continue;
		*tab = 0;
		const char *proto = tab + 1;
		rows++;
		if (snprintf(name, sizeof name, "_$s%s%sWP", type, rest) >= (int)sizeof name) continue;
		int had = find_sym(name) >= 0;
		size_t at = strlen(name) - 2;
		memcpy(name + at, "Mc", 2);
		if (had || find_sym(name) >= 0) {
			imported++;
			continue;
		}
		char under[512];
		snprintf(under, sizeof under, "_%s", proto);
		if (!os_sym(proto) && find_sym(under) < 0) {
			unknown++;
			continue;
		}
		unsigned k = add_sym(name);
		syms[k].kind = K_DATA;
		syms[k].synthetic = 1;
		syms[k].sdk_added = 1;
		n_sdk_added++;
	}
	int bad = !gzeof(f);
	gzclose(f);
	fprintf(stderr, "   SDK conformances: %u of the table's %u types are stand-ins here, with %u "
	        "conformances: %u added, %u the app imports, %u to a protocol neither this OS nor the "
	        "gap has%s\n", standins_seen, types, rows, n_sdk_added, imported, unknown,
	        bad ? "; the table could not be read to its end" : "");
}

void conform_plan(void) {
	char *logged = NULL;
	size_t logged_len = 0;
	plan_log = open_memstream(&logged, &logged_len);
	if (!plan_log) plan_log = stderr;
	first_of = malloc((nsyms ? nsyms : 1) * sizeof *first_of);
	for (unsigned i = 0; i < nsyms; i++) first_of[i] = -1;
	index_standins();
	read_raw_values();
	// The members a stand-in's associated types are read off, by its descriptor's name. A symbol
	// the protocols add later is no member of anything.
	by_name = syms_by_name();
	n_by_name = nsyms;
	// The conformance symbols, and their stand-ins, read once: which stand-ins are option sets has to
	// be known before any of their conformances is planned.
	struct todo { unsigned sym; int standin; char *text; } *todo = NULL;
	unsigned n_todo = 0, todo_cap = 0;
	option_set = calloc(nsyms ? nsyms : 1, 1);
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_DATA || !(ends(syms[i].name, "Mc") || ends(syms[i].name, "WP")))
			continue;
		if (n_todo == todo_cap) {
			todo_cap = todo_cap ? todo_cap * 2 : 256;
			todo = realloc(todo, todo_cap * sizeof *todo);
		}
		char *d = demangle_sym(syms[i].name);
		int st = standin_of(d);
		if (st >= 0 && strstr(d, " : Swift.OptionSet in ")) option_set[st] = 1;
		todo[n_todo++] = (struct todo){ i, st, d };
	}
	for (unsigned n = 0; n < n_todo; n++) {
		unsigned i = todo[n].sym;
		int st = todo[n].standin, mc = ends(syms[i].name, "Mc");
		char *d = todo[n].text;
		char why[256] = "";
		if (st < 0 || syms[st].equivalent) {
			if (st >= 0 && mc) plan_fill(i, (unsigned)st, d);
			else if (st >= 0)
				snprintf(why, sizeof why, "the witness table of a type that is another of this OS's: "
				         "its descriptor's table is filled from that type's");
			else
				why_no_standin(syms[i].name, d, why, sizeof why);
			if (*why)
				fprintf(plan_log, "   no neutral witness table for %s\n      %s\n", syms[i].name, why);
			free(d);
			continue;
		}
		char *t = NULL, proto[256];
		char *psym = protocol_of(d, &t, proto, sizeof proto);
		free(d);
		int k = psym ? conformance_of((unsigned)st, psym, t, 0, why, sizeof why)
		             : written_conformance((unsigned)st, proto, 0, why, sizeof why);
		if (k < 0)
			fprintf(plan_log, "   no neutral witness table for %s\n      %s\n", syms[i].name, why);
		free(psym);
		free(t);
		if (k < 0) continue;
		// A WP is the table itself, which a built one is only once the runtime has filled it in.
		if (!mc && conforms[k].synth && !pattern_is_table(conforms[k].synth)) {
			fprintf(plan_log, "   no neutral witness table for %s\n      a built table is a pattern "
			        "the runtime fills in: the app gets it through the descriptor\n", syms[i].name);
			continue;
		}
		syms[i].kind = mc ? K_CONFORM : K_CONFORM_WP;
		syms[i].entry = (unsigned)k;
	}
	free(todo);
	free(by_name);
	by_name = NULL;
	n_by_name = 0;
	// An SDK conformance refused is no promise the app was made: nothing is written for it.
	unsigned refused = 0;
	for (unsigned i = 0; n_sdk_added && i < nsyms; i++) {
		if (!syms[i].sdk_added) continue;
		if (syms[i].kind == K_CONFORM) {
			n_sdk_built++;
			continue;
		}
		syms[i].kind = K_SKIP;
		syms[i].hidden = 1;
		refused++;
	}
	if (n_sdk_added)
		fprintf(plan_log, "   SDK conformances the app does not import: %u built, %u refused, each "
		        "with its reason above\n", n_sdk_built, refused);
	if (plan_log != stderr && !fclose(plan_log)) fwrite(logged, 1, logged_len, stderr);
	free(logged);
	plan_log = stderr;
}

// ---- the kinds ----

static const char *conform_outcome(const struct sym *s, const char **hazard) {
	(void)s;
	*hazard = NULL;
	return "conformance";
}

// A built table's results, for trylayer to call as swiftc does: "built" lists each as
// <word>:<of>:<what>, the word of its witness, the word of the associated type whose value it is
// (0 for Self; <base>.<word> for a base protocol's, the base's word here and the associated
// type's in its table) and BUILT_WHAT's word for what it writes -- "read" the same for a read
// coroutine, which yields it, and "async" for an async requirement, which resumes with it. A table of a
// protocol the layer writes lists its dispatch thunks' words as "thunks", <word>:<symbol>, and its
// base protocols' and associated conformances' as "conformances", <word>:<protocol>:<of>, <of>
// the associated type's word, 0 for a base protocol or one a base protocol's table answers.
static void conform_report(FILE *f, const struct sym *s) {
	const struct synth *sy = s->kind == K_CONFORM ? conforms[s->entry].synth : NULL;
	static const char *const lists[] = { "built", "read", "async" };
	for (unsigned l = 0; l < 3; l++) {
		int first = 1;
		for (unsigned r = 0; sy && r < sy->nreq; r++) {
			const struct witness_req *w = &sy->req[r];
			unsigned which = w->how == W_READ ? 1 : w->async ? 2 : 0;
			if (!w->built_what || which != l) continue;
			if (first) fprintf(f, ", \"%s\": \"", lists[l]);
			fprintf(f, "%s%u:", first ? "" : " ", r + 1);
			if (w->built_base) fprintf(f, "%u.", w->built_base);
			fprintf(f, "%u:%s", w->built_of, BUILT_WHAT[w->built_what]);
			first = 0;
		}
		if (!first) fputs("\"", f);
	}
	// The results a type's own literal initialiser builds: each as <word>:<its descriptor>, which
	// trylayer calls as it calls a built one, and holds to a value of that type.
	int lit_first = 1;
	for (unsigned r = 0; sy && r < sy->nreq; r++) {
		const struct witness_req *w = &sy->req[r];
		if (w->how != W_INIT) continue;
		fprintf(f, "%s%u:%s", lit_first ? ", \"literal\": \"" : " ", r + 1, w->init_type + 1);
		lit_first = 0;
	}
	if (!lit_first) fputs("\"", f);
	// The results a stub's code gives: each as <word>:<the stub's report word for it>.
	int val_first = 1;
	for (unsigned r = 0; sy && r < sy->nreq; r++) {
		const struct witness_req *w = &sy->req[r];
		if (w->how != W_VALUE) continue;
		fprintf(f, "%s%u:%s", val_first ? ", \"values\": \"" : " ", r + 1,
		        w->named ? "name" : stub_value_word(w->value));
		val_first = 0;
	}
	if (!val_first) fputs("\"", f);
	if (!sy || sy->layer < 0) return;
	int first = 1;
	for (unsigned r = 0; r < sy->nreq; r++) {
		const struct witness_req *w = &sy->req[r];
		if (w->how != W_THUNK) continue;
		const char *tj = syms[w->thunk - 1].name;
		fprintf(f, "%s%u:%s", first ? ", \"thunks\": \"" : " ", r + 1, tj + (tj[0] == '_'));
		first = 0;
	}
	if (!first) fputs("\"", f);
	first = 1;
	for (unsigned r = 0; r < sy->nreq; r++) {
		const struct witness_req *w = &sy->req[r];
		if (w->how != W_CONFORMANCE) continue;
		fprintf(f, "%s%u:%s:%u", first ? ", \"conformances\": \"" : " ", r + 1, w->protocol,
		        w->built_of);
		first = 0;
	}
	if (!first) fputs("\"", f);
}

const struct kind kind_conform = { "conformance descriptor", EXPORT_ADDR, IN_DATA, NULL, 0,
                                   conform_outcome, conform_report };
const struct kind kind_conform_wp = { "witness table", EXPORT_ADDR, IN_DATA, NULL, 0,
                                      conform_outcome, NULL };

// ---- __TEXT: a built table's code ----

// Each witness's instructions:
//
//   W_CONFORMANCE  handed (associated type, conforming type, table) and asked for the associated
//                  type's or the base protocol's witness table: swift_conformsToProtocol(type,
//                  protocol), five
//   W_NOTHING      ret
//   W_COPY_SELF    the six of an opaque member's `{ self }` with Self's metadata in x0, where
//                  witness_method passes it
//   W_EQUAL, W_LESS  memcmp of the two values (x0, x1) for Self's size (x2), its sign as a Bool
//   W_HASH_INTO    Hasher.combine(bytes:) of self (x20) and Self's size (x1), the hasher (x0) its
//                  inout self
//   W_HASH_VALUE   _hashValue(for: self) with Self and this table, x0 and x1
//   W_DECODE       memset the result (x8) to Self's size (x1) of zeros; then destroy the decoder
//                  (x0, owned), as __swift_destroy_boxed_opaque_existential_1 does: its type's
//                  destroy witness, or swift_release of its box where the value is not inline
//   W_EMPTY_STRING the empty string's two words
//   W_EMPTY_ARRAY  the empty array's storage, into the indirect result (x8); W_EMPTY_SET and
//                  W_EMPTY_DICT the empty set's and dictionary's singleton
//   W_BUILT        oslift_default_value(its plan, x8, its label), tail-called through the slot the
//                  pack's helper is bound to -- which returns to the caller with x19-x28, x20 and
//                  x21 among them, as they came -- or, the slot empty without the pack, ret
//   W_INIT         the type's own literal initialiser from its slot, its literal in x0 and x1 or
//                  d0, tail-called with the caller's x8; or ret, the slot empty
//   W_VALUE        a typed stub's instructions (mklayer_stubs.c's plain_stub): the value, the
//                  label in x0, and its class's tail, which reports the label once and returns;
//                  a static String's is the label itself as a String (stub_named_string_code)
//
// and the shared ones, assemble_shared()'s, which read Self's size and value witnesses from the
// metadata swiftc's convention hands each (read off its IR for a type conforming to each
// protocol): the set algebra loops over Self's bytes, an Optional is tagged by Self's own
// storeEnumTagSinglePayload, and a stand-in without storage takes no turns of the loops.
static unsigned assemble_shared(const struct witness_req *w, int64_t pc, uint32_t *ins);
static unsigned read_code(const struct witness_req *w, int64_t pc, uint32_t *ins);

#define BUILT_WITNESS_WORDS 10
// W_INIT's: the slot's two, its cbz, the literal's two words (nop where it has fewer), the branch
// and the ret.
#define INIT_WITNESS_WORDS 7

// An async requirement's entry: x0, the result's buffer swiftc hands an async function, moved to
// x8 for the sync witness that writes the value, called in a frame of its own; then its caller
// resumed through the context in x22, which the witness keeps, x20 zero for "did not throw" --
// as swiftc's own witness of AsyncIteratorProtocol.next() for an iterator of Int does it:
// `store i64 0; store i8 1` into %0, then `musttail call` of the context's second word with
// `swiftself null`.
#define ASYNC_ENTRY_WORDS 8

static uint64_t code_size(const struct witness_req *w) {
	uint32_t scratch[64];
	if (w->how >= W_RAW_ZERO) return 4ull * assemble_shared(w, 0, scratch);
	switch (w->how) {
	case W_READ: return 4ull * read_code(w, 0, scratch);
	case W_CONFORMANCE: return 20;
	case W_NOTHING: return 4;
	case W_COPY_SELF: return 24;
	case W_EQUAL: case W_LESS: return 44;
	case W_HASH_INTO: return 60;
	case W_HASH_VALUE: return 24;
	case W_DECODE: return 100;
	case W_EMPTY_STRING: return 12;
	case W_EMPTY_ARRAY: case W_EMPTY_SET: case W_EMPTY_DICT: return 16;
	case W_BUILT: return 4 * BUILT_WITNESS_WORDS;
	case W_NIL_TAG: return 12;
	case W_INIT: return 4 * INIT_WITNESS_WORDS;
	case W_VALUE: return 4ull * (w->named ? NAMED_STRING_WORDS : stub_value_words(w->value));
	default: return 0;
	}
}

// A filled conformance's instantiation function, handed (table, type, arguments): its plan in x3,
// on to oslift_equivalent_witness, or back with the table as the pattern left it while the pack
// has not filled the slot. Seven instructions.
#define FILL_CODE_WORDS 7

// Where each shared witness's one copy is, by kind and W_RAW_ZERO's size; and, while emitting,
// whether it has been written.
static uint64_t shared_at[N_WITNESS][17];
static unsigned char shared_done[N_WITNESS][17];

static uint64_t place_code(uint64_t at) {
	memset(shared_at, 0, sizeof shared_at);
	for (unsigned k = 0; k < n_conforms; k++) {
		if (conforms[k].dead) continue;
		struct synth *s = conforms[k].synth;
		for (unsigned r = 0; s && r < s->nreq; r++) {
			struct witness_req *w = &s->req[r];
			if (!code_size(w)) continue;
			if (w->how < W_RAW_ZERO) {
				w->code_at = reserve(&at, 4, code_size(w));
			} else {
				uint64_t *one = &shared_at[w->how][w->param];
				if (!*one) *one = reserve(&at, 4, code_size(w));
				w->code_at = *one;
			}
			if (w->async) w->async_at = reserve(&at, 4, 4 * ASYNC_ENTRY_WORDS);
		}
		if (conforms[k].fill) conforms[k].fill->code_at = reserve(&at, 4, 4 * FILL_CODE_WORDS);
	}
	return at;
}

static void emit_fill_code(const struct fill *f) {
	emit_at(f->code_at);
	int64_t pc = (int64_t)f->code_at;
	uint64_t slot = rt_slot[RT_EQUIVALENT];
	uint32_t ins[FILL_CODE_WORDS] = {
	    adrp(3, pc, (int64_t)f->plan_at),
	    add_imm(3, 3, (unsigned)(f->plan_at & 0xfff)),
	    adrp(16, pc + 8, (int64_t)slot),
	    ldr_x(16, 16, (unsigned)(slot & 0xfff)),
	    0xb4000000u | (2u << 5) | 16u,                    // cbz x16, the ret
	    br_x(16),
	    0xd65f03c0u };                                    // ret
	put(ins, sizeof ins);
}

// The two instructions that load a runtime slot into x16 at `pc`.
static void load_slot(uint32_t *ins, int64_t pc, enum runtime rt) {
	ins[0] = adrp(16, pc, (int64_t)rt_slot[rt]);
	ins[1] = ldr_x(16, 16, (unsigned)(rt_slot[rt] & 0xfff));
}

// The frame of a shared witness that calls out: x19 and x20 kept, as swiftc's own keep them.
#define FRAME_IN  0xa9be4ff4u, 0xa9017bfdu, 0x910043fdu   // stp x20, x19, [sp, #-32]!; stp x29,
                                                          // x30, [sp, #16]; add x29, sp, #16
#define FRAME_OUT 0xa9417bfdu, 0xa8c24ff4u, 0xd65f03c0u   // ldp x29, x30; ldp x20, x19; ret
#define RET 0xd65f03c0u

// A shared witness's instructions, at `pc`, into `ins`; how many. The registers are swiftc's for
// each requirement, where a witness is handed Self's metadata after its own arguments: init?(rawValue:)
// and the set operations' result in x8, the other value in x0, self in x20; insert's member result
// in x0 and its argument in x1, as an indirect result beside a direct Bool is not x8.
static unsigned assemble_shared(const struct witness_req *w, int64_t pc, uint32_t *ins) {
	unsigned n = 0;
	switch (w->how) {
	case W_RAW_ZERO: {
		// rawValue: the raw value's zeros into the result (x8).
		static const uint32_t store[17] = { 0, 0x3900011fu, 0x7900011fu, 0, 0xb900011fu, 0, 0, 0,
		                                    0xf900011fu, 0, 0, 0, 0, 0, 0, 0,
		                                    0xa9007d1fu };   // strb, strh, str w, str x, stp xzr
		ins[n++] = store[w->param];
		ins[n++] = RET;
		break;
	}
	case W_RAW_STRING:
		ins[n++] = movz_x(9, 0xe000, 3);                          // the empty string's two words
		ins[n++] = stp_x(31, 9, 8, 0);
		ins[n++] = RET;
		break;
	case W_RAW_NIL:
	case W_RAW_NIL_STRING: {
		// init?(rawValue:): x8 the Optional, x0 the raw value (owned), x1 Self. Nil is the first
		// of the Optional's one empty case, which Self's witnesses know how to store.
		const uint32_t head[] = { FRAME_IN, mov_x(19, 0), ldur_x(9, 1, -8), ldr_x(16, 9, 56),
		                          mov_x(3, 1), mov_x(0, 8), movz_w(1, 1), movz_w(2, 1), blr_x(16) };
		memcpy(ins, head, sizeof head);
		n = sizeof head / 4;
		if (w->how == W_RAW_NIL_STRING) {
			ins[n++] = ldr_x(0, 19, 8);                            // the String's object, released
			load_slot(ins + n, pc + 4 * n, RT_BRIDGE_RELEASE), n += 2;
			ins[n++] = blr_x(16);
		}
		const uint32_t tail[] = { FRAME_OUT };
		memcpy(ins + n, tail, sizeof tail);
		n += 3;
		break;
	}
	case W_RAW_SOME: {
		// init?(rawValue:) of an option set: the raw value's bytes, Self's size of them, then the
		// payload's case.
		const uint32_t head[] = { FRAME_IN, mov_x(19, 8), mov_x(20, 1), ldur_x(9, 1, -8),
		                          ldr_x(2, 9, 64), mov_x(1, 0), mov_x(0, 8) };
		memcpy(ins, head, sizeof head);
		n = sizeof head / 4;
		load_slot(ins + n, pc + 4 * n, RT_MEMCPY), n += 2;
		const uint32_t tail[] = { blr_x(16), ldur_x(9, 20, -8), ldr_x(16, 9, 56), mov_x(0, 19),
		                          mov_w_zero(1), movz_w(2, 1), mov_x(3, 20), blr_x(16), FRAME_OUT };
		memcpy(ins + n, tail, sizeof tail);
		n += sizeof tail / 4;
		break;
	}
	case W_OPTION_INIT:
	case W_SET_EMPTY: {
		// OptionSet.init(rawValue:): memcpy(result, raw value, Self's size), Self in x1; init():
		// memset(result, 0, Self's size), Self in x0.
		int copy = w->how == W_OPTION_INIT;
		ins[n++] = ldur_x(9, copy ? 1 : 0, -8);
		ins[n++] = ldr_x(2, 9, 64);
		ins[n++] = copy ? mov_x(1, 0) : mov_w_zero(1);
		ins[n++] = mov_x(0, 8);
		load_slot(ins + n, pc + 4 * n, copy ? RT_MEMCPY : RT_MEMSET), n += 2;
		ins[n++] = br_x(16);
		break;
	}
	case W_SET_UNION: case W_SET_INTERSECTION: case W_SET_XOR:
	case W_SET_FORM_UNION: case W_SET_FORM_INTERSECTION: case W_SET_FORM_XOR: {
		// self (x20) and the other (x0), byte by byte, into the result (x8) or into self.
		int form = w->how >= W_SET_FORM_UNION;
		enum witness op = form ? (enum witness)(w->how - 3) : w->how;
		uint32_t combine = op == W_SET_UNION ? orr_w(14, 14, 15)
		                 : op == W_SET_INTERSECTION ? and_w(14, 14, 15) : eor_w(14, 14, 15);
		const uint32_t code[] = {
		    ldur_x(9, 1, -8), ldr_x(13, 9, 64), mov_x(10, 20), mov_x(11, 0),
		    mov_x(12, form ? 20 : 8),
		    cbz_x(13, 5, 12), ldrb_post(14, 10), ldrb_post(15, 11), combine, strb_post(14, 12),
		    sub_imm(13, 13, 1), b_rel(11, 5),
		    RET };
		memcpy(ins, code, sizeof code);
		n = sizeof code / 4;
		break;
	}
	case W_SET_CONTAINS: {
		// Every bit of the member (x0) is one of self's (x20).
		const uint32_t code[] = {
		    ldur_x(9, 1, -8), ldr_x(13, 9, 64), mov_x(10, 20), mov_x(11, 0),
		    cbz_x(13, 4, 11), ldrb_post(14, 10), ldrb_post(15, 11), bic_w(14, 15, 14),
		    cbnz_w(14, 8, 13), sub_imm(13, 13, 1), b_rel(10, 4),
		    movz_w(0, 1), RET,
		    mov_w_zero(0), RET };
		memcpy(ins, code, sizeof code);
		n = sizeof code / 4;
		break;
	}
	case W_SET_INSERT: {
		// The member (x1) into self (x20) and into the result (x0); whether any bit was new. The
		// member after the insert is the one handed in either way: had nothing been new, the
		// bits in common would have been all of it.
		const uint32_t code[] = {
		    ldur_x(9, 2, -8), ldr_x(13, 9, 64), mov_x(10, 20), mov_x(11, 1), mov_x(12, 0),
		    mov_w_zero(16),
		    cbz_x(13, 6, 16), ldrb(14, 10), ldrb_post(15, 11), bic_w(17, 15, 14),
		    orr_w(16, 16, 17), orr_w(14, 14, 15), strb_post(14, 10), strb_post(15, 12),
		    sub_imm(13, 13, 1), b_rel(15, 6),
		    cmp_w_zero(16), cset_ne(0), RET };
		memcpy(ins, code, sizeof code);
		n = sizeof code / 4;
		break;
	}
	case W_SET_REMOVE: {
		// The bits in common into the result (x8); none, nil; else they leave self.
		const uint32_t code[] = {
		    FRAME_IN, mov_x(19, 1), ldur_x(9, 1, -8), ldr_x(13, 9, 64), mov_x(17, 13),
		    mov_x(10, 20), mov_x(11, 0), mov_x(12, 8), mov_w_zero(16),
		    cbz_x(13, 11, 19), ldrb_post(14, 10), ldrb_post(15, 11), and_w(14, 14, 15),
		    orr_w(16, 16, 14), strb_post(14, 12), sub_imm(13, 13, 1), b_rel(18, 11),
		    movz_w(1, 1), cbz_w(16, 20, 32), mov_x(10, 20), mov_x(11, 0), mov_x(13, 17),
		    cbz_x(13, 24, 31), ldrb(14, 10), ldrb_post(15, 11), bic_w(14, 14, 15),
		    strb_post(14, 10), sub_imm(13, 13, 1), b_rel(30, 24),
		    mov_w_zero(1),
		    ldur_x(9, 19, -8), ldr_x(16, 9, 56), mov_x(0, 8), movz_w(2, 1), mov_x(3, 19),
		    blr_x(16), FRAME_OUT };
		memcpy(ins, code, sizeof code);
		n = sizeof code / 4;
		break;
	}
	case W_SET_UPDATE: {
		// The member (x0) into self; the bits it had in common into the result (x8), nil if none.
		const uint32_t code[] = {
		    FRAME_IN, mov_x(19, 1), ldur_x(9, 1, -8), ldr_x(13, 9, 64), mov_x(10, 20),
		    mov_x(11, 0), mov_x(12, 8), mov_w_zero(16),
		    cbz_x(13, 10, 20), ldrb(14, 10), ldrb_post(15, 11), and_w(17, 14, 15),
		    orr_w(16, 16, 17), strb_post(17, 12), orr_w(14, 14, 15), strb_post(14, 10),
		    sub_imm(13, 13, 1), b_rel(19, 10),
		    cmp_w_zero(16), cset_eq(1),
		    ldur_x(9, 19, -8), ldr_x(16, 9, 56), mov_x(0, 8), movz_w(2, 1), mov_x(3, 19),
		    blr_x(16), FRAME_OUT };
		memcpy(ins, code, sizeof code);
		n = sizeof code / 4;
		break;
	}
	case W_ARRAY_LITERAL: {
		// The result (x8) zeroed, then every element's bits into it: the array's count at 16, its
		// elements from 32, a stride apart; then the array, owned, released.
		const uint32_t head[] = {
		    FRAME_IN, mov_x(19, 0), ldur_x(9, 1, -8), ldr_x(13, 9, 64), ldr_x(17, 9, 72),
		    mov_x(12, 8), mov_x(14, 13),
		    cbz_x(14, 9, 13), strb_post(31, 12), sub_imm(14, 14, 1), b_rel(12, 9),
		    ldr_x(11, 19, 16), add_imm(10, 19, 32),
		    cbz_x(11, 15, 29), mov_x(12, 8), mov_x(14, 13), mov_x(16, 10),
		    cbz_x(14, 19, 26), ldrb(15, 12), ldrb_post(9, 16), orr_w(15, 15, 9),
		    strb_post(15, 12), sub_imm(14, 14, 1), b_rel(25, 19),
		    add_x(10, 10, 17), sub_imm(11, 11, 1), b_rel(28, 15),
		    mov_x(0, 19) };
		memcpy(ins, head, sizeof head);
		n = sizeof head / 4;
		load_slot(ins + n, pc + 4 * n, RT_BRIDGE_RELEASE), n += 2;
		const uint32_t tail[] = { blr_x(16), FRAME_OUT };
		memcpy(ins + n, tail, sizeof tail);
		n += sizeof tail / 4;
		break;
	}
	case W_MIRROR: {
		// Mirror(self, children: [:], displayStyle: nil, ancestorRepresentation: .generated), as
		// swiftc calls it: the two enums are resilient, so each is made in a stack buffer by its
		// own metadata's witnesses -- nil by storeEnumTagSinglePayload, .generated by
		// destructiveInjectEnumTag with the case's exported tag -- and handed by address. 32
		// bytes each: on 17.0 they are 1 and 16. The result (x8) is the getter's own; self (x20),
		// plain data, is handed over as the subject, and Self (x0) is the initialiser's A.
		const uint32_t head[] = {
		    sub_imm(31, 31, 112), stp_x(22, 21, 31, 64), stp_x(20, 19, 31, 80),
		    stp_x(29, 30, 31, 96), add_imm(29, 31, 96), mov_x(19, 0), mov_x(21, 8),
		    movz_x(0, 0, 0) };
		memcpy(ins, head, sizeof head);
		n = sizeof head / 4;
		load_slot(ins + n, pc + 4 * n, RT_DISPLAY_STYLE), n += 2;
		const uint32_t nil[] = { blr_x(16), ldur_x(9, 0, -8), ldr_x(16, 9, 56), mov_x(3, 0),
		                         add_imm(0, 31, 0), movz_w(1, 1), movz_w(2, 1), blr_x(16),
		                         movz_x(0, 0, 0) };
		memcpy(ins + n, nil, sizeof nil);
		n += sizeof nil / 4;
		load_slot(ins + n, pc + 4 * n, RT_ANCESTOR), n += 2;
		ins[n++] = blr_x(16);
		ins[n++] = mov_x(22, 0);
		load_slot(ins + n, pc + 4 * n, RT_ANCESTOR_GENERATED), n += 2;
		const uint32_t generated[] = { ldr_w(1, 16, 0), ldur_x(9, 22, -8), ldr_x(16, 9, 104),
		                               add_imm(0, 31, 32), mov_x(2, 22), blr_x(16), mov_x(8, 21),
		                               mov_x(0, 20) };
		memcpy(ins + n, generated, sizeof generated);
		n += sizeof generated / 4;
		load_slot(ins + n, pc + 4 * n, RT_EMPTY_ARRAY), n += 2;
		const uint32_t args[] = { mov_x(1, 16), add_imm(2, 31, 0), add_imm(3, 31, 32),
		                          mov_x(4, 19) };
		memcpy(ins + n, args, sizeof args);
		n += sizeof args / 4;
		load_slot(ins + n, pc + 4 * n, RT_MIRROR_INIT), n += 2;
		const uint32_t tail[] = { blr_x(16), ldp_x(29, 30, 31, 96), ldp_x(20, 19, 31, 80),
		                          ldp_x(22, 21, 31, 64), add_imm(31, 31, 112), RET };
		memcpy(ins + n, tail, sizeof tail);
		n += sizeof tail / 4;
		break;
	}
	default:
		break;
	}
	return n;
}

static void emit_witness(const struct witness_req *w) {
	int64_t pc = (int64_t)w->code_at;
	uint32_t ins[64];
	unsigned n = 0;
	if (w->how >= W_RAW_ZERO) {
		if (shared_done[w->how][w->param]) return;
		shared_done[w->how][w->param] = 1;
		n = assemble_shared(w, pc, ins);
		emit_at(w->code_at);
		put(ins, 4ull * n);
		return;
	}
	switch (w->how) {
	case W_CONFORMANCE:
		ins[n++] = adrp(1, pc, (int64_t)w->slot_at);
		ins[n++] = ldr_x(1, 1, (unsigned)(w->slot_at & 0xfff));
		load_slot(ins + n, pc + 8, RT_CONFORMS), n += 2;
		ins[n++] = br_x(16);
		break;
	case W_NOTHING:
		ins[n++] = 0xd65f03c0u;                           // ret
		break;
	case W_COPY_SELF:
		ins[n++] = ldur_x(9, 0, -8);
		ins[n++] = mov_x(2, 0);
		ins[n++] = mov_x(0, 8);
		ins[n++] = mov_x(1, 20);
		ins[n++] = ldr_x(16, 9, 16);                      // initializeWithCopy
		ins[n++] = br_x(16);
		break;
	case W_EQUAL:
	case W_LESS:
		ins[n++] = 0xa9bf7bfdu;                           // stp x29, x30, [sp, #-16]!
		ins[n++] = 0x910003fdu;                           // mov x29, sp
		ins[n++] = ldur_x(9, 2, -8);                      // Self's value witnesses
		ins[n++] = ldr_x(2, 9, 64);                       // its size
		load_slot(ins + n, pc + 16, RT_MEMCMP), n += 2;
		ins[n++] = blr_x(16);
		ins[n++] = 0x7100001fu;                           // cmp w0, #0
		ins[n++] = w->how == W_EQUAL ? 0x1a9f17e0u        // cset w0, eq
		                             : 0x1a9fa7e0u;       // cset w0, lt
		ins[n++] = 0xa8c17bfdu;                           // ldp x29, x30, [sp], #16
		ins[n++] = 0xd65f03c0u;                           // ret
		break;
	case W_HASH_INTO:
		ins[n++] = 0xa9be4ff4u;                           // stp x20, x19, [sp, #-32]!
		ins[n++] = 0xa9017bfdu;                           // stp x29, x30, [sp, #16]
		ins[n++] = 0x910043fdu;                           // add x29, sp, #16
		ins[n++] = ldur_x(9, 1, -8);
		ins[n++] = ldr_x(9, 9, 64);                       // Self's size
		ins[n++] = mov_x(10, 20);                         // self
		ins[n++] = mov_x(20, 0);                          // the hasher, combine's self
		ins[n++] = mov_x(0, 10);                          // the bytes from self
		ins[n++] = 0x8b090141u;                           // add x1, x10, x9: to its end
		load_slot(ins + n, pc + 36, RT_COMBINE_BYTES), n += 2;
		ins[n++] = blr_x(16);
		ins[n++] = 0xa9417bfdu;                           // ldp x29, x30, [sp, #16]
		ins[n++] = 0xa8c24ff4u;                           // ldp x20, x19, [sp], #32
		ins[n++] = 0xd65f03c0u;                           // ret
		break;
	case W_HASH_VALUE:
		ins[n++] = mov_x(2, 1);                           // this table
		ins[n++] = mov_x(1, 0);                           // Self
		ins[n++] = mov_x(0, 20);                          // self
		load_slot(ins + n, pc + 12, RT_HASH_VALUE), n += 2;
		ins[n++] = br_x(16);
		break;
	case W_DECODE:
		ins[n++] = 0xa9be4ff4u;                           // stp x20, x19, [sp, #-32]!
		ins[n++] = 0xa9017bfdu;                           // stp x29, x30, [sp, #16]
		ins[n++] = 0x910043fdu;                           // add x29, sp, #16
		ins[n++] = mov_x(19, 0);                          // the decoder
		ins[n++] = ldur_x(9, 1, -8);
		ins[n++] = ldr_x(2, 9, 64);                       // Self's size
		ins[n++] = mov_x(0, 8);                           // the result
		ins[n++] = 0x2a1f03e1u;                           // mov w1, wzr
		load_slot(ins + n, pc + 32, RT_MEMSET), n += 2;
		ins[n++] = blr_x(16);
		ins[n++] = ldr_x(1, 19, 24);                      // the decoder's type
		ins[n++] = ldur_x(9, 1, -8);
		ins[n++] = ldr_w(10, 9, 80);                      // its value witnesses' flags
		ins[n++] = 0x3788008au;                           // tbnz w10, #17 (not inline), +4
		ins[n++] = mov_x(0, 19);
		ins[n++] = ldr_x(16, 9, 8);                       // destroy(value, type)
		ins[n] = b_to(pc + 4 * n, pc + 4 * (n + 4));      // on to the call
		n++;
		ins[n++] = ldr_x(0, 19, 0);                       // the box
		load_slot(ins + n, pc + 4 * n, RT_RELEASE), n += 2;
		ins[n++] = blr_x(16);
		ins[n++] = 0xa9417bfdu;                           // ldp x29, x30, [sp, #16]
		ins[n++] = 0xa8c24ff4u;                           // ldp x20, x19, [sp], #32
		ins[n++] = 0xd65f03c0u;                           // ret
		break;
	case W_EMPTY_STRING:
		ins[n++] = movz_x(0, 0, 0);
		ins[n++] = movz_x(1, 0xe000, 3);                  // 0xe000000000000000
		ins[n++] = 0xd65f03c0u;                           // ret
		break;
	case W_EMPTY_ARRAY:
	case W_EMPTY_SET:
	case W_EMPTY_DICT: {
		uint64_t slot = rt_slot[w->how == W_EMPTY_ARRAY ? RT_EMPTY_ARRAY
		                        : w->how == W_EMPTY_SET ? RT_EMPTY_SET : RT_EMPTY_DICT];
		ins[n++] = adrp(9, pc, (int64_t)slot);
		ins[n++] = ldr_x(9, 9, (unsigned)(slot & 0xfff));
		ins[n++] = str_x(9, 8, 0);
		ins[n++] = 0xd65f03c0u;                           // ret
		break;
	}
	case W_BUILT: {
		uint64_t slot = rt_slot[RT_DEFAULT_VALUE], plan = w->plan->plan_at,
		         label = w->plan->label_at;
		uint32_t code[BUILT_WITNESS_WORDS] = {
		    adrp(16, pc, (int64_t)slot),
		    ldr_x(16, 16, (unsigned)(slot & 0xfff)),
		    0xb4000000u | (7u << 5) | 16u,            // cbz x16, the ret
		    adrp(0, pc + 12, (int64_t)plan),
		    add_imm(0, 0, (unsigned)(plan & 0xfff)),
		    mov_x(1, 8),                              // the result buffer
		    adrp(2, pc + 24, (int64_t)label),
		    add_imm(2, 2, (unsigned)(label & 0xfff)),
		    br_x(16),                                 // oslift_default_value(plan, x8, label)
		    0xd65f03c0u };                            // ret
		memcpy(ins, code, sizeof code);
		n = BUILT_WITNESS_WORDS;
		break;
	}
	case W_NIL_TAG:
		ins[n++] = movz_w(9, 1);
		ins[n++] = 0x39000109u;                           // strb w9, [x8]
		ins[n++] = 0xd65f03c0u;                           // ret
		break;
	case W_VALUE:
		n = w->named ? stub_named_string_code(pc, w->label_at, strlen(w->value_label), ins)
		             : stub_value_code(w->value, pc, w->label_at, ins);
		break;
	case W_INIT: {
		// The initialiser from its slot -- or back, with x8's buffer as it was, while it is empty
		// -- its literal in x0 and x1 or d0, and on to it with the caller's x8 and return address.
		uint64_t slot = w->init_at;
		ins[n++] = adrp(16, pc, (int64_t)slot);
		ins[n++] = ldr_x(16, 16, (unsigned)(slot & 0xfff));
		ins[n++] = 0xb4000000u | (4u << 5) | 16u;         // cbz x16, the ret
		ins[n++] = 0xd503201fu;                           // nop
		ins[n++] = 0xd503201fu;                           // nop
		literal_argument(w->literal, ins + 3);
		ins[n++] = br_x(16);
		ins[n++] = 0xd65f03c0u;                           // ret
		break;
	}
	case W_READ:
		n = read_code(w, pc, ins);
		break;
	default:
		return;
	}
	emit_at(w->code_at);
	put(ins, 4ull * n);
}

// A read coroutine, called as swiftc calls Collection.subscript.read's witness (measured with
// -emit-ir against the 27.0 SDK: `{ ptr, ptr } (ptr dereferenceable(32) %buffer, ptr %index,
// ptr swiftself %self, ptr %Self, ptr %table)`, an Int element stored into the buffer and
// `{ continuation, buffer }` returned, the continuation `void (ptr, i1)` a ret): the buffer's 32
// bytes zeroed, the value of the witness `param` names written into it as that witness would
// write it through x8 -- the pack's helper called for a built one, the buffer kept across in a
// frame -- and the buffer yielded in x1, the continuation in x0. x20 is never touched.
static unsigned read_code(const struct witness_req *w, int64_t pc, uint32_t *ins) {
	unsigned n = 0;
	ins[n++] = stp_x(31, 31, 0, 0);                       // stp xzr, xzr, [x0]
	ins[n++] = stp_x(31, 31, 0, 16);                      // stp xzr, xzr, [x0, #16]
	enum witness how = (enum witness)w->param;
	if (how == W_RAW_STRING) {
		ins[n++] = movz_x(9, 0xe000, 3);                  // the empty string's flags
		ins[n++] = str_x(9, 0, 8);
	} else if (how == W_EMPTY_ARRAY || how == W_EMPTY_SET || how == W_EMPTY_DICT) {
		uint64_t slot = rt_slot[how == W_EMPTY_ARRAY ? RT_EMPTY_ARRAY
		                        : how == W_EMPTY_SET ? RT_EMPTY_SET : RT_EMPTY_DICT];
		ins[n] = adrp(9, pc + 4 * n, (int64_t)slot);
		n++;
		ins[n++] = ldr_x(9, 9, (unsigned)(slot & 0xfff));
		ins[n++] = str_x(9, 0, 0);
	} else if (how == W_NIL_TAG) {
		ins[n++] = movz_w(9, 1);
		ins[n++] = 0x39000009u;                           // strb w9, [x0]
	} else if (how == W_BUILT) {
		uint64_t slot = rt_slot[RT_DEFAULT_VALUE], plan = w->plan ? w->plan->plan_at : 0,
		         label = w->plan ? w->plan->label_at : 0;
		ins[n++] = 0xa9be7bfdu;                           // stp x29, x30, [sp, #-32]!
		ins[n++] = 0x910003fdu;                           // mov x29, sp
		ins[n++] = str_x(0, 31, 16);                      // the buffer, kept
		ins[n] = adrp(16, pc + 4 * n, (int64_t)slot);
		n++;
		ins[n++] = ldr_x(16, 16, (unsigned)(slot & 0xfff));
		unsigned skip = n++;                              // cbz x16, past the call
		ins[n++] = mov_x(1, 0);                           // the result buffer
		ins[n] = adrp(0, pc + 4 * n, (int64_t)plan);
		n++;
		ins[n++] = add_imm(0, 0, (unsigned)(plan & 0xfff));
		ins[n] = adrp(2, pc + 4 * n, (int64_t)label);
		n++;
		ins[n++] = add_imm(2, 2, (unsigned)(label & 0xfff));
		ins[n++] = blr_x(16);                             // oslift_default_value(plan, x0, label)
		ins[skip] = cbz_x(16, (int)skip, (int)n);
		ins[n++] = ldr_x(0, 31, 16);
		ins[n++] = 0xa8c27bfdu;                           // ldp x29, x30, [sp], #32
	}
	ins[n++] = mov_x(1, 0);                               // the value's address, yielded
	ins[n] = adrp(0, pc + 4 * n, pc + 4 * (n + 3));
	n++;
	ins[n] = add_imm(0, 0, (unsigned)((pc + 4 * (n + 2)) & 0xfff));
	n++;
	ins[n++] = 0xd65f03c0u;                               // ret
	ins[n++] = 0xd65f03c0u;                               // the continuation: ret
	return n;
}

// An async requirement's entry, at its async_at (ASYNC_ENTRY_WORDS).
static void emit_async_entry(const struct witness_req *w) {
	int64_t pc = (int64_t)w->async_at;
	uint32_t ins[ASYNC_ENTRY_WORDS] = {
	    0xa9bf7bfdu,                                      // stp x29, x30, [sp, #-16]!
	    0x910003fdu,                                      // mov x29, sp
	    mov_x(8, 0),                                      // the result's buffer
	    0x94000000u | ((uint32_t)(((int64_t)w->code_at - (pc + 12)) / 4) & 0x3ffffff), // bl
	    0xa8c17bfdu,                                      // ldp x29, x30, [sp], #16
	    0xd2800014u,                                      // movz x20, #0: did not throw
	    ldr_x(16, 22, 8),                                 // the caller's resume function
	    br_x(16) };
	emit_at(w->async_at);
	put(ins, sizeof ins);
}

static void emit_code(void) {
	memset(shared_done, 0, sizeof shared_done);
	for (unsigned k = 0; k < n_conforms; k++) {
		if (conforms[k].dead) continue;
		if (conforms[k].fill) emit_fill_code(conforms[k].fill);
		struct synth *s = conforms[k].synth;
		for (unsigned r = 0; s && r < s->nreq; r++) {
			emit_witness(&s->req[r]);
			if (s->req[r].async) emit_async_entry(&s->req[r]);
		}
	}
}

const struct piece conform_code = { "neutral witness tables' code", IN_TEXT, place_code,
                                    emit_code };

// ---- __TEXT,__swift5_proto: a 32-bit offset to each record, the list the runtime reads ----

static uint64_t place_list(uint64_t at) {
	for (unsigned k = 0; k < n_conforms; k++)
		if (!conforms[k].fill && !conforms[k].dead) conforms[k].record_at = reserve(&at, 4, 4);
	return at;
}

static void emit_list(void) {
	for (unsigned k = 0; k < n_conforms; k++) {
		if (conforms[k].fill || conforms[k].dead) continue;
		emit_at(conforms[k].record_at);
		int32_t rel32 = (int32_t)((int64_t)conforms[k].desc_at - (int64_t)conforms[k].record_at);
		put(&rel32, sizeof rel32);
	}
}

const struct piece conform_list = { "conformance list", IN_PROTO, place_list, emit_list };

// ---- __DATA: the records ----

// The bytes of an associated type's mangled name: each "#<k>;" in it a symbolic reference to the
// stand-in's descriptor, 0x01 and four bytes, which the runtime resolves where it could not look
// the layer's type up by its name.
static size_t name_bytes(const char *name) {
	size_t n = 0;
	for (const char *c = name; *c; c++) {
		if (*c != '#') { n++; continue; }
		c = strchr(c, ';');
		n += 5;
	}
	return n;
}

// The length of a requirement's mangled name with its nul: an associated conformance's is the
// relative reference to its accessor, 0xff 0x07 and four bytes.
static size_t name_size(const struct witness_req *w) {
	return w->how == W_CONFORMANCE ? 7 : w->how == W_SELF_NAME ? strlen(w->name) + 2
	     : w->how == W_NAME ? name_bytes(w->name) + 1 : 0;
}

// An associated type's name at `at`, its references resolved.
static void put_name(const char *name, uint64_t at) {
	for (const char *c = name; *c; c++) {
		if (*c != '#') {
			put(c, 1);
			at++;
			continue;
		}
		unsigned k = (unsigned)strtoul(c + 1, (char **)&c, 10);
		unsigned char ref[5] = { 0x01 };
		int32_t rel32 = (int32_t)((int64_t)syms[k].addr - (int64_t)(at + 1));
		memcpy(ref + 1, &rel32, sizeof rel32);
		put(ref, sizeof ref);
		at += 5;
	}
	put("", 1);
}

// A built one's record: the 16 bytes every conformance has, the resilient witnesses' count, and the
// generic witness table's 12.
#define BUILT_RECORD 32

// A conformance: its protocol's bind slot, the 16-byte record, the witness table. Three binds --
// its protocol, its table's copy, its table's first word -- naming the protocol twice and the
// donor once. A built one: its protocol's slot, the record, the table pattern, the runtime's
// 16-word instantiation cache, a slot per associated conformance's or base protocol's protocol and
// the names its words point at; a bind for each word of the pattern but those left to a default.
static uint64_t place_records(uint64_t at) {
	for (unsigned k = 0; k < n_conforms; k++) {
		if (conforms[k].dead) continue;
		struct synth *s = conforms[k].synth;
		struct fill *f = conforms[k].fill;
		if (f) {
			// Its protocol's slot, the other type's slot, the record and its generic witness table
			// header, the pattern, the cache and the plan; binds for the two slots, the pattern's
			// first word and the plan.
			conforms[k].slot_at = reserve(&at, 8, 8);
			f->type_slot_at = reserve(&at, 8, 8);
			conforms[k].desc_at = reserve(&at, 4, 16 + 12);
			conforms[k].table_at = reserve(&at, 8, 8ull * (1 + f->nreq));
			f->cache_at = reserve(&at, 8, 16 * 8);
			f->plan_at = reserve(&at, 8, sizeof(struct oslift_conformance_plan));
			bind_reserve(4, 2 * (strlen(f->protocol) + 1) + strlen(f->type) + 1);
			continue;
		}
		if (!s) {
			conforms[k].slot_at = reserve(&at, 8, 8);
			conforms[k].desc_at = reserve(&at, 1, 16);
			conforms[k].table_at = reserve(&at, 1, 8 * WT_WORDS);
			bind_reserve(3, strlen(NEUTRAL[conforms[k].neutral].descriptor) * 2 +
			                strlen(NEUTRAL[conforms[k].neutral].donor) + 3);
			continue;
		}
		// A protocol the layer writes is named directly, with no slot.
		if (s->layer < 0) {
			conforms[k].slot_at = reserve(&at, 8, 8);
			bind_reserve(1, strlen(s->protocol) + 1);
		}
		conforms[k].desc_at = reserve(&at, 4, BUILT_RECORD);
		conforms[k].table_at = reserve(&at, 8, 8ull * (1 + s->nreq));
		s->cache_at = reserve(&at, 8, 16 * 8);
		bind_reserve(1 + s->nreq, 0);
		for (unsigned r = 0; r < s->nreq; r++) {
			struct witness_req *w = &s->req[r];
			if (w->how == W_CONFORMANCE) {
				w->slot_at = reserve(&at, 8, 8);
				bind_reserve(1, w->proto_layer ? 0 : strlen(w->protocol) + 1);
			}
			if (w->how == W_THUNK && w->by_name) bind_reserve(0, strlen(syms[w->thunk - 1].name));
			// On two bytes, as swiftc aligns them: the word pointing here sets the low bit to say
			// "a mangled name", which an odd address would carry into the next.
			if (name_size(w)) w->name_at = reserve(&at, 2, name_size(w));
			// A stub's label, which its tail reports.
			if (w->how == W_VALUE) w->label_at = reserve(&at, 1, strlen(w->value_label) + 1);
			// A literal initialiser's slot, bound by its name.
			if (w->how == W_INIT) {
				w->init_at = reserve(&at, 8, 8);
				bind_reserve(1, strlen(w->init));
			}
			// A built result's plan, written by the helper when it refuses, and its label.
			if (w->plan) {
				w->plan->plan_at = reserve(&at, 8, sizeof(struct oslift_default_plan));
				w->plan->label_at = reserve(&at, 1, strlen(w->plan->label) + 1);
				bind_reserve(1, w->plan->descriptor ? strlen(w->plan->descriptor) + 1 : 0);
			}
			// An async one's function pointer: its entry, relative, and the context it asks for.
			if (w->async) w->afp_at = reserve(&at, 4, 8);
		}
	}
	// The entry points the tables that were kept call: one withdrawn may have used one no other
	// does.
	memset(rt_used, 0, sizeof rt_used);
	stats.n_conform_built = stats.n_conform_inferred = 0;
	for (unsigned k = 0; k < n_conforms; k++) {
		if (conforms[k].dead) continue;
		if (conforms[k].fill) rt_used[RT_EQUIVALENT] = 1;
		const struct synth *s = conforms[k].synth;
		for (unsigned r = 0; s && r < s->nreq; r++) {
			use_runtime(s->req[r].how, s->req[r].param);
			stats.n_conform_built += s->req[r].built_what != BUILT_NONE;
		}
		if (s) stats.n_conform_inferred += s->ninferred;
	}
	for (unsigned rt = 0; rt < N_RT; rt++) {
		if (!rt_used[rt]) continue;
		rt_slot[rt] = reserve(&at, 8, 8);
		bind_reserve(1, strlen(RUNTIME[rt]) + 1);
	}
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind == K_CONFORM) syms[i].addr = conforms[syms[i].entry].desc_at;
		else if (syms[i].kind == K_CONFORM_WP) syms[i].addr = conforms[syms[i].entry].table_at;
	}
	return at;
}

// A conformance record: the protocol through its slot, the stand-in's descriptor, the
// witness table, and flags of zero -- a direct type descriptor, nothing conditional,
// resilient or generic. The table is zeros until the binds copy the donor's into it and
// point its first word back at this record.
static void emit_donor(const struct conform *c) {
	emit_at(c->slot_at);
	uint64_t zero = 0;
	put(&zero, 8);
	add_bind(c->slot_at, BIND_DLSYM, bind_str(NEUTRAL[c->neutral].descriptor));
	emit_at(c->desc_at);
	int32_t rec[4] = {
	    (int32_t)(((int64_t)c->slot_at - (int64_t)c->desc_at) | 1),
	    (int32_t)((int64_t)syms[c->standin].addr - (int64_t)(c->desc_at + 4)),
	    (int32_t)((int64_t)c->table_at - (int64_t)(c->desc_at + 8)),
	    0 };
	put(rec, sizeof rec);
	emit_at(c->table_at);
	uint64_t table[WT_WORDS] = {0};
	put(table, sizeof table);
	uint32_t donor = bind_str(NEUTRAL[c->neutral].donor);
	bind_str(NEUTRAL[c->neutral].descriptor);
	add_bind(c->table_at, BIND_WITNESS_TABLE, donor);
	add_bind(c->table_at, BIND_IMAGE_RELATIVE, (uint32_t)c->desc_at);
}

// A built one, as swiftc lays out a conformance with resilient witnesses: flags 0x30000
// (HasResilientWitnesses, HasGenericWitnessTable), nothing conditional, no witnesses listed, then
// the generic witness table -- its size in words, 1 for "requires instantiation" with no private
// words, no instantiator, and the cache. The pattern's words point at the record, at each name
// with its low bit set -- a mangled name rather than metadata -- and at the code; the binds write
// them, the layer having no fixups. A word left zero is the protocol's default, which the runtime
// copies in, as it realises each base protocol's word, when it instantiates the table.
static void emit_built(const struct conform *c) {
	const struct synth *s = c->synth;
	uint64_t zero = 0;
	if (s->layer < 0) {
		emit_at(c->slot_at);
		put(&zero, 8);
		add_bind(c->slot_at, BIND_DLSYM, bind_str(s->protocol));
	}
	emit_at(c->desc_at);
	uint64_t d = c->desc_at;
	int32_t rec[BUILT_RECORD / 4] = {
	    s->layer < 0 ? (int32_t)(((int64_t)c->slot_at - (int64_t)d) | 1)
	                 : (int32_t)((int64_t)syms[s->layer].addr - (int64_t)d),
	    (int32_t)((int64_t)syms[c->standin].addr - (int64_t)(d + 4)),
	    (int32_t)((int64_t)c->table_at - (int64_t)(d + 8)),
	    0x30000,
	    0,                                                // no resilient witnesses listed
	    (int32_t)((1 + s->nreq) | 1u << 16),              // size; requires instantiation
	    0,                                                // no instantiator
	    (int32_t)((int64_t)s->cache_at - (int64_t)(d + 28)) };
	put(rec, sizeof rec);
	emit_at(c->table_at);
	uint64_t words[SYNTH_WORDS] = {0};
	put(words, 8ull * (1 + s->nreq));
	add_bind(c->table_at, BIND_IMAGE_RELATIVE, (uint32_t)d);
	for (unsigned r = 0; r < s->nreq; r++) {
		const struct witness_req *w = &s->req[r];
		if (w->how == W_DEFAULT) continue;
		uint64_t word = c->table_at + 8ull * (1 + r);
		if (w->how == W_THUNK && w->by_name) {
			const char *tj = syms[w->thunk - 1].name;
			add_bind(word, BIND_DLSYM, bind_str(tj + (tj[0] == '_')));
			continue;
		}
		uint64_t to = w->how == W_THUNK ? syms[w->thunk - 1].addr : w->async ? w->afp_at
		            : name_size(w) ? w->name_at + 1 : w->code_at;
		add_bind(word, BIND_IMAGE_RELATIVE, (uint32_t)to);
	}
	emit_at(s->cache_at);
	uint64_t cache[16] = {0};
	put(cache, sizeof cache);
	for (unsigned r = 0; r < s->nreq; r++) {
		const struct witness_req *w = &s->req[r];
		if (w->how == W_CONFORMANCE) {
			emit_at(w->slot_at);
			put(&zero, 8);
			if (w->proto_layer)
				add_bind(w->slot_at, BIND_IMAGE_RELATIVE,
				         (uint32_t)syms[w->proto_layer - 1].addr);
			else
				add_bind(w->slot_at, BIND_DLSYM, bind_str(w->protocol));
		}
		if (name_size(w)) {
			emit_at(w->name_at);
			if (w->how == W_CONFORMANCE) {
				unsigned char ref[7] = { 0xff, 0x07 };
				int32_t rel32 = (int32_t)((int64_t)w->code_at - (int64_t)(w->name_at + 2));
				memcpy(ref + 2, &rel32, sizeof rel32);
				put(ref, sizeof ref);
			} else if (w->how == W_SELF_NAME) {
				put("\xff", 1);
				put(w->name, strlen(w->name) + 1);
			} else {
				put_name(w->name, w->name_at);
			}
		}
		if (w->how == W_VALUE) {
			emit_at(w->label_at);
			put(w->value_label, strlen(w->value_label) + 1);
		}
		if (w->how == W_INIT) {
			emit_at(w->init_at);
			uint64_t slot = 0;
			put(&slot, 8);
			add_bind(w->init_at, BIND_DLSYM, bind_str(w->init + 1));
		}
		if (w->plan) {
			emit_at(w->plan->plan_at);
			struct oslift_default_plan plan = { NULL, w->plan->flags, 0 };
			put(&plan, sizeof plan);
			if (w->plan->descriptor)
				add_bind(w->plan->plan_at, BIND_DLSYM, bind_str(w->plan->descriptor));
			else
				add_bind(w->plan->plan_at, BIND_IMAGE_RELATIVE,
				         (uint32_t)syms[w->plan->standin].addr);
			emit_at(w->plan->label_at);
			put(w->plan->label, strlen(w->plan->label) + 1);
		}
		if (w->async) {
			emit_at(w->afp_at);
			int32_t afp[2] = { (int32_t)((int64_t)w->async_at - (int64_t)w->afp_at),
			                   ASYNC_CONTEXT_SIZE };
			put(afp, sizeof afp);
		}
	}
}

// A filled one: as a built one's record, but naming the other type, with eight private words, the
// instantiation function and an empty pattern -- every word of it is the other type's once the
// function has run -- and the plan the function hands on. The type is the other one's descriptor,
// through a slot (flags 0x8, an indirect type descriptor): 17.0's associated type lookup matches
// the conforming type's descriptor against the record's before it reads the type's parameters, and
// the conforming type is the other one -- with the stand-in's descriptor there it found no match
// and read a null metadata.
static void emit_fill(const struct conform *c) {
	const struct fill *f = c->fill;
	emit_at(c->slot_at);
	uint64_t zero = 0;
	put(&zero, 8);
	add_bind(c->slot_at, BIND_DLSYM, bind_str(f->protocol));
	emit_at(f->type_slot_at);
	put(&zero, 8);
	add_bind(f->type_slot_at, BIND_DLSYM, bind_str(f->type));
	emit_at(c->desc_at);
	uint64_t d = c->desc_at;
	int32_t rec[7] = {
	    (int32_t)(((int64_t)c->slot_at - (int64_t)d) | 1),
	    (int32_t)((int64_t)f->type_slot_at - (int64_t)(d + 4)),
	    (int32_t)((int64_t)c->table_at - (int64_t)(d + 8)),
	    0x20000 | 1 << 3,
	    (int32_t)((1 + f->nreq) | (FILL_PRIVATE_WORDS << 1 | 1u) << 16),
	    (int32_t)((int64_t)f->code_at - (int64_t)(d + 20)),
	    (int32_t)((int64_t)f->cache_at - (int64_t)(d + 24)) };
	put(rec, sizeof rec);
	emit_at(c->table_at);
	uint64_t words[WT_WORDS] = {0};
	for (unsigned n = 1 + f->nreq; n;) {
		unsigned chunk = n < WT_WORDS ? n : WT_WORDS;
		put(words, 8ull * chunk);
		n -= chunk;
	}
	add_bind(c->table_at, BIND_IMAGE_RELATIVE, (uint32_t)d);
	emit_at(f->cache_at);
	uint64_t cache[16] = {0};
	put(cache, sizeof cache);
	emit_at(f->plan_at);
	struct oslift_conformance_plan plan = { NULL, FILL_PRIVATE_WORDS };
	put(&plan, sizeof plan);
	add_bind(f->plan_at, BIND_DLSYM, bind_str(f->protocol));
}

static void emit_records(void) {
	for (unsigned k = 0; k < n_conforms; k++) {
		if (conforms[k].dead) continue;
		if (conforms[k].fill) emit_fill(&conforms[k]);
		else if (conforms[k].synth) emit_built(&conforms[k]);
		else emit_donor(&conforms[k]);
	}
	uint64_t zero = 0;
	for (unsigned rt = 0; rt < N_RT; rt++) {
		if (!rt_used[rt]) continue;
		emit_at(rt_slot[rt]);
		put(&zero, 8);
		add_bind(rt_slot[rt], BIND_DLSYM, bind_str(RUNTIME[rt]));
	}
}

const struct piece conform_records = { "conformance records", IN_DATA, place_records,
                                       emit_records };

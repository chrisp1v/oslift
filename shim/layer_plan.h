// What a layer and the pack read of each other: the bind table mklayer writes and shim/layer_binds.c
// fills, and the plans a layer hands the pack's helpers (shim/layer_helpers.c) -- a record per
// symbol, written by mklayer on the phone into the layer's __DATA, for a call too general to be a
// few instructions of generated code: building a value out of another type's metadata, or asking
// the runtime for a conformance. The layer's code for such a symbol saves the call's registers,
// loads its plan and tail-calls or calls the helper through a bind slot; the helper is compiled
// once, on the Mac, and knows nothing of any type or app.
//
// Shared by both sides, so the writer and the reader cannot disagree on a field. Plain C, fixed
// sizes, no pointers but the bound ones.
#ifndef OSLIFT_LAYER_PLAN_H
#define OSLIFT_LAYER_PLAN_H

#include <stdint.h>

// ---- the bind table ----
//
// The layer has no fixups. A word that holds an address only load can know -- a stand-in's value
// witness table, which lives in the OS, its descriptor, an absolute address in the layer, a
// runtime entry point or a pack helper a stub reaches -- is a slot in a table the layer publishes
// as _oslift_layer_binds: a count, the offset of its strings, the binds and the strings. These are
// the kinds of bind.
#define BIND_IMAGE_RELATIVE 0u   // write (mach header + arg)
#define BIND_DLSYM          1u   // write dlsym(the name at arg)
// Copy the class-constraint bit out of the uint32 that dlsym(the name at arg) points at. Not a
// pointer store: whether `any P` is one word or five follows from this bit, so it is read off a
// real descriptor on the running OS rather than assumed.
#define BIND_CLASS_CONSTRAINT 2u
// Arm a forwarder: arg names the target's Tu record and, after its nul, the library dladdr must
// find it in. The slot is the forwarder's unit (FWD_UNIT in mklayer_forward.c). Only if the record
// is in that library and declares a non-zero context size are the size copied, the target's entry
// written into the unit and the unit's record pointed at the forwarder; otherwise it stays on the
// abort stub it was written pointing at, with ASYNC_CONTEXT_SIZE, which is also what a process gets
// that never fills the table.
#define BIND_TU_SIZE 3u
// Copy a donor's witness table into the slot: arg names the donor's table and, after its nul, the
// protocol, whose requirement count on this OS says how many words (mklayer_conform.c says whose
// and why).
#define BIND_WITNESS_TABLE 4u
// Lay a plain frozen stand-in out from its field table: the slot is its metadata's witness word,
// arg the table's offset in the image (shim/frozen_layout.h). The shim writes the empty tuple's
// witnesses there first -- a table that cannot be laid out leaves the stand-in as it would be
// without one -- and its own once the table lays out (shim/frozen_witnesses.c), along with the
// field offsets after the descriptor word, which it reads: the descriptor's bind comes first.
#define BIND_FROZEN_LAYOUT 5u

struct bind { uint32_t slot, kind, arg; };

// A neutral witness table's room in the layer, the header word and every requirement: View and
// ViewModifier have six on 17.0, and the filler refuses a protocol that would not fit.
#define OSLIFT_WITNESS_TABLE_WORDS 16

// Where a protocol descriptor keeps NumRequirements: flags, parent, name, the requirements in its
// signature, then this.
#define OSLIFT_PROTOCOL_NUM_REQUIREMENTS 4

// ---- the plans ----

// Room for this many key arguments, fields or arguments to destroy in a plan. Tab has three key
// arguments and three fields; a type with more of any is refused by the writer rather than cut
// short.
#define OSLIFT_PLAN_SLOTS 8

// A word of the call the layer's code received: x0-x7 are words 0-7 and the caller's stack
// arguments 8 on, as AAPCS64 passes what does not fit in registers.
#define OSLIFT_PLAN_STACK 8

// ---- memberwise construction ----
//
// An initialiser of an OS type that the OS lacks, whose parameters are the type's stored fields:
// the value is built in the result buffer field by field. The type's metadata comes from its
// descriptor and the initialiser's generic arguments, the field offsets from that metadata.

enum oslift_construct_how {
	OSLIFT_CONSTRUCT_TAKE = 1,  // the field's value arrives indirectly and owned: take it in place
	OSLIFT_CONSTRUCT_COPY = 2,  // arrives indirectly and borrowed: copy it in place
	OSLIFT_CONSTRUCT_CALL = 3,  // arrives as a closure `() -> T`: call it with the field as its result
};

struct oslift_construct_field {
	uint8_t how;                // an oslift_construct_how
	uint8_t word;               // the value's address, or the closure's function (its context is next)
	uint8_t field;              // its index in the type's field offset vector
	uint8_t type;               // TAKE and COPY: which key argument is the field's type
};

// An argument the initialiser owns that no field takes -- a section's title, where the type it is
// built as has no title -- destroyed once the value is built, as the initialiser would have. A
// value of a generic parameter arrives by address with its metadata in another word; a loadable
// one of a concrete type -- a LocalizedStringKey -- in registers, a word each, which are put back
// at their offsets in the value before its type's destroy witness runs on it.
#define OSLIFT_DROP_LOADED_WORDS 4

struct oslift_construct_drop {
	uint8_t word;               // the value's address, or its first register
	uint8_t type;               // the word its type's metadata arrives in; unused for a loaded one
	uint8_t nregs;              // a loaded value: how many registers, from `word` on; else 0
	uint8_t offsets[OSLIFT_DROP_LOADED_WORDS];  // a loaded value: each register's byte offset
	const void *metadata;       // a loaded value: its type's metadata, filled by a bind
};

struct oslift_construct_plan {
	const void *descriptor;     // the OS type's nominal type descriptor, filled by a bind
	uint8_t nargs;              // the type's key arguments, all generic parameters' metadata
	uint8_t nfields;
	uint8_t ndrops;
	uint8_t args[OSLIFT_PLAN_SLOTS];        // the word each key argument arrives in
	struct oslift_construct_field fields[OSLIFT_PLAN_SLOTS];
	struct oslift_construct_drop drops[OSLIFT_PLAN_SLOTS];
};

// ---- a conformance the runtime is asked for ----
//
// An opaque result type answered with a concrete type of this OS: its conformance accessor is
// handed the opaque type's generic arguments and returns the concrete type's witness table, which
// the runtime looks up -- the conformance is often conditional, and the lookup instantiates it.

struct oslift_witness_plan {
	const void *descriptor;     // the concrete type's nominal type descriptor, filled by a bind
	const void *protocol;       // the protocol's descriptor, filled by a bind
	uint8_t nargs;              // the concrete type's key arguments, all generic parameters
	uint8_t args[OSLIFT_PLAN_SLOTS];        // each, its index among the opaque type's arguments
};

// ---- a type answered as another ----
//
// A type the newer SDK added that is this OS's existing type under another name: its access
// function returns the other type's metadata, resolved by mangled name the first time.

struct oslift_equivalent_plan {
	const void *metadata;       // zero until the first call resolves the name
	uint32_t length;            // of the mangled name that follows
	char name[];
};

// A generic type answered as another applied to its parameters -- TabSection<A, B, C, D> as 17.0's
// Group<B> -- is that type's metadata, so a conformance of it the app asks the runtime for has to
// be the other type's. The layer's conformance has a generic witness table whose instantiation
// function hands the table the runtime made and this plan to the pack's oslift_equivalent_witness,
// which fills it from the runtime's own lookup of the other type's conformance.

struct oslift_conformance_plan {
	const void *protocol;       // the protocol's descriptor, filled by a bind
	uint32_t private_words;     // how many words the layer's table has before its address point
};

// ---- a value built from a type's metadata ----
//
// A stub whose result is a type the app does not lay out itself -- one it reaches through the
// type's metadata accessor, which swiftc calls only for a type whose size it does not know, and so
// returns through x8 -- is handed that buffer and a plan, and the pack's oslift_default_value builds
// a value of the type in it out of the type's metadata: nil of an Optional of it, zeros of plain
// data, an enum's first case without a payload, a struct field by field from its field records, or
// for a class stand-in with no stored properties a fresh instance, returned in x0. mklayer asks the
// pack's oslift_default_check, on the phone and before it writes the stub, which of these the type
// gets, so the report says what the call will build and a type that gets none stays a hazard.

enum oslift_default_how {
	OSLIFT_DEFAULT_NONE = 0,    // no value: the stub stays a hazard
	OSLIFT_DEFAULT_NIL,         // nil of an Optional of the type
	OSLIFT_DEFAULT_ZERO,        // plain data, zero a value of it
	OSLIFT_DEFAULT_CASE,        // an enum's first case without a payload, or its first payload's
	                            // case with the payload built
	OSLIFT_DEFAULT_FIELDS,      // a struct, each field built in turn
	OSLIFT_DEFAULT_INSTANCE,    // a class with no stored properties: a fresh instance in x0
};

// The result is an Optional of the plan's type, and its value nil.
#define OSLIFT_DEFAULT_OPTIONAL 1u

struct oslift_default_plan {
	const void *descriptor;     // the type's nominal type descriptor, filled by a bind
	uint32_t flags;             // OSLIFT_DEFAULT_OPTIONAL
	uint32_t refused;           // set once the helper has said it built nothing for this plan
};

// A modify coroutine's caller hands it a buffer of this many bytes (measured in swiftc's IR: an
// alloca of [32 x i8]). A modify accessor of a type the plan names yields the value the plan builds
// -- oslift_default_modify -- in that buffer where it fits there on this OS, else in memory of its
// own whose address the buffer's first word keeps, as swiftc's own coroutines keep a frame that
// does not fit; its continuation hands the buffer to oslift_default_destroy, which destroys what
// the caller left there and frees that memory.
#define OSLIFT_MODIFY_BUFFER 32

#endif

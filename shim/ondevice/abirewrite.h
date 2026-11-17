// Rewrites of a newer SDK's mangled names into the spellings an older OS may export for the same
// entry point. String edits only: each candidate means something only once dlsym finds it, and
// mklayer checks that before it relies on one. The phone's port of tools/abi.py.
#ifndef OSLIFT_ABIREWRITE_H
#define OSLIFT_ABIREWRITE_H

#include <stdbool.h>
#include <stddef.h>

// Up to `max` spellings without an `isolation:` parameter, best first, each malloc'd; how many
// were written. Zero when the symbol has no such parameter. The typed-throws and Sendable edits
// that came with isolation in the same SDK are made with it.
//
// This is tools/abi.py's edit, kept identical to it, and it only takes the parameter out where
// that leaves the rest of the list well formed: in the middle or at the end of three or more, or
// alone. abirewrite_older_shaped covers the shapes it gets wrong.
size_t abirewrite_older(const char *sym, char **out, size_t max);

struct abi_signature;

// The spelling without the `isolation:` parameter for the shapes abirewrite_older mangles wrongly,
// malloc'd, or NULL: the parameter first of two or more, where the list marker `_` has to move
// behind the new first element, and last of two, where the one left is no longer a tuple and an
// all-empty label list becomes `y`. `sig` is the symbol's signature, which says how many
// parameters there are, which is the isolated one and what type follows it -- the mangling alone
// does not mark where one element ends. The first element has to be one whose mangling is known
// from its name (String, Int, UInt, Bool); any other refuses.
char *abirewrite_older_shaped(const char *sym, const struct abi_signature *sig);

// For a protocol requirement's dispatch thunk (Tj), the protocol extension member with the same
// signature, malloc'd; NULL when the symbol is not one.
char *abirewrite_method_sibling(const char *sym);

// The spelling without @Sendable on function-type parameters, malloc'd; NULL when it has none.
// @Sendable changes the mangling (Yb) and nothing in the calling convention.
char *abirewrite_unsendable(const char *sym);

// Whether the signature throws a typed error, which is passed in an indirect buffer.
bool abirewrite_typed_throws(const char *sym);

// The spelling with its typed throws clause made a plain `throws`, malloc'd; NULL when it has
// none. A name to demangle and nothing else: 17.0's demangler rejects `YK` outright, and every
// other part of the signature is what a register count needs.
char *abirewrite_untyped_throws(const char *sym);

// What a Swift function takes in integer registers, read off the text the OS's demangler printed
// for it. Only an allow-list of parameter types is counted -- an optional actor, String and a
// closure two registers each; a generic parameter, which is passed by address, Int, UInt, Bool, a
// class reference and a type abirewrite_indirect_type names one -- and anything else refuses the
// signature, since a guess here moves an argument into the wrong register.
//
// The convention it assumes, read off what swiftc 6.4 emits for the callers and settled on the
// phone by tools/fwdprobe: an async function's indirect result is its first argument, in x0, not
// x8; then the formal parameters in order; then generic metadata and witness tables. self is x20
// and the async context x22, which no rewrite here touches. A synchronous function's result
// buffer is x8, which takes none of x0-x7, so a caller counting one subtracts it from `formal`
// (mklayer_opaque.c).
struct abi_signature {
	bool thunk;            // "dispatch thunk of": a protocol requirement, called witness_method
	char extension[64];    // the module of "(extension in M):", empty when not an extension
	char member[128];      // the member's name, which finds where the context ends in the mangling
	bool async, throws, typed_throws;
	int indirect;          // 1 when the result comes back through a buffer passed in x0
	int formal;            // registers the indirect result and every formal parameter take
	int iso;               // the first register of the `isolated` parameter, -1 when there is none
	int nparams;           // formal parameters, the isolated one included
	int iso_index;         // which of them is the isolated one, -1 when none is
	int own_generic;       // the function's own generic metadata and witness tables, counted high
	char params[2048];     // the parameter types in order, labels and the isolated one left out
	char result[512];
	char generics[512];    // the generic clause, marker protocols left out
	char why[256];         // what refused it
};

// Whether a type, by its text, is one every caller outside its library passes by address whatever
// its size -- a resilient type of a library built for evolution. The text cannot say; the layer
// writer can, for the stand-ins it writes, and sets this once they are planned. NULL, as in every
// other user of this file, means none is.
extern bool (*abirewrite_indirect_type)(const char *t, size_t n);

// Reads `demangled`, the OS demangler's text for `mangled`; false, with `why` set, when any part
// of it is off the allow-list. `mangled` answers what the text cannot: whether a named type is a
// class.
bool abirewrite_signature(const char *mangled, const char *demangled, struct abi_signature *out);

#endif

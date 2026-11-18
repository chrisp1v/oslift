// A mangled type name read into a tree the way this OS's Swift demangler reads it, and written back
// out with every back-reference spelled out where it stands -- so that one argument can be replaced
// by another type without renumbering what refers to the parts around it.
//
// What it is for: a name holding a symbolic reference this OS's runtime turns down fails as a
// whole, and one such reference deep inside a view type takes every type around it down too. Where
// the argument holding it is one whose generic parameter has to be a View, EmptyView is a
// well-formed answer for that argument. mangled_rewrite.c decides where that holds and asks this
// to write the name with it.
//
// Pure, like swift_witness_scan.h: bytes in, bytes out, and what a reference leads to and what an
// argument may be replaced with asked of the caller, so the same code reads names on a Mac.
//
// Only the grammar a type built from nominal types is written in is read: symbolic references,
// bound generics, standard substitutions, back-references, identifiers, tuples, optionals, opaque
// types, generic parameters, parameter packs and their expansions, and the retroactive
// conformances a bound generic's arguments can end in. Anything else ends the read and the name is
// left as it was. A back-reference read wrong would make the rewrite a different type, so the
// substitution list follows the demangler's rules (lib/Demangling/Demangler.cpp, Swift 5.5 to 5.9
// and 6.4, and 17.0's demangleSymbolicReference read in its disassembly): an identifier, and a
// nominal, bound generic, optional or opaque type, adds itself when it is made; a standard
// substitution, a generic parameter, a tuple, a pack, an expansion or a conformance does not; a
// symbolic reference does unless it names an opaque type descriptor.
// shim/ondevice/tryunformable.c's `model` holds this to the runtime: every name an image keeps that
// resolves without context, read, written back out and looked up again.
//
// A retroactive conformance -- a conformance an argument meets that a module other than its type's
// and its protocol's declares, `<conformance> g <index>` before the G -- is read and not written.
// The runtime builds a bound generic type from its nominal type and its arguments alone
// (TypeDecoder, 5.9 and 6.4 alike) and finds each conformance a requirement asks for itself, so a
// name without them is the same type. And Swift 6 spells a pack's conformances with an operator,
// `HX`, that no runtime before 6.0 reads, and an opaque type's dependent one with `HO`, which none
// before 6.2 does: on 17.0 a name holding either fails whole, though nothing in it is needed.
// `newer` says which a read met.
#ifndef OSLIFT_MANGLED_TREE_H
#define OSLIFT_MANGLED_TREE_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Ice Cubes' root view name is 2972 bytes and reads into 907 nodes; these leave room for a name
// several times that.
#define MT_MAX_NODES 8192
#define MT_MAX_CHILDREN 16384
#define MT_MAX_STACK 1024
#define MT_MAX_SUBSTITUTIONS 4096
#define MT_MAX_SPELLING 16384
#define MT_MAX_LEVELS 4
// A reference the resolver turns down could have been either a type or an opaque type descriptor,
// which differ in whether they add a substitution; each such reference has a bit saying which
// reading is being tried. An opaque type is tried first: the layer's zero records in view types are
// the opaque results of members this OS does not have -- all four in Ice Cubes' root view are.
#define MT_MAX_GUESSES 32
// How many readings of the unusable references a name gets before it is given up on.
#define MT_MAX_ATTEMPTS 64
// What the demangler accepts as a repeat count (SubstitutionMerging::MaxRepeatCount).
#define MT_MAX_REPEAT 2048
// How many arguments a rewrite replaces before it is no longer a narrow repair.
#define MT_MAX_REPLACED 8

#define MT_SYMBOLIC_FIRST 0x01
#define MT_SYMBOLIC_LAST 0x17
#define MT_SYMBOLIC_SIZE 5
#define MT_CONTEXT_DIRECT 0x01
#define MT_CONTEXT_INDIRECT 0x02

// What a context reference leads to, as this OS's resolver takes it.
enum mt_ref {
	MT_REF_TYPE,      // a struct, enum or class descriptor
	MT_REF_PROTOCOL,
	MT_REF_OPAQUE,    // an opaque type descriptor
	MT_REF_UNUSABLE,  // any other kind of context, or an empty slot: the resolver turns it down
};

enum mt_kind {
	MT_REFERENCE,   // a symbolic reference; `ref` says to what
	MT_LEAF,        // copied as spelled: a standard substitution, a generic parameter, a module
	MT_IDENTIFIER,
	MT_NOMINAL,     // a context and an identifier, then V, C or O
	MT_BOUND,       // a nominal type and its arguments, then G
	MT_OPAQUE,      // an opaque type descriptor and its arguments, then Qo and an index
	MT_TUPLE,       // each element a type and maybe a label, then t
	MT_OPTIONAL,    // a type, then Sg
	MT_EMPTY_LIST,  // y
	MT_FIRST,       // _
	MT_PACK,        // its elements' types, then QP
	MT_EXPANSION,   // a pattern type and a count type, then Qp
	MT_CONFORMANCE, // a conformance, or a protocol named for one (`letter` its H operator): never
	                // written, so it keeps no children
	MT_RETROACTIVE, // a conformance, then g and an index: popped by the G or Qo that follows
	MT_DEPENDENT,   // an associated type of a type: Qx, Qy, Qz
};

#define MT_IS_TYPE 1u     // pops as a Type node does
#define MT_STANDARD 2u    // a standard substitution, which a bound generic can take as its nominal
#define MT_UNUSABLE 4u    // a reference the resolver turns down

// The conformance operators a read met that a runtime older than Swift 6 has no case for.
#define MT_NEWER_PACK 1u    // HX, a pack conformance (6.0)
#define MT_NEWER_OPAQUE 2u  // HO, an opaque type's dependent conformance (6.2)

struct mt_node {
	uint8_t kind, flags, ref, letter;
	uint8_t levels;                     // MT_BOUND, MT_OPAQUE: how many argument lists
	uint8_t level_size[MT_MAX_LEVELS];  // and how many arguments each holds
	int8_t guess;                       // an unusable reference's bit in type_guesses, or -1
	uint16_t spelling, spelled;         // MT_LEAF, MT_IDENTIFIER, MT_OPAQUE's index: the text
	uint16_t first, count;              // the children, in mt_tree.children
	const void *target;                 // MT_REFERENCE: the descriptor, NULL for an empty slot
};

// Children: MT_NOMINAL [context, identifier]; MT_BOUND [nominal, arguments...]; MT_OPAQUE
// [reference, arguments...]; MT_TUPLE [type, label or -1] per element; MT_OPTIONAL [type];
// MT_PACK [type...]; MT_EXPANSION [pattern, count]; MT_DEPENDENT [base, identifier, protocol or
// -1], its base a generic parameter made for it where the operator names one (Qy, Qz). A
// protocol spelled by name is an MT_NOMINAL whose letter is P, and no type.
struct mt_tree {
	struct mt_node node[MT_MAX_NODES];
	int16_t children[MT_MAX_CHILDREN];
	char spelling[MT_MAX_SPELLING];
	int nodes, nchildren, nspelling;
	int root;
	int unusable;             // how many references the resolver turns down
	int retroactive;          // how many retroactive conformances were read, none of them written
	uint32_t newer;           // MT_NEWER_*: what among them a runtime before Swift 6 cannot read
	uint32_t type_guesses;    // a set bit reads that unusable reference as a type
	int guesses;
	const char *why;          // why the last read stopped, when it did
	size_t stopped;           // and how far into the name it had read
	size_t operator_at;       // where the operator it stopped in began
};

// Says what the reference whose marker is at `marker` leads to, and the descriptor in *target.
typedef enum mt_ref (*mt_classify)(const uint8_t *marker, const void **target, void *context);

struct mt_reader {
	struct mt_tree *t;
	const char *name;
	size_t length, at;
	int16_t stack[MT_MAX_STACK];
	int depth;
	int16_t subs[MT_MAX_SUBSTITUTIONS];
	int nsubs;
	mt_classify classify;
	void *context;
	int again;  // the read stopped on a wrong guess, which has been flipped
	size_t op;  // where the operator being read began
};

static inline int mt_fail(struct mt_reader *r, const char *why) {
	r->t->why = why;
	r->t->stopped = r->at;
	r->t->operator_at = r->op;
	return 0;
}

static inline int mt_new(struct mt_reader *r, unsigned kind, unsigned flags) {
	struct mt_tree *t = r->t;
	if (t->nodes >= MT_MAX_NODES) {
		return mt_fail(r, "more nodes than this reads"), -1;
	}
	struct mt_node *n = &t->node[t->nodes];
	memset(n, 0, sizeof(*n));
	n->kind = (uint8_t)kind;
	n->flags = (uint8_t)flags;
	n->guess = -1;
	return t->nodes++;
}

static inline int mt_push(struct mt_reader *r, int n) {
	if (r->depth >= MT_MAX_STACK) {
		return mt_fail(r, "a deeper stack than this reads");
	}
	r->stack[r->depth++] = (int16_t)n;
	return 1;
}

static inline int mt_pop(struct mt_reader *r) {
	return r->depth ? r->stack[--r->depth] : -1;
}

static inline int mt_top_kind(const struct mt_reader *r) {
	return r->depth ? r->t->node[r->stack[r->depth - 1]].kind : -1;
}

static inline int mt_substitute(struct mt_reader *r, int n) {
	if (r->nsubs >= MT_MAX_SUBSTITUTIONS) {
		return mt_fail(r, "more substitutions than this reads");
	}
	r->subs[r->nsubs++] = (int16_t)n;
	return 1;
}

static inline int mt_spell(struct mt_reader *r, int n, const char *text, size_t size) {
	struct mt_tree *t = r->t;
	if (size > 0xFFFF || (size_t)t->nspelling + size > MT_MAX_SPELLING) {
		return mt_fail(r, "more text than this reads");
	}
	memcpy(t->spelling + t->nspelling, text, size);
	t->node[n].spelling = (uint16_t)t->nspelling;
	t->node[n].spelled = (uint16_t)size;
	t->nspelling += (int)size;
	return 1;
}

static inline int mt_children(struct mt_reader *r, int n, const int16_t *kids, int count) {
	struct mt_tree *t = r->t;
	if (t->nchildren + count > MT_MAX_CHILDREN) {
		return mt_fail(r, "more children than this reads");
	}
	t->node[n].first = (uint16_t)t->nchildren;
	t->node[n].count = (uint16_t)count;
	memcpy(t->children + t->nchildren, kids, (size_t)count * sizeof(*kids));
	t->nchildren += count;
	return 1;
}

static inline int mt_digit(char c) { return c >= '0' && c <= '9'; }

// A run of digits, as demangleNatural reads it.
static inline int mt_natural(struct mt_reader *r, unsigned long *value) {
	if (r->at >= r->length || !mt_digit(r->name[r->at])) {
		return 0;
	}
	unsigned long v = 0;
	while (r->at < r->length && mt_digit(r->name[r->at])) {
		v = v * 10 + (unsigned long)(r->name[r->at++] - '0');
		if (v > 0xFFFFFFu) {
			return 0;
		}
	}
	*value = v;
	return 1;
}

// `_`, or digits and `_`, as demangleIndex reads it.
static inline int mt_index(struct mt_reader *r) {
	unsigned long ignored;
	if (r->at < r->length && r->name[r->at] == '_') {
		r->at++;
		return 1;
	}
	if (!mt_natural(r, &ignored) || r->at >= r->length || r->name[r->at] != '_') {
		return 0;
	}
	r->at++;
	return 1;
}

// The read took an unusable reference the wrong way: flip its guess and start over.
static inline int mt_reread(struct mt_reader *r, int guess) {
	r->t->type_guesses ^= 1u << guess;
	r->again = 1;
	return mt_fail(r, "an unusable reference read the wrong way");
}

static inline int mt_reference(struct mt_reader *r) {
	const uint8_t *marker = (const uint8_t *)r->name + r->at;
	if (r->at + MT_SYMBOLIC_SIZE > r->length) {
		return mt_fail(r, "a symbolic reference runs past the end");
	}
	// An accessor function or an existential shape is reached by a direct offset, which cannot be
	// written anywhere but where it stands; any other marker this OS has no case for.
	if (*marker != MT_CONTEXT_DIRECT && *marker != MT_CONTEXT_INDIRECT) {
		return mt_fail(r, "a symbolic reference of a kind that cannot be moved");
	}
	const void *target = NULL;
	enum mt_ref what = r->classify(marker, &target, r->context);
	r->at += MT_SYMBOLIC_SIZE;
	int n = mt_new(r, MT_REFERENCE, 0);
	if (n < 0) {
		return 0;
	}
	struct mt_node *nd = &r->t->node[n];
	nd->target = target;
	if (what == MT_REF_UNUSABLE) {
		if (r->t->guesses >= MT_MAX_GUESSES) {
			return mt_fail(r, "more unusable references than this reads");
		}
		nd->guess = (int8_t)r->t->guesses++;
		nd->flags |= MT_UNUSABLE;
		r->t->unusable++;
		what = (r->t->type_guesses >> nd->guess) & 1 ? MT_REF_TYPE : MT_REF_OPAQUE;
	}
	nd->ref = (uint8_t)what;
	if (what == MT_REF_TYPE) {
		nd->flags |= MT_IS_TYPE;
	}
	if (what != MT_REF_OPAQUE && !mt_substitute(r, n)) {
		return 0;
	}
	return mt_push(r, n);
}

// The argument lists a bound generic or an opaque type takes, popped as demangleBoundGenerics pops
// them: types down to a `_`, which starts another list, or the `y` that opens the first. `args`
// gets them in text order and `sizes` how many each list holds.
static inline int mt_pop_levels(struct mt_reader *r, int16_t *args, int *nargs, uint8_t *levels,
                                uint8_t sizes[MT_MAX_LEVELS]) {
	int16_t popped[MT_MAX_STACK];
	uint8_t popped_sizes[MT_MAX_LEVELS];
	int npopped = 0, nlevels = 0;
	for (;;) {
		if (nlevels == MT_MAX_LEVELS) {
			return mt_fail(r, "more argument lists than this reads");
		}
		int size = 0;
		while (r->depth && (r->t->node[r->stack[r->depth - 1]].flags & MT_IS_TYPE)) {
			popped[npopped++] = r->stack[--r->depth];
			size++;
		}
		if (size > 0xFF) {
			return mt_fail(r, "more arguments than this reads");
		}
		popped_sizes[nlevels++] = (uint8_t)size;
		int top = mt_top_kind(r);
		if (top != MT_EMPTY_LIST && top != MT_FIRST) {
			return mt_fail(r, "generic arguments with no `y` before them");
		}
		r->depth--;
		if (top == MT_EMPTY_LIST) {
			break;
		}
	}
	// Last list first, each list last argument first: reversed, that is the order of the text.
	for (int i = 0; i < npopped; i++) {
		args[i] = popped[npopped - 1 - i];
	}
	for (int l = 0; l < nlevels; l++) {
		sizes[l] = popped_sizes[nlevels - 1 - l];
	}
	*nargs = npopped;
	*levels = (uint8_t)nlevels;
	return 1;
}

static inline int mt_generic(struct mt_reader *r, unsigned kind, size_t index_at) {
	int16_t kids[1 + MT_MAX_STACK];
	int nargs = 0;
	uint8_t levels = 0, sizes[MT_MAX_LEVELS];
	// The retroactive conformances come off first, as popRetroactiveConformances takes them, and
	// are left behind.
	while (mt_top_kind(r) == MT_RETROACTIVE) {
		r->depth--;
	}
	if (!mt_pop_levels(r, kids + 1, &nargs, &levels, sizes)) {
		return 0;
	}
	int head = mt_pop(r);
	if (head < 0) {
		return mt_fail(r, "generic arguments with nothing to apply them to");
	}
	const struct mt_node *h = &r->t->node[head];
	if (kind == MT_BOUND) {
		if (h->kind == MT_REFERENCE && (h->flags & MT_UNUSABLE) && h->ref == MT_REF_OPAQUE) {
			return mt_reread(r, h->guess);
		}
		if (!(h->kind == MT_REFERENCE && h->ref == MT_REF_TYPE) && h->kind != MT_NOMINAL &&
		    !(h->kind == MT_LEAF && (h->flags & MT_STANDARD))) {
			return mt_fail(r, "a bound generic of something that is not a nominal type");
		}
	} else if (h->kind != MT_REFERENCE || h->ref != MT_REF_OPAQUE) {
		if (h->kind == MT_REFERENCE && (h->flags & MT_UNUSABLE)) {
			return mt_reread(r, h->guess);
		}
		return mt_fail(r, "Qo after something that is not an opaque type descriptor");
	}
	int n = mt_new(r, kind, MT_IS_TYPE);
	if (n < 0) {
		return 0;
	}
	kids[0] = (int16_t)head;
	struct mt_node *nd = &r->t->node[n];
	nd->levels = levels;
	memcpy(nd->level_size, sizes, levels);
	if (!mt_children(r, n, kids, 1 + nargs) ||
	    (kind == MT_OPAQUE && !mt_spell(r, n, r->name + index_at, r->at - index_at)) ||
	    !mt_substitute(r, n)) {
		return 0;
	}
	return mt_push(r, n);
}

static inline int mt_leaf(struct mt_reader *r, unsigned flags, const char *text, size_t size,
                          unsigned long repeat) {
	int n = mt_new(r, MT_LEAF, flags);
	if (n < 0 || !mt_spell(r, n, text, size)) {
		return 0;
	}
	for (unsigned long i = 0; i < repeat; i++) {
		if (!mt_push(r, n)) {
			return 0;
		}
	}
	return 1;
}

static inline int mt_standard(struct mt_reader *r) {
	if (r->at >= r->length) {
		return mt_fail(r, "S at the end");
	}
	char c = r->name[r->at];
	if (c == 'o' || c == 'C') {
		r->at++;
		return mt_leaf(r, 0, c == 'o' ? "So" : "SC", 2, 1);
	}
	if (c == 'g') {
		r->at++;
		int wrapped = mt_pop(r);
		if (wrapped < 0 || !(r->t->node[wrapped].flags & MT_IS_TYPE)) {
			return mt_fail(r, "Sg after something that is not a type");
		}
		int n = mt_new(r, MT_OPTIONAL, MT_IS_TYPE);
		int16_t kid = (int16_t)wrapped;
		if (n < 0 || !mt_children(r, n, &kid, 1) || !mt_substitute(r, n)) {
			return 0;
		}
		return mt_push(r, n);
	}
	// A repeat count, then `c` for the second-level table, then the letter. With no count there is
	// one; with N there are N, all the same node.
	unsigned long repeat = 1;
	if (mt_digit(c) && (!mt_natural(r, &repeat) || repeat > MT_MAX_REPEAT)) {
		return mt_fail(r, "a standard substitution's repeat count is out of range");
	}
	char text[3] = {'S', 0, 0};
	size_t size = 1;
	if (r->at < r->length && r->name[r->at] == 'c') {
		text[size++] = 'c';
		r->at++;
	}
	if (r->at >= r->length) {
		return mt_fail(r, "S at the end");
	}
	char letter = r->name[r->at++];
	if (!((letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z'))) {
		return mt_fail(r, "a standard substitution that is not a letter");
	}
	text[size++] = letter;
	return mt_leaf(r, MT_IS_TYPE | MT_STANDARD, text, size, repeat ? repeat : 1);
}

// The demangler's multi-substitution: lowercase letters push and go on, an uppercase letter pushes
// and ends, digits are a repeat count or, before `_`, an index past the letters.
static inline int mt_back_reference(struct mt_reader *r) {
	long repeat = -1;
	for (;;) {
		if (r->at >= r->length) {
			return mt_fail(r, "A at the end");
		}
		char c = r->name[r->at++];
		int index = -1, last = 0;
		if (c >= 'a' && c <= 'z') {
			index = c - 'a';
		} else if (c >= 'A' && c <= 'Z') {
			index = c - 'A';
			last = 1;
		} else if (c == '_') {
			index = (int)(repeat + 27);
			repeat = -1;
			last = 1;
		} else {
			unsigned long n;
			r->at--;
			if (!mt_natural(r, &n)) {
				return mt_fail(r, "A followed by something that is not an index");
			}
			repeat = (long)n;
			continue;
		}
		if (index < 0 || index >= r->nsubs || repeat > MT_MAX_REPEAT) {
			return mt_fail(r, "a back-reference to a substitution not made");
		}
		for (long k = repeat > 1 ? repeat : 1; k > 0; k--) {
			if (!mt_push(r, r->subs[index])) {
				return 0;
			}
		}
		if (last) {
			return 1;
		}
		repeat = -1;
	}
}

static inline int mt_identifier(struct mt_reader *r) {
	size_t start = r->at;
	unsigned long size;
	// A leading 0 is a word substitution or punycode, both of which lean on the words of earlier
	// identifiers; neither is read.
	if (r->name[start] == '0' || !mt_natural(r, &size) || !size || r->at + size > r->length) {
		return mt_fail(r, "an identifier this does not read");
	}
	for (size_t i = r->at; i < r->at + size; i++) {
		unsigned char c = (unsigned char)r->name[i];
		if (c < 0x20 || c >= 0x7F) {
			return mt_fail(r, "an identifier that is not plain text");
		}
	}
	r->at += size;
	int n = mt_new(r, MT_IDENTIFIER, 0);
	// An identifier is a substitution like a type: it is what AA names, a module more often than
	// not. A tuple's labels are identifiers too.
	if (n < 0 || !mt_spell(r, n, r->name + start, r->at - start) || !mt_substitute(r, n)) {
		return 0;
	}
	return mt_push(r, n);
}

static inline int mt_nominal(struct mt_reader *r, char letter) {
	int name = mt_pop(r);
	int context = mt_pop(r);
	if (name < 0 || context < 0 || r->t->node[name].kind != MT_IDENTIFIER) {
		return mt_fail(r, "a nominal type with no name");
	}
	const struct mt_node *c = &r->t->node[context];
	if (!(c->kind == MT_IDENTIFIER || c->kind == MT_LEAF || c->kind == MT_NOMINAL ||
	      (c->kind == MT_REFERENCE && c->ref == MT_REF_TYPE))) {
		return mt_fail(r, "a nominal type in a context this does not read");
	}
	int n = mt_new(r, MT_NOMINAL, letter == 'P' ? 0 : MT_IS_TYPE);
	int16_t kids[2] = {(int16_t)context, (int16_t)name};
	if (n < 0 || !mt_children(r, n, kids, 2) || !mt_substitute(r, n)) {
		return 0;
	}
	r->t->node[n].letter = (uint8_t)letter;
	return mt_push(r, n);
}

static inline int mt_tuple(struct mt_reader *r) {
	int16_t pairs[2 * MT_MAX_STACK];
	int npairs = 0;
	if (mt_top_kind(r) == MT_EMPTY_LIST) {
		r->depth--;
	} else {
		// Element by element from the last, as popTuple does: the first has a `_` after it.
		for (int first = 0; !first;) {
			if (mt_top_kind(r) == MT_FIRST) {
				r->depth--;
				first = 1;
			}
			int label = mt_top_kind(r) == MT_IDENTIFIER ? mt_pop(r) : -1;
			int type = mt_pop(r);
			if (type < 0 || !(r->t->node[type].flags & MT_IS_TYPE) || npairs >= MT_MAX_STACK) {
				return mt_fail(r, "a tuple element that is not a type");
			}
			pairs[2 * npairs] = (int16_t)type;
			pairs[2 * npairs + 1] = (int16_t)label;
			npairs++;
		}
	}
	int16_t kids[2 * MT_MAX_STACK];
	for (int i = 0; i < npairs; i++) {
		kids[2 * i] = pairs[2 * (npairs - 1 - i)];
		kids[2 * i + 1] = pairs[2 * (npairs - 1 - i) + 1];
	}
	int n = mt_new(r, MT_TUPLE, MT_IS_TYPE);
	if (n < 0 || !mt_children(r, n, kids, 2 * npairs)) {
		return 0;
	}
	return mt_push(r, n);
}

// A pack's element types, popped as popPack pops them: down to the `_` after the first, or a `y`
// for none. A pack is no substitution.
static inline int mt_pack(struct mt_reader *r) {
	int16_t popped[MT_MAX_STACK], kids[MT_MAX_STACK];
	int n = 0;
	if (mt_top_kind(r) == MT_EMPTY_LIST) {
		r->depth--;
	} else {
		for (int first = 0; !first;) {
			if (mt_top_kind(r) == MT_FIRST) {
				r->depth--;
				first = 1;
			}
			int type = mt_pop(r);
			if (type < 0 || !(r->t->node[type].flags & MT_IS_TYPE) || n >= MT_MAX_STACK) {
				return mt_fail(r, "a pack element that is not a type");
			}
			popped[n++] = (int16_t)type;
		}
	}
	for (int i = 0; i < n; i++) {
		kids[i] = popped[n - 1 - i];
	}
	int node = mt_new(r, MT_PACK, MT_IS_TYPE);
	if (node < 0 || !mt_children(r, node, kids, n)) {
		return 0;
	}
	return mt_push(r, node);
}

// `repeat P` over a count C: P, then C, then Qp. No substitution either.
static inline int mt_expansion(struct mt_reader *r) {
	int count = mt_pop(r);
	int pattern = mt_pop(r);
	if (count < 0 || pattern < 0 || !(r->t->node[count].flags & MT_IS_TYPE) ||
	    !(r->t->node[pattern].flags & MT_IS_TYPE)) {
		return mt_fail(r, "Qp without a pattern type and a count type");
	}
	int n = mt_new(r, MT_EXPANSION, MT_IS_TYPE);
	int16_t kids[2] = {(int16_t)pattern, (int16_t)count};
	if (n < 0 || !mt_children(r, n, kids, 2)) {
		return 0;
	}
	return mt_push(r, n);
}

// An associated type, as demangleAssociatedTypeSimple reads it: its name -- an identifier and,
// optionally, the protocol it is declared in -- and its base: a type popped from under the name
// (Qx), a generic parameter written after the operator (Qy), or the first one (Qz). Like a type,
// it is a substitution.
static inline int mt_dependent(struct mt_reader *r, char op) {
	int base = -1;
	if (op == 'z') {
		if ((base = mt_new(r, MT_LEAF, MT_IS_TYPE)) < 0 || !mt_spell(r, base, "x", 1)) {
			return 0;
		}
	} else if (op == 'y') {
		size_t start = r->at;
		if (r->at < r->length && r->name[r->at] == 'd') {
			r->at++;
			if (!mt_index(r) || !mt_index(r)) {
				return mt_fail(r, "Qyd without its two indices");
			}
		} else if (!mt_index(r)) {
			return mt_fail(r, "Qy without an index");
		}
		char text[24] = "q";
		size_t size = r->at - start;
		if (size + 1 >= sizeof(text)) {
			return mt_fail(r, "Qy with an index this does not read");
		}
		memcpy(text + 1, r->name + start, size);
		if ((base = mt_new(r, MT_LEAF, MT_IS_TYPE)) < 0 || !mt_spell(r, base, text, size + 1)) {
			return 0;
		}
	}
	int protocol = -1;
	if (r->depth) {
		const struct mt_node *top = &r->t->node[r->stack[r->depth - 1]];
		if ((top->kind == MT_REFERENCE && top->ref == MT_REF_PROTOCOL) ||
		    (top->kind == MT_NOMINAL && top->letter == 'P')) {
			protocol = mt_pop(r);
		}
	}
	int name = mt_pop(r);
	if (name < 0 || r->t->node[name].kind != MT_IDENTIFIER) {
		return mt_fail(r, "an associated type with no name");
	}
	if (op == 'x') {
		base = mt_pop(r);
		if (base < 0 || !(r->t->node[base].flags & MT_IS_TYPE)) {
			return mt_fail(r, "Qx of something that is not a type");
		}
	}
	int n = mt_new(r, MT_DEPENDENT, MT_IS_TYPE);
	int16_t kids[3] = {(int16_t)base, (int16_t)name, (int16_t)protocol};
	if (n < 0 || !mt_children(r, n, kids, 3) || !mt_substitute(r, n)) {
		return 0;
	}
	r->t->node[n].letter = (uint8_t)op;
	return mt_push(r, n);
}

// What popProtocol takes: a reference to a protocol descriptor, a standard substitution (SH, SQ),
// or a name and the context it is in -- a protocol in a conformance is spelled without its P.
static inline int mt_pop_protocol(struct mt_reader *r) {
	int top = mt_pop(r);
	const struct mt_node *n = top >= 0 ? &r->t->node[top] : NULL;
	if (n && ((n->kind == MT_REFERENCE && n->ref == MT_REF_PROTOCOL) ||
	          (n->kind == MT_LEAF && (n->flags & MT_STANDARD)))) {
		return 1;
	}
	if (!n || n->kind != MT_IDENTIFIER) {
		return mt_fail(r, "a conformance to something that is not a protocol");
	}
	int context = mt_pop(r);
	const struct mt_node *c = context >= 0 ? &r->t->node[context] : NULL;
	if (c && (c->kind == MT_IDENTIFIER || (c->kind == MT_LEAF && !(c->flags & MT_IS_TYPE)) ||
	          c->kind == MT_NOMINAL || (c->kind == MT_REFERENCE && c->ref == MT_REF_TYPE))) {
		return 1;
	}
	return mt_fail(r, "a protocol in a context this does not read");
}

// A conformance on top of the stack, not a protocol named for one, popped.
static inline int mt_pop_conformance(struct mt_reader *r) {
	int top = mt_top_kind(r) == MT_CONFORMANCE ? r->stack[r->depth - 1] : -1;
	if (top < 0 || r->t->node[top].letter == 'P' || r->t->node[top].letter == 'p') {
		return mt_fail(r, "a conformance made of something that is not a conformance");
	}
	r->depth--;
	return 1;
}

// A list of conformances, as popAnyProtocolConformanceList pops it: down to the `_` after the
// first, or a `y` for none.
static inline int mt_pop_conformances(struct mt_reader *r) {
	if (mt_top_kind(r) == MT_EMPTY_LIST) {
		r->depth--;
		return 1;
	}
	for (int first = 0; !first;) {
		if (mt_top_kind(r) == MT_FIRST) {
			r->depth--;
			first = 1;
		}
		if (!mt_pop_conformance(r)) {
			return 0;
		}
	}
	return 1;
}

static inline int mt_pop_type(struct mt_reader *r, const char *why) {
	int type = mt_pop(r);
	return type >= 0 && (r->t->node[type].flags & MT_IS_TYPE) ? 1 : mt_fail(r, why);
}

// The H operators a conformance is built with (demangleConcreteProtocolConformance and its
// siblings): what each pops, and a node standing for what it makes. A protocol's conformance
// reference is a node too, `letter` P or p, which only HC takes.
static inline int mt_conformance(struct mt_reader *r) {
	if (r->at >= r->length) {
		return mt_fail(r, "H at the end");
	}
	char op = r->name[r->at++];
	int ok;
	switch (op) {
	case 'P':  // the conformance is in the type's module
	case 'p':  // in the protocol's
		ok = mt_pop_protocol(r);
		break;
	case 'C':
		// The conditional conformances, the protocol and where the conformance is -- a reference
		// made by HP or Hp, or a module after the protocol -- and the type.
		ok = mt_pop_conformances(r);
		if (ok && mt_top_kind(r) == MT_CONFORMANCE &&
		    (r->t->node[r->stack[r->depth - 1]].letter == 'P' ||
		     r->t->node[r->stack[r->depth - 1]].letter == 'p')) {
			r->depth--;
		} else if (ok) {
			int module = mt_pop(r);
			const struct mt_node *m = module >= 0 ? &r->t->node[module] : NULL;
			ok = m && (m->kind == MT_IDENTIFIER || (m->kind == MT_LEAF && !(m->flags & MT_IS_TYPE)))
			         ? mt_pop_protocol(r)
			         : mt_fail(r, "a retroactive conformance with no module");
		}
		ok = ok && mt_pop_type(r, "a conformance of something that is not a type");
		break;
	case 'D':  // a generic parameter's: its type and the protocol
		ok = mt_index(r) ? mt_pop_protocol(r) && mt_pop_type(r, "HD of something not a type")
		                 : mt_fail(r, "HD with no index");
		break;
	case 'I':  // a base protocol's, of a dependent conformance
		ok = mt_index(r) ? mt_pop_protocol(r) && mt_pop_conformance(r)
		                 : mt_fail(r, "HI with no index");
		break;
	case 'A':  // an associated type's, of a dependent conformance
		ok = mt_index(r) ? mt_pop_protocol(r) && mt_pop_type(r, "HA of something not a type") &&
		                       mt_pop_conformance(r)
		                 : mt_fail(r, "HA with no index");
		break;
	case 'O':  // an opaque type's, of a dependent conformance
		ok = mt_pop_type(r, "HO of something not a type") && mt_pop_conformance(r);
		r->t->newer |= MT_NEWER_OPAQUE;
		break;
	case 'X':  // a pack's: one conformance per element
		ok = mt_pop_conformances(r);
		r->t->newer |= MT_NEWER_PACK;
		break;
	default:
		return mt_fail(r, "an H operator this does not read");
	}
	int n = ok ? mt_new(r, MT_CONFORMANCE, 0) : -1;
	if (n < 0) {
		return 0;
	}
	r->t->node[n].letter = (uint8_t)op;
	return mt_push(r, n);
}

// `g` and an index after a conformance: a retroactive one, which the G or Qo after it pops.
static inline int mt_retroactive(struct mt_reader *r) {
	if (!mt_index(r)) {
		return mt_fail(r, "g with no index");
	}
	int n = mt_pop_conformance(r) ? mt_new(r, MT_RETROACTIVE, 0) : -1;
	if (n < 0) {
		return 0;
	}
	r->t->retroactive++;
	return mt_push(r, n);
}

static inline int mt_generic_parameter(struct mt_reader *r) {
	size_t start = r->at - 1;
	if (r->at < r->length && r->name[r->at] == 'd') {
		r->at++;
		if (!mt_index(r) || !mt_index(r)) {
			return mt_fail(r, "qd without its two indices");
		}
	} else if (r->at < r->length && r->name[r->at] == 'z') {
		r->at++;
	} else if (!mt_index(r)) {
		return mt_fail(r, "a generic parameter this does not read");
	}
	return mt_leaf(r, MT_IS_TYPE, r->name + start, r->at - start, 1);
}

static inline int mt_read_once(struct mt_reader *r) {
	struct mt_tree *t = r->t;
	t->nodes = t->nchildren = t->nspelling = 0;
	t->unusable = t->guesses = t->retroactive = 0;
	t->newer = 0;
	t->root = -1;
	t->why = NULL;
	r->at = 0;
	r->depth = r->nsubs = 0;
	r->again = 0;
	while (r->at < r->length) {
		uint8_t c = (uint8_t)r->name[r->at];
		r->op = r->at;
		if (c >= MT_SYMBOLIC_FIRST && c <= MT_SYMBOLIC_LAST) {
			if (!mt_reference(r)) {
				return 0;
			}
			continue;
		}
		r->at++;
		int ok;
		switch (c) {
		case 'y':
		case '_': {
			int n = mt_new(r, c == 'y' ? MT_EMPTY_LIST : MT_FIRST, 0);
			ok = n >= 0 && mt_push(r, n);
			break;
		}
		case 'G':
			ok = mt_generic(r, MT_BOUND, 0);
			break;
		case 'Q':
			if (r->at < r->length && r->name[r->at] == 'o') {
				size_t index_at = ++r->at;
				ok = mt_index(r) ? mt_generic(r, MT_OPAQUE, index_at)
				                 : mt_fail(r, "Qo with no index");
			} else if (r->at < r->length && r->name[r->at] == 'P') {
				r->at++;
				ok = mt_pack(r);
			} else if (r->at < r->length && r->name[r->at] == 'p') {
				r->at++;
				ok = mt_expansion(r);
			} else if (r->at < r->length &&
			           (r->name[r->at] == 'x' || r->name[r->at] == 'y' || r->name[r->at] == 'z')) {
				ok = mt_dependent(r, r->name[r->at++]);
			} else {
				ok = mt_fail(r, "a Q operator other than Qo, QP, Qp, Qx, Qy and Qz");
			}
			break;
		case 'H':
			ok = mt_conformance(r);
			break;
		case 'g':
			ok = mt_retroactive(r);
			break;
		case 'S':
			ok = mt_standard(r);
			break;
		case 's':
			ok = mt_leaf(r, 0, "s", 1, 1);
			break;
		case 'x':
			ok = mt_leaf(r, MT_IS_TYPE, "x", 1, 1);
			break;
		case 'q':
			ok = mt_generic_parameter(r);
			break;
		case 'A':
			ok = mt_back_reference(r);
			break;
		case 't':
			ok = mt_tuple(r);
			break;
		case 'V':
		case 'C':
		case 'O':
		case 'P':
			ok = mt_nominal(r, (char)c);
			break;
		default:
			if (c >= '0' && c <= '9') {
				r->at--;
				ok = mt_identifier(r);
			} else {
				ok = mt_fail(r, "an operator this does not read");
			}
			break;
		}
		if (!ok) {
			return 0;
		}
	}
	if (r->depth != 1 || !(t->node[r->stack[0]].flags & MT_IS_TYPE)) {
		r->op = r->at;
		return mt_fail(r, "the name is not one type");
	}
	t->root = r->stack[0];
	return 1;
}

// Whether HX or HO, as the conformance operator, plausibly starts at byte `i` of a name: a scan for
// a name to read, cheap enough to ask of every lookup, which takes a reference's bytes for text, so
// its caller steps over references. HX ends a list of conformances, so it follows the end of one --
// HC's C, an index's _, HO's O, HX's X -- or an empty list's y; HO follows the type of a dependent
// conformance, and every such chain starts with HD, which `seen_hd` keeps. The letters alone
// would also be found in identifiers: PhotosUI's PHObject holds HO.
static inline int mt_newer_at(const char *name, size_t length, size_t i, int *seen_hd) {
	if (name[i] != 'H' || i + 1 >= length) {
		return 0;
	}
	char next = name[i + 1], before = i ? name[i - 1] : 0;
	if (next == 'D') {
		*seen_hd = 1;
		return 0;
	}
	if (next == 'X') {
		return before == 'C' || before == '_' || before == 'O' || before == 'X' || before == 'y';
	}
	return next == 'O' && *seen_hd;
}

// Reads `name` into `t`; 1 if the whole of it is one type in the grammar above.
static inline int mt_read(struct mt_tree *t, const char *name, size_t length,
                          mt_classify classify, void *context) {
	struct mt_reader r;
	r.t = t;
	r.name = name;
	r.length = length;
	r.classify = classify;
	r.context = context;
	r.op = 0;
	t->type_guesses = 0;
	const char *first_why = NULL;
	size_t first_stopped = 0, first_operator = 0;
	for (int attempt = 0; attempt < MT_MAX_ATTEMPTS; attempt++) {
		if (mt_read_once(&r)) {
			return 1;
		}
		if (!first_why) {
			first_why = t->why;
			first_stopped = t->stopped;
			first_operator = t->operator_at;
		}
		// A guess the name contradicted -- a Qo applied to a type, a G to an opaque descriptor --
		// has been flipped.
		if (r.again) {
			continue;
		}
		// Stopped for some other reason. A wrong guess can be that reason without the name saying
		// so -- a type read where an opaque descriptor stood adds a substitution, and every
		// back-reference after it then names the wrong thing -- so the readings of the unusable
		// references read before the stop are counted through, in binary, until one reads.
		uint32_t below = t->guesses >= 32 ? 0xFFFFFFFFu : (1u << t->guesses) - 1;
		uint32_t next = (t->type_guesses & below) + 1;
		if (!t->guesses || (next & ~below)) {
			break;
		}
		t->type_guesses = (t->type_guesses & ~below) | next;
	}
	// The first reading's reason, which is the one about the name rather than about a guess.
	t->why = first_why ? first_why : "the unusable references' readings did not settle";
	t->stopped = first_stopped;
	t->operator_at = first_operator;
	return 0;
}

// What may stand in for argument `index` of generic depth `depth` of what `descriptor` describes
// -- a type descriptor, or an opaque one when `opaque` -- as a type descriptor to refer to, or NULL.
typedef const void *(*mt_neutral)(const void *descriptor, int opaque, unsigned depth,
                                  unsigned index, void *context);

// One argument a rewrite replaced.
struct mt_replaced {
	const void *descriptor;  // whose argument it was
	unsigned depth, index;
	const void *with;
};

// Distinct descriptors a rewrite refers to, each through one slot however often it is named; and
// how many references the written name can hold, every back-reference being spelled out.
#define MT_MAX_SLOTS 1024
#define MT_MAX_WRITTEN_REFS 16384

struct mt_writer {
	const struct mt_tree *t;
	char *out;
	size_t size, used;
	uint32_t ref_at[MT_MAX_WRITTEN_REFS];  // where each reference's offset goes
	uint16_t ref_slot[MT_MAX_WRITTEN_REFS];
	int written_refs;
	const void *slot_to[MT_MAX_SLOTS];
	size_t slot_at[MT_MAX_SLOTS];  // after mt_write: each slot's place in the output
	int refs;                      // how many slots
	mt_neutral neutral;
	void *context;
	int8_t broken[MT_MAX_NODES], fixable[MT_MAX_NODES];
	struct mt_replaced replaced[MT_MAX_REPLACED];
	int nreplaced;
	int failed;
};

static inline int mt_child(const struct mt_tree *t, int n, int i) {
	return t->children[t->node[n].first + i];
}

static inline int mt_broken(struct mt_writer *w, int n) {
	if (w->broken[n] >= 0) {
		return w->broken[n];
	}
	const struct mt_node *nd = &w->t->node[n];
	int broken = nd->kind == MT_REFERENCE && (nd->flags & MT_UNUSABLE);
	for (int i = 0; i < nd->count && !broken; i++) {
		int c = mt_child(w->t, n, i);
		broken = c >= 0 && mt_broken(w, c);
	}
	return w->broken[n] = (int8_t)broken;
}

// What replaces argument `arg` of the bound generic or opaque type `n`, or NULL to keep it.
static inline const void *mt_replacement(struct mt_writer *w, int n, int arg, unsigned *depth,
                                         unsigned *index);

// Whether every unusable reference under `n` sits inside an argument that can be replaced -- the
// innermost one that can, so that as much of the type as possible is kept.
static inline int mt_fixable(struct mt_writer *w, int n) {
	if (!mt_broken(w, n)) {
		return 1;
	}
	if (w->fixable[n] >= 0) {
		return w->fixable[n];
	}
	const struct mt_node *nd = &w->t->node[n];
	int fixable = 1;
	if (nd->kind == MT_BOUND || nd->kind == MT_OPAQUE) {
		fixable = !mt_broken(w, mt_child(w->t, n, 0));
		for (int a = 1; fixable && a < nd->count; a++) {
			unsigned depth, index;
			int c = mt_child(w->t, n, a);
			fixable = !mt_broken(w, c) || mt_fixable(w, c) ||
			          mt_replacement(w, n, a, &depth, &index) != NULL;
		}
	} else if (nd->kind == MT_TUPLE || nd->kind == MT_OPTIONAL || nd->kind == MT_NOMINAL ||
	           nd->kind == MT_PACK || nd->kind == MT_EXPANSION || nd->kind == MT_DEPENDENT) {
		for (int i = 0; fixable && i < nd->count; i++) {
			int c = mt_child(w->t, n, i);
			fixable = c < 0 || mt_fixable(w, c);
		}
	} else {
		fixable = 0;
	}
	return w->fixable[n] = (int8_t)fixable;
}

static inline const void *mt_replacement(struct mt_writer *w, int n, int arg, unsigned *depth,
                                         unsigned *index) {
	const struct mt_node *nd = &w->t->node[n];
	const struct mt_node *head = &w->t->node[mt_child(w->t, n, 0)];
	if (head->kind != MT_REFERENCE || (head->flags & MT_UNUSABLE) || !head->target) {
		return NULL;
	}
	// Which list the argument is in is its generic depth, and its place in that list its index.
	unsigned k = (unsigned)arg - 1;
	unsigned level = 0;
	while (level < nd->levels && k >= nd->level_size[level]) {
		k -= nd->level_size[level++];
	}
	if (level >= nd->levels) {
		return NULL;
	}
	*depth = level;
	*index = k;
	return w->neutral(head->target, nd->kind == MT_OPAQUE, level, k, w->context);
}

static inline void mt_put(struct mt_writer *w, const char *text, size_t size) {
	if (w->used + size > w->size) {
		w->failed = 1;
		return;
	}
	memcpy(w->out + w->used, text, size);
	w->used += size;
}

// Every reference is written indirect, through a slot after the text: the buffer is nowhere near
// the image the descriptor is in, and a slot holds a whole pointer.
static inline void mt_put_reference(struct mt_writer *w, const void *target) {
	int slot = 0;
	while (slot < w->refs && w->slot_to[slot] != target) {
		slot++;
	}
	if (!target || w->written_refs >= MT_MAX_WRITTEN_REFS ||
	    (slot == w->refs && w->refs >= MT_MAX_SLOTS) || w->used + 1 > 0xFFFFFFFFu) {
		w->failed = 1;
		return;
	}
	if (slot == w->refs) {
		w->slot_to[w->refs++] = target;
	}
	char marker[MT_SYMBOLIC_SIZE] = {MT_CONTEXT_INDIRECT, 0, 0, 0, 0};
	w->ref_at[w->written_refs] = (uint32_t)(w->used + 1);
	w->ref_slot[w->written_refs++] = (uint16_t)slot;
	mt_put(w, marker, sizeof(marker));
}

static inline void mt_write_node(struct mt_writer *w, int n);

static inline void mt_write_generic(struct mt_writer *w, int n) {
	const struct mt_node *nd = &w->t->node[n];
	mt_write_node(w, mt_child(w->t, n, 0));
	mt_put(w, "y", 1);
	int a = 1;
	for (unsigned l = 0; l < nd->levels; l++) {
		if (l) {
			mt_put(w, "_", 1);
		}
		for (unsigned k = 0; k < nd->level_size[l]; k++, a++) {
			int c = mt_child(w->t, n, a);
			unsigned depth, index;
			const void *with;
			if (!mt_broken(w, c) || mt_fixable(w, c) ||
			    !(with = mt_replacement(w, n, a, &depth, &index))) {
				mt_write_node(w, c);
				continue;
			}
			mt_put_reference(w, with);
			int seen = 0;
			for (int i = 0; i < w->nreplaced; i++) {
				const struct mt_replaced *p = &w->replaced[i];
				seen |= p->descriptor == w->t->node[mt_child(w->t, n, 0)].target &&
				        p->depth == depth && p->index == index;
			}
			if (!seen && w->nreplaced < MT_MAX_REPLACED) {
				w->replaced[w->nreplaced++] = (struct mt_replaced){
				    w->t->node[mt_child(w->t, n, 0)].target, depth, index, with};
			} else if (!seen) {
				w->failed = 1;
			}
		}
	}
	if (nd->kind == MT_BOUND) {
		mt_put(w, "G", 1);
	} else {
		mt_put(w, "Qo", 2);
		mt_put(w, w->t->spelling + nd->spelling, nd->spelled);
	}
}

static inline void mt_write_node(struct mt_writer *w, int n) {
	const struct mt_node *nd = &w->t->node[n];
	if (w->failed) {
		return;
	}
	switch (nd->kind) {
	case MT_REFERENCE:
		if (nd->flags & MT_UNUSABLE) {
			w->failed = 1;
			return;
		}
		mt_put_reference(w, nd->target);
		return;
	case MT_LEAF:
	case MT_IDENTIFIER:
		mt_put(w, w->t->spelling + nd->spelling, nd->spelled);
		return;
	case MT_NOMINAL: {
		char letter = (char)nd->letter;
		mt_write_node(w, mt_child(w->t, n, 0));
		mt_write_node(w, mt_child(w->t, n, 1));
		mt_put(w, &letter, 1);
		return;
	}
	case MT_BOUND:
	case MT_OPAQUE:
		mt_write_generic(w, n);
		return;
	case MT_TUPLE:
		if (!nd->count) {
			mt_put(w, "yt", 2);
			return;
		}
		for (int i = 0; i < nd->count; i += 2) {
			mt_write_node(w, mt_child(w->t, n, i));
			if (mt_child(w->t, n, i + 1) >= 0) {
				mt_write_node(w, mt_child(w->t, n, i + 1));
			}
			if (!i) {
				mt_put(w, "_", 1);
			}
		}
		mt_put(w, "t", 1);
		return;
	case MT_OPTIONAL:
		mt_write_node(w, mt_child(w->t, n, 0));
		mt_put(w, "Sg", 2);
		return;
	case MT_PACK:
		if (!nd->count) {
			mt_put(w, "y", 1);
		}
		for (int i = 0; i < nd->count; i++) {
			mt_write_node(w, mt_child(w->t, n, i));
			if (!i) {
				mt_put(w, "_", 1);
			}
		}
		mt_put(w, "QP", 2);
		return;
	case MT_EXPANSION:
		mt_write_node(w, mt_child(w->t, n, 0));
		mt_write_node(w, mt_child(w->t, n, 1));
		mt_put(w, "Qp", 2);
		return;
	case MT_DEPENDENT:
		// Always with its base written before it, which Qx reads for any of the three.
		mt_write_node(w, mt_child(w->t, n, 0));
		mt_write_node(w, mt_child(w->t, n, 1));
		if (mt_child(w->t, n, 2) >= 0) {
			mt_write_node(w, mt_child(w->t, n, 2));
		}
		mt_put(w, "Qx", 2);
		return;
	default:
		w->failed = 1;
	}
}

// Writes the tree into `out`: the text, a nul, then at the next 8-byte boundary one pointer-sized
// slot per reference holding its descriptor, each reference's offset leading to its own slot.
// Arguments holding a reference the resolver turns down are replaced as `neutral` says, and no
// retroactive conformance is written, wherever one was read. Answers the text's length, or 0 if
// the name cannot be written whole -- a broken part no argument encloses, or not enough room. On
// success w->replaced lists what was replaced, and the slots are at w->slot_at, for a caller that
// has to sign what they hold.
static inline size_t mt_write(struct mt_writer *w, const struct mt_tree *t, char *out,
                              size_t size, mt_neutral neutral, void *context) {
	w->t = t;
	w->out = out;
	w->size = size;
	w->used = 0;
	w->refs = 0;
	w->written_refs = 0;
	w->neutral = neutral;
	w->context = context;
	w->nreplaced = 0;
	w->failed = 0;
	memset(w->broken, -1, sizeof(w->broken));
	memset(w->fixable, -1, sizeof(w->fixable));
	if (t->root < 0 || !mt_fixable(w, t->root)) {
		return 0;
	}
	mt_write_node(w, t->root);
	if (w->failed) {
		return 0;
	}
	size_t text = w->used;
	size_t slots = (text + 1 + 7) & ~(size_t)7;
	if (slots + (size_t)w->refs * sizeof(void *) > size) {
		return 0;
	}
	memset(out + text, 0, slots - text);
	for (int i = 0; i < w->refs; i++) {
		w->slot_at[i] = slots + (size_t)i * sizeof(void *);
		memcpy(out + w->slot_at[i], &w->slot_to[i], sizeof(void *));
	}
	for (int i = 0; i < w->written_refs; i++) {
		int32_t delta = (int32_t)((ptrdiff_t)w->slot_at[w->ref_slot[i]] - (ptrdiff_t)w->ref_at[i]);
		memcpy(out + w->ref_at[i], &delta, sizeof(delta));
	}
	return text;
}

#endif

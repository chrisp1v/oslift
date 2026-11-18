// A mangled name this OS's demangler cannot parse, rewritten into one it can.
//
// Swift 6 added a symbolic-reference marker for an Objective-C protocol existential that iOS 17's
// Swift 5.9 has no case for, and an unhandled marker is not a degraded parse: the whole name fails
// and the lookup answers with no metadata. The repair is that the record the reference points at
// carries the fully spelled type in text (`So8NSCoding_p`), which this OS resolves to exactly the
// metadata the newer mangling means, so the reference is replaced by that spelling.
//
// A reference the runtime did parse is preserved by target rather than by offset, because moving
// a name moves every offset in it: each becomes an indirect reference through a pointer slot in
// this buffer, which is always within reach where a direct offset to the image might not be.
//
// And a name holding a reference this OS's resolver turns down -- a layer's zero record, an empty
// slot -- is answered, where it can be, with EmptyView or EmptyModifier in place of the argument
// that holds it; and a name Swift 6 spelled a pack's or an opaque type's conformance into (HX, HO,
// operators 17.0's demangler stops at) is answered with itself less its retroactive conformances,
// which the runtime never reads. Both run inside the runtime, as its own override of
// swift_getTypeByMangledName; see the end of this file. A lookup that still fails is reported with
// why: each requirement of the generic type it forms put to the runtime, or why they are not.
#include <dlfcn.h>
#include <mach/mach.h>
#include <pthread.h>
#if __has_feature(ptrauth_calls)
#include <ptrauth.h>
#endif
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// A symbolic reference: a marker byte in this range, then a 32-bit offset from its own position.
#define SYMBOLIC_FIRST 0x01
#define SYMBOLIC_LAST 0x17
#define SYMBOLIC_SIZE 5

// Where a record that stands for a spelled-out type keeps the spelling, as a relative pointer.
#define CARRIED_TYPE_OFFSET 4

// An existential's mangling ends in this, and the enclosing name supplies its own copy -- so the
// carried spelling contributes everything up to it.
#define EXISTENTIAL_SUFFIX "_p"

// Kinds that reach a context descriptor, which is what can be preserved indirectly.
#define SYMBOLIC_CONTEXT_DIRECT 0x01
#define SYMBOLIC_CONTEXT_INDIRECT 0x02

// `Qo` names one of an opaque type's underlying types, with its index after it, and the reference
// in front of it names the descriptor that lists them.
#define OPAQUE_OPERATOR "Qo"

// What an opaque type whose descriptor this OS does not have is answered with. The branch that
// would use such a `some View` is behind an availability check against a newer OS and cannot run,
// so the answer only has to be formable, empty and conforming to the protocol the position
// expects. No value of it is ever made, and the enclosing body type's layout is computed at run
// time from its parts, so the wrong size stays consistent with itself within this process.
#define OPAQUE_SUBSTITUTE "7SwiftUI9EmptyViewV"

#define MAX_NAME 4096
#define MAX_REFERENCES 64
#define CACHE_SIZE 64

#include "mangled_tree.h"
#include "oslift_shim.h"

static int read_bytes(const void *at, void *into, size_t size) {
	mach_vm_size_t got = 0;
	return at && vm_read_overwrite(mach_task_self(), (vm_address_t)at, size, (vm_address_t)into,
	                               (vm_size_t *)&got) == KERN_SUCCESS &&
	       got == size;
}

static const void *read_pointer(const void *at) {
	uintptr_t value = 0;
	if (((uintptr_t)at & 7) || !read_bytes(at, &value, sizeof(value))) {
		return NULL;
	}
	return (const void *)value;
}

static const void *read_relative(const void *at) {
	int32_t delta = 0;
	if (((uintptr_t)at & 3) || !read_bytes(at, &delta, sizeof(delta)) || !delta) {
		return NULL;
	}
	return (const char *)at + delta;
}

// The text a record carries, if it carries any: printable, terminated, and spelling an
// existential, which is the only shape the enclosing name was built around.
static size_t carried_type(const void *target, char *out, size_t size) {
	const char *text = read_relative((const char *)target + CARRIED_TYPE_OFFSET);
	if (!text) {
		return 0;
	}
	for (size_t i = 0; i + 1 < size; i++) {
		char c;
		if (!read_bytes(text + i, &c, 1)) {
			return 0;
		}
		if (!c) {
			out[i] = '\0';
			size_t suffix = strlen(EXISTENTIAL_SUFFIX);
			if (i <= suffix || memcmp(out + i - suffix, EXISTENTIAL_SUFFIX, suffix) != 0) {
				return 0;
			}
			out[i - suffix] = '\0';
			return i - suffix;
		}
		if ((unsigned char)c < 0x20 || (unsigned char)c >= 0x7F) {
			return 0;
		}
		out[i] = c;
	}
	return 0;
}

// How many bytes of `Qo` and its index follow a reference, or 0 if it is not followed by one. An
// index is mangled as the digits of one less than it, then an underscore, so the first is just an
// underscore; both forms are accepted because what matters is where the run ends.
static size_t opaque_run(const char *name, size_t length, size_t after) {
	size_t operator_length = sizeof(OPAQUE_OPERATOR) - 1;
	if (after + operator_length > length ||
	    memcmp(name + after, OPAQUE_OPERATOR, operator_length) != 0) {
		return 0;
	}
	size_t i = after + operator_length;
	while (i < length && name[i] >= '0' && name[i] <= '9') {
		i++;
	}
	if (i < length && name[i] == '_') {
		i++;
	}
	return i - after;
}

static const void *reference_target(const uint8_t *marker) {
	int32_t delta;
	memcpy(&delta, marker + 1, sizeof(delta));
	if (!delta) {
		return NULL;
	}
	const void *at = (const char *)(marker + 1) + delta;
	return *marker == SYMBOLIC_CONTEXT_INDIRECT ? read_pointer(at) : at;
}

// Whether this name carries a reference of a kind this OS's demangler has no case for, which the
// record it points at identifies by carrying a spelled-out type.
//
// Such a name has to be rewritten before the runtime is asked, not after it fails, because it does
// not always fail. With the reference in a second generic argument the runtime answers with the
// first argument instead: a _DictionaryStorage<String, CAAction> lookup comes back as String. A
// wrong answer is then taken for a good one, where a null one would have been repaired, and the
// caller passes String where a dictionary's metadata belongs.
int oslift_name_needs_rewrite_first(const char *name, size_t length) {
	if (!name) {
		return 0;
	}
	for (size_t i = 0; i + SYMBOLIC_SIZE <= length;) {
		uint8_t c = (uint8_t)name[i];
		if (c < SYMBOLIC_FIRST || c > SYMBOLIC_LAST) {
			i++;
			continue;
		}
		if (c != SYMBOLIC_CONTEXT_DIRECT && c != SYMBOLIC_CONTEXT_INDIRECT) {
			char spelling[256];
			const void *target = reference_target((const uint8_t *)name + i);
			if (target && carried_type(target, spelling, sizeof(spelling))) {
				return 1;
			}
		}
		i += SYMBOLIC_SIZE;
	}
	return 0;
}

// Whether any reference in this name resolves to nothing, and through which slot. This has to be
// asked before the name is handed to the runtime: the runtime's resolver calls fatalError on such
// a name rather than answering null, so there would be nothing left to substitute into.
int oslift_name_has_unresolvable_reference(const char *name, size_t length,
                                           const void **slot_out) {
	if (!name) {
		return 0;
	}
	for (size_t i = 0; i + SYMBOLIC_SIZE <= length;) {
		uint8_t c = (uint8_t)name[i];
		if (c < SYMBOLIC_FIRST || c > SYMBOLIC_LAST) {
			i++;
			continue;
		}
		int32_t delta;
		memcpy(&delta, name + i + 1, sizeof(delta));
		const void *at = delta ? (const char *)(name + i + 1) + delta : NULL;
		if (!at) {
			*slot_out = NULL;
			return 1;
		}
		if (c == SYMBOLIC_CONTEXT_INDIRECT && !read_pointer(at)) {
			*slot_out = at;
			return 1;
		}
		i += SYMBOLIC_SIZE;
	}
	return 0;
}

// Said once per slot, by address: what the slot was supposed to bind is not knowable here, since
// the fixup chain that named it was overwritten when it was bound, but an image offset is enough
// for tools/diagnose.py to name it from the binary afterwards.
void oslift_report_unresolvable(const void *slot, const char *name) {
	static const void *seen[CACHE_SIZE];
	static int seen_used;
	static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
	pthread_mutex_lock(&lock);
	int fresh = 1;
	for (int i = 0; i < seen_used; i++) {
		if (seen[i] == slot) {
			fresh = 0;
			break;
		}
	}
	if (fresh && seen_used < CACHE_SIZE) {
		seen[seen_used++] = slot;
	}
	pthread_mutex_unlock(&lock);
	if (!fresh) {
		return;
	}
	char where[160], from[160];
	oslift_describe_address((uint64_t)(uintptr_t)slot, where, sizeof(where));
	oslift_describe_address((uint64_t)(uintptr_t)name, from, sizeof(from));
	fprintf(stderr, "[oslift] a name referred to a descriptor through an empty slot at %s, which "
	                "the runtime would have aborted on; answering with no type instead "
	                "[name at %s]\n", where, from);
	fflush(stderr);
}

struct cached {
	const char *name;
	size_t length;
	const char *rewritten;
	size_t rewritten_length;
};

static struct cached cache[CACHE_SIZE];
static int cache_used;
static pthread_mutex_t cache_lock = PTHREAD_MUTEX_INITIALIZER;

// Rewrites `name`, or returns NULL when there is nothing here it can repair. Called once the
// runtime has failed on the name as it stands, or ahead of asking it at all when the name carries
// a reference it has no case for.
const char *oslift_rewrite_for_this_demangler(const char *name, size_t length,
                                              size_t *out_length) {
	if (!name || !length || length > MAX_NAME) {
		return NULL;
	}

	pthread_mutex_lock(&cache_lock);
	for (int i = 0; i < cache_used; i++) {
		if (cache[i].name == name && cache[i].length == length) {
			const char *hit = cache[i].rewritten;
			*out_length = cache[i].rewritten_length;
			pthread_mutex_unlock(&cache_lock);
			return hit;
		}
	}
	pthread_mutex_unlock(&cache_lock);

	// What each reference becomes, worked out before anything is written: spelled out in text by
	// what it points at, answered with a substitute because what it points at is not there, or
	// preserved by target. Anything else means this name cannot be moved.
	char carried[MAX_REFERENCES][256];
	size_t carried_length[MAX_REFERENCES];
	size_t consume[MAX_REFERENCES];
	const void *keep[MAX_REFERENCES];
	int references = 0, rewritable = 0;
	size_t extra = 0;
	for (size_t i = 0; i + SYMBOLIC_SIZE <= length;) {
		uint8_t c = (uint8_t)name[i];
		if (c < SYMBOLIC_FIRST || c > SYMBOLIC_LAST) {
			i++;
			continue;
		}
		if (references >= MAX_REFERENCES) {
			return NULL;
		}
		const void *target = reference_target((const uint8_t *)name + i);
		size_t opaque = opaque_run(name, length, i + SYMBOLIC_SIZE);
		consume[references] = SYMBOLIC_SIZE;
		carried_length[references] = target ? carried_type(target, carried[references],
		                                                   sizeof(carried[references]))
		                                    : 0;
		if (carried_length[references]) {
			rewritable++;
		} else if (!target && opaque) {
			// An opaque type whose descriptor is not here. The reference and the operator that
			// indexes it stand for one type together, so they are replaced together.
			memcpy(carried[references], OPAQUE_SUBSTITUTE, sizeof(OPAQUE_SUBSTITUTE));
			carried_length[references] = sizeof(OPAQUE_SUBSTITUTE) - 1;
			consume[references] = SYMBOLIC_SIZE + opaque;
			rewritable++;
		} else if (target && (c == SYMBOLIC_CONTEXT_DIRECT || c == SYMBOLIC_CONTEXT_INDIRECT)) {
			keep[references] = target;
			extra += sizeof(uintptr_t) + 8;
		} else {
			// Neither spelled out nor a context descriptor, so it cannot be moved -- and moving
			// the name is what a rewrite is.
			return NULL;
		}
		extra += carried_length[references];
		i += consume[references];
		references++;
	}
	if (!rewritable) {
		return NULL;
	}

	char *buf = malloc(length + extra + 16);
	if (!buf) {
		return NULL;
	}
	// Each preserved reference needs its offset patched once its slot has been placed, which can
	// only happen after the text is complete.
	size_t patch_at[MAX_REFERENCES];
	const void *patch_to[MAX_REFERENCES];
	int patches = 0, seen = 0;
	size_t used = 0;
	for (size_t i = 0; i < length;) {
		uint8_t c = (uint8_t)name[i];
		if (c < SYMBOLIC_FIRST || c > SYMBOLIC_LAST || i + SYMBOLIC_SIZE > length) {
			buf[used++] = name[i++];
			continue;
		}
		if (carried_length[seen]) {
			memcpy(buf + used, carried[seen], carried_length[seen]);
			used += carried_length[seen];
		} else {
			buf[used++] = SYMBOLIC_CONTEXT_INDIRECT;
			patch_at[patches] = used;
			patch_to[patches] = keep[seen];
			patches++;
			memset(buf + used, 0, sizeof(int32_t));
			used += sizeof(int32_t);
		}
		i += consume[seen];
		seen++;
	}
	size_t text_length = used;
	buf[used] = '\0';

	// The slots go after the text, aligned, and each offset is written relative to its own
	// position -- which is how the demangler will read it.
	size_t slots = (used + 1 + 7) & ~(size_t)7;
	for (int i = 0; i < patches; i++) {
		uintptr_t value = (uintptr_t)patch_to[i];
		memcpy(buf + slots, &value, sizeof(value));
		int32_t delta = (int32_t)((ptrdiff_t)slots - (ptrdiff_t)patch_at[i]);
		memcpy(buf + patch_at[i], &delta, sizeof(delta));
		slots += sizeof(value);
	}

	pthread_mutex_lock(&cache_lock);
	if (cache_used < CACHE_SIZE) {
		cache[cache_used].name = name;
		cache[cache_used].length = length;
		cache[cache_used].rewritten = buf;
		cache[cache_used].rewritten_length = text_length;
		cache_used++;
	}
	pthread_mutex_unlock(&cache_lock);

	*out_length = text_length;
	return buf;
}

// A name resolving says nothing about whether it resolved to the right thing, and metadata with
// the wrong layout fails nowhere near here -- a container built on it traps when it computes a
// size. So the answer is named and measured, not just counted.
#define VALUE_WITNESS_SIZE_INDEX 8

static void describe_resolved(const void *type) {
	if (!oslift_address_is_readable((uint64_t)type - sizeof(void *))) {
		fputs(" -> metadata that cannot be read", stderr);
		return;
	}
	// Read without authenticating: a value witness pointer is signed, so a raw load of a real one
	// is not an address at all. Unreadable here means the metadata is genuinely formed, and
	// readable means it is not -- which is the opposite of what it looks like.
	const size_t *witnesses = ((const size_t *const *)type)[-1];
	if (!oslift_address_is_readable((uint64_t)(witnesses + VALUE_WITNESS_SIZE_INDEX))) {
		fprintf(stderr, " -> metadata whose value witness table is signed (%p)",
		        (const void *)witnesses);
		return;
	}
	TypeNamePair named = swift_getTypeName(type, true);
	fprintf(stderr, " -> %.*s, value witnesses unsigned at %p (%zu bytes)", (int)named.length,
	        named.data ? named.data : "", (const void *)witnesses,
	        witnesses[VALUE_WITNESS_SIZE_INDEX]);
}

// A symbolic reference starts with a control byte, so printing a name raw makes one that begins
// with a reference look like an empty string.
static void put_name(const char *name, size_t length) {
	for (size_t i = 0; i < length; i++) {
		unsigned char c = (unsigned char)name[i];
		if (c >= 0x20 && c < 0x7f) {
			fputc(c, stderr);
		} else {
			fprintf(stderr, "\\x%02x", c);
		}
	}
}

void oslift_report_rewrite(const char *original, size_t original_length, const char *rewritten,
                           size_t length, const void *resolved) {
	static const char *seen[CACHE_SIZE];
	static int seen_used;
	static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
	pthread_mutex_lock(&lock);
	int fresh = 1;
	for (int i = 0; i < seen_used; i++) {
		if (seen[i] == rewritten) {
			fresh = 0;
			break;
		}
	}
	if (fresh && seen_used < CACHE_SIZE) {
		seen[seen_used++] = rewritten;
	}
	pthread_mutex_unlock(&lock);
	if (!fresh) {
		return;
	}
	fputs("[oslift] a name this demangler cannot parse, ", stderr);
	put_name(original, original_length);
	fputs(", was rewritten to ", stderr);
	put_name(rewritten, length);
	fprintf(stderr, ", which %s", resolved ? "resolved" : "did not resolve either");
	if (resolved) {
		describe_resolved(resolved);
	}
	fputc('\n', stderr);
	fflush(stderr);
}

// What follows answers a name holding a reference this OS's resolver turns down.
//
// ResolveAsSymbolicReference -- read in 15.0's and 17.0's disassembly -- takes a context reference
// to a protocol, an opaque type, or anything whose kind has bit 4 set, which is every type; any
// other kind it turns down, a zero record's kind 0 among them, and the demangler stops there. With
// swift_witness_scan.h's demangle fix that fails the lookup; without it the lookup answers with the
// last type read -- Swift.Int, for a view holding a zero record where the opaque result of iOS 18's
// TabContent.badge(_:) belongs.
//
// Failing honestly still takes the whole type down, and a view type is a tree of which this OS
// cannot form one leaf. So where the reference sits inside an argument whose generic parameter has
// to be a View, and nothing else, the argument is answered with EmptyView, and with EmptyModifier
// for a ViewModifier: the layer already uses both as neutral witnesses for a stand-in's
// conformances. That spot of the screen is empty instead of the app being gone. The innermost such
// argument is the one replaced, so as much of the type as can be formed is kept.
//
// And a name Swift 6 spelled a pack's or an opaque type's conformance into (HX, HO) is answered
// with the same name without its retroactive conformances, which is the same type to any runtime:
// the Claude app's QueryPackCursor<AnthropicTagged<Message, String>, StoredStopPayload?> -- a
// sharing-grdb cursor over a parameter pack, one of whose elements conforms to QueryRepresentable
// in the app's own ClaudeModels -- failed at the HX and the app faulted on the null.
#define CONTEXT_KIND_MASK 0x1Fu
#define CONTEXT_KIND_PROTOCOL 3u
#define CONTEXT_KIND_OPAQUE 4u
#define CONTEXT_KIND_TYPE_BIT 0x10u
#define CONTEXT_KIND_STRUCT 17u
#define CONTEXT_KIND_ENUM 18u
#define CONTEXT_IS_GENERIC 0x80u

static enum mt_ref resolver_takes(uint32_t flags) {
	uint32_t kind = flags & CONTEXT_KIND_MASK;
	if (kind == CONTEXT_KIND_PROTOCOL) {
		return MT_REF_PROTOCOL;
	}
	if (kind == CONTEXT_KIND_OPAQUE) {
		return MT_REF_OPAQUE;
	}
	return (kind & CONTEXT_KIND_TYPE_BIT) ? MT_REF_TYPE : MT_REF_UNUSABLE;
}

// An indirect reference's slot holds a pointer an arm64e process signs: the resolver authenticates
// it with the DA key and this discriminator blended with the slot's address.
#define INDIRECT_REFERENCE_DISCRIMINATOR 0xae86

static const void *slot_value(const void *value) {
#if __has_feature(ptrauth_calls)
	return ptrauth_strip(value, ptrauth_key_asda);
#else
	return value;
#endif
}

// Whether this name holds what this OS's runtime cannot take as it stands: a context reference
// leading somewhere the resolver turns down, or the conformance operators Swift 6 added, HX for a
// pack's and HO for an opaque type's, which this OS's demangler has no case for -- it stops at the
// H, and the whole name fails. They only ever stand in a retroactive conformance, which
// mangled_tree.h reads and leaves out; the scan for them (mt_newer_at) can be wrong about an
// identifier's text, so a match is only a reason to read the name. Every lookup in the process asks
// this, so the words are read directly rather than through vm_read: they are the words the
// resolver loads itself as soon as the demangler reaches the reference.
static int name_refused(const char *name, size_t length) {
	int seen_hd = 0;
	for (size_t i = 0; i < length;) {
		uint8_t c = (uint8_t)name[i];
		if (c < SYMBOLIC_FIRST || c > SYMBOLIC_LAST || i + SYMBOLIC_SIZE > length) {
			if (mt_newer_at(name, length, i, &seen_hd)) {
				return 1;
			}
			i++;
			continue;
		}
		if (c == SYMBOLIC_CONTEXT_DIRECT || c == SYMBOLIC_CONTEXT_INDIRECT) {
			int32_t delta;
			memcpy(&delta, name + i + 1, sizeof(delta));
			const void *at = delta ? name + i + 1 + delta : NULL;
			if (at && c == SYMBOLIC_CONTEXT_INDIRECT) {
				at = slot_value(*(const void *const *)at);
			}
			if (!at || resolver_takes(*(const uint32_t *)at) == MT_REF_UNUSABLE) {
				return 1;
			}
		}
		i += SYMBOLIC_SIZE;
	}
	return 0;
}

// The descriptor a context reference leads to, read the careful way: this is the path that runs
// once something is already known to be wrong.
static const void *context_target(const uint8_t *marker) {
	int32_t delta;
	memcpy(&delta, marker + 1, sizeof(delta));
	if (!delta) {
		return NULL;
	}
	const void *at = (const char *)(marker + 1) + delta;
	return *marker == SYMBOLIC_CONTEXT_INDIRECT ? slot_value(read_pointer(at)) : at;
}

static enum mt_ref classify_reference(const uint8_t *marker, const void **target, void *context) {
	(void)context;
	uint32_t flags;
	*target = context_target(marker);
	if (!*target || !read_bytes(*target, &flags, sizeof(flags))) {
		return MT_REF_UNUSABLE;
	}
	return resolver_takes(flags);
}

// The protocols that make an argument replaceable, and what replaces it. Looked up again on the
// path that needs them while still missing, for a process that loads SwiftUI after this did.
static const void *view_protocol, *view_modifier_protocol, *empty_view, *empty_modifier;

static void find_neutral_types(void) {
	if (view_protocol && empty_view && view_modifier_protocol && empty_modifier) {
		return;
	}
	view_protocol = dlsym(RTLD_DEFAULT, "$s7SwiftUI4ViewMp");
	view_modifier_protocol = dlsym(RTLD_DEFAULT, "$s7SwiftUI12ViewModifierMp");
	empty_view = dlsym(RTLD_DEFAULT, "$s7SwiftUI9EmptyViewVMn");
	empty_modifier = dlsym(RTLD_DEFAULT, "$s7SwiftUI13EmptyModifierVMn");
}

__attribute__((constructor)) static void oslift_find_neutral_types(void) {
	find_neutral_types();
}

// Where a generic signature sits in a descriptor: a struct's or enum's fixed fields take 28 bytes,
// then an instantiation cache and a default pattern come before the header; an opaque type's
// header follows its flags and parent. The header counts parameters, then requirements; the
// parameters take a byte each, and the requirements, 12 bytes each, start at the next 4-byte
// boundary.
#define TYPE_GENERIC_HEADER 36
#define OPAQUE_GENERIC_HEADER 8
#define GENERIC_HEADER_SIZE 8
#define REQUIREMENT_SIZE 12
// A requirement's flags: its kind in the low five bits, Protocol being 0, and whether it is about
// a pack. Its protocol is a relative pointer whose low bit says it leads to a pointer and whose
// next bit says the protocol is an Objective-C one.
#define REQUIREMENT_KIND_MASK 0x1Fu
#define REQUIREMENT_KIND_PROTOCOL 0u
#define REQUIREMENT_IS_PACK 0x20u
#define PROTOCOL_INDIRECT 1
#define PROTOCOL_OBJC 2
#define MAX_PARAMETER_SPELLING 32

static void index_spelling(unsigned n, char *out, size_t size) {
	if (n) {
		snprintf(out, size, "%u_", n - 1);
	} else {
		snprintf(out, size, "_");
	}
}

// How a requirement names generic parameter (depth, index): x for the first, q_, q0_ and on for
// the rest at depth 0, qd__ and on deeper -- an index being `_` for 0 and n-1 then `_` above it.
static void parameter_spelling(unsigned depth, unsigned index, char *out, size_t size) {
	char a[16], b[16];
	if (!depth && !index) {
		snprintf(out, size, "x");
	} else if (!depth) {
		index_spelling(index - 1, a, sizeof(a));
		snprintf(out, size, "q%s", a);
	} else {
		index_spelling(depth - 1, a, sizeof(a));
		index_spelling(index, b, sizeof(b));
		snprintf(out, size, "qd%s%s", a, b);
	}
}

// A requirement whose subject is a plain parameter is spelled only with these; one about a
// parameter's associated type is not.
static int plain_parameter(const char *s) {
	if (!strcmp(s, "x")) {
		return 1;
	}
	if (s[0] != 'q') {
		return 0;
	}
	for (s++; *s; s++) {
		if (*s != 'd' && *s != '_' && (*s < '0' || *s > '9')) {
			return 0;
		}
	}
	return 1;
}

static int read_text(const void *at, char *out, size_t size) {
	for (size_t i = 0; i < size; i++) {
		if (!read_bytes((const char *)at + i, out + i, 1)) {
			return 0;
		}
		if (!out[i]) {
			return 1;
		}
		if ((unsigned char)out[i] < 0x20 || (unsigned char)out[i] >= 0x7F) {
			return 0;
		}
	}
	return 0;
}

// What may stand in for argument (depth, index) of the type or opaque type `descriptor` describes:
// EmptyView where that parameter's one requirement is View, EmptyModifier where it is
// ViewModifier, and nothing where it has any other requirement or none -- nor anywhere in a type
// that constrains an associated type of a parameter, which a replaced argument would have to
// satisfy too and which a flat list of requirements cannot check.
static const void *neutral_argument(const void *descriptor, int opaque, unsigned depth,
                                    unsigned index, void *context) {
	(void)context;
	find_neutral_types();
	uint32_t flags;
	if (!read_bytes(descriptor, &flags, sizeof(flags)) || !(flags & CONTEXT_IS_GENERIC)) {
		return NULL;
	}
	uint32_t kind = flags & CONTEXT_KIND_MASK;
	size_t header;
	if (opaque && kind == CONTEXT_KIND_OPAQUE) {
		header = OPAQUE_GENERIC_HEADER;
	} else if (!opaque && (kind == CONTEXT_KIND_STRUCT || kind == CONTEXT_KIND_ENUM)) {
		header = TYPE_GENERIC_HEADER;
	} else {
		return NULL;
	}
	uint16_t counts[4];
	if (!read_bytes((const char *)descriptor + header, counts, sizeof(counts))) {
		return NULL;
	}
	const char *requirements = (const char *)descriptor + header + GENERIC_HEADER_SIZE +
	                           ((counts[0] + 3u) & ~3u);
	char wanted[MAX_PARAMETER_SPELLING];
	parameter_spelling(depth, index, wanted, sizeof(wanted));
	const void *protocol = NULL;
	int constraints = 0;
	for (unsigned r = 0; r < counts[1]; r++) {
		const char *req = requirements + r * REQUIREMENT_SIZE;
		int32_t word[3];
		char param[MAX_PARAMETER_SPELLING];
		if (!read_bytes(req, word, sizeof(word)) ||
		    !read_text(req + 4 + word[1], param, sizeof(param)) || !plain_parameter(param)) {
			return NULL;
		}
		if (strcmp(param, wanted) != 0) {
			continue;
		}
		constraints++;
		if (((uint32_t)word[0] & REQUIREMENT_KIND_MASK) != REQUIREMENT_KIND_PROTOCOL ||
		    ((uint32_t)word[0] & REQUIREMENT_IS_PACK) || (word[2] & PROTOCOL_OBJC)) {
			return NULL;
		}
		protocol = req + 8 + (word[2] & ~3);
		if (word[2] & PROTOCOL_INDIRECT) {
			protocol = slot_value(read_pointer(protocol));
		}
	}
	if (constraints != 1 || !protocol) {
		return NULL;
	}
	if (protocol == view_protocol) {
		return empty_view;
	}
	return protocol == view_modifier_protocol ? empty_modifier : NULL;
}

// A type descriptor's name, or where a descriptor of any other kind is.
static void descriptor_label(const void *descriptor, char *out, size_t size) {
	uint32_t words[3];
	char name[96];
	if (read_bytes(descriptor, words, sizeof(words)) && (words[0] & CONTEXT_KIND_TYPE_BIT) &&
	    read_text((const char *)descriptor + 8 + (int32_t)words[2], name, sizeof(name))) {
		snprintf(out, size, "%s", name);
		return;
	}
	oslift_describe_address((uint64_t)(uintptr_t)descriptor, out, size);
}

// The first reference in the name the resolver turns down, said as what it is; 0 if there is none.
static int turned_down_label(const char *name, size_t length, char *out, size_t size) {
	snprintf(out, size, "?");
	for (size_t i = 0; i + SYMBOLIC_SIZE <= length;) {
		uint8_t c = (uint8_t)name[i];
		if (c != SYMBOLIC_CONTEXT_DIRECT && c != SYMBOLIC_CONTEXT_INDIRECT) {
			i += (c >= SYMBOLIC_FIRST && c <= SYMBOLIC_LAST) ? SYMBOLIC_SIZE : 1;
			continue;
		}
		const void *target = NULL;
		if (classify_reference((const uint8_t *)name + i, &target, NULL) == MT_REF_UNUSABLE) {
			uint32_t flags = 0;
			char where[200];
			if (!target) {
				snprintf(out, size, "an empty slot");
			} else {
				read_bytes(target, &flags, sizeof(flags));
				oslift_describe_address((uint64_t)(uintptr_t)target, where, sizeof(where));
				snprintf(out, size, "a context of kind %u at %s", flags & CONTEXT_KIND_MASK,
				         where);
			}
			return 1;
		}
		i += SYMBOLIC_SIZE;
	}
	return 0;
}

// What a read met that this OS's demangler cannot: the operators, and the retroactive
// conformances they stand in.
static void newer_label(unsigned newer, int retroactive, char *out, size_t size) {
	snprintf(out, size, "%s%s%s among its %d retroactive conformance(s), which the runtime does "
	                    "not use",
	         newer & MT_NEWER_PACK ? "a pack's conformance (HX)" : "",
	         (newer & MT_NEWER_PACK) && (newer & MT_NEWER_OPAQUE) ? " and " : "",
	         newer & MT_NEWER_OPAQUE ? "an opaque type's (HO)" : "", retroactive);
}

// Said once per name: what was answered and how, or why it was not. `newer` and `retroactive` are
// what the read met (mt_tree's), 0 where it did not finish.
static void report_neutral(const char *name, size_t length, const struct mt_writer *w,
                           int answered, const char *why, unsigned newer, int retroactive) {
	char text[1024], at[160], ref[300], dropped[256];
	oslift_describe_mangled_name(name, length, text, sizeof(text));
	oslift_describe_address((uint64_t)(uintptr_t)name, at, sizeof(at));
	int turned_down = turned_down_label(name, length, ref, sizeof(ref));
	newer_label(newer, retroactive, dropped, sizeof(dropped));
	// The verdict before the name, which runs to a kilobyte and is easily read with its end cut
	// off.
	if (!turned_down && !newer) {
		fprintf(stderr, "[oslift] a name this OS cannot take is left to fail: %s [name at %s] %s\n",
		        why, at, text);
		fflush(stderr);
		return;
	}
	if (!turned_down) {
		fprintf(stderr, "[oslift] a name this demangler cannot read -- %s -- %s [name at %s] %s\n",
		        dropped, answered ? "is read without them" : why, at, text);
		fflush(stderr);
		return;
	}
	if (!answered) {
		fprintf(stderr, "[oslift] a type this OS cannot form is left to fail: it refers to %s, "
		                "which the runtime turns down, and %s [name at %s] %s\n",
		        ref, why, at, text);
		fflush(stderr);
		return;
	}
	if (!w->nreplaced) {
		fprintf(stderr, "[oslift] a type this OS cannot form is read without its %d retroactive "
		                "conformance(s), which the runtime does not use and where it refers to %s, "
		                "which the runtime turns down [name at %s] %s\n",
		        retroactive, ref, at, text);
		fflush(stderr);
		return;
	}
	char replaced[512];
	size_t used = 0;
	replaced[0] = '\0';
	for (int i = 0; i < w->nreplaced && used < sizeof(replaced); i++) {
		char owner[160];
		descriptor_label(w->replaced[i].descriptor, owner, sizeof(owner));
		int n = snprintf(replaced + used, sizeof(replaced) - used,
		                 "%s%s for argument %u of depth %u of %s", i ? ", " : "",
		                 w->replaced[i].with == empty_view ? "SwiftUI.EmptyView"
		                                                   : "SwiftUI.EmptyModifier",
		                 w->replaced[i].index, w->replaced[i].depth, owner);
		used = n > 0 ? used + (size_t)n : used;
	}
	fprintf(stderr, "[oslift] a type this OS cannot form is answered with %s: it refers to %s, "
	                "which the runtime turns down%s%s [name at %s] %s\n",
	        replaced, ref, newer ? "; and holds " : "", newer ? dropped : "", at, text);
	fflush(stderr);
}

// Room for this many names, answered or not. An answer is a buffer the runtime may still be
// reading on another thread, so none is ever freed, and a name past the last entry is left to fail
// rather than given a new buffer on every lookup.
#define NEUTRAL_CACHE_SIZE 256
// The longest name this reads, and the room its rewrite is written into before it is copied out at
// its own size. Every back-reference is spelled out, so a rewrite runs longer than its name:
// Ice Cubes' root view, 2972 bytes, is 3919 written out, and SwiftUI's longest concrete type
// reference, a Section of nested StaticIfs, more than 16 KB.
#define NEUTRAL_MAX_NAME 16384
#define NEUTRAL_BUFFER 262144

struct neutral_entry {
	const char *name;
	size_t length;
	// The name's bytes: a name built at run time can be another name at the same address later.
	char *copy;
	// NULL for a name this cannot answer, which is worth remembering as much as an answer.
	char *rewritten;
	size_t rewritten_length;
};

static struct neutral_entry neutral_cache[NEUTRAL_CACHE_SIZE];
static int neutral_used;
static pthread_mutex_t neutral_lock = PTHREAD_MUTEX_INITIALIZER;

static const struct neutral_entry *neutral_find(const char *name, size_t length) {
	for (int i = 0; i < neutral_used; i++) {
		const struct neutral_entry *e = &neutral_cache[i];
		if (e->name == name && e->length == length && !memcmp(e->copy, name, length)) {
			return e;
		}
	}
	return NULL;
}

// The name with every argument that holds a reference the resolver turns down answered with a
// neutral type, and every retroactive conformance left out, or 0 where that cannot be done or
// there is nothing to do. Said once per name either way, but for one the scan in name_refused
// took for holding HX or HO by an identifier's text, or that could not be read and refers to
// nothing turned down -- which would only be either, and fails, if it does, where
// oslift_report_failed_lookup says why.
int oslift_neutral_rewrite(const char *name, size_t length, const char **out,
                           size_t *out_length) {
	if (!name || !length || length > NEUTRAL_MAX_NAME) {
		return 0;
	}
	pthread_mutex_lock(&neutral_lock);
	const struct neutral_entry *hit = neutral_find(name, length);
	int full = neutral_used >= NEUTRAL_CACHE_SIZE;
	int answered = hit && hit->rewritten;
	if (answered) {
		*out = hit->rewritten;
		*out_length = hit->rewritten_length;
	}
	pthread_mutex_unlock(&neutral_lock);
	if (full && !hit) {
		static int said;
		if (!__atomic_exchange_n(&said, 1, __ATOMIC_RELAXED)) {
			fprintf(stderr, "[oslift] %d names this OS cannot form have been seen; the rest are "
			                "left to fail, unanswered and unnamed here\n", NEUTRAL_CACHE_SIZE);
		}
	}
	if (hit || full) {
		return answered;
	}

	struct mt_tree *tree = malloc(sizeof(*tree));
	struct mt_writer *writer = malloc(sizeof(*writer));
	char *buffer = malloc(NEUTRAL_BUFFER);
	char *copy = malloc(length);
	char *rewritten = NULL;
	size_t text = 0;
	const char *why = NULL;
	char stopped[160];
	unsigned newer = 0;
	int retroactive = 0, quiet = 0;
	if (!tree || !writer || !buffer || !copy) {
		why = "there was no memory to read it";
	} else if (!mt_read(tree, name, length, classify_reference, NULL)) {
		snprintf(stopped, sizeof(stopped), "the name could not be read past byte %zu: %s",
		         tree->stopped, tree->why);
		why = stopped;
		char ignored[8];
		quiet = !turned_down_label(name, length, ignored, sizeof(ignored));
	} else if ((newer = tree->newer, retroactive = tree->retroactive, !tree->unusable && !newer)) {
		why = "it holds nothing this runtime cannot read";
		quiet = 1;
	} else if (!(text = mt_write(writer, tree, buffer, NEUTRAL_BUFFER, neutral_argument, NULL))) {
		why = tree->unusable ? "no argument whose parameter has to be just a View or a "
		                       "ViewModifier holds it"
		                     : "it could not be written out again";
	} else {
		size_t slots = (text + 1 + 7) & ~(size_t)7;
		size_t size = slots + (size_t)writer->refs * sizeof(void *);
		rewritten = malloc(size);
		if (rewritten) {
			memcpy(rewritten, buffer, size);
#if __has_feature(ptrauth_calls)
			for (int i = 0; i < writer->refs; i++) {
				void **slot = (void **)(void *)(rewritten + writer->slot_at[i]);
				*slot = ptrauth_sign_unauthenticated(
				    *slot, ptrauth_key_asda,
				    ptrauth_blend_discriminator(slot, INDIRECT_REFERENCE_DISCRIMINATOR));
			}
#endif
		} else {
			why = "there was no memory for the rewrite";
		}
	}
	free(buffer);
	free(tree);

	pthread_mutex_lock(&neutral_lock);
	// Another thread may have answered the same name meanwhile, and its answer is the one used.
	hit = neutral_find(name, length);
	int keep = !hit && copy && neutral_used < NEUTRAL_CACHE_SIZE;
	if (keep) {
		memcpy(copy, name, length);
		neutral_cache[neutral_used++] = (struct neutral_entry){name, length, copy, rewritten, text};
		answered = rewritten != NULL;
	} else {
		answered = hit && hit->rewritten;
		if (answered) {
			*out = hit->rewritten;
			*out_length = hit->rewritten_length;
		}
	}
	pthread_mutex_unlock(&neutral_lock);
	if (!keep) {
		free(copy);
		free(rewritten);
		free(writer);
		return answered;
	}
	if (!quiet) {
		report_neutral(name, length, writer, answered, why, newer, retroactive);
	}
	free(writer);
	if (answered) {
		*out = rewritten;
		*out_length = text;
	}
	return answered;
}

// oslift_type_lookup_override's question: the name the runtime should read instead of this one,
// written over it, or nothing written. A name whose every reference the resolver takes and that
// holds no HX or HO -- nearly every name -- costs one pass over its bytes and a word or two per
// reference.
__attribute__((visibility("hidden"), used)) void oslift_name_for_this_runtime(const char **name,
                                                                              size_t *length) {
	oslift_trace_type_request(*name, *length);
	if (!name_refused(*name, *length)) {
		return;
	}
	const char *rewritten;
	size_t rewritten_length;
	if (oslift_neutral_rewrite(*name, *length, &rewritten, &rewritten_length)) {
		*name = rewritten;
		*length = rewritten_length;
	}
}

// What the runtime calls in place of its own swift_getTypeByMangledName once swift_witness_patch.c
// has put this in the wrapper's override slot. The wrapper calls an override with the lookup's own
// arguments and the runtime's implementation after them, and that is the whole contract: x0 the
// request, x1 and x2 the name, x3 the generic arguments, x4 and x5 the two substitution functions,
// passed by address, x6 the implementation, and x8 where the answer is built -- on 15.0, 16.5 and
// 17.0 alike. So this either answers the lookup itself (pack_lookup.c, for a type with parameter
// packs on a runtime without them) and returns, or replaces at most the name and tail-calls the
// implementation with everything else as it came, which C cannot say: the answer is a C++ object
// returned through x8.
// Looked up rather than linked, as the override itself is (tools/relaxprobe.c builds this file
// alone); none means no answer.
typedef int (*pack_answer_fn)(uintptr_t *registers);
static pack_answer_fn pack_answer;
static pthread_once_t pack_answer_once = PTHREAD_ONCE_INIT;

static void find_pack_answer(void) {
	pack_answer = (pack_answer_fn)dlsym(RTLD_SELF, "oslift_pack_answer");
}

__attribute__((visibility("hidden"), used)) int oslift_lookup_entry(uintptr_t *registers) {
	pthread_once(&pack_answer_once, find_pack_answer);
	if (pack_answer && pack_answer(registers)) {
		return 1;
	}
	oslift_name_for_this_runtime((const char **)&registers[1], (size_t *)&registers[2]);
	return 0;
}

// A lookup the runtime answered with an error: the name, where it is, and the context's type,
// for the first names only. The runtime says nothing of a name that fails inside it -- an
// associated type witness fails with the outer name only, its bytes printed raw.
#define LOOKUP_FAILURES_SAID 48

// pack_lookup.c's explanation of which part failed, found as the pack answer is.
static void (*explain_failed)(uintptr_t *registers);
static int (*explaining)(void);

static void find_explain(void) {
	explain_failed = (void (*)(uintptr_t *))dlsym(RTLD_SELF, "oslift_explain_failed_lookup");
	explaining = (int (*)(void))dlsym(RTLD_SELF, "oslift_explaining_lookup");
}

__attribute__((visibility("hidden"), used)) void oslift_lookup_after(uintptr_t *registers) {
	const char *answer = (const char *)registers[7];
	uint16_t tag;
	memcpy(&tag, answer + 0x18, sizeof(tag));
	static pthread_once_t once = PTHREAD_ONCE_INIT;
	pthread_once(&once, find_explain);
	if (tag != 1 || (explaining && explaining())) {
		return;
	}
	const char *name = (const char *)registers[1];
	size_t length = (size_t)registers[2];
	static const char *said[LOOKUP_FAILURES_SAID];
	static int nsaid;
	static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
	pthread_mutex_lock(&lock);
	int fresh = nsaid < LOOKUP_FAILURES_SAID;
	for (int i = 0; i < nsaid && fresh; i++) {
		fresh = said[i] != name;
	}
	if (fresh) {
		said[nsaid++] = name;
	}
	pthread_mutex_unlock(&lock);
	if (!fresh) {
		return;
	}
	char text[1024], at[160];
	oslift_describe_mangled_name(name, length, text, sizeof(text));
	oslift_describe_address((uint64_t)(uintptr_t)name, at, sizeof(at));
	fprintf(stderr, "[oslift] lookup failed: %s  [name at %s, %zu bytes]\n", text, at, length);
	if (explain_failed) {
		explain_failed(registers);
	}
}

__attribute__((naked)) void oslift_type_lookup_override(void) {
	__asm__ volatile(
#if __arm64e__
	    "pacibsp\n"
#endif
	    "stp x29, x30, [sp, #-0x50]!\n"
	    "mov x29, sp\n"
	    "stp x0, x1, [sp, #0x10]\n"
	    "stp x2, x3, [sp, #0x20]\n"
	    "stp x4, x5, [sp, #0x30]\n"
	    "stp x6, x8, [sp, #0x40]\n"
	    "add x0, sp, #0x10\n"
	    "bl _oslift_lookup_entry\n"
	    "cbnz w0, 1f\n"
	    "ldp x0, x1, [sp, #0x10]\n"
	    "ldp x2, x3, [sp, #0x20]\n"
	    "ldp x4, x5, [sp, #0x30]\n"
	    "ldp x6, x8, [sp, #0x40]\n"
#if __arm64e__
	    "blraaz x6\n"
#else
	    "blr x6\n"
#endif
	    "add x0, sp, #0x10\n"
	    "bl _oslift_lookup_after\n"
	    "1:\n"
	    "ldp x29, x30, [sp], #0x50\n"
#if __arm64e__
	    "retab\n"
#else
	    "ret\n"
#endif
	);
}

// ---- why a generic type did not form: its requirements, each put to the runtime ----
//
// A bound generic type fails whole when an argument does not meet a requirement of its type's
// generic signature, and the runtime says nothing of which: the Claude app's
// LaterOnlyFormatStyle<Date.AnchoredRelativeFormatStyle> failed at launch with no requirement
// named, and its binary is encrypted on disk. So a failed name that is a type referred to by a
// symbolic reference and its arguments -- {Type}y...G -- is read into a tree, each argument written
// out on its own and resolved in the lookup's context, and each requirement of the descriptor's
// signature put to the runtime with them as _checkGenericRequirements puts it: a protocol by
// swift_conformsToProtocol, a same type by resolving both sides, a base class by walking the
// superclass chain, a layout by the metadata's kind. The key arguments a later requirement may
// name -- each key parameter's metadata, then each key conformance's witness table -- are the ones
// found, in the descriptor's order. A struct's or enum's header is TYPE_GENERIC_HEADER bytes in, a
// class's after its eleven words and the same two.
#define CLASS_GENERIC_HEADER 52
#define CONTEXT_KIND_CLASS 16u
#define PARAMETER_HAS_KEY 0x80u
#define REQUIREMENT_HAS_KEY 0x80u
#define REQUIREMENT_KIND_SAME_TYPE 1u
#define REQUIREMENT_KIND_BASE_CLASS 2u
#define REQUIREMENT_KIND_LAYOUT 0x1Fu
#define LAYOUT_CLASS 0u
#define MAX_CHECKED_PARAMETERS 32
#define MAX_KEY_ARGUMENTS 64
#define ARGUMENT_BUFFER 65536
// A metadata kind past this is a class's isa pointer; the other two are classes all the same.
#define METADATA_KIND_LAST_NON_CLASS 0x7FFu
#define METADATA_KIND_FOREIGN_CLASS 0x303u
#define METADATA_KIND_OBJC_WRAPPER 0x305u

// The runtime is asked from inside a report, and nothing it fails to find there is reported again.
static __thread int checking_requirements;

// A mangled name's length: to its nul, each symbolic reference's offset taken whole.
static size_t name_length_at(const char *name) {
	size_t i = 0;
	for (unsigned char c; i < MAX_NAME && read_bytes(name + i, &c, 1) && c;) {
		i += (c >= SYMBOLIC_FIRST && c <= SYMBOLIC_LAST) ? SYMBOLIC_SIZE : 1;
	}
	return i;
}

// "Module.Name" of a protocol's or type's descriptor, by its name and its parent's.
static void context_label(const void *descriptor, char *out, size_t size) {
	char name[128], parent_name[128];
	const void *parent = NULL;
	int32_t delta = 0;
	snprintf(out, size, "?");
	if (!descriptor ||
	    !read_text(read_relative((const char *)descriptor + 8), name, sizeof(name))) {
		return;
	}
	if (read_bytes((const char *)descriptor + 4, &delta, sizeof(delta)) && delta) {
		parent = (const char *)descriptor + 4 + (delta & ~1);
		if (delta & 1) {
			parent = slot_value(read_pointer(parent));
		}
	}
	if (parent &&
	    read_text(read_relative((const char *)parent + 8), parent_name, sizeof(parent_name))) {
		snprintf(out, size, "%s.%s", parent_name, name);
	} else {
		snprintf(out, size, "%s", name);
	}
}

static void metadata_label(const void *metadata, char *out, size_t size) {
	TypeNamePair name = {0};
	if (metadata) {
		name = swift_getTypeName(metadata, true);
	}
	if (name.data) {
		snprintf(out, size, "%.*s", (int)name.length, name.data);
	} else {
		snprintf(out, size, "%s", metadata ? "?" : "nothing");
	}
}

static const void *no_neutral_argument(const void *descriptor, int opaque, unsigned depth,
                                       unsigned index, void *context) {
	(void)descriptor, (void)opaque, (void)depth, (void)index, (void)context;
	return NULL;
}

// Argument node `n` of the tree written out as a name of its own -- every back-reference spelled
// out, every symbolic reference through a slot after it -- and resolved; NULL where it cannot be
// written or does not resolve. `described`, where given, gets the name as written.
static const void *resolve_argument(struct mt_tree *tree, struct mt_writer *writer, int n,
                                    char *buffer, const void *context, const void *const *args,
                                    char *described, size_t described_size) {
	int root = tree->root;
	tree->root = n;
	size_t text = mt_write(writer, tree, buffer, ARGUMENT_BUFFER, no_neutral_argument, NULL);
	tree->root = root;
	if (described) {
		if (text) {
			oslift_describe_mangled_name(buffer, text, described, described_size);
		} else {
			snprintf(described, described_size, "an argument that cannot be written alone");
		}
	}
	if (!text) {
		return NULL;
	}
#if __has_feature(ptrauth_calls)
	for (int i = 0; i < writer->refs; i++) {
		void **slot = (void **)(void *)(buffer + writer->slot_at[i]);
		*slot = ptrauth_sign_unauthenticated(
		    *slot, ptrauth_key_asda,
		    ptrauth_blend_discriminator(slot, INDIRECT_REFERENCE_DISCRIMINATOR));
	}
#endif
	return swift_getTypeByMangledNameInContext(buffer, text, context, args);
}

static uint64_t metadata_word(const void *metadata, unsigned index) {
	uint64_t word = 0;
	if (!metadata || !oslift_read_word((uint64_t)(uintptr_t)metadata + 8u * index, &word)) {
		return 0;
	}
	return word;
}

static int is_class_metadata(const void *metadata) {
	uint64_t kind = metadata_word(metadata, 0);
	return kind > METADATA_KIND_LAST_NON_CLASS || kind == METADATA_KIND_FOREIGN_CLASS ||
	       kind == METADATA_KIND_OBJC_WRAPPER;
}

// Whether `metadata` is the class `base` or one below it: a Swift class's superclass is its second
// word, and an Objective-C class wrapper's class its second word too.
static int is_subclass(const void *metadata, const void *base) {
	if (metadata_word(base, 0) == METADATA_KIND_OBJC_WRAPPER) {
		base = (const void *)(uintptr_t)metadata_word(base, 1);
	}
	if (metadata_word(metadata, 0) == METADATA_KIND_OBJC_WRAPPER) {
		metadata = (const void *)(uintptr_t)metadata_word(metadata, 1);
	}
	for (int depth = 0; metadata && depth < 64; depth++) {
		if (metadata == base) {
			return 1;
		}
		metadata = (const void *)(uintptr_t)metadata_word(metadata, 1);
	}
	return 0;
}

// One requirement, said with whether it holds; a protocol's witness table, where it is a key
// argument, added to `key`.
static void check_requirement(const char *req, unsigned r, const void *descriptor,
                              const void **key, unsigned *nkey) {
	int32_t word[3];
	if (!read_bytes(req, word, sizeof(word))) {
		return;
	}
	uint32_t flags = (uint32_t)word[0], kind = flags & REQUIREMENT_KIND_MASK;
	const char *param = read_relative(req + 4);
	size_t param_length = param ? name_length_at(param) : 0;
	char subject[512], what[256], verdict[1400];
	oslift_describe_mangled_name(param ? param : "", param_length, subject, sizeof(subject));
	const void *metadata = param_length ? swift_getTypeByMangledNameInContext(
	                                          param, param_length, descriptor, key)
	                                    : NULL;
	metadata_label(metadata, what, sizeof(what));
	if (!metadata) {
		snprintf(verdict, sizeof(verdict), "%s -- cannot be checked: it does not resolve", subject);
	} else if (kind == REQUIREMENT_KIND_PROTOCOL && (word[2] & PROTOCOL_OBJC)) {
		snprintf(verdict, sizeof(verdict), "%s (%s) : an Objective-C protocol, not checked here",
		         subject, what);
	} else if (kind == REQUIREMENT_KIND_PROTOCOL) {
		const void *protocol = req + 8 + (word[2] & ~3);
		if (word[2] & PROTOCOL_INDIRECT) {
			protocol = slot_value(read_pointer(protocol));
		}
		char proto[160];
		context_label(protocol, proto, sizeof(proto));
		const void *table = protocol ? swift_conformsToProtocol(metadata, protocol) : NULL;
		if ((flags & REQUIREMENT_HAS_KEY) && *nkey < MAX_KEY_ARGUMENTS) {
			key[(*nkey)++] = table;
		}
		snprintf(verdict, sizeof(verdict), "%s (%s) : %s -- %s", subject, what, proto,
		         table ? "holds" : "does not hold: no conformance is on record");
	} else if (kind == REQUIREMENT_KIND_SAME_TYPE || kind == REQUIREMENT_KIND_BASE_CLASS) {
		const char *other = read_relative(req + 8);
		size_t other_length = other ? name_length_at(other) : 0;
		const void *against = other_length ? swift_getTypeByMangledNameInContext(
		                                         other, other_length, descriptor, key)
		                                   : NULL;
		char other_text[512], other_what[256];
		oslift_describe_mangled_name(other ? other : "", other_length, other_text,
		                             sizeof(other_text));
		metadata_label(against, other_what, sizeof(other_what));
		int holds = against && (kind == REQUIREMENT_KIND_SAME_TYPE ? metadata == against
		                                                           : is_subclass(metadata, against));
		snprintf(verdict, sizeof(verdict), "%s (%s) %s %s (%s) -- %s", subject, what,
		         kind == REQUIREMENT_KIND_SAME_TYPE ? "==" : ":", other_text, other_what,
		         holds ? "holds" : against ? "does not hold" : "cannot be checked");
	} else if (kind == REQUIREMENT_KIND_LAYOUT && (uint32_t)word[2] == LAYOUT_CLASS) {
		snprintf(verdict, sizeof(verdict), "%s (%s) : AnyObject -- %s", subject, what,
		         is_class_metadata(metadata) ? "holds" : "does not hold");
	} else {
		snprintf(verdict, sizeof(verdict), "%s (%s): a requirement of kind %u, not checked here",
		         subject, what, kind);
	}
	fprintf(stderr, "[oslift]    %u. %s\n", r + 1, verdict);
}

// What each argument came to: its metadata, or a pack's elements' -- a key argument of a pack
// parameter is a pack of metadata the runtime lays out after the shapes of the packs, which this
// does not build, so in a signature with packs a requirement is checked against the arguments
// themselves and only where its subject is a parameter.
#define PARAMETER_KIND_MASK 0x3Fu
#define PARAMETER_KIND_PACK 1u
#define MAX_PACK_ELEMENTS 16

struct checked_argument {
	char spelled[MAX_PARAMETER_SPELLING];
	int pack;
	unsigned count;
	const void *metadata[MAX_PACK_ELEMENTS];
};

// A protocol requirement on a parameter, checked for each of its argument's elements (or its one
// metadata) by swift_conformsToProtocol, as the runtime checks a pack requirement element by
// element; anything else said not to be checked.
static void check_pack_requirement(const char *req, unsigned r,
                                   const struct checked_argument *argv, unsigned nargs) {
	int32_t word[3];
	char subject[MAX_PARAMETER_SPELLING];
	if (!read_bytes(req, word, sizeof(word)) ||
	    !read_text(req + 4 + word[1], subject, sizeof(subject)) || !plain_parameter(subject)) {
		fprintf(stderr, "[oslift]    %u. a requirement on something other than a parameter, not "
		                "checked here in a signature with packs\n", r + 1);
		return;
	}
	uint32_t flags = (uint32_t)word[0], kind = flags & REQUIREMENT_KIND_MASK;
	const struct checked_argument *arg = NULL;
	for (unsigned a = 0; a < nargs && !arg; a++) {
		arg = strcmp(argv[a].spelled, subject) ? NULL : &argv[a];
	}
	if (!arg || kind != REQUIREMENT_KIND_PROTOCOL || (word[2] & PROTOCOL_OBJC)) {
		fprintf(stderr, "[oslift]    %u. %s: a requirement of kind %u%s, not checked here in a "
		                "signature with packs\n", r + 1, subject, kind,
		        (flags & REQUIREMENT_IS_PACK) ? " on a pack" : "");
		return;
	}
	const void *protocol = req + 8 + (word[2] & ~3);
	if (word[2] & PROTOCOL_INDIRECT) {
		protocol = slot_value(read_pointer(protocol));
	}
	char proto[160], what[256];
	context_label(protocol, proto, sizeof(proto));
	for (unsigned e = 0; e < arg->count; e++) {
		if (!protocol || !swift_conformsToProtocol(arg->metadata[e], protocol)) {
			char element[32] = "";
			if (arg->pack) {
				snprintf(element, sizeof(element), " for element %u", e + 1);
			}
			metadata_label(arg->metadata[e], what, sizeof(what));
			fprintf(stderr, "[oslift]    %u. %s : %s%s -- does not hold%s (%s): no conformance is "
			                "on record\n", r + 1, subject, arg->pack ? "each " : "", proto, element,
			        what);
			return;
		}
	}
	fprintf(stderr, "[oslift]    %u. %s : %s%s -- holds%s\n", r + 1, subject,
	        arg->pack ? "each " : "", proto, arg->pack ? " for every element" : "");
}

// What a tree's root is, for a name whose requirements are not read because it is not a generic
// type and its arguments.
static const char *shape_label(unsigned kind) {
	switch (kind) {
	case MT_REFERENCE: return "a type referred to alone";
	case MT_NOMINAL: return "a type spelled out with no arguments";
	case MT_OPAQUE: return "an opaque type";
	case MT_TUPLE: return "a tuple";
	case MT_OPTIONAL: return "an Optional";
	case MT_PACK: return "a pack";
	case MT_EXPANSION: return "a pack expansion";
	default: return "a standard type or a generic parameter";
	}
}

// Where a mangled name in a descriptor ends: its first nul outside a symbolic reference (0x01-0x17
// are a 4-byte relative reference, 0x18-0x1F an 8-byte absolute one).
static size_t descriptor_name_length(const char *name) {
	size_t i = 0;
	uint8_t c;
	while (i < ARGUMENT_BUFFER && read_bytes(name + i, &c, 1) && c) {
		i += c >= SYMBOLIC_FIRST && c <= SYMBOLIC_LAST ? SYMBOLIC_SIZE : c <= 0x1F ? 9 : 1;
	}
	return i;
}

// What an opaque type descriptor says its underlying type is -- the function's result as its own
// module wrote it -- and what it requires of it, each name with its references named. The runtime
// forms the opaque type by resolving that name in the descriptor's context, so a name that holds a
// type, conformance or operator this OS lacks is the reason the opaque type does not form.
static void report_opaque_underlying(const void *descriptor) {
	uint32_t flags;
	if (!read_bytes(descriptor, &flags, sizeof(flags)) ||
	    (flags & CONTEXT_KIND_MASK) != CONTEXT_KIND_OPAQUE) {
		fprintf(stderr, "[oslift]    its descriptor is not an opaque type descriptor\n");
		return;
	}
	unsigned underlying = flags >> 16;
	const char *at = (const char *)descriptor + OPAQUE_GENERIC_HEADER;
	fprintf(stderr, "[oslift]    its descriptor at %p: flags 0x%08x, %u underlying type(s)\n",
	        descriptor, flags, underlying);
	if (flags & CONTEXT_IS_GENERIC) {
		uint16_t counts[4];
		if (!read_bytes(at, counts, sizeof(counts))) {
			fprintf(stderr, "[oslift]    its descriptor's generic header at %p is not readable\n",
			        (const void *)at);
			return;
		}
		const char *requirements = at + GENERIC_HEADER_SIZE + ((counts[0] + 3u) & ~3u);
		fprintf(stderr, "[oslift]    its descriptor: %u parameter(s), %u requirement(s), %u "
		                "underlying type(s)%s\n", counts[0], counts[1], underlying,
		        counts[3] ? " (and a generic header flag this does not read)" : "");
		for (unsigned r = 0; r < counts[1]; r++) {
			const char *req = requirements + r * REQUIREMENT_SIZE;
			int32_t word[3];
			if (!read_bytes(req, word, sizeof(word))) {
				fprintf(stderr, "[oslift]      requirement %u at %p is not readable\n", r,
				        (const void *)req);
				return;
			}
			const char *param = req + 4 + word[1];
			char subject[256], object[512];
			oslift_describe_mangled_name(param, descriptor_name_length(param), subject,
			                             sizeof(subject));
			uint32_t kind = (uint32_t)word[0] & REQUIREMENT_KIND_MASK;
			if (kind == REQUIREMENT_KIND_PROTOCOL) {
				const void *protocol = req + 8 + (word[2] & ~3);
				if (word[2] & PROTOCOL_INDIRECT) {
					protocol = slot_value(read_pointer(protocol));
				}
				if (word[2] & PROTOCOL_OBJC) {
					snprintf(object, sizeof(object), "an Objective-C protocol");
				} else if (protocol) {
					context_label(protocol, object, sizeof(object));
				} else {
					snprintf(object, sizeof(object), "a protocol this OS does not have (null)");
				}
				fprintf(stderr, "[oslift]      %s : %s\n", subject, object);
			} else if (kind == 1 || kind == 2) {
				const char *type = req + 8 + word[2];
				oslift_describe_mangled_name(type, descriptor_name_length(type), object,
				                             sizeof(object));
				fprintf(stderr, "[oslift]      %s %s %s\n", subject, kind == 1 ? "==" : ":",
				        object);
			} else {
				fprintf(stderr, "[oslift]      %s: a requirement of kind %u\n", subject, kind);
			}
		}
		if (counts[3]) {
			return;  // packs or values put a header here this does not step over
		}
		at = requirements + counts[1] * REQUIREMENT_SIZE;
	}
	for (unsigned u = 0; u < underlying && u < 4; u++) {
		int32_t offset;
		if (!read_bytes(at + 4 * u, &offset, sizeof(offset))) {
			return;
		}
		const char *name = at + 4 * u + offset;
		char described[1536];
		oslift_describe_mangled_name(name, descriptor_name_length(name), described,
		                             sizeof(described));
		fprintf(stderr, "[oslift]    underlying type %u: %s\n", u, described);
	}
}

// The requirements of the generic type a failed name forms, each with whether it holds -- or why
// they are not read: the name stopped the reader at an operator, it is not a generic type and its
// arguments, or an argument does not resolve alone, which is then the type to look at.
static void report_requirements(const char *name, size_t length, const void *context,
                                const void *const *args) {
	struct mt_tree *tree = malloc(sizeof(*tree));
	struct mt_writer *writer = malloc(sizeof(*writer));
	char *buffer = malloc(ARGUMENT_BUFFER);
	struct checked_argument *argv = malloc(MAX_CHECKED_PARAMETERS * sizeof(*argv));
	if (!tree || !writer || !buffer || !argv) {
		fprintf(stderr, "[oslift]    its requirements are not read: there was no memory to read "
		                "the name\n");
		goto done;
	}
	if (!mt_read(tree, name, length, classify_reference, NULL)) {
		// The operator it stopped in, a reference whole.
		char op[64];
		size_t from = tree->operator_at < length ? tree->operator_at : length;
		size_t to = tree->stopped > from ? tree->stopped : from + 1;
		uint8_t first = from < length ? (uint8_t)name[from] : 0;
		if (first >= SYMBOLIC_FIRST && first <= SYMBOLIC_LAST && to < from + SYMBOLIC_SIZE) {
			to = from + SYMBOLIC_SIZE;
		}
		oslift_describe_mangled_name(name + from, (to < length ? to : length) - from, op,
		                             sizeof(op));
		fprintf(stderr, "[oslift]    its requirements are not read: the name could not be read "
		                "past byte %zu, in `%s` at byte %zu: %s\n", tree->stopped, op, from,
		        tree->why);
		goto done;
	}
	if (tree->newer) {
		char dropped[256];
		newer_label(tree->newer, tree->retroactive, dropped, sizeof(dropped));
		fprintf(stderr, "[oslift]    it holds %s, and read without them did not resolve "
		                "either\n", dropped);
	}
	if (tree->node[tree->root].kind == MT_OPAQUE) {
		// An opaque type's requirements are its descriptor's, which this does not read; what it
		// can say is whether its arguments resolve alone. One that does not is the type to look
		// at; if every one does, what fails is the opaque type's own underlying type -- the
		// function's result as its module wrote it -- or a conformance that result needs.
		const struct mt_node *opaque = &tree->node[tree->root];
		unsigned unresolved_args = 0;
		fprintf(stderr, "[oslift]    it is an opaque type over %u argument(s); each alone:\n",
		        opaque->count ? (unsigned)opaque->count - 1 : 0);
		for (unsigned a = 1; a < opaque->count; a++) {
			char described[512], what[256];
			const void *metadata = resolve_argument(tree, writer, mt_child(tree, tree->root, (int)a),
			                                        buffer, context, args, described,
			                                        sizeof(described));
			metadata_label(metadata, what, sizeof(what));
			fprintf(stderr, "[oslift]      %u. %s -> %s\n", a, described,
			        metadata ? what : "DOES NOT RESOLVE");
			unresolved_args += !metadata;
		}
		if (!unresolved_args) {
			fprintf(stderr, "[oslift]    every argument resolves alone: what fails is the opaque "
			                "type's underlying type, or a conformance it needs\n");
		}
		const struct mt_node *reference = &tree->node[mt_child(tree, tree->root, 0)];
		if (reference->kind == MT_REFERENCE && reference->target) {
			report_opaque_underlying(reference->target);
		} else {
			fprintf(stderr, "[oslift]    its descriptor is not read: the opaque type's first child "
			                "is node kind %u, ref %u, target %p\n", reference->kind, reference->ref,
			        reference->target);
		}
		goto done;
	}
	if (tree->node[tree->root].kind != MT_BOUND) {
		fprintf(stderr, "[oslift]    its requirements are not read: it is %s, not a generic type "
		                "and its arguments\n", shape_label(tree->node[tree->root].kind));
		goto done;
	}
	const struct mt_node *bound = &tree->node[tree->root];
	const struct mt_node *head = &tree->node[mt_child(tree, tree->root, 0)];
	if (head->kind != MT_REFERENCE || head->ref != MT_REF_TYPE || !head->target) {
		fprintf(stderr, "[oslift]    its type is spelled out, not referred to, so its "
		                "requirements are not read here\n");
		goto done;
	}
	const void *descriptor = head->target;
	char type[160];
	context_label(descriptor, type, sizeof(type));
	uint32_t flags = 0;
	read_bytes(descriptor, &flags, sizeof(flags));
	uint32_t kind = flags & CONTEXT_KIND_MASK;
	size_t header = kind == CONTEXT_KIND_STRUCT || kind == CONTEXT_KIND_ENUM ? TYPE_GENERIC_HEADER
	              : kind == CONTEXT_KIND_CLASS ? CLASS_GENERIC_HEADER : 0;
	uint16_t counts[4];
	uint8_t params[MAX_CHECKED_PARAMETERS];
	if (!(flags & CONTEXT_IS_GENERIC) || !header ||
	    !read_bytes((const char *)descriptor + header, counts, sizeof(counts))) {
		fprintf(stderr, "[oslift]    %s is not a generic struct, enum or class whose "
		                "requirements this reads\n", type);
		goto done;
	}
	unsigned nargs = (unsigned)bound->count - 1, nparams = counts[0], nreqs = counts[1];
	if (nargs != nparams || nparams > MAX_CHECKED_PARAMETERS ||
	    !read_bytes((const char *)descriptor + header + GENERIC_HEADER_SIZE, params, nparams)) {
		fprintf(stderr, "[oslift]    %s has %u generic parameter(s), and the name %u "
		                "argument(s)\n", type, nparams, nargs);
		goto done;
	}
	// The arguments, each resolved alone -- a pack's elements one by one -- and the key arguments
	// they give. Where one does not resolve the requirements are not put to the runtime: a
	// parameter would be a null metadata.
	const void *key[MAX_KEY_ARGUMENTS] = {0};
	unsigned nkey = 0, unresolved = 0;
	int packs = 0;
	char line[1024], failed[2][600];
	int nfailed = 0;
	int n = snprintf(line, sizeof(line), "[oslift]    %s has %u requirement(s); with", type, nreqs);
	size_t used = n > 0 ? (size_t)n : 0;
	for (unsigned a = 0, level = 0, k = 0; a < nargs; a++, k++) {
		while (level + 1 < bound->levels && k >= bound->level_size[level]) {
			k = 0;
			level++;
		}
		struct checked_argument *arg = &argv[a];
		parameter_spelling(level, k, arg->spelled, sizeof(arg->spelled));
		int node = mt_child(tree, tree->root, (int)a + 1);
		arg->pack = (params[a] & PARAMETER_KIND_MASK) == PARAMETER_KIND_PACK;
		packs |= arg->pack;
		// A pack parameter's argument is a pack, element by element; anything else one type.
		int elements = !arg->pack ? 1 : tree->node[node].kind == MT_PACK ? tree->node[node].count
		                                                                  : -1;
		arg->count = elements > 0 ? (unsigned)elements : 0;
		char what[256], described[512];
		n = used < sizeof(line) ? snprintf(line + used, sizeof(line) - used, "%s %s = %s",
		                                   a ? "," : "", arg->spelled, arg->pack ? "Pack{" : "")
		                        : 0;
		used += n > 0 ? (size_t)n : 0;
		if (elements < 0 || elements > MAX_PACK_ELEMENTS) {
			n = used < sizeof(line) ? snprintf(line + used, sizeof(line) - used, "%s}",
			                                   elements < 0 ? "an expansion this does not check"
			                                                : "more elements than this checks")
			                        : 0;
			used += n > 0 ? (size_t)n : 0;
			arg->count = 0;
			unresolved++;
			continue;
		}
		for (unsigned e = 0; e < arg->count; e++) {
			int element = arg->pack ? mt_child(tree, node, (int)e) : node;
			arg->metadata[e] = resolve_argument(tree, writer, element, buffer, context, args,
			                                    described, sizeof(described));
			metadata_label(arg->metadata[e], what, sizeof(what));
			n = used < sizeof(line)
			        ? snprintf(line + used, sizeof(line) - used, "%s%s", e ? ", " : "",
			                   arg->metadata[e] ? what : "an argument that does not resolve")
			        : 0;
			used += n > 0 ? (size_t)n : 0;
			if (!arg->metadata[e]) {
				unresolved++;
				char element[32] = "";
				if (arg->pack) {
					snprintf(element, sizeof(element), ", element %u,", e + 1);
				}
				if (nfailed < 2) {
					snprintf(failed[nfailed++], sizeof(failed[0]), "%s%s does not resolve alone: "
					         "%s", arg->spelled, element, described);
				}
			}
		}
		if (arg->pack) {
			n = used < sizeof(line) ? snprintf(line + used, sizeof(line) - used, "}") : 0;
			used += n > 0 ? (size_t)n : 0;
		} else if ((params[a] & PARAMETER_HAS_KEY) && nkey < MAX_KEY_ARGUMENTS) {
			key[nkey++] = arg->metadata[0];
		}
	}
	if (unresolved) {
		fprintf(stderr, "%s: not checked, %u argument(s) not resolving alone\n", line, unresolved);
		for (int i = 0; i < nfailed; i++) {
			fprintf(stderr, "[oslift]    %s\n", failed[i]);
		}
		goto done;
	}
	fprintf(stderr, "%s:\n", line);
	const char *requirements = (const char *)descriptor + header + GENERIC_HEADER_SIZE +
	                           ((nparams + 3u) & ~3u);
	for (unsigned r = 0; r < nreqs; r++) {
		if (packs) {
			check_pack_requirement(requirements + r * REQUIREMENT_SIZE, r, argv, nargs);
		} else {
			check_requirement(requirements + r * REQUIREMENT_SIZE, r, descriptor, key, &nkey);
		}
	}
done:
	free(argv);
	free(buffer);
	free(writer);
	free(tree);
}

// The cheap always-on line for a lookup that answered null, once per name: what OSLIFT_TRACE_TYPES
// says in full, said without it, for the first names only -- and for a generic type, what each of
// its requirements came to with the name's arguments.
#define FAILED_REPORTS 32

void oslift_report_failed_lookup(const char *name, size_t length, const void *context,
                                 const void *const *args) {
	if (checking_requirements) {
		return;
	}
	static const char *seen[FAILED_REPORTS];
	static size_t seen_length[FAILED_REPORTS];
	static int seen_used, overflowed;
	static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
	pthread_mutex_lock(&lock);
	int fresh = 1;
	for (int i = 0; i < seen_used && fresh; i++) {
		fresh = !(seen[i] == name && seen_length[i] == length);
	}
	int say_full = 0;
	if (fresh && seen_used < FAILED_REPORTS) {
		seen[seen_used] = name;
		seen_length[seen_used++] = length;
	} else if (fresh) {
		say_full = !overflowed;
		overflowed = 1;
		fresh = 0;
	}
	pthread_mutex_unlock(&lock);
	if (say_full) {
		fprintf(stderr, "[oslift] more than %d names have found no type; the rest are not named "
		                "here (OSLIFT_TRACE_TYPES=bad names every one)\n",
		        FAILED_REPORTS);
	}
	if (!fresh) {
		return;
	}
	char text[1024], at[160];
	oslift_describe_mangled_name(name, length, text, sizeof(text));
	oslift_describe_address((uint64_t)(uintptr_t)name, at, sizeof(at));
	fprintf(stderr, "[oslift] no type for %s [name at %s]\n", text, at);
	checking_requirements = 1;
	report_requirements(name, length, context, args);
	checking_requirements = 0;
	fflush(stderr);
}

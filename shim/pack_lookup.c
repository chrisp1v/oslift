// Parameter packs on a Swift runtime that has none (before iOS 17's, Swift 5.9).
//
// A generic type with a pack parameter -- `struct S<each T>` -- is compiled against 5.9's ABI: its
// generic signature's header says so (flag HasTypePacks, where 5.8 reads a count of "extra
// arguments"), it lists which key arguments are packs and of what length (a pack shape header
// after the requirements), and its key arguments start with one count per shape class, followed
// by a pointer to each pack's elements. The 16.5 runtime reads none of that:
//
// - its demangler stops at a pack expansion (`Qp`) or a pack (`QP`), so any type spelled with one
//   fails -- the Claude app's QueryPackCursor<each T> could not form its superclass,
//   QueryCursor<(repeat each T.QueryOutput)>, and aborted;
// - resolving a generic parameter in such a type's context, it takes the shape count for the
//   first argument;
// - its generic metadata cache compares the first key words as types and the next as witness
//   tables, so two instances with packs of the same length are the same metadata to it, and a pack
//   the caller built on its stack is kept in the metadata after the stack is gone.
//
// So, on an OS before 17:
//
// - a type lookup whose name holds a pack, or that is made in the context of a type with packs,
//   is evaluated here: the name read into a tree (mangled_tree.h), generic parameters read from
//   the context's arguments the 5.9 way, tuples and packs flattened over their expansions, bound
//   generic types instantiated with key arguments built the 5.9 way, associated types found
//   through the conformance. Parts with no generic parameter in them are left to the runtime,
//   written out as names of their own. The answer is written where the runtime would write its
//   own. A name this cannot evaluate goes on to the runtime as before.
// - swift_getGenericMetadata is hooked for descriptors with packs: the packs are interned (one
//   heap copy per distinct list of elements, tagged as 5.9 tags heap packs), and instances are
//   kept in a cache of this file's own, keyed by every key word, and made by the descriptor's own
//   instantiation and completion functions as the runtime would make them.
//
// OSLIFT_TRACE_PACKS=1 logs each evaluation and each instance made.
#include <dlfcn.h>
#include <mach/mach.h>
#include <pthread.h>
#if __has_include(<ptrauth.h>)
#include <ptrauth.h>
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/sysctl.h>

#include "mangled_tree.h"

#ifndef __has_feature
#define __has_feature(x) 0
#endif

typedef struct {
	const void *value;
	size_t state;
} response;

typedef struct {
	const void *value;
	size_t requirement;
} dependency;

extern const void *swift_conformsToProtocol(const void *type, const void *protocol);
extern response swift_getGenericMetadata(size_t request, const void *const *arguments,
                                         const void *descriptor);
extern response swift_getTupleTypeMetadata(size_t request, size_t flags,
                                           const void *const *elements, const char *labels,
                                           const void *proposed);
extern response swift_getAssociatedTypeWitness(size_t request, const void *table,
                                               const void *type, const void *base,
                                               const void *requirement);
__attribute__((swiftcall)) extern const void *swift_getTypeByMangledNameInContext(
    const char *name, size_t length, const void *context, const void *const *arguments);

#define PACK_HEAP_TAG 1u
#define TUPLE_NON_CONSTANT_LABELS 0x10000u
#define MAX_ARGUMENTS 64
#define MAX_ELEMENTS 256
#define NAME_BUFFER 65536

static int active;    // the OS is older than 17
static int tracing;
static response (*original_generic_metadata)(size_t, const void *const *, const void *);

#define TRACE(...)                                                                                \
	do {                                                                                          \
		if (tracing) {                                                                            \
			fprintf(stderr, "[oslift] packs: " __VA_ARGS__);                                      \
		}                                                                                         \
	} while (0)

// A pointer without its signature. An arm64 process on arm64e hardware still reads data the
// system's arm64e libraries signed -- a witness table's first word is -- so the bits above the
// 39-bit address space are cleared by hand where ptrauth_strip is not available.
static const void *strip(const void *p) {
#if __has_feature(ptrauth_calls)
	return ptrauth_strip(p, ptrauth_key_asda);
#else
	return (const void *)((uintptr_t)p & 0x7FFFFFFFFFull);
#endif
}

static const void *relative(const void *at) {
	int32_t delta;
	memcpy(&delta, at, sizeof(delta));
	return delta ? (const char *)at + delta : NULL;
}

// A relative pointer whose low bit says it leads to a pointer.
static const void *indirectable(const void *at) {
	int32_t delta;
	memcpy(&delta, at, sizeof(delta));
	if (!delta) {
		return NULL;
	}
	const char *to = (const char *)at + (delta & ~1);
	return (delta & 1) ? strip(*(const void *const *)to) : to;
}

// ---- generic signatures ----

#define KIND_MASK 0x1Fu
#define KIND_EXTENSION 1u
#define KIND_ANONYMOUS 2u
#define KIND_PROTOCOL 3u
#define KIND_OPAQUE 4u
#define KIND_CLASS 16u
#define KIND_STRUCT 17u
#define KIND_ENUM 18u
#define CONTEXT_GENERIC 0x80u
#define PARAM_KEY 0x80u
#define PARAM_KIND_MASK 0x3Fu
#define PARAM_PACK 1u
#define REQ_KIND_PROTOCOL 0u
#define REQ_PACK 0x20u
#define REQ_KEY 0x80u
#define HAS_TYPE_PACKS 1u
#define PACK_KIND_METADATA 0u
#define PACK_KIND_WITNESS 1u
#define MAX_DEPTHS 8

struct signature {
	const uint8_t *descriptor;
	unsigned params, requirements, key, flags;
	const uint8_t *param;        // a byte each
	const uint8_t *requirement;  // 12 bytes each
	unsigned packs, shapes;
	const uint16_t *pack;        // 4 halfwords each: kind, index, shape class, unused
	unsigned depth_start[MAX_DEPTHS];
	unsigned depths;
};

static int header_offset(const uint8_t *descriptor) {
	uint32_t flags;
	memcpy(&flags, descriptor, sizeof(flags));
	if (!(flags & CONTEXT_GENERIC)) {
		return -1;
	}
	switch (flags & KIND_MASK) {
	case KIND_STRUCT:
	case KIND_ENUM:
		return 36;
	case KIND_CLASS:
		return 52;
	case KIND_EXTENSION:
		return 12;
	case KIND_ANONYMOUS:
	case KIND_OPAQUE:
		return 8;
	default:
		return -1;
	}
}

static const uint8_t *parent_of(const uint8_t *descriptor) {
	return indirectable(descriptor + 4);
}

static const uint8_t *real_descriptor(const uint8_t *descriptor);

static int read_signature(const uint8_t *descriptor, struct signature *s) {
	memset(s, 0, sizeof(*s));
	descriptor = descriptor ? real_descriptor(descriptor) : NULL;
	int offset = descriptor ? header_offset(descriptor) : -1;
	if (offset < 0) {
		return 0;
	}
	const uint8_t *header = descriptor + offset;
	uint16_t h[4];
	memcpy(h, header, sizeof(h));
	s->descriptor = descriptor;
	s->params = h[0];
	s->requirements = h[1];
	s->key = h[2];
	s->flags = h[3];
	s->param = header + 8;
	uintptr_t after = (uintptr_t)(s->param + s->params);
	s->requirement = (const uint8_t *)((after + 3) & ~(uintptr_t)3);
	if (s->flags & HAS_TYPE_PACKS) {
		const uint16_t *shape = (const uint16_t *)(const void *)(s->requirement + 12u * s->requirements);
		s->packs = shape[0];
		s->shapes = shape[1];
		s->pack = shape + 2;
	}
	// Each generic context's count includes its parents': the parameters at depth d are the ones
	// between the (d-1)th generic ancestor's count and the dth's, outermost first.
	unsigned counts[MAX_DEPTHS], n = 0;
	for (const uint8_t *c = descriptor; c && n < MAX_DEPTHS; c = parent_of(c)) {
		int o = header_offset(c);
		if (o >= 0) {
			uint16_t count;
			memcpy(&count, c + o, sizeof(count));
			counts[n++] = count;
		}
	}
	s->depths = n;
	for (unsigned d = 0; d < n; d++) {
		s->depth_start[d] = d ? counts[n - d] : 0;
	}
	return 1;
}

static int has_packs(const uint8_t *descriptor) {
	descriptor = real_descriptor(descriptor);
	int offset = header_offset(descriptor);
	if (offset < 0) {
		return 0;
	}
	uint16_t flags;
	memcpy(&flags, descriptor + offset + 6, sizeof(flags));
	return flags & HAS_TYPE_PACKS;
}

static int pack_shape(const struct signature *s, unsigned kind, unsigned index) {
	for (unsigned i = 0; i < s->packs; i++) {
		if (s->pack[4 * i] == kind && s->pack[4 * i + 1] == index) {
			return s->pack[4 * i + 2];
		}
	}
	return -1;
}

static const char *descriptor_name(const uint8_t *descriptor) {
	uint32_t flags;
	memcpy(&flags, descriptor, sizeof(flags));
	return (flags & KIND_MASK) >= KIND_CLASS ? relative(descriptor + 8) : "?";
}

// ---- interned packs: [count][elements...], handed out as the elements' address | 1 ----

struct interned {
	struct interned *next;
	size_t count;
	const void *element[];
};

#define INTERN_BUCKETS 1024
static struct interned *intern_table[INTERN_BUCKETS];
static pthread_mutex_t intern_lock = PTHREAD_MUTEX_INITIALIZER;

static uintptr_t hash_words(const void *const *words, size_t count, uintptr_t seed) {
	uintptr_t h = seed ^ 0x9E3779B97F4A7C15ull;
	for (size_t i = 0; i < count; i++) {
		h = (h ^ (uintptr_t)words[i]) * 0x100000001B3ull;
		h ^= h >> 29;
	}
	return h;
}

static uintptr_t intern(const void *const *elements, size_t count) {
	uintptr_t h = hash_words(elements, count, count) % INTERN_BUCKETS;
	pthread_mutex_lock(&intern_lock);
	struct interned *e = intern_table[h];
	while (e && !(e->count == count &&
	              !memcmp(e->element, elements, count * sizeof(void *)))) {
		e = e->next;
	}
	if (!e) {
		e = malloc(sizeof(*e) + count * sizeof(void *));
		e->count = count;
		memcpy(e->element, elements, count * sizeof(void *));
		e->next = intern_table[h];
		intern_table[h] = e;
	}
	pthread_mutex_unlock(&intern_lock);
	return (uintptr_t)e->element | PACK_HEAP_TAG;
}

static const void *const *pack_elements(uintptr_t pack) {
	return (const void *const *)(pack & ~(uintptr_t)PACK_HEAP_TAG);
}

// ---- a class descriptor as 5.8 can read it ----
//
// A class descriptor's trailing objects -- its resilient superclass, its vtable and method
// descriptors, its override table -- come after the generic signature, and with packs after the
// pack shape header too, which 5.8 does not know is there: it reads them all at the wrong offset
// (the Claude app's QueryPackCursor completed with "resilient vtable ... contains out-of-bounds
// method descriptor"). So a class with packs is instantiated and completed with a shadow of its
// descriptor: the same bytes without the pack shape section and with no packs flagged, each
// relative pointer rebased to the same target, mapped within the ±2 GB a relative pointer reaches.
// The metadata's Description is the shadow while it is made, and the descriptor again after.
// Everything here that reads a signature reads the real descriptor in its place.

#define CLASS_RESILIENT_SUPERCLASS (1u << (16 + 13))
#define CLASS_OVERRIDE_TABLE (1u << (16 + 14))
#define CLASS_VTABLE (1u << (16 + 15))
#define TYPE_IMPORT_INFO (1u << (16 + 2))
#define TYPE_PRESPECIALIZATIONS (1u << (16 + 3))
#define TYPE_INITIALIZATION(flags) (((flags) >> 16) & 3u)
#define CLASS_DESCRIPTION_SLOT 8
#define REQ_KIND_LAYOUT 0x1Fu
#define REQ_KIND_SAME_CONFORMANCE 3u
#define MAX_SHADOWS 64

struct shadow {
	const uint8_t *real, *copy;
};
static struct shadow shadows[MAX_SHADOWS];
static int nshadows;
static pthread_mutex_t shadow_lock = PTHREAD_MUTEX_INITIALIZER;

static const uint8_t *real_descriptor(const uint8_t *descriptor) {
	int n = __atomic_load_n(&nshadows, __ATOMIC_ACQUIRE);
	for (int i = 0; i < n; i++) {
		if (shadows[i].copy == descriptor) {
			return shadows[i].real;
		}
	}
	return descriptor;
}

static void *near(const void *to, size_t size) {
	static const long hints[] = {0x10000000, 0x20000000, 0x40000000, -0x10000000, -0x20000000,
	                             0x60000000};
	for (size_t i = 0; i < sizeof(hints) / sizeof(hints[0]); i++) {
		uintptr_t hint = ((uintptr_t)to + (uintptr_t)hints[i]) & ~(uintptr_t)0x3FFF;
		void *p = mmap((void *)hint, size, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
		if (p == MAP_FAILED) {
			continue;
		}
		intptr_t distance = (intptr_t)p - (intptr_t)to;
		if (distance > -0x70000000L && distance < 0x70000000L) {
			return p;
		}
		munmap(p, size);
	}
	return NULL;
}

static const uint8_t *make_shadow(const uint8_t *real) {
	uint32_t flags;
	memcpy(&flags, real, sizeof(flags));
	struct signature s;
	if ((flags & KIND_MASK) != KIND_CLASS || !read_signature(real, &s) ||
	    !(s.flags & HAS_TYPE_PACKS)) {
		return NULL;
	}
	if (flags & (TYPE_IMPORT_INFO | TYPE_PRESPECIALIZATIONS)) {
		TRACE("%s has trailing objects this does not move\n", descriptor_name(real));
		return NULL;
	}
	size_t pack_start = (size_t)(s.requirement + 12u * s.requirements - real);
	size_t pack_size = 4 + 8u * s.packs;
	// The trailing objects after the pack section, in order, and the relative pointers in them.
	uint32_t at = (uint32_t)(pack_start + pack_size);
	uint32_t rel[4096];
	unsigned nrel = 0;
#define REL(o) (nrel < 4096 ? (void)(rel[nrel++] = (uint32_t)(o)) : (void)0)
	if (flags & CLASS_RESILIENT_SUPERCLASS) {
		REL(at);
		at += 4;
	}
	switch (TYPE_INITIALIZATION(flags)) {
	case 1:  // singleton
		REL(at), REL(at + 4), REL(at + 8);
		at += 12;
		break;
	case 2:  // foreign
		REL(at);
		at += 4;
		break;
	}
	if (flags & CLASS_VTABLE) {
		uint32_t size;
		memcpy(&size, real + at + 4, sizeof(size));
		at += 8;
		for (uint32_t i = 0; i < size; i++, at += 8) {
			REL(at + 4);
		}
	}
	if (flags & CLASS_OVERRIDE_TABLE) {
		uint32_t entries;
		memcpy(&entries, real + at, sizeof(entries));
		at += 4;
		for (uint32_t i = 0; i < entries; i++, at += 12) {
			REL(at), REL(at + 4), REL(at + 8);
		}
	}
	if (nrel >= 4096) {
		return NULL;
	}
	size_t total = at, size = total - pack_size;
	uint8_t *copy = near(real, (size + 0x3FFF) & ~(size_t)0x3FFF);
	if (!copy) {
		TRACE("no memory near %s for its shadow\n", descriptor_name(real));
		return NULL;
	}
	memcpy(copy, real, pack_start);
	memcpy(copy + pack_start, real + pack_start + pack_size, total - pack_start - pack_size);
	// No packs, to 5.8: its "extra arguments" count.
	memset(copy + (s.param - 8 - real) + 6, 0, 2);
	// Every relative pointer, in the shadow's offsets: the fixed fields, the requirements', then
	// the trailing objects', which moved up by the pack section.
	uint32_t fixed[] = {4, 8, 12, 16, 20, 44, 48};
	uint32_t all[4096 + 64 + 3 * 1024];
	unsigned nall = 0;
	for (size_t i = 0; i < sizeof(fixed) / sizeof(fixed[0]); i++) {
		all[nall++] = fixed[i];
	}
	if (flags & CLASS_RESILIENT_SUPERCLASS) {
		all[nall++] = 24;
	}
	for (unsigned r = 0; r < s.requirements && nall + 2 < sizeof(all) / sizeof(all[0]); r++) {
		uint32_t base = (uint32_t)(s.requirement - real) + 12u * r, rflags;
		memcpy(&rflags, real + base, sizeof(rflags));
		all[nall++] = base + 4;
		uint32_t kind = rflags & KIND_MASK;
		if (kind != REQ_KIND_LAYOUT && kind != REQ_KIND_SAME_CONFORMANCE) {
			all[nall++] = base + 8;
		}
	}
	for (unsigned i = 0; i < nrel && nall < sizeof(all) / sizeof(all[0]); i++) {
		all[nall++] = rel[i] - (uint32_t)pack_size;
	}
	for (unsigned i = 0; i < nall; i++) {
		uint32_t o = all[i];
		size_t real_offset = o < pack_start ? o : o + pack_size;
		int32_t delta;
		memcpy(&delta, copy + o, sizeof(delta));
		if (!delta) {
			continue;
		}
		intptr_t moved = (intptr_t)(real + real_offset) - (intptr_t)(copy + o);
		delta = (int32_t)((intptr_t)delta + moved);
		memcpy(copy + o, &delta, sizeof(delta));
	}
	mprotect(copy, (size + 0x3FFF) & ~(size_t)0x3FFF, PROT_READ);
	TRACE("%s: shadow descriptor at %p without its %zu-byte pack section, %u relative pointers "
	      "moved\n",
	      descriptor_name(real), (void *)copy, pack_size, nall);
	return copy;
}

static const uint8_t *shadow_of(const uint8_t *real) {
	pthread_mutex_lock(&shadow_lock);
	const uint8_t *copy = NULL;
	for (int i = 0; i < nshadows && !copy; i++) {
		if (shadows[i].real == real) {
			copy = shadows[i].copy;
		}
	}
	if (!copy && nshadows < MAX_SHADOWS && (copy = make_shadow(real))) {
		shadows[nshadows].real = real;
		shadows[nshadows].copy = copy;
		__atomic_store_n(&nshadows, nshadows + 1, __ATOMIC_RELEASE);
	}
	pthread_mutex_unlock(&shadow_lock);
	return copy;
}

static void set_description(const void *metadata, const uint8_t *descriptor) {
	const void **slot = (const void **)metadata + CLASS_DESCRIPTION_SLOT;
#if __has_feature(ptrauth_calls)
	*slot = ptrauth_sign_unauthenticated(descriptor, ptrauth_key_process_dependent_data,
	                                     ptrauth_blend_discriminator(slot, 0xae86));
#else
	*slot = descriptor;
#endif
}

// ---- generic metadata for descriptors with packs ----

struct instance {
	struct instance *next;
	const uint8_t *descriptor;
	const void *metadata;
	pthread_t maker;
	int done;
	unsigned words;
	const void *word[];
};

#define INSTANCE_BUCKETS 1024
static struct instance *instance_table[INSTANCE_BUCKETS];
static pthread_mutex_t instance_lock = PTHREAD_MUTEX_INITIALIZER;

typedef const void *(*instantiator)(const void *descriptor, const void *arguments,
                                    const void *pattern);
typedef __attribute__((swiftcall)) dependency (*completer)(const void *metadata, void *context,
                                                           const void *pattern);

static const void *sign_function(const void *p) {
#if __has_feature(ptrauth_calls)
	return ptrauth_sign_unauthenticated(p, ptrauth_key_function_pointer, 0);
#else
	return p;
#endif
}

static const void *make_instance(const struct signature *s, const void *const *words) {
	int offset = header_offset(s->descriptor);
	const uint8_t *pattern = relative(s->descriptor + offset - 4);
	if (!pattern) {
		TRACE("%s has no instantiation pattern\n", descriptor_name(s->descriptor));
		return NULL;
	}
	instantiator instantiate = (instantiator)sign_function(relative(pattern));
	const void *complete_at = relative(pattern + 4);
	uint32_t flags;
	memcpy(&flags, s->descriptor, sizeof(flags));
	const uint8_t *shadow = (flags & KIND_MASK) == KIND_CLASS ? shadow_of(s->descriptor) : NULL;
	const void *metadata = instantiate(shadow ? shadow : s->descriptor, words, pattern);
	if (metadata && complete_at) {
		completer complete = (completer)sign_function(complete_at);
		void *context[4] = {0};
		for (int attempt = 0; attempt < 16; attempt++) {
			dependency d = complete(metadata, context, pattern);
			if (!d.value) {
				break;
			}
			TRACE("%s waits on %p (state %zu)\n", descriptor_name(s->descriptor), d.value,
			      d.requirement);
		}
	}
	if (metadata && shadow) {
		set_description(metadata, s->descriptor);
	}
	return metadata;
}

static response instance_of(const uint8_t *descriptor, const void *const *arguments) {
	struct signature s;
	read_signature(descriptor, &s);
	// 5.8's allocators copy key + "extra" words, and the flags are the extra count to them: one
	// word more than the caller's, which is zero here.
	unsigned words = s.key;
	const void **key = calloc(words + 2, sizeof(void *));
	memcpy(key, arguments, words * sizeof(void *));
	for (unsigned i = 0; i < s.packs; i++) {
		unsigned index = s.pack[4 * i + 1], shape = s.pack[4 * i + 2];
		if (index >= words || shape >= words) {
			continue;
		}
		size_t count = (size_t)key[shape];
		key[index] = (const void *)intern(pack_elements((uintptr_t)key[index]), count);
	}
	uintptr_t h = hash_words(key, words, (uintptr_t)descriptor) % INSTANCE_BUCKETS;
	pthread_t self = pthread_self();
	for (;;) {
		pthread_mutex_lock(&instance_lock);
		struct instance *e = instance_table[h];
		while (e && !(e->descriptor == descriptor && e->words == words &&
		              !memcmp(e->word, key, words * sizeof(void *)))) {
			e = e->next;
		}
		if (e && (e->done || pthread_equal(e->maker, self))) {
			const void *metadata = e->metadata;
			pthread_mutex_unlock(&instance_lock);
			free(key);
			return (response){metadata, 0};
		}
		if (e) {
			// Another thread is making it.
			pthread_mutex_unlock(&instance_lock);
			sched_yield();
			continue;
		}
		e = calloc(1, sizeof(*e) + words * sizeof(void *));
		e->descriptor = descriptor;
		e->maker = self;
		e->words = words;
		memcpy(e->word, key, words * sizeof(void *));
		e->next = instance_table[h];
		instance_table[h] = e;
		pthread_mutex_unlock(&instance_lock);

		const void *metadata = make_instance(&s, key);
		pthread_mutex_lock(&instance_lock);
		e->metadata = metadata;
		e->done = 1;
		pthread_mutex_unlock(&instance_lock);
		TRACE("made %s<%u key words> = %p\n", descriptor_name(descriptor), words, metadata);
		free(key);
		return (response){metadata, 0};
	}
}

static int readable(const void *at) {
	uint64_t word;
	mach_vm_size_t got = 0;
	return at && !((uintptr_t)at & 3) &&
	       vm_read_overwrite(mach_task_self(), (vm_address_t)at, sizeof(word),
	                         (vm_address_t)&word, (vm_size_t *)&got) == KERN_SUCCESS &&
	       got == sizeof(word);
}

// OSLIFT_TRACE_PACKS: each key witness table a caller hands the runtime's cache is checked to be
// one -- a readable word leading to a readable conformance descriptor -- since a bad one stored
// there faults every later lookup of the same type, far from whoever passed it.
static void check_witnesses(const uint8_t *descriptor, const void *const *arguments,
                            const void *caller) {
	struct signature s;
	if (!read_signature(descriptor, &s)) {
		return;
	}
	unsigned at = s.shapes;
	for (unsigned p = 0; p < s.params; p++) {
		at += (s.param[p] & PARAM_KEY) != 0;
	}
	for (unsigned r = 0; r < s.requirements; r++) {
		const uint8_t *req = s.requirement + 12u * r;
		uint32_t flags;
		memcpy(&flags, req, sizeof(flags));
		if (!(flags & REQ_KEY)) {
			continue;
		}
		const void *table = arguments[at];
		const void *conformance = readable(table) ? strip(*(const void *const *)table) : NULL;
		if (!readable(conformance)) {
			Dl_info info = {0};
			dladdr(caller, &info);
			fprintf(stderr, "[oslift] packs: %s gets a bad witness table %p for requirement %u "
			                "(key word %u) from %s+0x%lx\n",
			        descriptor_name(descriptor), table, r, at,
			        info.dli_fname ? strrchr(info.dli_fname, '/') + 1 : "?",
			        (unsigned long)((uintptr_t)caller - (uintptr_t)info.dli_fbase));
		}
		at++;
	}
}

static response oslift_getGenericMetadata(size_t request, const void *const *arguments,
                                          const void *descriptor) {
	if (descriptor && has_packs(descriptor)) {
		return instance_of(descriptor, arguments);
	}
	if (tracing && descriptor) {
		check_witnesses(descriptor, arguments, __builtin_return_address(0));
		const char *name = descriptor_name(descriptor);
		if (name && strstr(name, "Placeholder")) {
			Dl_info info = {0};
			dladdr(descriptor, &info);
			struct signature sig;
			read_signature(descriptor, &sig);
			fprintf(stderr, "[oslift] packs: %s at %s+0x%lx (%u params, %u reqs, %u key) args %p %p "
			                "from %p\n",
			        name, info.dli_fname ? strrchr(info.dli_fname, '/') + 1 : "?",
			        (unsigned long)((uintptr_t)descriptor - (uintptr_t)info.dli_fbase), sig.params,
			        sig.requirements, sig.key, arguments[0], sig.key > 1 ? arguments[1] : NULL,
			        __builtin_return_address(0));
		}
	}
	return original_generic_metadata(request, arguments, descriptor);
}

static const void *generic_metadata(const uint8_t *descriptor, const void *const *arguments) {
	if (has_packs(descriptor)) {
		return instance_of(descriptor, arguments).value;
	}
	return (original_generic_metadata ? original_generic_metadata
	                                  : swift_getGenericMetadata)(0, arguments, descriptor)
	    .value;
}

// ---- evaluating a name ----

enum { VALUE_TYPE, VALUE_PACK };

struct value {
	int kind;
	const void *type;
	const void *const *element;
	size_t count;
};

struct context {
	struct signature s;
	const void *const *arguments;
	int valid;
};

struct evaluation {
	struct mt_tree *tree;
	struct mt_writer *writer;
	char *buffer;
	const struct context *c;
	const char *why;
};

static int fail(struct evaluation *e, const char *why) {
	if (!e->why) {
		e->why = why;
	}
	return 0;
}

static int is_parameter(const struct mt_tree *t, int n) {
	const struct mt_node *nd = &t->node[n];
	if (nd->kind != MT_LEAF || !nd->spelled) {
		return 0;
	}
	char c = t->spelling[nd->spelling];
	return c == 'x' || c == 'q';
}

// demangleIndex: `_` is 0, digits and `_` are the number plus one.
static int read_index(const char **p, const char *end, unsigned *out) {
	if (*p < end && **p == '_') {
		(*p)++;
		*out = 0;
		return 1;
	}
	unsigned v = 0;
	int digits = 0;
	while (*p < end && **p >= '0' && **p <= '9') {
		v = v * 10 + (unsigned)(**p - '0');
		(*p)++;
		digits++;
	}
	if (!digits || *p >= end || **p != '_') {
		return 0;
	}
	(*p)++;
	*out = v + 1;
	return 1;
}

// x, qz: (0, 0); q<index>: (0, index + 1); qd<depth><index>: (depth + 1, index).
static int parameter_position(const char *text, size_t size, unsigned *depth, unsigned *index) {
	const char *p = text, *end = text + size;
	if (size == 1 && *p == 'x') {
		*depth = *index = 0;
		return 1;
	}
	if (p >= end || *p++ != 'q') {
		return 0;
	}
	if (p < end && *p == 'z') {
		*depth = *index = 0;
		return p + 1 == end;
	}
	if (p < end && *p == 'd') {
		p++;
		unsigned d, i;
		if (!read_index(&p, end, &d) || !read_index(&p, end, &i)) {
			return 0;
		}
		*depth = d + 1;
		*index = i;
		return p == end;
	}
	unsigned i;
	if (!read_index(&p, end, &i)) {
		return 0;
	}
	*depth = 0;
	*index = i + 1;
	return p == end;
}

// Where flat parameter `p`'s key argument is, or -1 if it has none.
static int key_index(const struct signature *s, unsigned p) {
	if (p >= s->params || !(s->param[p] & PARAM_KEY)) {
		return -1;
	}
	unsigned at = s->shapes;
	for (unsigned q = 0; q < p; q++) {
		at += (s->param[q] & PARAM_KEY) != 0;
	}
	return (int)at;
}

static int parameter_value(struct evaluation *e, const char *text, size_t size,
                           struct value *out) {
	unsigned depth, index;
	const struct context *c = e->c;
	if (!c || !c->valid) {
		return fail(e, "a generic parameter with no context");
	}
	if (!parameter_position(text, size, &depth, &index) || depth >= c->s.depths) {
		return fail(e, "a generic parameter this does not read");
	}
	unsigned p = c->s.depth_start[depth] + index;
	int at = key_index(&c->s, p);
	if (at < 0) {
		return fail(e, "a generic parameter with no key argument");
	}
	if ((c->s.param[p] & PARAM_KIND_MASK) == PARAM_PACK) {
		int shape = pack_shape(&c->s, PACK_KIND_METADATA, (unsigned)at);
		if (shape < 0) {
			return fail(e, "a pack parameter the shape header does not list");
		}
		out->kind = VALUE_PACK;
		out->count = (size_t)c->arguments[shape];
		out->element = pack_elements((uintptr_t)c->arguments[at]);
		return 1;
	}
	out->kind = VALUE_TYPE;
	out->type = c->arguments[at];
	return 1;
}

static int is_open(const struct mt_tree *t, int n) {
	if (n < 0) {
		return 0;
	}
	const struct mt_node *nd = &t->node[n];
	if (is_parameter(t, n) || nd->kind == MT_PACK || nd->kind == MT_EXPANSION) {
		return 1;
	}
	for (int i = 0; i < nd->count; i++) {
		if (is_open(t, mt_child(t, n, i))) {
			return 1;
		}
	}
	return 0;
}

static const void *no_replacement(const void *descriptor, int opaque, unsigned depth,
                                  unsigned index, void *context) {
	(void)descriptor, (void)opaque, (void)depth, (void)index, (void)context;
	return NULL;
}

#define INDIRECT_REFERENCE_DISCRIMINATOR 0xae86

// A part with no generic parameter in it, written as a name of its own and left to the runtime.
static const void *closed_type(struct evaluation *e, int n) {
	int root = e->tree->root;
	e->tree->root = n;
	size_t text = mt_write(e->writer, e->tree, e->buffer, NAME_BUFFER, no_replacement, NULL);
	e->tree->root = root;
	if (!text) {
		return fail(e, "a part that cannot be written alone"), NULL;
	}
#if __has_feature(ptrauth_calls)
	for (int i = 0; i < e->writer->refs; i++) {
		void **slot = (void **)(void *)(e->buffer + e->writer->slot_at[i]);
		*slot = ptrauth_sign_unauthenticated(
		    *slot, ptrauth_key_asda,
		    ptrauth_blend_discriminator(slot, INDIRECT_REFERENCE_DISCRIMINATOR));
	}
#endif
	const void *type = swift_getTypeByMangledNameInContext(e->buffer, text, NULL, NULL);
	if (!type) {
		fail(e, "a part with no generic parameter in it did not resolve");
	}
	return type;
}

static int evaluate(struct evaluation *e, int n, long element, struct value *out);

static int evaluate_type(struct evaluation *e, int n, long element, const void **type) {
	struct value v;
	if (!evaluate(e, n, element, &v)) {
		return 0;
	}
	if (v.kind != VALUE_TYPE) {
		return fail(e, "a pack where a type belongs");
	}
	*type = v.type;
	return 1;
}

// The elements a tuple or a pack lists, each expansion expanded in place.
static int evaluate_elements(struct evaluation *e, int n, int stride, long element,
                             const void **types, size_t *count, int *labelled_expansion) {
	const struct mt_node *nd = &e->tree->node[n];
	*count = 0;
	for (int i = 0; i < nd->count; i += stride) {
		int c = mt_child(e->tree, n, i);
		const struct mt_node *cn = &e->tree->node[c];
		if (cn->kind == MT_EXPANSION) {
			struct value shape;
			if (stride == 2 && mt_child(e->tree, n, i + 1) >= 0) {
				*labelled_expansion = 1;
			}
			if (!evaluate(e, mt_child(e->tree, c, 1), -1, &shape)) {
				return 0;
			}
			if (shape.kind != VALUE_PACK) {
				return fail(e, "an expansion over something that is not a pack");
			}
			for (size_t k = 0; k < shape.count; k++) {
				if (*count >= MAX_ELEMENTS ||
				    !evaluate_type(e, mt_child(e->tree, c, 0), (long)k, &types[*count])) {
					return fail(e, "an expansion's element");
				}
				(*count)++;
			}
			continue;
		}
		if (*count >= MAX_ELEMENTS || !evaluate_type(e, c, element, &types[*count])) {
			return 0;
		}
		(*count)++;
	}
	return 1;
}

static int evaluate_tuple(struct evaluation *e, int n, long element, struct value *out) {
	const void *types[MAX_ELEMENTS];
	size_t count;
	int labelled_expansion = 0;
	if (!evaluate_elements(e, n, 2, element, types, &count, &labelled_expansion)) {
		return 0;
	}
	if (labelled_expansion) {
		return fail(e, "a labelled expansion");
	}
	const struct mt_node *nd = &e->tree->node[n];
	char labels[1024];
	size_t used = 0;
	int any_label = 0;
	for (int i = 0; i < nd->count; i += 2) {
		int c = mt_child(e->tree, n, i), label = mt_child(e->tree, n, i + 1);
		if (e->tree->node[c].kind == MT_EXPANSION) {
			struct value shape;
			evaluate(e, mt_child(e->tree, c, 1), -1, &shape);
			for (size_t k = 0; k < shape.count && used + 1 < sizeof(labels); k++) {
				labels[used++] = ' ';
			}
			continue;
		}
		if (label >= 0) {
			const struct mt_node *l = &e->tree->node[label];
			// An identifier is spelled with its length first.
			const char *text = e->tree->spelling + l->spelling;
			size_t size = l->spelled;
			while (size && *text >= '0' && *text <= '9') {
				text++;
				size--;
			}
			if (used + size + 1 >= sizeof(labels)) {
				return fail(e, "tuple labels too long");
			}
			memcpy(labels + used, text, size);
			used += size;
			any_label = 1;
		}
		labels[used++] = ' ';
	}
	labels[used] = 0;
	// 5.9's builder unwraps a one-element tuple without a label, which is what a tuple of one
	// expanded element is.
	if (count == 1 && !any_label) {
		out->kind = VALUE_TYPE;
		out->type = types[0];
		return 1;
	}
	response r = swift_getTupleTypeMetadata(0, count | (any_label ? TUPLE_NON_CONSTANT_LABELS : 0),
	                                        types, any_label ? labels : NULL, NULL);
	if (!r.value) {
		return fail(e, "the tuple did not form");
	}
	out->kind = VALUE_TYPE;
	out->type = r.value;
	return 1;
}

static int evaluate_pack(struct evaluation *e, int n, long element, struct value *out) {
	const void *types[MAX_ELEMENTS];
	size_t count;
	int ignored = 0;
	if (!evaluate_elements(e, n, 1, element, types, &count, &ignored)) {
		return 0;
	}
	out->kind = VALUE_PACK;
	out->count = count;
	out->element = pack_elements(intern(types, count));
	return 1;
}

static int instantiate(struct evaluation *e, const uint8_t *descriptor, const struct value *args,
                       unsigned nargs, struct value *out);

// The descriptor a bound generic's head names: a reference to it, or a standard substitution
// (Sa, SD, Sh, Sq...), whose descriptor the standard library exports.
static const uint8_t *head_descriptor(struct evaluation *e, int head) {
	const struct mt_node *h = &e->tree->node[head];
	if (h->kind == MT_REFERENCE && h->ref == MT_REF_TYPE) {
		return h->target;
	}
	if (h->kind == MT_LEAF && (h->flags & MT_STANDARD) && h->spelled < 8) {
		char symbol[16];
		snprintf(symbol, sizeof(symbol), "$s%.*sMn", (int)h->spelled,
		         e->tree->spelling + h->spelling);
		return dlsym(RTLD_DEFAULT, symbol);
	}
	return NULL;
}

static int evaluate_bound(struct evaluation *e, int n, long element, struct value *out) {
	const struct mt_node *nd = &e->tree->node[n];
	const uint8_t *descriptor = head_descriptor(e, mt_child(e->tree, n, 0));
	if (!descriptor) {
		return fail(e, "a bound generic whose type is not a reference or a standard one");
	}
	struct value args[MAX_ARGUMENTS];
	unsigned nargs = 0;
	for (int i = 1; i < nd->count; i++) {
		if (nargs >= MAX_ARGUMENTS || !evaluate(e, mt_child(e->tree, n, i), element, &args[nargs])) {
			return fail(e, "a bound generic's argument");
		}
		nargs++;
	}
	return instantiate(e, descriptor, args, nargs, out);
}

static int evaluate_optional(struct evaluation *e, int n, long element, struct value *out) {
	static const uint8_t *optional;
	if (!optional) {
		optional = dlsym(RTLD_DEFAULT, "$sSqMn");
	}
	struct value arg;
	if (!optional || !evaluate(e, mt_child(e->tree, n, 0), element, &arg)) {
		return fail(e, "an optional's type");
	}
	return instantiate(e, optional, &arg, 1, out);
}

// The space-separated associated type names a protocol declares; the position of `name`, or -1.
static int associated_position(const uint8_t *protocol, const char *name, size_t size) {
	const char *names = relative(protocol + 20);
	if (!names) {
		return -1;
	}
	int position = 0;
	for (const char *p = names; *p;) {
		const char *end = strchr(p, ' ');
		size_t length = end ? (size_t)(end - p) : strlen(p);
		if (length == size && !memcmp(p, name, size)) {
			return position;
		}
		position++;
		p += length;
		if (*p == ' ') {
			p++;
		}
	}
	return -1;
}

#define PROTOCOL_REQUIREMENT_KIND_MASK 0x0Fu
#define PROTOCOL_REQUIREMENT_ASSOCIATED_TYPE 7u

static const void *associated_type(const void *type, const uint8_t *protocol, int position) {
	uint32_t in_signature, requirements;
	memcpy(&in_signature, protocol + 12, sizeof(in_signature));
	memcpy(&requirements, protocol + 16, sizeof(requirements));
	const uint8_t *requirement = protocol + 24 + 12u * in_signature;
	int seen = 0;
	for (uint32_t i = 0; i < requirements; i++) {
		uint32_t flags;
		memcpy(&flags, requirement + 8u * i, sizeof(flags));
		if ((flags & PROTOCOL_REQUIREMENT_KIND_MASK) != PROTOCOL_REQUIREMENT_ASSOCIATED_TYPE) {
			continue;
		}
		if (seen++ != position) {
			continue;
		}
		const void *table = swift_conformsToProtocol(type, protocol);
		if (!table) {
			return NULL;
		}
		return swift_getAssociatedTypeWitness(0, table, type, requirement - 8, requirement + 8u * i)
		    .value;
	}
	return NULL;
}

static const uint8_t *requirement_protocol(const uint8_t *requirement) {
	int32_t delta;
	memcpy(&delta, requirement + 8, sizeof(delta));
	if (!delta || (delta & 2)) {
		return NULL;  // none, or an Objective-C protocol
	}
	const char *to = (const char *)requirement + 8 + (delta & ~3);
	return (delta & 1) ? strip(*(const void *const *)to) : (const uint8_t *)to;
}

static size_t symbolic_length(const char *name) {
	size_t i = 0;
	for (;;) {
		uint8_t c = (uint8_t)name[i];
		if (!c) {
			return i;
		}
		if (c >= 0x01 && c <= 0x17) {
			i += 5;
		} else if (c >= 0x18 && c <= 0x1F) {
			i += 1 + sizeof(void *);
		} else {
			i++;
		}
	}
}

static int evaluate_dependent(struct evaluation *e, int n, long element, struct value *out) {
	int base = mt_child(e->tree, n, 0), name = mt_child(e->tree, n, 1),
	    protocol_node = mt_child(e->tree, n, 2);
	const void *type;
	if (!evaluate_type(e, base, element, &type)) {
		return 0;
	}
	const struct mt_node *nm = &e->tree->node[name];
	const char *text = e->tree->spelling + nm->spelling;
	size_t size = nm->spelled;
	while (size && *text >= '0' && *text <= '9') {
		text++;
		size--;
	}
	const uint8_t *protocol = NULL;
	int position = -1;
	if (protocol_node >= 0) {
		const struct mt_node *p = &e->tree->node[protocol_node];
		if (p->kind != MT_REFERENCE || p->ref != MT_REF_PROTOCOL) {
			return fail(e, "an associated type's protocol named by text");
		}
		protocol = p->target;
		position = associated_position(protocol, text, size);
	} else if (is_parameter(e->tree, base) && e->c && e->c->valid) {
		// No protocol written: one the parameter is required to conform to declares it.
		const struct mt_node *b = &e->tree->node[base];
		unsigned bd, bi;
		parameter_position(e->tree->spelling + b->spelling, b->spelled, &bd, &bi);
		const struct signature *s = &e->c->s;
		for (unsigned r = 0; r < s->requirements && position < 0; r++) {
			const uint8_t *req = s->requirement + 12u * r;
			uint32_t flags;
			memcpy(&flags, req, sizeof(flags));
			if ((flags & KIND_MASK) != REQ_KIND_PROTOCOL) {
				continue;
			}
			const char *param = relative(req + 4);
			unsigned rd, ri;
			if (!param || !parameter_position(param, symbolic_length(param), &rd, &ri) ||
			    rd != bd || ri != bi) {
				continue;
			}
			const uint8_t *candidate = requirement_protocol(req);
			int at = candidate ? associated_position(candidate, text, size) : -1;
			if (at >= 0) {
				protocol = candidate;
				position = at;
			}
		}
	}
	if (!protocol || position < 0) {
		return fail(e, "an associated type whose protocol was not found");
	}
	const void *witness = associated_type(type, protocol, position);
	if (!witness) {
		return fail(e, "an associated type's witness");
	}
	out->kind = VALUE_TYPE;
	out->type = witness;
	return 1;
}

static int evaluate(struct evaluation *e, int n, long element, struct value *out) {
	const struct mt_tree *t = e->tree;
	const struct mt_node *nd = &t->node[n];
	if (is_parameter(t, n)) {
		if (!parameter_value(e, t->spelling + nd->spelling, nd->spelled, out)) {
			return 0;
		}
		if (out->kind == VALUE_PACK && element >= 0) {
			if ((size_t)element >= out->count) {
				return fail(e, "packs of different lengths in one expansion");
			}
			out->kind = VALUE_TYPE;
			out->type = out->element[element];
		}
		return 1;
	}
	if (!is_open(t, n) && nd->kind != MT_BOUND && nd->kind != MT_OPTIONAL) {
		out->kind = VALUE_TYPE;
		return (out->type = closed_type(e, n)) != NULL;
	}
	switch (nd->kind) {
	case MT_TUPLE:
		return evaluate_tuple(e, n, element, out);
	case MT_PACK:
		return evaluate_pack(e, n, element, out);
	case MT_BOUND:
		if (!is_open(t, n)) {
			// Closed, but its type may have packs, which only this can make.
			const uint8_t *d = head_descriptor(e, mt_child(t, n, 0));
			if (!d || !has_packs(d)) {
				out->kind = VALUE_TYPE;
				return (out->type = closed_type(e, n)) != NULL;
			}
		}
		return evaluate_bound(e, n, element, out);
	case MT_OPTIONAL:
		if (!is_open(t, n)) {
			out->kind = VALUE_TYPE;
			return (out->type = closed_type(e, n)) != NULL;
		}
		return evaluate_optional(e, n, element, out);
	case MT_DEPENDENT:
		return evaluate_dependent(e, n, element, out);
	case MT_EXPANSION:
		return fail(e, "an expansion outside a tuple or a pack");
	default:
		return fail(e, "a part of a kind this does not evaluate");
	}
}

static enum mt_ref classify(const uint8_t *marker, const void **target, void *context) {
	(void)context;
	int32_t delta;
	memcpy(&delta, marker + 1, sizeof(delta));
	const void *at = delta ? (const char *)(marker + 1) + delta : NULL;
	if (at && *marker == MT_CONTEXT_INDIRECT) {
		at = strip(*(const void *const *)at);
	}
	*target = at;
	if (!at) {
		return MT_REF_UNUSABLE;
	}
	uint32_t flags;
	memcpy(&flags, at, sizeof(flags));
	uint32_t kind = flags & KIND_MASK;
	return kind == KIND_PROTOCOL ? MT_REF_PROTOCOL
	       : kind == 4           ? MT_REF_OPAQUE
	       : (kind & 0x10)       ? MT_REF_TYPE
	                             : MT_REF_UNUSABLE;
}

// Evaluates `name` in context `c`; the type, or NULL with `*why` saying what stopped it.
static const void *evaluate_name(const char *name, size_t length, const struct context *c,
                                 struct value *result, const char **why) {
	struct evaluation e = {0};
	e.tree = malloc(sizeof(*e.tree));
	e.writer = malloc(sizeof(*e.writer));
	e.buffer = malloc(NAME_BUFFER);
	e.c = c;
	const void *type = NULL;
	struct value v = {0};
	if (!e.tree || !e.writer || !e.buffer) {
		e.why = "no memory";
	} else if (!mt_read(e.tree, name, length, classify, NULL)) {
		e.why = e.tree->why;
	} else if (evaluate(&e, e.tree->root, -1, &v)) {
		type = v.kind == VALUE_TYPE ? v.type : NULL;
		if (result) {
			*result = v;
		}
		if (!type && !result) {
			e.why = "a pack where a type was asked for";
		}
	}
	free(e.tree);
	free(e.writer);
	free(e.buffer);
	if (why) {
		*why = e.why;
	}
	return type;
}

// Key arguments the 5.9 way for `descriptor` given every parameter's value: a count per shape
// class, each parameter's type or interned pack, then each key requirement's witness table or
// interned pack of them -- each requirement's subject found by evaluating its name over the
// arguments laid so far.
static int instantiate(struct evaluation *e, const uint8_t *descriptor, const struct value *args,
                       unsigned nargs, struct value *out) {
	struct context c = {0};
	if (!read_signature(descriptor, &c.s)) {
		return fail(e, "a bound generic of a type that is not generic");
	}
	if (nargs != c.s.params) {
		return fail(e, "a bound generic with a different number of arguments");
	}
	const void **key = calloc(c.s.key + 2, sizeof(void *));
	unsigned at = c.s.shapes;
	for (unsigned p = 0; p < c.s.params; p++) {
		if (!(c.s.param[p] & PARAM_KEY)) {
			continue;
		}
		if ((c.s.param[p] & PARAM_KIND_MASK) == PARAM_PACK) {
			int shape = pack_shape(&c.s, PACK_KIND_METADATA, at);
			if (args[p].kind != VALUE_PACK || shape < 0) {
				free(key);
				return fail(e, "a pack parameter's argument");
			}
			key[shape] = (const void *)args[p].count;
			key[at] = (const void *)intern(args[p].element, args[p].count);
		} else {
			if (args[p].kind != VALUE_TYPE) {
				free(key);
				return fail(e, "a pack for a parameter that is not one");
			}
			key[at] = args[p].type;
		}
		at++;
	}
	c.arguments = key;
	c.valid = 1;
	for (unsigned r = 0; r < c.s.requirements; r++) {
		const uint8_t *req = c.s.requirement + 12u * r;
		uint32_t flags;
		memcpy(&flags, req, sizeof(flags));
		if (!(flags & REQ_KEY)) {
			continue;
		}
		const uint8_t *protocol = requirement_protocol(req);
		const char *param = relative(req + 4);
		if ((flags & KIND_MASK) != REQ_KIND_PROTOCOL || !protocol || !param) {
			free(key);
			return fail(e, "a key requirement this does not make");
		}
		struct value subject;
		const char *why = NULL;
		evaluate_name(param, symbolic_length(param), &c, &subject, &why);
		if (why) {
			free(key);
			return fail(e, why);
		}
		if (flags & REQ_PACK) {
			const void *tables[MAX_ELEMENTS];
			if (subject.kind != VALUE_PACK || subject.count > MAX_ELEMENTS) {
				free(key);
				return fail(e, "a pack requirement on something that is not a pack");
			}
			for (size_t k = 0; k < subject.count; k++) {
				if (!(tables[k] = swift_conformsToProtocol(subject.element[k], protocol))) {
					free(key);
					return fail(e, "a pack element does not conform");
				}
			}
			key[at] = (const void *)intern(tables, subject.count);
		} else {
			if (subject.kind != VALUE_TYPE ||
			    !(key[at] = swift_conformsToProtocol(subject.type, protocol))) {
				free(key);
				return fail(e, "an argument does not conform");
			}
		}
		at++;
	}
	if (at != c.s.key) {
		TRACE("%s: laid %u key words, its header says %u\n", descriptor_name(descriptor), at,
		      c.s.key);
	}
	const void *metadata = generic_metadata(descriptor, key);
	free(key);
	if (!metadata) {
		return fail(e, "the generic type did not form");
	}
	out->kind = VALUE_TYPE;
	out->type = metadata;
	return 1;
}

// ---- the lookup ----

// The registers swift_getTypeByMangledName's override gets: the request, the name, the generic
// arguments, the two substitution functions (std::function objects, by address), the
// implementation, and where the answer goes.
struct lookup_registers {
	uintptr_t request;
	const char *name;
	size_t length;
	const void *const *arguments;
	const void *substitute;
	const void *witness;
	const void *implementation;
	void *answer;
};

// The descriptor whose arguments `arguments` are, where the substitution function is the
// runtime's lambda over a SubstGenericParametersFromMetadata built from metadata or a context
// descriptor: libc++'s std::function keeps its callable's address after a three-word buffer, the
// callable keeps the lambda after its vtable, and the lambda keeps its capture's address; the
// substitutions start with their source kind (0, metadata), then the descriptor and the arguments.
// The arguments it holds have to be the ones the lookup was given.
// An aligned address in the user range: anything a capture holds that is not one is not read.
static int plausible(const void *p) {
	uintptr_t v = (uintptr_t)p;
	return v >= 0x100000000ull && v < 0x0000800000000000ull && !(v & 7);
}

static const uint8_t *substitution_descriptor(const void *function, const void *const *arguments) {
	if (!plausible(function) || !arguments) {
		return NULL;
	}
	const void *callable = *(const void *const *)((const char *)function + 0x18);
	if (!plausible(callable)) {
		return NULL;
	}
	const uint8_t *substitutions = *(const void *const *)((const char *)callable + 8);
	if (!plausible(substitutions)) {
		return NULL;
	}
	uint32_t kind;
	memcpy(&kind, substitutions, sizeof(kind));
	const uint8_t *descriptor = *(const void *const *)(substitutions + 8);
	const void *const *held = *(const void *const *const *)(substitutions + 16);
	return kind == 0 && held == arguments ? descriptor : NULL;
}

static int holds_pack(const char *name, size_t length) {
	for (size_t i = 0; i + 1 < length;) {
		uint8_t c = (uint8_t)name[i];
		if (c >= 0x01 && c <= 0x17) {
			i += 5;
			continue;
		}
		if (c >= 0x18 && c <= 0x1F) {
			i += 1 + sizeof(void *);
			continue;
		}
		if (c == 'Q' && (name[i + 1] == 'p' || name[i + 1] == 'P')) {
			return 1;
		}
		i++;
	}
	return 0;
}

// Answers the lookup, writing the runtime's answer object (TypeLookupErrorOr<TypeInfo>: the
// metadata, its state, the ownership, and a 16-bit tag that is 0 for a type), or 0 to leave it to
// the runtime.
__attribute__((visibility("default"), used)) int oslift_pack_answer(struct lookup_registers *r) {
	if (!active || !r->name || !r->length) {
		return 0;
	}
	const uint8_t *descriptor = substitution_descriptor(r->substitute, r->arguments);
	int packed_context = descriptor && has_packs(descriptor);
	if (!packed_context && !holds_pack(r->name, r->length)) {
		return 0;
	}
	struct context c = {0};
	if (descriptor && read_signature(descriptor, &c.s)) {
		c.arguments = r->arguments;
		c.valid = 1;
	}
	const char *why = NULL;
	const void *type = evaluate_name(r->name, r->length, &c, NULL, &why);
	if (tracing) {
		char shown[160];
		size_t k = 0;
		for (size_t i = 0; i < r->length && k + 5 < sizeof(shown); i++) {
			uint8_t ch = (uint8_t)r->name[i];
			if (ch >= 0x01 && ch <= 0x17 && i + 4 < r->length) {
				k += (size_t)snprintf(shown + k, sizeof(shown) - k, "{%02x}", ch);
				i += 4;
			} else {
				shown[k++] = (ch >= 0x20 && ch < 0x7F) ? (char)ch : '?';
			}
		}
		shown[k] = 0;
		TRACE("%s in %s: %s%s\n", shown, descriptor ? descriptor_name(descriptor) : "no context",
		      type ? "answered" : "left to the runtime: ", type ? "" : (why ? why : "?"));
	}
	if (!type) {
		return 0;
	}
	char *answer = r->answer;
	memset(answer, 0, 0x18);
	memcpy(answer, &type, sizeof(type));
	uint16_t tag = 0;
	memcpy(answer + 0x18, &tag, sizeof(tag));
	return 1;
}

// ---- why a lookup failed: the smallest part of the name that fails on its own ----
//
// The runtime fails a whole name for one part of it and says nothing of which. Each type node of
// the name, children first, is written out alone and looked up in the lookup's own context; the
// first that fails while every type under it resolves is the culprit. Lookups made while
// explaining are not explained themselves.
static __thread int explaining;

__attribute__((visibility("default"), used)) int oslift_explaining_lookup(void) {
	return explaining;
}

static int part_resolves(struct evaluation *e, int n, const uint8_t *descriptor,
                         const void *const *arguments, char *shown, size_t shown_size,
                         int *culprit) {
	const struct mt_node *nd = &e->tree->node[n];
	int children_ok = 1;
	// A bound generic's or an opaque type's first child is what the arguments apply to.
	int first = nd->kind == MT_BOUND || nd->kind == MT_OPAQUE;
	for (int i = first; i < nd->count; i++) {
		int c = mt_child(e->tree, n, i);
		if (c >= 0 && (e->tree->node[c].flags & MT_IS_TYPE) &&
		    !part_resolves(e, c, descriptor, arguments, shown, shown_size, culprit)) {
			children_ok = 0;
		}
	}
	if (*culprit >= 0) {
		return 0;
	}
	if (!children_ok) {
		return 0;
	}
	int root = e->tree->root;
	e->tree->root = n;
	size_t text = mt_write(e->writer, e->tree, e->buffer, NAME_BUFFER, no_replacement, NULL);
	e->tree->root = root;
	if (!text) {
		return 1;  // cannot be tried alone; taken as fine
	}
#if __has_feature(ptrauth_calls)
	for (int i = 0; i < e->writer->refs; i++) {
		void **slot = (void **)(void *)(e->buffer + e->writer->slot_at[i]);
		*slot = ptrauth_sign_unauthenticated(
		    *slot, ptrauth_key_asda,
		    ptrauth_blend_discriminator(slot, INDIRECT_REFERENCE_DISCRIMINATOR));
	}
#endif
	if (swift_getTypeByMangledNameInContext(e->buffer, text, descriptor, arguments)) {
		return 1;
	}
	extern int oslift_describe_mangled_name(const char *, size_t, char *, size_t);
	oslift_describe_mangled_name(e->buffer, text, shown, shown_size);
	*culprit = n;
	return 0;
}

__attribute__((visibility("default"), used)) void oslift_explain_failed_lookup(
    struct lookup_registers *r) {
	if (explaining) {
		return;
	}
	explaining = 1;
	const uint8_t *descriptor = substitution_descriptor(r->substitute, r->arguments);
	struct evaluation e = {0};
	e.tree = malloc(sizeof(*e.tree));
	e.writer = malloc(sizeof(*e.writer));
	e.buffer = malloc(NAME_BUFFER);
	char shown[1024] = "";
	int culprit = -1;
	if (e.tree && e.writer && e.buffer && mt_read(e.tree, r->name, r->length, classify, NULL)) {
		part_resolves(&e, e.tree->root, descriptor, r->arguments, shown, sizeof(shown), &culprit);
		if (culprit >= 0 && culprit != e.tree->root) {
			fprintf(stderr, "[oslift] lookup failed at: %s  (in %s)\n", shown,
			        descriptor ? descriptor_name(real_descriptor(descriptor)) : "no context");
			// What each of its requirements comes to, where it is a generic type.
			if (e.tree->node[culprit].kind == MT_BOUND) {
				extern void oslift_report_failed_lookup(const char *, size_t, const void *,
				                                        const void *const *);
				int root = e.tree->root;
				e.tree->root = culprit;
				char *own = malloc(NAME_BUFFER);
				size_t text = own ? mt_write(e.writer, e.tree, own, NAME_BUFFER, no_replacement,
				                             NULL)
				                  : 0;
				e.tree->root = root;
#if __has_feature(ptrauth_calls)
				for (int i = 0; text && i < e.writer->refs; i++) {
					void **slot = (void **)(void *)(own + e.writer->slot_at[i]);
					*slot = ptrauth_sign_unauthenticated(
					    *slot, ptrauth_key_asda,
					    ptrauth_blend_discriminator(slot, INDIRECT_REFERENCE_DISCRIMINATOR));
				}
#endif
				if (text) {
					explaining = 0;
					oslift_report_failed_lookup(own, text, descriptor, r->arguments);
					explaining = 1;
				}
			}
		} else if (culprit == e.tree->root) {
			fprintf(stderr, "[oslift] lookup failed as a whole: every part resolves alone (in "
			                "%s)\n",
			        descriptor ? descriptor_name(real_descriptor(descriptor)) : "no context");
		}
	} else if (e.tree) {
		fprintf(stderr, "[oslift] lookup failed, unread here: %s at byte %zu\n",
		        e.tree->why ? e.tree->why : "?", e.tree->stopped);
	}
	free(e.tree);
	free(e.writer);
	free(e.buffer);
	explaining = 0;
}

static int os_major(void) {
	char version[32] = {0};
	size_t length = sizeof(version) - 1;
	if (sysctlbyname("kern.osproductversion", version, &length, NULL, 0) != 0) {
		return 0;
	}
	return atoi(version);
}

typedef void (*hook_fn)(void *symbol, void *replacement, void **original);

__attribute__((constructor)) static void oslift_install_pack_support(void) {
	int major = os_major();
	if (!major || major >= 17) {
		return;
	}
	const char *t = getenv("OSLIFT_TRACE_PACKS");
	tracing = t && *t == '1';
	hook_fn hook = (hook_fn)dlsym(RTLD_DEFAULT, "MSHookFunction");
	if (!hook) {
		void *ellekit = dlopen("/var/jb/usr/lib/libellekit.dylib", RTLD_LAZY);
		hook = ellekit ? (hook_fn)dlsym(ellekit, "MSHookFunction") : NULL;
	}
	if (!hook) {
		fprintf(stderr, "[oslift] packs: no MSHookFunction in this process; types with "
		                "parameter packs will not form\n");
		return;
	}
	hook((void *)&swift_getGenericMetadata, (void *)&oslift_getGenericMetadata,
	     (void **)&original_generic_metadata);
	if (!original_generic_metadata) {
		fprintf(stderr, "[oslift] packs: swift_getGenericMetadata could not be hooked\n");
		return;
	}
	active = 1;
}

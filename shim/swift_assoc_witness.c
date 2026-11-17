// Answers for the Failure associated type AsyncSequence and AsyncIteratorProtocol gained in iOS 18
// and this OS's protocol descriptors do not declare.
//
// Both accessors turn a requirement descriptor into a slot index by subtracting the protocol's
// requirement base, so a descriptor the loader could not place indexes the witness table at a wild
// offset. The guard is therefore a range check rather than a NULL check: a descriptor that
// resolved to a stub elsewhere in the shim is just as far out of range as zero.
//
// The substitute has to be the type the app's own witness names, because the runtime derives
// layout from it; assoc_recover.c reads that witness, falling back to `any Error`. Never is a last
// resort only: it is zero-sized and uninhabited, so it is wrong for any Failure a value can be
// held in.
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "oslift_shim.h"

// A requirement descriptor further than this from the protocol's requirement base is not a slot
// in any real protocol, so it is one the loader could not place.
#define MAX_REQUIREMENTS 1024

// The app also asks for the same associated type as a mangled name -- the member name, the
// protocol, and an operator naming the generic parameter it is a member of -- which reaches
// neither accessor: the runtime looks the member up in the protocol descriptor's associated type
// names, does not find Failure, and returns null before any witness is consulted.
#define FAILURE_MEMBER "7Failure"
#define ASYNC_SEQUENCE_SUB "Sci"
#define ASYNC_ITERATOR_SUB "ScI"
#define SUBSTITUTION_LENGTH 3
// `Qz` is a member of the first generic parameter. Any other form names a parameter this cannot
// identify from the arguments alone, and is left to fail rather than answered for the wrong type.
#define FIRST_PARAMETER_MEMBER "Qz"

// How many conforming types are reported for before the table is full.
#define MAX_REPORTED 16

static const void *async_sequence_proto;
static const void *async_iterator_proto;

static const void *never_metadata;
static const void *never_error_witness;
// The requirement bases of the two protocols that gained Failure: outside these two the call goes
// through and fails as it would without the shim.
static const void *async_sequence_base;
static const void *async_iterator_base;

// OSLIFT_FAILURE=never answers with Never instead of the app's own type, so the two can be
// compared on a device without a rebuild.
static int answer_never(void) {
	static int cached = -1;
	if (cached < 0) {
		const char *mode = getenv("OSLIFT_FAILURE");
		cached = mode && strcmp(mode, "never") == 0;
	}
	return cached;
}

// Once, because both accessors are hot enough that a dlsym per call would show.
__attribute__((constructor)) static void oslift_load_fallbacks(void) {
	never_metadata = dlsym(RTLD_DEFAULT, "$ss5NeverON");
	never_error_witness = dlsym(RTLD_DEFAULT, "$ss5NeverOs5ErrorsWP");
	async_sequence_base = dlsym(RTLD_DEFAULT, "$sSciTL");
	async_iterator_base = dlsym(RTLD_DEFAULT, "$sScITL");
	async_sequence_proto = dlsym(RTLD_DEFAULT, "$sSciMp");
	async_iterator_proto = dlsym(RTLD_DEFAULT, "$sScIMp");
	if (!never_metadata || !never_error_witness) {
		fprintf(stderr, "[oslift] Never metadata %p / Error witness %p: missing associated "
		                "types will crash rather than resolve\n",
		        never_metadata, never_error_witness);
	}
}

static int placed(const void *req_base, const void *requirement) {
	uintptr_t delta = (uintptr_t)requirement - (uintptr_t)req_base;
	return requirement && delta < MAX_REQUIREMENTS * sizeof(void *) &&
	       (delta & (sizeof(void *) - 1)) == 0;
}

// An unplaced requirement of any other protocol is left to fail rather than answered with a type
// whose layout would then be used to copy real values.
static int substitutable(const void *req_base, const void *requirement) {
	if (placed(req_base, requirement)) {
		return 0;
	}
	if (req_base != async_sequence_base && req_base != async_iterator_base) {
		fprintf(stderr, "[oslift] unplaced requirement %p of protocol at %p is not one this shim "
		                "can answer for\n",
		        requirement, req_base);
		return 0;
	}
	return 1;
}

// Whether this is the first time the conforming type has been answered for, so the caller can
// attach a one-off dump of the table rather than one per call.
static int report(const char *what, const void *conforming_type) {
	// Both accessors are called from arbitrary threads, so the slot is claimed atomically: a plain
	// read-then-increment can let two threads past the bound and write past the array.
	static const void *seen[MAX_REPORTED];
	static _Atomic unsigned count;
	unsigned seen_count = __c11_atomic_load(&count, __ATOMIC_ACQUIRE);
	for (unsigned i = 0; i < seen_count && i < MAX_REPORTED; i++) {
		if (seen[i] == conforming_type) {
			return 0;
		}
	}
	unsigned slot = __c11_atomic_fetch_add(&count, 1, __ATOMIC_ACQ_REL);
	// Past the end there is nowhere to record that this type has been seen, so reporting it would
	// report it again on every later call, on a path the app takes thousands of times.
	if (slot >= MAX_REPORTED) {
		return 0;
	}
	seen[slot] = conforming_type;
	fprintf(stderr, "[oslift] %s for type %p has no descriptor on this OS; substituting\n", what,
	        conforming_type);
	return 1;
}

SWIFTCALL MetadataResponse oslift_getAssociatedTypeWitness(size_t request, void *wtable,
                                                           const void *conforming_type,
                                                           const void *req_base,
                                                           const void *assoc_type) {
	if (substitutable(req_base, assoc_type)) {
		const void *answer = answer_never() ? NULL
		                                    : oslift_failure_type(wtable, conforming_type, req_base);
		if (report("associated type", conforming_type)) {
			oslift_dump_witness_table("associated type", wtable, conforming_type, req_base,
			                          assoc_type);
			oslift_report_failure_answer(answer);
		}
		if (!answer) {
			answer = never_metadata;
		}
		if (answer) {
			return (MetadataResponse){answer, 0};
		}
	}
	if (placed(req_base, assoc_type)) {
		oslift_trace_associated_type(wtable, conforming_type, req_base, assoc_type);
	}
	return swift_getAssociatedTypeWitness(request, wtable, conforming_type, req_base, assoc_type);
}

SWIFTCALL const void *oslift_getAssociatedConformanceWitness(void *wtable,
                                                             const void *conforming_type,
                                                             const void *assoc_type,
                                                             const void *req_base,
                                                             const void *assoc_conformance) {
	if (substitutable(req_base, assoc_conformance)) {
		const void *answer =
		    answer_never() ? NULL : oslift_failure_conformance(wtable, conforming_type, req_base);
		if (report("associated conformance", conforming_type)) {
			oslift_dump_witness_table("associated conformance", wtable, conforming_type, req_base,
			                          assoc_conformance);
			fprintf(stderr, "[oslift] associated conformance answered with %p\n", answer);
		}
		if (!answer) {
			answer = never_error_witness;
		}
		if (answer) {
			return answer;
		}
	}
	return swift_getAssociatedConformanceWitness(wtable, conforming_type, assoc_type, req_base,
	                                             assoc_conformance);
}

// The substitute for a mangled name that asks for Failure, or NULL for any other name.
static const void *failure_by_name(const char *name, size_t length, const void *const *args) {
	size_t member = sizeof(FAILURE_MEMBER) - 1;
	size_t tail = sizeof(FIRST_PARAMETER_MEMBER) - 1;
	if (length != member + SUBSTITUTION_LENGTH + tail || !name ||
	    memcmp(name, FAILURE_MEMBER, member) != 0 ||
	    memcmp(name + member + SUBSTITUTION_LENGTH, FIRST_PARAMETER_MEMBER, tail) != 0) {
		return NULL;
	}
	const void *proto = NULL;
	const void *req_base = NULL;
	if (memcmp(name + member, ASYNC_SEQUENCE_SUB, SUBSTITUTION_LENGTH) == 0) {
		proto = async_sequence_proto;
		req_base = async_sequence_base;
	} else if (memcmp(name + member, ASYNC_ITERATOR_SUB, SUBSTITUTION_LENGTH) == 0) {
		proto = async_iterator_proto;
		req_base = async_iterator_base;
	} else {
		return NULL;
	}

	// The member is of the first generic parameter, so the conforming type is the first argument.
	const void *conforming_type = args ? args[0] : NULL;
	void *wtable = NULL;
	if (conforming_type && proto) {
		wtable = (void *)swift_conformsToProtocol(conforming_type, proto);
	}
	const void *answer = wtable ? oslift_failure_type(wtable, conforming_type, req_base)
	                            : oslift_any_error_type();
	if (report("associated type named in a mangled name", conforming_type)) {
		oslift_report_failure_answer(answer);
	}
	return answer;
}

// One place for every mangled-name lookup the shim sees. dyld does not redirect a call the
// defining image makes, so the shim's own callers -- the "2" form of the entry point, which the
// shim defines rather than this OS, and the forwards through self_interpose.c -- call this
// directly instead of reaching the interpose below.
const void *oslift_lookup_type_by_name(const char *name, size_t length, const void *context,
                                       const void *const *args) {
	oslift_trace_type_name(name, length);
	// A name referring to a descriptor through an empty slot is not asked of the runtime at all.
	const void *slot = NULL;
	const void *result = NULL;
	int unresolvable = oslift_name_has_unresolvable_reference(name, length, &slot);
	// A name carrying a reference this demangler has no case for is not asked of the runtime
	// either: it may answer with one of the generic arguments rather than failing.
	if (!unresolvable && !oslift_name_needs_rewrite_first(name, length)) {
		result = swift_getTypeByMangledNameInContext(name, length, context, args);
	}
	if (!result) {
		size_t rewritten_length = 0;
		const char *rewritten = oslift_rewrite_for_this_demangler(name, length,
		                                                          &rewritten_length);
		if (rewritten) {
			result = swift_getTypeByMangledNameInContext(rewritten, rewritten_length, context,
			                                             args);
			oslift_report_rewrite(name, length, rewritten, rewritten_length, result);
		}
	}
	// The runtime's override answers a name whose reference it turns down with a neutral argument
	// where it can; one with an empty slot never reaches it, so it is asked here.
	if (!result && unresolvable) {
		const char *neutral = NULL;
		size_t neutral_length = 0;
		if (oslift_neutral_rewrite(name, length, &neutral, &neutral_length)) {
			result = swift_getTypeByMangledNameInContext(neutral, neutral_length, context, args);
		}
	}
	if (!result && unresolvable) {
		oslift_report_unresolvable(slot, name);
	}
	if (!result) {
		result = failure_by_name(name, length, args);
	}
	if (!result) {
		oslift_report_failed_lookup(name, length, context, args);
	}
	oslift_trace_type_lookup(name, length, result);
	return result;
}

const void *oslift_substitute_failed_lookup(const char *name, size_t length, const void *context,
                                            const void *const *args, const void *result) {
	if (!result) {
		result = failure_by_name(name, length, args);
	}
	if (!result) {
		oslift_report_failed_lookup(name, length, context, args);
	}
	oslift_trace_type_lookup(name, length, result);
	return result;
}

static const void *oslift_getTypeByMangledNameInContext(const char *name, size_t length,
                                                        const void *context,
                                                        const void *const *args) {
	return oslift_lookup_type_by_name(name, length, context, args);
}

__attribute__((used, section("__DATA,__interpose"))) static const void *const
    oslift_interpose_assoc_type[2] = {(const void *)&oslift_getAssociatedTypeWitness,
                                      (const void *)&swift_getAssociatedTypeWitness};

__attribute__((used, section("__DATA,__interpose"))) static const void *const
    oslift_interpose_type_lookup[2] = {(const void *)&oslift_getTypeByMangledNameInContext,
                                       (const void *)&swift_getTypeByMangledNameInContext};


__attribute__((used, section("__DATA,__interpose"))) static const void *const
    oslift_interpose_assoc_conformance[2] = {
        (const void *)&oslift_getAssociatedConformanceWitness,
        (const void *)&swift_getAssociatedConformanceWitness};

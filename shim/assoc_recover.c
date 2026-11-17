// Recovers the type an app declared for an associated type this OS's protocol does not have.
//
// The app's conformance descriptor lists a resilient witness per requirement, each naming its
// requirement through an imported per-requirement symbol. A requirement this OS lacks has no
// symbol to import, so the loader leaves that pointer NULL and the runtime skips the witness --
// but the witness is still in the binary, and for an associated type it is a mangled type name.
// Which entry to read is decided by elimination: only the NULL ones are candidates, and one is
// accepted only if its witness resolves to a type.
//
// Answering Never for a Failure that is really `any Error` would tell the runtime the type is
// uninhabited and zero-sized where the app's code has a 40-byte existential, so every size the
// runtime derives from it -- task context, async frame, box -- would come out wrong.
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>

#include "oslift_shim.h"

// A conformance with more witnesses than this, or a requirement further than this from the
// protocol's base, means the layout read here is not the layout in front of us.
#define MAX_WITNESSES 64
#define MAX_REQUIREMENTS 1024

// Protocol conformance descriptor layout and flags.
#define CONFORMANCE_FLAGS 12
#define CONFORMANCE_TRAILING 16
#define CONFORMANCE_RETROACTIVE (1u << 6)
#define CONFORMANCE_NUM_CONDITIONAL_SHIFT 8
#define CONFORMANCE_NUM_CONDITIONAL_MASK 0xFFu
#define CONFORMANCE_HAS_RESILIENT_WITNESSES (1u << 16)

#define GENERIC_REQUIREMENT_SIZE 12

// A witness pointer with this bit set is a mangled name to resolve rather than a direct answer.
#define WITNESS_IS_MANGLED_NAME 1

// Mangled names embed symbolic references: a marker byte in this range plus a 4-byte offset,
// whose bytes may include NUL, so the length cannot come from strlen.
#define SYMBOLIC_FIRST 0x01
#define SYMBOLIC_LAST 0x17
#define SYMBOLIC_PAYLOAD 4

static const void *error_protocol;
static const void *any_error;
static const void *never_type;
static const void *async_sequence_base;

// A struct's metadata: its kind, its descriptor, then its generic arguments -- the type parameters
// in order and after them a witness table per conformance requirement.
#define STRUCT_METADATA_KIND 0x200
#define METADATA_DESCRIPTOR 1
#define METADATA_ARGUMENTS 2

// This OS's own async sequences have conformances with no Failure to read, written before iOS 18
// gave the protocols one, so their answer is what iOS 18 declares instead
// (_Concurrency.swiftinterface's `@_implements(..., Failure)` typealiases). Without it an operator
// over the app's own sequence said `any Error` where the app's code has Base.Failure, and the
// operators' next(isolation:) (concurrency_isolation.swift) wrote an error of the wrong type into
// the caller's buffer. A sequence and its Iterator share the generic arguments.
enum declared_failure {
	// Base.Failure, Base being the first argument, its AsyncSequence table the one after the
	// type parameters.
	BASE_FAILURE,
	// The Failure type parameter, the second argument.
	SECOND_PARAMETER,
	NEVER,
};

static struct {
	const char *descriptor;
	enum declared_failure failure;
	unsigned parameters;
	const void *resolved;
} declared[] = {
    {"$ss16AsyncMapSequenceVMn", BASE_FAILURE, 2},
    {"$ss16AsyncMapSequenceV8IteratorVMn", BASE_FAILURE, 2},
    {"$ss19AsyncFilterSequenceVMn", BASE_FAILURE, 1},
    {"$ss19AsyncFilterSequenceV8IteratorVMn", BASE_FAILURE, 1},
    {"$ss19AsyncPrefixSequenceVMn", BASE_FAILURE, 1},
    {"$ss19AsyncPrefixSequenceV8IteratorVMn", BASE_FAILURE, 1},
    {"$ss20AsyncFlatMapSequenceVMn", BASE_FAILURE, 2},
    {"$ss20AsyncFlatMapSequenceV8IteratorVMn", BASE_FAILURE, 2},
    {"$ss22AsyncDropFirstSequenceVMn", BASE_FAILURE, 1},
    {"$ss22AsyncDropFirstSequenceV8IteratorVMn", BASE_FAILURE, 1},
    {"$ss22AsyncDropWhileSequenceVMn", BASE_FAILURE, 1},
    {"$ss22AsyncDropWhileSequenceV8IteratorVMn", BASE_FAILURE, 1},
    {"$ss23AsyncCompactMapSequenceVMn", BASE_FAILURE, 2},
    {"$ss23AsyncCompactMapSequenceV8IteratorVMn", BASE_FAILURE, 2},
    {"$ss24AsyncPrefixWhileSequenceVMn", BASE_FAILURE, 1},
    {"$ss24AsyncPrefixWhileSequenceV8IteratorVMn", BASE_FAILURE, 1},
    {"$sScSMn", NEVER, 0},
    {"$sScS8IteratorVMn", NEVER, 0},
    {"$sScsMn", SECOND_PARAMETER, 0},
    {"$sScs8IteratorVMn", SECOND_PARAMETER, 0},
    {"$sScGMn", NEVER, 0},
    {"$sScG8IteratorVMn", NEVER, 0},
    {"$sScgMn", SECOND_PARAMETER, 0},
    {"$sScg8IteratorVMn", SECOND_PARAMETER, 0},
};

// Types are resolved through the shim's own lookup, which rewrites names this OS's demangler cannot
// parse, and it is called by name: the shim interposes swift_getTypeByMangledNameInContext, and a
// dlsym of an interposed name answers with the interposer anyway.
__attribute__((constructor)) static void oslift_load_recovery(void) {
	error_protocol = dlsym(RTLD_DEFAULT, "$ss5ErrorMp");
	// `any Error` is what Swift 6 defaults AsyncIteratorProtocol.Failure to.
	any_error = oslift_lookup_type_by_name("s5Error_p", sizeof("s5Error_p") - 1, NULL, NULL);
	never_type = dlsym(RTLD_DEFAULT, "$ss5NeverON");
	async_sequence_base = dlsym(RTLD_DEFAULT, "$sSciTL");
	for (size_t i = 0; i < sizeof(declared) / sizeof(declared[0]); i++) {
		declared[i].resolved = dlsym(RTLD_DEFAULT, declared[i].descriptor);
	}
}

static size_t mangled_length(const char *name) {
	size_t i = 0;
	while (name[i]) {
		unsigned char b = (unsigned char)name[i];
		i += (b >= SYMBOLIC_FIRST && b <= SYMBOLIC_LAST) ? 1 + SYMBOLIC_PAYLOAD : 1;
	}
	return i;
}

// A relative indirectable pointer: the low bit says the target is a pointer slot to load.
static const void *resolve_indirectable(const int32_t *field) {
	int32_t rel = *field;
	if (rel == 0) {
		return NULL;
	}
	const void *target = (const char *)field + (rel & ~1);
	return (rel & 1) ? *(const void *const *)target : target;
}

// Hands each witness whose requirement the loader could not resolve to `visit`, stopping at the
// first one it accepts.
static const void *for_each_unresolved_witness(void *wtable, const void *req_base,
                                               const void *(*visit)(const void *witness,
                                                                    const void *conforming_type),
                                               const void *conforming_type) {
	const void *descriptor = ((void *const *)wtable)[0];
	// A witness table's slots are signed on arm64e, so this raw read can yield a pointer with
	// authentication bits still in it. Requiring the descriptor to lie in a loaded image rejects
	// that without having to know the process's own pointer signing.
	Dl_info info;
	if (!descriptor || !dladdr(descriptor, &info) || !info.dli_fname) {
		return NULL;
	}
	const uint32_t flags = *(const uint32_t *)((const char *)descriptor + CONFORMANCE_FLAGS);
	if (!(flags & CONFORMANCE_HAS_RESILIENT_WITNESSES)) {
		return NULL;
	}
	unsigned conditional =
	    (flags >> CONFORMANCE_NUM_CONDITIONAL_SHIFT) & CONFORMANCE_NUM_CONDITIONAL_MASK;
	const char *at = (const char *)descriptor + CONFORMANCE_TRAILING +
	                 ((flags & CONFORMANCE_RETROACTIVE) ? 4 : 0) +
	                 conditional * GENERIC_REQUIREMENT_SIZE;
	uint32_t count = *(const uint32_t *)at;
	if (count == 0 || count > MAX_WITNESSES) {
		return NULL;
	}

	// Every requirement that did resolve must be a slot in this protocol. If one is not, the
	// layout assumed here is not the one in memory and nothing below can be trusted.
	const int32_t *entries = (const int32_t *)(at + 4);
	for (uint32_t i = 0; i < count; i++) {
		const void *requirement = resolve_indirectable(&entries[i * 2]);
		if (!requirement) {
			continue;
		}
		uintptr_t delta = (uintptr_t)requirement - (uintptr_t)req_base;
		if (delta >= MAX_REQUIREMENTS * sizeof(void *) || (delta & (sizeof(void *) - 1)) != 0) {
			return NULL;
		}
	}

	for (uint32_t i = 0; i < count; i++) {
		if (resolve_indirectable(&entries[i * 2])) {
			continue;
		}
		int32_t rel = entries[i * 2 + 1];
		if (rel == 0) {
			continue;
		}
		const void *witness = (const char *)&entries[i * 2 + 1] + rel;
		const void *answer = visit(witness, conforming_type);
		if (answer) {
			return answer;
		}
	}
	return NULL;
}

static const void *resolve_as_type(const void *witness, const void *conforming_type) {
	if (!((uintptr_t)witness & WITNESS_IS_MANGLED_NAME)) {
		return NULL;
	}
	const char *name = (const char *)((uintptr_t)witness & ~(uintptr_t)WITNESS_IS_MANGLED_NAME);
	size_t len = mangled_length(name);
	if (len == 0) {
		return NULL;
	}
	const void *type = oslift_lookup_type_by_name(name, len, NULL, NULL);
	if (type) {
		return type;
	}
	// A name mentioning the conforming type's generic parameters needs its context: for a struct
	// or enum the descriptor is the second word of the metadata and the arguments follow it.
	const void *const *words = (const void *const *)conforming_type;
	return oslift_lookup_type_by_name(name, len, words[1], &words[2]);
}

// What iOS 18 declares Failure to be for one of this OS's own async sequences, or NULL for any
// other type. Base.Failure is answered the way this answers any Failure, so an operator over the
// app's sequence names the app's type however deep it is nested.
static const void *declared_failure(const void *conforming_type) {
	const void *const *words = (const void *const *)conforming_type;
	if (!words || (uintptr_t)words[0] != STRUCT_METADATA_KIND) {
		return NULL;
	}
	for (size_t i = 0; i < sizeof(declared) / sizeof(declared[0]); i++) {
		if (!declared[i].resolved || declared[i].resolved != words[METADATA_DESCRIPTOR]) {
			continue;
		}
		const void *const *args = &words[METADATA_ARGUMENTS];
		switch (declared[i].failure) {
		case NEVER:
			return never_type;
		case SECOND_PARAMETER:
			return args[1];
		case BASE_FAILURE:
			if (!async_sequence_base) {
				return NULL;
			}
			return oslift_failure_type((void *)args[declared[i].parameters], args[0],
			                           async_sequence_base);
		}
	}
	return NULL;
}

// The type the app declared for the associated type this OS is missing, what iOS 18 declares for
// one of this OS's own sequences, or `any Error`.
const void *oslift_failure_type(void *wtable, const void *conforming_type, const void *req_base) {
	const void *type = for_each_unresolved_witness(wtable, req_base, resolve_as_type,
	                                               conforming_type);
	if (!type) {
		type = declared_failure(conforming_type);
	}
	return type ? type : any_error;
}

// The conformance to Error for that same type, including the self-conformance for `any Error`.
const void *oslift_failure_conformance(void *wtable, const void *conforming_type,
                                       const void *req_base) {
	if (!error_protocol) {
		return NULL;
	}
	const void *type = oslift_failure_type(wtable, conforming_type, req_base);
	return type ? swift_conformsToProtocol(type, error_protocol) : NULL;
}

// For the paths with no conformance to read the app's own witness out of.
const void *oslift_any_error_type(void) {
	return any_error;
}

void oslift_report_failure_answer(const void *type) {
	const char *how = type == any_error ? "any Error (default)"
	                                    : "the app's own witness, or what iOS 18 declares";
	fprintf(stderr, "[oslift] missing associated type answered with %s (%p)\n", how, type);
}

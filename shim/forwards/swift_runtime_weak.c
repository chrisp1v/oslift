// Runtime entry points the app weak-imports and then calls through a stub that tests nothing, so
// an absent one is a branch to address zero rather than a missing symbol. These three are the ones
// tools/weakcheck.py finds called without a null test; each forwards to an entry point 17.0 does
// export.
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

// OSLIFT_PROVIDES: _swift_getExtendedFunctionTypeMetadata
// OSLIFT_PROVIDES: _swift_coroFrameAlloc
// OSLIFT_PROVIDES: _swift_task_isCancelledWithFlags

#define SWIFTCALL __attribute__((swiftcall))

// FunctionTypeFlags, from include/swift/ABI/MetadataValues.h.
#define FUNCTION_TYPE_THROWS 0x01000000U
#define FUNCTION_TYPE_EXTENDED_FLAGS 0x80000000U

// ExtendedFunctionTypeFlags, same file.
#define EXTENDED_TYPED_THROWS 0x00000001U

extern const void *swift_getFunctionTypeMetadataGlobalActor(
    uint32_t flags, uint32_t diffKind, const void *const *parameters,
    const uint32_t *parameterFlags, const void *result, const void *globalActor);
extern void *swift_slowAlloc(size_t size, size_t alignMask);
extern SWIFTCALL int swift_task_isCancelled(void *task);

// FUNCTION_TYPE_EXTENDED_FLAGS is what tells the runtime a trailing extended-flags field is there,
// so clearing it is a requirement and not a simplification: 17.0's metadata has no such field.
// What the flags said folds into what 17.0 can represent -- typed throws becomes untyped `throws`,
// since a throwing function described as non-throwing would get thunks with no error path at all,
// while isolation and a sending result are dropped. The cost is that two Swift 6 function types
// differing only in a dropped flag share one metadata, so a dynamic cast between them succeeds.
const void *swift_getExtendedFunctionTypeMetadata(
		uint32_t flags, uint32_t diffKind, const void *const *parameters,
		const uint32_t *parameterFlags, const void *result, const void *globalActor,
		uint32_t extFlags, const void *thrownError) {
	uint32_t older = flags & ~FUNCTION_TYPE_EXTENDED_FLAGS;
	if (thrownError || (extFlags & EXTENDED_TYPED_THROWS)) {
		older |= FUNCTION_TYPE_THROWS;
		static int reported;
		if (!reported) {
			reported = 1;
			fprintf(stderr, "[oslift] a function type's typed throws is being described as an "
			                "untyped throws; the thrown type %p is not in its metadata\n",
			        thrownError);
		}
	}
	return swift_getFunctionTypeMetadataGlobalActor(older, diffKind, parameters, parameterFlags,
	                                                result, globalActor);
}

// The frame of a yield-once coroutine. The real one allocates typed, which is allocator telemetry
// rather than semantics -- the compiler frees it with free() either way -- and the slow path keeps
// Swift's allocation-failure abort rather than returning null to a caller that does not check.
// A zero size is rounded up as the real one does, so that two frames never share an address.
void *swift_coroFrameAlloc(size_t size, uint64_t typeId) {
	(void)typeId;
	return swift_slowAlloc(size ? size : 1, 0);
}

// The flag selects whether cancellation shields and scopes are taken into account. 17.0 has
// neither, so the task's own state is both answers and this forward is exact.
SWIFTCALL int swift_task_isCancelledWithFlags(void *task, uint64_t flags) {
	(void)flags;
	return swift_task_isCancelled(task);
}

// Swift 6 runtime entry points that iOS 16.5's libswiftCore lacks. Each "2" form is identical to
// the form that already exists, except that one descriptor argument arrives ptrauth-signed
// (process-independent data key); stripping the signature and calling the older exported entry
// point, which re-signs it itself, makes these exact rather than stubs. Checked against
// swiftlang/swift stdlib/public/runtime/MetadataLookup.cpp and include/swift/Runtime/Casting.h;
// discriminators from include/swift/ABI/MetadataValues.h.
//
// OSLIFT_PROVIDES: _swift_conformsToProtocol2
// OSLIFT_PROVIDES: _swift_getTypeByMangledNameInContext2
// OSLIFT_PROVIDES: _swift_getTypeByMangledNameInContextInMetadataState2
// OSLIFT_PROVIDES: _swift_getOpaqueTypeMetadata2
// OSLIFT_PROVIDES: _swift_getOpaqueTypeConformance2
// OSLIFT_PROVIDES: _swift_willThrowTypedImpl
//
// The two type lookups are also the way an app's lookups reach the shim's name rewriting and its
// failed-lookup answers: the interpose in swift_assoc_witness.c covers the older entry point only,
// and an OS that has these would resolve them inside libswiftCore without it. So they stay in front
// of the OS's own wherever it has them (mklayer_alias.c, "this OS before the pack"):
// OSLIFT_OVERRIDES: _swift_getTypeByMangledNameInContext2
// OSLIFT_OVERRIDES: _swift_getTypeByMangledNameInContextInMetadataState2
#include <ptrauth.h>
#include <stddef.h>

#define DISC_PROTOCOL_DESCRIPTOR    0xe909
#define DISC_OPAQUE_TYPE_DESCRIPTOR 0xbdd1
#define DISC_CONTEXT_DESCRIPTOR     0xb5e3

#if __has_feature(ptrauth_calls)
#define STRIP(p, disc) \
	((void *)ptrauth_auth_data((void *)(p), ptrauth_key_process_independent_data, (disc)))
#else
#define STRIP(p, disc) ((void *)(p))
#endif

#include "../oslift_shim.h"

extern SWIFTCALL const void *swift_getTypeByMangledNameInContextInMetadataState(
    size_t metadataState, const char *nameStart, size_t nameLength,
    const void *context, const void *const *genericArgs);
extern SWIFTCALL MetadataResponse swift_getOpaqueTypeMetadata(
    size_t request, const void *const *arguments, const void *descriptor, unsigned index);
extern SWIFTCALL const void *swift_getOpaqueTypeConformance(
    const void *const *arguments, const void *descriptor, unsigned index);

// dyld does not redirect a call the interposing image makes, so the lookups below go through the
// shim's own shared entry point, oslift_lookup_type_by_name, rather than the interpose in
// swift_assoc_witness.c; otherwise the app would see a null here that every other caller is
// answered for.
//
// 17.0 exports all of these itself, and on 17.0 the app gets these anyway: the dyld hook resolves
// every two-level import by flat lookup, and the shim is loaded before libswiftCore is searched.
// That is wanted for the two type lookups -- the OS's own would call its own non-2 lookup
// internally, which no interpose reaches, so a type this OS lacks would come back null rather
// than as its stand-in -- and harmless for the rest, which are the OS's functions by
// construction: strip the signature, call the older entry point.

// C, as callers declare it; see oslift_shim.h.
const void *swift_conformsToProtocol2(const void *type, const void *protocol) {
	return swift_conformsToProtocol(type, STRIP(protocol, DISC_PROTOCOL_DESCRIPTOR));
}

SWIFTCALL const void *swift_getTypeByMangledNameInContext2(
		const char *nameStart, size_t nameLength,
		const void *context, const void *const *genericArgs) {
	return oslift_lookup_type_by_name(
	    nameStart, nameLength, STRIP(context, DISC_CONTEXT_DESCRIPTOR), genericArgs);
}

SWIFTCALL const void *swift_getTypeByMangledNameInContextInMetadataState2(
		size_t metadataState, const char *nameStart, size_t nameLength,
		const void *context, const void *const *genericArgs) {
	// A reference through an empty slot is one the runtime aborts on rather than fails, so such a
	// name goes the way the plain lookup takes it, which never puts it to the runtime as it is.
	const void *slot = NULL;
	if (oslift_name_has_unresolvable_reference(nameStart, nameLength, &slot)) {
		return oslift_lookup_type_by_name(
		    nameStart, nameLength, STRIP(context, DISC_CONTEXT_DESCRIPTOR), genericArgs);
	}
	const void *result = swift_getTypeByMangledNameInContextInMetadataState(
	    metadataState, nameStart, nameLength,
	    STRIP(context, DISC_CONTEXT_DESCRIPTOR), genericArgs);
	return oslift_substitute_failed_lookup(nameStart, nameLength,
	                                       STRIP(context, DISC_CONTEXT_DESCRIPTOR), genericArgs,
	                                       result);
}

SWIFTCALL MetadataResponse swift_getOpaqueTypeMetadata2(
		size_t request, const void *const *arguments, const void *descriptor, unsigned index) {
	return swift_getOpaqueTypeMetadata(
	    request, arguments, STRIP(descriptor, DISC_OPAQUE_TYPE_DESCRIPTOR), index);
}

SWIFTCALL const void *swift_getOpaqueTypeConformance2(
		const void *const *arguments, const void *descriptor, unsigned index) {
	return swift_getOpaqueTypeConformance(
	    arguments, STRIP(descriptor, DISC_OPAQUE_TYPE_DESCRIPTOR), index);
}

// Notifies a debugger hook that a typed error is being thrown; the 16.5 runtime has no
// typed-throws hook to forward to, and doing nothing is what an unhooked runtime does.
SWIFTCALL void swift_willThrowTypedImpl(void *value, const void *type,
                                        const void *errorConformance) {
	(void)value;
	(void)type;
	(void)errorConformance;
}

// The interposes in swift_assoc_witness.c, for the forwards' own calls.
//
// dyld redirects calls through an interpose in every image but the one that carries it, and the
// forwards are linked into that image, so without these their lookups reach the runtime
// unanswered. On 17.0 AsyncIteratorProtocol's next(isolation:) default asks for Failure, a
// requirement this OS's protocol does not declare, and swift_getAssociatedTypeWitness indexes the
// witness table with the unplaced descriptor and crashes.
//
// mkshim.py links this file and the forwards into one object before it links the shim. The
// definitions are hidden, so the forwards' references bind to them and that link makes them
// local: the rest of the shim, linked afterwards, still reaches the runtime under the same names.
#include "oslift_shim.h"

#define HIDDEN __attribute__((visibility("hidden")))

HIDDEN SWIFTCALL MetadataResponse swift_getAssociatedTypeWitness(size_t request, void *wtable,
                                                                 const void *conforming_type,
                                                                 const void *req_base,
                                                                 const void *assoc_type) {
	return oslift_getAssociatedTypeWitness(request, wtable, conforming_type, req_base, assoc_type);
}

HIDDEN SWIFTCALL const void *swift_getAssociatedConformanceWitness(void *wtable,
                                                                   const void *conforming_type,
                                                                   const void *assoc_type,
                                                                   const void *req_base,
                                                                   const void *assoc_conformance) {
	return oslift_getAssociatedConformanceWitness(wtable, conforming_type, assoc_type, req_base,
	                                              assoc_conformance);
}

HIDDEN SWIFTCALL const void *swift_getTypeByMangledNameInContext(const char *name, size_t length,
                                                                 const void *context,
                                                                 const void *const *generic_args) {
	return oslift_lookup_type_by_name(name, length, context, generic_args);
}

// What one file of the shim defines and another calls, and the Swift runtime entry points more than
// one of them uses. The files that define these include it too, so a declaration that drifts from
// its definition is a compile error rather than a call with the wrong arguments.
#ifndef OSLIFT_SHIM_H
#define OSLIFT_SHIM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SWIFTCALL __attribute__((swiftcall))

// libswiftCore, which the shim links, declared as the runtime declares them and called directly:
// they exist on every OS the shim supports, and looking them up in every loaded image instead
// would find the shim's own interposer, not the runtime, for one that the shim redirects.
typedef struct {
	const char *data;
	uintptr_t length;
} TypeNamePair;
SWIFTCALL TypeNamePair swift_getTypeName(const void *type, bool qualified);
// A C function, unlike its neighbours: swiftc declares it, and the "2" form, without swiftcc at
// every deployment target (checked with -emit-ir against 13.0, 15.0 and 17.0). On arm64 the two
// conventions pass two pointers and return one the same way.
const void *swift_conformsToProtocol(const void *type, const void *protocol);
SWIFTCALL const void *swift_getTypeByMangledNameInContext(const char *name, size_t length,
                                                          const void *context,
                                                          const void *const *generic_args);
// What a metadata request returns, in two registers: the metadata and the state it is in.
typedef struct {
	const void *value;
	size_t state;
} MetadataResponse;
SWIFTCALL MetadataResponse swift_getAssociatedTypeWitness(size_t request, void *wtable,
                                                          const void *conforming_type,
                                                          const void *req_base,
                                                          const void *assoc_type);
SWIFTCALL const void *swift_getAssociatedConformanceWitness(void *wtable,
                                                            const void *conforming_type,
                                                            const void *assoc_type,
                                                            const void *req_base,
                                                            const void *assoc_conformance);

// addr_describe.c
void oslift_describe_address(uint64_t addr, char *out, size_t size);
void oslift_describe_address_in_fault(uint64_t addr, char *out, size_t size);
int oslift_address_is_readable(uint64_t addr);
int oslift_read_word(uint64_t addr, uint64_t *out);

// swift_assoc_witness.c. The shim's answers to the lookups it interposes, which the interposes
// lead to. Called by name from inside the shim -- the "2" entry points, and the forwards through
// self_interpose.c -- because dyld does not redirect a call the interposing image makes.
SWIFTCALL MetadataResponse oslift_getAssociatedTypeWitness(size_t request, void *wtable,
                                                           const void *conforming_type,
                                                           const void *req_base,
                                                           const void *assoc_type);
SWIFTCALL const void *oslift_getAssociatedConformanceWitness(void *wtable,
                                                             const void *conforming_type,
                                                             const void *assoc_type,
                                                             const void *req_base,
                                                             const void *assoc_conformance);
const void *oslift_lookup_type_by_name(const char *name, size_t length, const void *context,
                                       const void *const *args);
const void *oslift_substitute_failed_lookup(const char *name, size_t length, const void *context,
                                            const void *const *args, const void *result);

// assoc_recover.c
const void *oslift_any_error_type(void);
const void *oslift_failure_type(void *wtable, const void *conforming_type, const void *req_base);
const void *oslift_failure_conformance(void *wtable, const void *conforming_type,
                                       const void *req_base);
void oslift_report_failure_answer(const void *type);

// type_trace.c
void oslift_trace_type_lookup(const char *name, size_t length, const void *result);
void oslift_trace_type_name(const char *name, size_t length);
void oslift_trace_type_request(const char *name, size_t length);
void oslift_trace_associated_type(void *const *wtable, const void *conforming_type,
                                  const void *req_base, const void *assoc_type);
int oslift_describe_mangled_name(const char *name, size_t length, char *out, size_t size);

// mangled_rewrite.c
const char *oslift_rewrite_for_this_demangler(const char *name, size_t length, size_t *out_length);
void oslift_report_rewrite(const char *original, size_t original_length, const char *rewritten,
                           size_t length, const void *resolved);
int oslift_name_needs_rewrite_first(const char *name, size_t length);
int oslift_name_has_unresolvable_reference(const char *name, size_t length,
                                           const void **slot_out);
void oslift_report_unresolvable(const void *slot, const char *name);
int oslift_neutral_rewrite(const char *name, size_t length, const char **out,
                           size_t *out_length);
// The line for a lookup that found no type, and for a generic one each requirement with whether
// it holds; the lookup's context and generic arguments resolve what the name's arguments refer to.
void oslift_report_failed_lookup(const char *name, size_t length, const void *context,
                                 const void *const *args);
// What the runtime calls in place of swift_getTypeByMangledName once swift_witness_patch.c has
// put it in the runtime's override slot. Not a C function: see its definition.
void oslift_type_lookup_override(void);

// witness_dump.c
void oslift_dump_witness_table(const char *what, void *wtable, const void *conforming_type,
                               const void *req_base, const void *requirement);

#ifdef __OBJC__
// metal_probe.m
void oslift_metal_probe(id device_object, const char *path);
#endif

#endif

// Builds a *generic* Swift struct stand-in by hand -- descriptor, metadata pattern, instantiation
// cache -- and asks the runtime to instantiate it at a type argument. This is the half of the type
// stand-ins that a static record cannot cover, so it is the one that decides whether the whole set
// can be written rather than compiled.
//
// Every layout here was read off what swiftc emitted for `public struct oslifttype2<A0> {}`:
// flags 0xd1 rather than 0x51, fieldOffsetVectorOffset 3 rather than 2, then a relative pointer to
// the cache, one to the pattern, numParams 1, numKeyArguments 1, one 0x80 param descriptor; and a
// 16-byte pattern whose instantiation function is `mov w3, #8; b swift_allocateGenericValueMetadata`.
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct { const char *data; size_t length; } TypeNamePair;
typedef struct { const void *value; size_t state; } MetadataResponse;

extern TypeNamePair swift_getTypeName(const void *type, int qualified);
extern MetadataResponse swift_getGenericMetadata(size_t request, const void *const *args,
                                                 const void *description);
extern void *swift_allocateGenericValueMetadata(const void *description, const void *const *args,
                                                const void *pattern, size_t extra_data_size);

#define REL(field, target) ((int32_t)((intptr_t)(target) - (intptr_t)&(field)))

// Static, not mmap'd: the pattern's instantiation function is a *relative* int32, so it has to sit
// within reach of this image's own code.
static struct {
	// module descriptor
	uint32_t m_flags;
	int32_t m_parent;
	int32_t m_name;
	char module_name[12];

	// generic struct descriptor, 48 bytes
	uint32_t flags;
	int32_t parent;
	int32_t name;
	int32_t access;
	int32_t fields;
	uint32_t num_fields;
	uint32_t field_offset_vector;
	int32_t inst_cache;
	int32_t pattern;
	uint16_t num_params, num_requirements;
	uint16_t num_key_args, num_extra_args;
	uint8_t param0;
	uint8_t pad[3];
	char type_name[12];

	// generic value metadata pattern, 16 bytes
	int32_t p_instantiate;
	int32_t p_complete;
	uint32_t p_flags;
	int32_t p_witnesses;

	// the value witness pointer the pattern points at indirectly, filled by dlsym
	const void *vwt_slot;
} g;

static uint64_t cache[16];  // the instantiation cache: 128 zeroed bytes

static void *instantiate(const void *description, const void *const *args, const void *pattern) {
	// w3 = 8 in the emitted version: one generic argument word of extra data.
	return swift_allocateGenericValueMetadata(description, args, pattern, 8);
}

int main(void) {
	memset(&g, 0, sizeof g);
	strcpy(g.module_name, "osliftgen");
	strcpy(g.type_name, "Boxed");

	g.m_flags = 0;
	g.m_parent = 0;
	g.m_name = REL(g.m_name, g.module_name);

	g.flags = 0xd1;                 // kind 17 Struct | 0x40 unique | 0x80 generic
	g.parent = REL(g.parent, &g.m_flags);
	g.name = REL(g.name, g.type_name);
	g.access = 0;
	g.fields = 0;
	g.num_fields = 0;
	g.field_offset_vector = 3;      // word 2 holds the generic argument
	g.inst_cache = (int32_t)((intptr_t)cache - (intptr_t)&g.inst_cache);
	g.pattern = (int32_t)((intptr_t)&g.p_instantiate - (intptr_t)&g.pattern);
	g.num_params = 1;
	g.num_requirements = 0;
	g.num_key_args = 1;
	g.num_extra_args = 0;
	g.param0 = 0x80;                // hasKeyArgument, kind Type

	g.p_instantiate = (int32_t)((intptr_t)(void *)instantiate - (intptr_t)&g.p_instantiate);
	g.p_complete = 0;
	g.p_flags = 0x40000000;
	const void *vwt = dlsym(RTLD_DEFAULT, "$sytWV");
	g.vwt_slot = vwt;
	// Low bit set means indirect: the runtime loads the pointer out of the slot.
	g.p_witnesses = (int32_t)((intptr_t)&g.vwt_slot - (intptr_t)&g.p_witnesses) | 1;

	printf("empty-tuple VWT: %p   instantiate: %p\n", vwt, (void *)instantiate);

	const void *intmd = dlsym(RTLD_DEFAULT, "$sSiN");
	const void *strmd = dlsym(RTLD_DEFAULT, "$sSSN");
	printf("Int metadata: %p   String metadata: %p\n", intmd, strmd);
	if (!vwt || !intmd || !strmd) { printf("missing a runtime symbol\n"); return 1; }

	int ok = 1;
	const void *args1[1] = { intmd };
	MetadataResponse r1 = swift_getGenericMetadata(0, args1, &g.flags);
	TypeNamePair n1 = swift_getTypeName(r1.value, 1);
	printf("instantiated at Int    -> \"%.*s\"  (state %zu)\n",
	       (int)n1.length, n1.data ? n1.data : "", r1.state);
	ok &= n1.data && strstr(n1.data, "Boxed") && strstr(n1.data, "Int");

	const void *args2[1] = { strmd };
	MetadataResponse r2 = swift_getGenericMetadata(0, args2, &g.flags);
	TypeNamePair n2 = swift_getTypeName(r2.value, 1);
	printf("instantiated at String -> \"%.*s\"  (state %zu)\n",
	       (int)n2.length, n2.data ? n2.data : "", r2.state);
	ok &= n2.data && strstr(n2.data, "Boxed") && strstr(n2.data, "String");

	// Two different arguments must give two different metadata records, and asking twice for the
	// same one must give the same record back -- that is the cache doing its job.
	MetadataResponse again = swift_getGenericMetadata(0, args1, &g.flags);
	printf("distinct per argument: %s   cached: %s\n",
	       r1.value != r2.value ? "yes" : "NO", again.value == r1.value ? "yes" : "NO");
	ok &= (r1.value != r2.value) && (again.value == r1.value);

	printf("=> %s\n", ok ? "RUNTIME INSTANTIATED THE HAND-WRITTEN GENERIC"
	                     : "did not instantiate as written");
	return ok ? 0 : 1;
}

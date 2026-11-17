// Builds a Swift nominal type descriptor and its metadata by hand, in plain memory, and asks this
// OS's Swift runtime to name the type. If the runtime reads the bytes back as the type they
// describe, a stand-in needs no compiler either -- the bytes are the whole artifact.
//
// The shape is what swiftc emitted for `public struct oslifttype1 {}`: flags 0x51 (kind 17, Struct,
// plus the unique bit), four int32 relative pointers, no fields; and metadata of a value witness
// table pointer at -8, the kind word 0x200, then the descriptor.
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

typedef struct { const char *data; size_t length; } TypeNamePair;
extern TypeNamePair swift_getTypeName(const void *type, int qualified);

#define REL(field, target) ((int32_t)((intptr_t)(target) - (intptr_t)&(field)))

struct module_desc {
	uint32_t flags;
	int32_t parent;
	int32_t name;
};

struct struct_desc {
	uint32_t flags;
	int32_t parent;
	int32_t name;
	int32_t access;
	int32_t fields;
	uint32_t num_fields;
	uint32_t field_offset_vector;
};

struct image {
	struct module_desc module;
	char module_name[16];
	struct struct_desc type;
	char type_name[16];
	uint64_t vwt;        // metadata[-1]
	uint64_t kind;       // metadata[0]
	uint64_t descriptor; // metadata[1]
};

int main(void) {
	// One page, writable: the runtime only reads these, but the value witness pointer is filled in
	// here rather than linked, which is what a generated layer would also do.
	struct image *im = mmap(NULL, 0x4000, PROT_READ | PROT_WRITE,
	                        MAP_PRIVATE | MAP_ANON, -1, 0);
	if (im == MAP_FAILED) { perror("mmap"); return 1; }
	memset(im, 0, sizeof *im);

	strcpy(im->module_name, "osliftgen");
	strcpy(im->type_name, "StandIn0");

	im->module.flags = 0;                        // context kind 0 = Module
	im->module.parent = 0;                       // top level
	im->module.name = REL(im->module.name, im->module_name);

	im->type.flags = 0x51;                       // kind 17 = Struct, | 0x40 unique
	im->type.parent = REL(im->type.parent, &im->module);
	im->type.name = REL(im->type.name, im->type_name);
	im->type.access = 0;                         // no metadata accessor needed to be named
	im->type.fields = 0;                         // no field descriptor
	im->type.num_fields = 0;
	im->type.field_offset_vector = 0;

	// An empty struct's value witnesses are the empty tuple's; the runtime ships them.
	void *vwt = dlsym(RTLD_DEFAULT, "$sytWV");
	printf("empty-tuple VWT via dlsym: %p\n", vwt);
	im->vwt = (uint64_t)(uintptr_t)vwt;
	im->kind = 0x200;                            // MetadataKind::Struct
	im->descriptor = (uint64_t)(uintptr_t)&im->type;

	const void *metadata = &im->kind;            // metadata points at the kind word
	TypeNamePair n = swift_getTypeName(metadata, 1);
	printf("swift_getTypeName(qualified) -> \"%.*s\" (len %zu)\n",
	       (int)n.length, n.data ? n.data : "", n.length);
	TypeNamePair s = swift_getTypeName(metadata, 0);
	printf("swift_getTypeName(plain)     -> \"%.*s\" (len %zu)\n",
	       (int)s.length, s.data ? s.data : "", s.length);

	int ok = n.data && strstr(n.data, "StandIn0") && strstr(n.data, "osliftgen");
	printf("=> %s\n", ok ? "RUNTIME ACCEPTED THE HAND-WRITTEN DESCRIPTOR"
	                     : "not named as written");
	return ok ? 0 : 1;
}

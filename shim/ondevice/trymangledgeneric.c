// Looks a generic stand-in up the way a newer app's code does: by a mangled name whose type is a
// symbolic reference to the descriptor, followed by its generic arguments -- RangeSet<Int> is
// "\x02<rel32>ySiG", the \x02 an indirect reference through a pointer the app's __got holds. That
// is a different road from swift_getGenericMetadata with the arguments in hand, which
// trygenericlayer.c takes: the demangler gathers the arguments itself and checks them against the
// descriptor's generic signature, and Goodnotes crashed when this came back null for RangeSet<Int>.
//
//   trymangledgeneric <layer.dylib> <descriptor symbol> <argument mangling, e.g. SiG>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define BIND_DLSYM            1u
#define BIND_CLASS_CONSTRAINT 2u
#define CLASS_CONSTRAINT_BIT  0x00010000u

struct bind { uint32_t slot, kind, arg; };
struct bind_table { uint32_t count, strings_offset; };
typedef struct { const char *data; size_t length; } TypeNamePair;

extern __attribute__((swiftcall)) const void *swift_getTypeByMangledNameInContext(
    const char *name, size_t length, const void *context, const void *const *generic_args);
extern __attribute__((swiftcall)) TypeNamePair swift_getTypeName(const void *type, int qualified);

// The indirect slot the name's \x02 reference points at, as an app's __got would hold it.
static const void *descriptor_slot;
static char name[64];

int main(int argc, char **argv) {
	setvbuf(stdout, NULL, _IONBF, 0);
	if (argc != 4) {
		fprintf(stderr, "usage: trymangledgeneric <layer.dylib> <descriptor> <args>\n");
		return 2;
	}
	void *h = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
	if (!h) { printf("dlopen FAILED: %s\n", dlerror()); return 1; }
	const struct bind_table *tbl = dlsym(h, "oslift_layer_binds");
	Dl_info info;
	if (!tbl || !dladdr(tbl, &info)) { printf("no bind table\n"); return 1; }
	const unsigned char *base = info.dli_fbase;
	const struct bind *b = (const void *)(tbl + 1);
	const char *strs = (const char *)tbl + tbl->strings_offset;
	for (uint32_t i = 0; i < tbl->count; i++) {
		void **slot = (void **)(void *)(base + b[i].slot);
		if (b[i].kind == BIND_DLSYM) {
			*slot = dlsym(RTLD_DEFAULT, strs + b[i].arg);
		} else if (b[i].kind == BIND_CLASS_CONSTRAINT) {
			uint32_t *flags = (uint32_t *)(void *)slot;
			const uint32_t *p = dlsym(RTLD_DEFAULT, strs + b[i].arg);
			if (p) *flags = (*flags & ~CLASS_CONSTRAINT_BIT) | (*p & CLASS_CONSTRAINT_BIT);
		} else {
			*slot = (void *)(base + b[i].arg);
		}
	}

	const char *sym = argv[2][0] == '_' ? argv[2] + 1 : argv[2];
	descriptor_slot = dlsym(h, sym);
	if (!descriptor_slot) { printf("the layer has no %s\n", argv[2]); return 1; }
	size_t args = strlen(argv[3]);
	if (args + 7 > sizeof name) { printf("argument mangling too long\n"); return 1; }
	name[0] = 0x02;
	int32_t rel = (int32_t)((intptr_t)&descriptor_slot - (intptr_t)(name + 1));
	memcpy(name + 1, &rel, 4);
	name[5] = 'y';
	memcpy(name + 6, argv[3], args);
	size_t len = 6 + args;

	const void *md = swift_getTypeByMangledNameInContext(name, len, NULL, NULL);
	if (!md) { printf("%s<%s>: NULL metadata\n", sym, argv[3]); return 1; }
	TypeNamePair n = swift_getTypeName(md, 1);
	printf("%s<%s>: %p %.*s\n", sym, argv[3], md, (int)n.length, n.data);
	return 0;
}

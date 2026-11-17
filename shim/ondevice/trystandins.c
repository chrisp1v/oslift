// Fills a generated layer's bind table and then asks the Swift runtime to name every stand-in it
// wrote. This is the work the pack's runtime would do once at load: the layer carries no fixups,
// so the two pointer fields in each metadata -- the value witness table, which is in the OS, and
// the descriptor, which is an absolute address in the layer itself -- are written here.
//
//   trystandins <layer.dylib>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define BIND_IMAGE_RELATIVE   0u
#define BIND_DLSYM            1u
#define BIND_CLASS_CONSTRAINT 2u

#define CLASS_CONSTRAINT_BIT 0x00010000u

struct bind { uint32_t slot, kind, arg; };
struct bind_table { uint32_t count, strings_offset; };

typedef struct { const char *data; size_t length; } TypeNamePair;
extern TypeNamePair swift_getTypeName(const void *type, int qualified);

int main(int argc, char **argv) {
	if (argc != 2) { fprintf(stderr, "usage: trystandins <layer.dylib>\n"); return 2; }
	void *h = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
	if (!h) { printf("dlopen FAILED: %s\n", dlerror()); return 1; }

	const struct bind_table *tbl = dlsym(h, "oslift_layer_binds");
	if (!tbl) { printf("no bind table: %s\n", dlerror()); return 1; }

	Dl_info info;
	if (!dladdr(tbl, &info) || !info.dli_fbase) { printf("dladdr failed\n"); return 1; }
	const unsigned char *base = info.dli_fbase;
	const struct bind *b = (const void *)((const unsigned char *)tbl + sizeof *tbl);
	const char *strs = (const char *)tbl + tbl->strings_offset;
	printf("bind table: %u slots, image base %p\n", tbl->count, (const void *)base);

	unsigned filled = 0, failed = 0;
	for (uint32_t i = 0; i < tbl->count; i++) {
		void **slot = (void **)(void *)(base + b[i].slot);
		if (b[i].kind == BIND_DLSYM || b[i].kind == BIND_CLASS_CONSTRAINT) {
			const char *name = strs + b[i].arg;
			void *p = dlsym(RTLD_DEFAULT, name);
			if (!p) { if (failed++ < 3) printf("  dlsym miss: %s\n", name); continue; }
			if (b[i].kind == BIND_CLASS_CONSTRAINT) {
				uint32_t *flags = (uint32_t *)(void *)(base + b[i].slot);
				*flags = (*flags & ~CLASS_CONSTRAINT_BIT) | (*(uint32_t *)p & CLASS_CONSTRAINT_BIT);
			} else {
				*slot = p;
			}
		} else if (b[i].kind == BIND_IMAGE_RELATIVE) {
			*slot = (void *)(base + b[i].arg);
		} else {
			printf("  unknown bind kind %u\n", b[i].kind);
			failed++;
			continue;
		}
		filled++;
	}
	printf("filled %u of %u (%u unresolved)\n", filled, tbl->count, failed);

	// Each descriptor-pointer slot sits one word past the metadata the app would hold.
	unsigned named = 0, wrong = 0;
	for (uint32_t i = 0; i < tbl->count; i++) {
		if (b[i].kind != BIND_IMAGE_RELATIVE) continue;
		const void *metadata = base + b[i].slot - 8;
		TypeNamePair n = swift_getTypeName(metadata, 1);
		if (n.data && n.length && strstr(n.data, "osliftlayer.")) {
			if (named < 6) printf("  %.*s\n", (int)n.length, n.data);
			named++;
		} else {
			if (wrong < 3) printf("  NOT NAMED: %.*s\n", (int)n.length, n.data ? n.data : "");
			wrong++;
		}
	}
	printf("=> named %u, wrong %u  %s\n", named, wrong,
	       (named && !wrong && !failed) ? "ALL OK" : "FAILURES");
	return (named && !wrong && !failed) ? 0 : 1;
}

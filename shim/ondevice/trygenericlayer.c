// Asks the Swift runtime to instantiate every generic stand-in a layer carries. A generic has no
// static metadata to name: the runtime builds one per set of type arguments, so the checks are the
// ones trygeneric.c makes -- instantiating at two different arguments gives two different records,
// the same argument twice gives one, and each comes back complete.
//
//   trygenericlayer <layer.dylib> <standins.txt>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BIND_DLSYM            1u
#define BIND_CLASS_CONSTRAINT 2u

#define CLASS_CONSTRAINT_BIT 0x00010000u

struct bind { uint32_t slot, kind, arg; };
struct bind_table { uint32_t count, strings_offset; };

typedef struct { const void *value; size_t state; } MetadataResponse;
typedef struct { const char *data; size_t length; } TypeNamePair;
extern MetadataResponse swift_getGenericMetadata(size_t request, const void *const *args,
                                                 const void *description);
extern TypeNamePair swift_getTypeName(const void *type, int qualified);

int main(int argc, char **argv) {
	// Unbuffered: a crash here is the interesting outcome, and a buffered line would be lost.
	setvbuf(stdout, NULL, _IONBF, 0);
	if (argc != 3) { fprintf(stderr, "usage: trygenericlayer <layer.dylib> <standins.txt>\n");
	                 return 2; }
	void *h = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
	if (!h) { printf("dlopen FAILED: %s\n", dlerror()); return 1; }

	const struct bind_table *tbl = dlsym(h, "oslift_layer_binds");
	if (!tbl) { printf("no bind table: %s\n", dlerror()); return 1; }
	Dl_info info;
	if (!dladdr(tbl, &info) || !info.dli_fbase) { printf("dladdr failed\n"); return 1; }
	const unsigned char *base = info.dli_fbase;
	const struct bind *b = (const void *)((const unsigned char *)tbl + sizeof *tbl);
	const char *strs = (const char *)tbl + tbl->strings_offset;
	unsigned unresolved = 0;
	for (uint32_t i = 0; i < tbl->count; i++) {
		void **slot = (void **)(void *)(base + b[i].slot);
		if (b[i].kind == BIND_DLSYM || b[i].kind == BIND_CLASS_CONSTRAINT) {
			void *p = dlsym(RTLD_DEFAULT, strs + b[i].arg);
			if (!p) { printf("  unresolved: %s\n", strs + b[i].arg); unresolved++; continue; }
			if (b[i].kind == BIND_CLASS_CONSTRAINT) {
				uint32_t *flags = (uint32_t *)(void *)(base + b[i].slot);
				*flags = (*flags & ~CLASS_CONSTRAINT_BIT) | (*(uint32_t *)p & CLASS_CONSTRAINT_BIT);
			} else {
				*slot = p;
			}
		} else {
			*slot = (void *)(base + b[i].arg);
		}
	}
	printf("bind table: %u slots, %u unresolved\n", tbl->count, unresolved);

	const void *intmd = dlsym(RTLD_DEFAULT, "$sSiN");
	const void *strmd = dlsym(RTLD_DEFAULT, "$sSSN");
	if (!intmd || !strmd) { printf("no Int/String metadata on this OS\n"); return 1; }

	FILE *f = fopen(argv[2], "r");
	if (!f) { perror(argv[2]); return 1; }
	char line[8192];
	unsigned ok = 0, bad = 0, absent = 0;
	while (fgets(line, sizeof line, f)) {
		if (*line == '#' || *line == '\n') continue;
		char *tab = strchr(line, '\t');
		if (!tab) continue;
		*tab = 0;
		unsigned params = (unsigned)strtoul(tab + 1, NULL, 10);
		const char *pack = strchr(tab + 1, '\t');
		if (!params || (pack && pack[1] != '0')) continue;   // plain or pack: not this tool's job
		const char *sym = line[0] == '_' ? line + 1 : line;
		const void *desc = dlsym(h, sym);
		if (!desc) { absent++; continue; }

		const void *args1[8] = {0}, *args2[8] = {0};
		for (unsigned p = 0; p < params && p < 8; p++) { args1[p] = intmd; args2[p] = strmd; }
		MetadataResponse r1 = swift_getGenericMetadata(0, args1, desc);
		MetadataResponse r2 = swift_getGenericMetadata(0, args2, desc);
		MetadataResponse r3 = swift_getGenericMetadata(0, args1, desc);
		TypeNamePair n1 = swift_getTypeName(r1.value, 1);
		int distinct = r1.value != r2.value;
		int cached = r1.value == r3.value;
		int complete = r1.state == 0 && r2.state == 0;
		int named = n1.data && n1.length && strstr(n1.data, "osliftlayer.");
		if (distinct && cached && complete && named) {
			if (ok < 4) printf("  %.*s\n", (int)n1.length, n1.data);
			ok++;
		} else {
			if (bad < 4) printf("  BAD %s: distinct=%d cached=%d complete=%d named=%d (%.*s)\n",
			                    sym, distinct, cached, complete, named,
			                    (int)n1.length, n1.data ? n1.data : "");
			bad++;
		}
	}
	fclose(f);
	printf("=> instantiated %u, wrong %u, not exported %u  %s\n", ok, bad, absent,
	       (ok && !bad && !unresolved) ? "ALL OK" : "FAILURES");
	return (ok && !bad && !unresolved) ? 0 : 1;
}

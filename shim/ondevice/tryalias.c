// Checks a layer's re-exports: for each "name target" line, the layer's `name` must resolve to the
// same address as this OS's `target`. A re-export is a promise about someone else's symbol, so the
// only proof is the address dyld hands back.
//
//   tryalias <layer.dylib> < pairs.txt
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
	if (argc != 2) { fprintf(stderr, "usage: tryalias <layer.dylib> < pairs\n"); return 2; }
	void *h = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
	if (!h) { printf("dlopen FAILED: %s\n", dlerror()); return 1; }
	char line[16384];
	unsigned n = 0, ok = 0;
	while (fgets(line, sizeof line, stdin)) {
		line[strcspn(line, "\r\n")] = 0;
		char *sep = strchr(line, ' ');
		if (!*line || !sep) continue;
		*sep++ = 0;
		n++;
		void *got = dlsym(h, line[0] == '_' ? line + 1 : line);
		void *want = dlsym(RTLD_DEFAULT, sep[0] == '_' ? sep + 1 : sep);
		Dl_info info;
		const char *where = got && dladdr(got, &info) ? info.dli_fname : "nowhere";
		if (got && got == want) {
			ok++;
			printf("  ok    %.60s -> %s\n", line, where);
		} else {
			printf("  WRONG %.60s -> %p, want %p\n", line, got, want);
		}
	}
	printf("=> %u of %u  %s\n", ok, n, n && ok == n ? "ALL OK" : "FAILURES");
	return n && ok == n ? 0 : 1;
}

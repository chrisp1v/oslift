// dlopens a generated stub dylib and calls every stub: each should hand back a pointer to its own
// name, so a mismatch localises to the stub rather than to the load.
//   trystubs <dylib> < symbols.txt
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
	if (argc != 2) { fprintf(stderr, "usage: trystubs <dylib> < symbols\n"); return 2; }
	void *h = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
	if (!h) { printf("dlopen FAILED: %s\n", dlerror()); return 1; }
	printf("dlopen ok\n");
	char line[4096];
	unsigned n = 0, bad = 0, nosym = 0;
	while (fgets(line, sizeof line, stdin)) {
		char *e = line + strlen(line);
		while (e > line && (e[-1] == '\n' || e[-1] == '\r')) *--e = 0;
		if (!*line) continue;
		n++;
		const char *lookup = line[0] == '_' ? line + 1 : line;  // dlsym wants it without the underscore
		const char *(*fn)(void) = (const char *(*)(void))dlsym(h, lookup);
		if (!fn) { if (nosym++ < 3) printf("  dlsym miss: %s\n", line); continue; }
		const char *got = fn();
		if (!got || strcmp(got, line) != 0) {
			if (bad++ < 3) printf("  WRONG: %s -> %s\n", line, got ? got : "(null)");
		}
	}
	printf("symbols=%u dlsym_miss=%u wrong=%u  => %s\n", n, nosym, bad,
	       (n && !nosym && !bad) ? "ALL OK" : "FAILURES");
	return (n && !nosym && !bad) ? 0 : 1;
}

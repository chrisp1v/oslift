// What a conformance descriptor slot actually holds, for each Mc the gap reports.
//
//   tryconformances <layer.dylib> <mc-symbols.txt> [pack.dylib]
//
// A conformance descriptor is not a witness table: the app loads the descriptor out of its __got
// and calls swift_getWitnessTable on it itself, so nothing that builds tables at load can reach
// one. docs/charts-conformances.md read off what a zero word does here -- conformance kind
// "witness table" with a relative pointer of zero, which resolves to null, so the table is null
// and the first protocol call through it branches to a small address with nothing in the log.
//
// That makes "answered with zero" strictly worse than "not answered", and worth telling apart
// before writing any stand-in. Unresolved means the app's weak slot stays null and the code that
// reads it was at least compiled knowing it might; a zero descriptor is a promise that breaks on
// use.
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
	setvbuf(stdout, NULL, _IONBF, 0);
	if (argc < 3) {
		fprintf(stderr, "usage: tryconformances <layer.dylib> <mc-symbols.txt> [pack.dylib]\n");
		return 2;
	}
	// The layer first, which is the order a lifted app loads them in: envhook applies extra-env
	// before it appends the shim, so the layer is ahead of the pack and is mapped by the time the
	// pack's constructors run. The pack's Charts conformances read type descriptors the layer
	// writes, so loading the pack first here reported them unbuilt for a reason the app does not
	// have.
	if (!dlopen(argv[1], RTLD_NOW | RTLD_GLOBAL)) {
		printf("layer did not load: %s\n", dlerror());
		return 1;
	}
	if (argc > 3 && !dlopen(argv[3], RTLD_NOW | RTLD_GLOBAL)) {
		printf("pack did not load: %s\n", dlerror());
		return 1;
	}

	FILE *f = fopen(argv[2], "r");
	if (!f) {
		perror(argv[2]);
		return 1;
	}
	char line[8192];
	unsigned zeroed = 0, real = 0, absent = 0;
	while (fgets(line, sizeof line, f)) {
		char *e = line + strlen(line);
		while (e > line && (e[-1] == '\n' || e[-1] == '\r')) *--e = 0;
		if (!*line || *line == '#') continue;
		const char *sym = line[0] == '_' ? line + 1 : line;
		const int32_t *d = dlsym(RTLD_DEFAULT, sym);
		if (!d) {
			printf("  absent   %s\n", sym);
			absent++;
			continue;
		}
		Dl_info info;
		const char *from = dladdr((void *)d, &info) && info.dli_fname
		                       ? strrchr(info.dli_fname, '/') ? strrchr(info.dli_fname, '/') + 1
		                                                      : info.dli_fname
		                       : "?";
		// Four words is the fixed part: protocol, type reference, witness table, flags.
		int all_zero = !d[0] && !d[1] && !d[2] && !d[3];
		printf("  %-8s %s\n           [%d %d %d %d] from %s\n",
		       all_zero ? "ZERO" : "real", sym, d[0], d[1], d[2], d[3], from);
		if (all_zero) {
			zeroed++;
		} else {
			real++;
		}
	}
	fclose(f);
	printf("conformances: %u zero (a null table on use), %u real, %u absent\n",
	       zeroed, real, absent);
	return zeroed ? 1 : 0;
}

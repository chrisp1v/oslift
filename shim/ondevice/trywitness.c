// Does a conformance descriptor actually yield a witness table on this OS?
//
//   trywitness <conformance Mc symbol> <metadata Ma symbol> [dylib...]
//
// tryconformances says whether a slot holds zeros; this says whether what it holds works. The
// failure being guarded against is the one docs/charts-conformances.md measured: a descriptor of
// zeros reads as kind "witness table" with a relative pointer of zero, so swift_getWitnessTable
// hands back null and the first protocol call through it branches to a small address. A real
// descriptor has to answer with a table whose first witness is a plausible code address.
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>

int main(int argc, char **argv) {
	setvbuf(stdout, NULL, _IONBF, 0);
	if (argc < 3) {
		fprintf(stderr, "usage: trywitness <Mc symbol> <Ma symbol> [dylib...]\n");
		return 2;
	}
	for (int i = 3; i < argc; i++) {
		if (!dlopen(argv[i], RTLD_NOW | RTLD_GLOBAL)) {
			printf("%s did not load: %s\n", argv[i], dlerror());
			return 1;
		}
	}
	dlopen("/usr/lib/swift/libswiftCore.dylib", RTLD_NOW | RTLD_GLOBAL);

	const void *desc = dlsym(RTLD_DEFAULT, argv[1]);
	void *acc = dlsym(RTLD_DEFAULT, argv[2]);
	const void *(*get)(const void *, const void *) =
	    (const void *(*)(const void *, const void *))dlsym(RTLD_DEFAULT, "swift_getWitnessTable");
	if (!desc || !acc || !get) {
		printf("missing: descriptor %p accessor %p swift_getWitnessTable %p\n", desc, acc,
		       (void *)get);
		return 1;
	}
	const int32_t *w = desc;
	printf("descriptor %p [%d %d %d %d]\n", desc, w[0], w[1], w[2], w[3]);

	// A non-generic metadata accessor takes a request and returns {metadata, state}.
	struct response { const void *metadata; long state; };
	struct response r = ((struct response (*)(long))acc)(0);
	printf("metadata   %p state %ld\n", r.metadata, r.state);
	if (!r.metadata) {
		printf("no metadata, so the conformance cannot be asked for\n");
		return 1;
	}

	const void *table = get(desc, r.metadata);
	printf("witness table %p\n", table);
	if (!table) {
		printf("NULL -- the first protocol call through this would branch to a small address\n");
		return 1;
	}
	// Slot 0 is the conformance descriptor; the witnesses follow. How many there are is the
	// protocol's requirement count, which this does not know, so a trailing zero is reported as
	// past the end rather than as a bad witness -- Equatable has one requirement, and calling its
	// second slot suspicious would be a scary line about nothing.
	const uintptr_t *slots = table;
	for (int i = 0; i < 3; i++) {
		const char *note = slots[i] > 0x100000 ? ""
		                 : slots[i] == 0 ? "  (zero: unused, or past this protocol's requirements)"
		                                 : "  <- too low to be code";
		printf("   witness[%d] %#lx%s\n", i, (unsigned long)slots[i], note);
	}
	int ok = slots[1] > 0x100000;
	printf("%s\n", ok ? "a usable table" : "NOT a usable table");
	return ok ? 0 : 1;
}

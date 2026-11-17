// OSLIFT_DUMP_CODE=<image>+<hex offset>:<words> prints that many instruction words of an image
// once it is loaded -- for reading, in a fault's diagnosis, a helper the app calls that the fault
// report's code window does not cover (the metadata cache helper an inlined initialiser calls,
// say). Offsets are from the image's Mach-O header, as a fault report gives them. Off unless set.
#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void dump_code(const struct mach_header *mh, intptr_t slide) {
	(void)slide;
	const char *spec = getenv("OSLIFT_DUMP_CODE");
	if (!spec) {
		return;
	}
	char image[256];
	unsigned long offset = 0, words = 0;
	const char *plus = strchr(spec, '+');
	if (!plus || (size_t)(plus - spec) >= sizeof(image) ||
	    sscanf(plus + 1, "%lx:%lu", &offset, &words) != 2 || words > 1024) {
		return;
	}
	memcpy(image, spec, (size_t)(plus - spec));
	image[plus - spec] = 0;
	Dl_info info;
	if (!dladdr(mh, &info) || !info.dli_fname) {
		return;
	}
	const char *base = strrchr(info.dli_fname, '/');
	if (strcmp(base ? base + 1 : info.dli_fname, image) != 0) {
		return;
	}
	const uint32_t *code = (const uint32_t *)((const char *)mh + offset);
	fprintf(stderr, "[oslift] code %s+%#lx:", image, offset);
	for (unsigned long i = 0; i < words; i++) {
		fprintf(stderr, " %08x", code[i]);
	}
	fprintf(stderr, "\n");
}

__attribute__((constructor)) static void oslift_dump_code_hook(void) {
	if (getenv("OSLIFT_DUMP_CODE")) {
		_dyld_register_func_for_add_image(dump_code);
	}
}

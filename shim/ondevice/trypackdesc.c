// Compares a generic descriptor the layer wrote against the one swiftc emits for the same shape.
//
//   trypackdesc <layer.dylib> <symbol> <pack|plain>
//
// A pack parameter is not a flag on the plain generic descriptor: it adds a shape class to the
// key arguments, moves the field offset vector a word later, sets HasTypePacks, spells the
// parameter TypePack rather than Type, and appends a pack-shape region. The reference values here
// were read off `public struct P<each A> {}` and `public struct T<A0> {}` compiled for
// arm64-apple-ios17.0, which is the same compiler the app's expectations come from.
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
	if (argc < 4) {
		fprintf(stderr, "usage: trypackdesc <layer.dylib> <symbol> <pack|plain>\n");
		return 2;
	}
	int want_pack = !strcmp(argv[3], "pack");
	void *h = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
	if (!h) {
		printf("the layer did not load: %s\n", dlerror());
		return 1;
	}
	const uint32_t *w = dlsym(h, argv[2]);
	if (!w) {
		printf("MISSING %s\n", argv[2]);
		return 1;
	}
	const uint16_t *h16 = (const uint16_t *)(w + 9);
	unsigned nparams = h16[0], nreq = h16[1], nkeys = h16[2], flags = h16[3];
	unsigned fovo = w[6];
	unsigned char pdesc = ((const unsigned char *)w)[44 + nparams - 1];

	printf("%s\n", argv[2]);
	printf("   kind            %u %s\n", w[0] & 0x1f, (w[0] & 0x1f) == 17 ? "Struct"
	                                                : (w[0] & 0x1f) == 18 ? "Enum" : "?");
	printf("   generic bit     %u (expect 1)\n", (w[0] >> 7) & 1);
	printf("   numParams       %u\n", nparams);
	printf("   numRequirements %u (expect 0)\n", nreq);
	printf("   numKeyArguments %u (expect %u)\n", nkeys, nparams + (want_pack ? 1u : 0u));
	printf("   generic flags   0x%04x (expect 0x%04x HasTypePacks)\n", flags, want_pack ? 1 : 0);
	printf("   fieldOffsetVec  %u (expect %u)\n", fovo, 2 + nparams + (want_pack ? 1u : 0u));
	printf("   last param      0x%02x (expect 0x%02x)\n", pdesc, want_pack ? 0x81 : 0x80);

	int bad = 0;
	bad += (w[0] & 0x1f) != 17 && (w[0] & 0x1f) != 18;
	bad += !((w[0] >> 7) & 1);
	bad += nreq != 0;
	bad += nkeys != nparams + (want_pack ? 1u : 0u);
	bad += flags != (unsigned)(want_pack ? 1 : 0);
	bad += fovo != 2 + nparams + (want_pack ? 1u : 0u);
	bad += pdesc != (want_pack ? 0x81u : 0x80u);

	if (want_pack) {
		const uint16_t *s = (const uint16_t *)((const unsigned char *)w + 44
		                                       + ((nparams + 3) & ~3u));
		printf("   packShapeHeader numPacks %u numShapeClasses %u (expect 1 1)\n", s[0], s[1]);
		printf("   packShape[0]    kind %u index %u shapeClass %u (expect 0 %u 0)\n",
		       s[2], s[3], s[4], nparams - 1 + 1);
		bad += s[0] != 1 || s[1] != 1;
		bad += s[2] != 0 || s[3] != nparams || s[4] != 0;
	}
	printf("%s\n", bad ? "MISMATCH against what swiftc emits" : "matches what swiftc emits");
	return bad ? 1 : 0;
}

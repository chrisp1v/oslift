// What the layer's signature costs, and that it is self-consistent.
//
//   trycodesign [bytes]
//
// mklayer gained three seconds when signing moved into it, which is far more than hashing ninety
// kilobytes can account for -- so this times the same call over the same amount of data, and the
// first hash separately from the rest, because CommonCrypto's first use pulls in corecrypto and
// whatever it does on the way up is paid once rather than per page.
#include "codesign.h"

#include <CommonCrypto/CommonDigest.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

int main(int argc, char **argv) {
	setvbuf(stdout, NULL, _IONBF, 0);
	size_t limit = argc > 1 ? (size_t)strtoul(argv[1], NULL, 0) : 90000;
	size_t region = oslift_codesign_size(limit, "liblayer");
	unsigned char *buf = calloc(limit + region, 1);
	if (!buf) {
		printf("out of memory\n");
		return 1;
	}
	for (size_t i = 0; i < limit; i++) {
		buf[i] = (unsigned char)(i * 31);
	}

	// The first hash on its own: anything paid once shows up here and not in the loop below.
	unsigned char digest[CC_SHA256_DIGEST_LENGTH];
	double t0 = now();
	CC_SHA256(buf, 4096, digest);
	double t1 = now();

	char hex[OSLIFT_CS_CDHASH_HEX];
	if (!oslift_codesign_write(buf, limit, region, "liblayer", 0, limit, hex)) {
		printf("the signature did not fit\n");
		return 1;
	}
	double t2 = now();

	printf("signing %zu bytes into %zu\n", limit, region);
	printf("  first CC_SHA256   %.4f s\n", t1 - t0);
	printf("  whole signature   %.4f s\n", t2 - t1);
	printf("  cdhash            %s\n", hex);

	// Writing it twice over the same bytes has to give the same hash, or something in the
	// signature depends on the memory it happens to land in.
	char again[OSLIFT_CS_CDHASH_HEX];
	oslift_codesign_write(buf, limit, region, "liblayer", 0, limit, again);
	int same = !strcmp(hex, again);
	printf("  repeatable        %s\n", same ? "yes" : "NO -- the hash moved");
	free(buf);
	return same ? 0 : 1;
}

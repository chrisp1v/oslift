// What the shim's Swift runtime relaxations write into libswiftCore on the device, word by word, at
// the image's unslid addresses -- the device half of tools/relaxcheck.py.
//
//   SDK=/opt/theos/sdks/iPhoneOS16.5.sdk
//   xcrun clang -arch arm64e -isysroot $SDK -target arm64e-apple-ios15.0 -O2 \
//       -L$SDK/usr/lib/swift -Wl,-needed-lswiftCore -o build/relaxprobe tools/relaxprobe.c
//   OSLIFT_PROBE_DIR=<a directory of yours> tools/runprobe.sh build/relaxprobe
//
// OSLIFT_PROBE_ENV=OSLIFT_PATCH=witness,lookup,sametype runs the opt-in relaxation as well.
//
// shim/swift_witness_patch.c is compiled in unchanged, constructor and all, so what runs is the
// load-time path a lifted app runs. A constructor of higher priority copies libswiftCore's __text
// before that one patches it, and main prints every word that differs. On a device whose OS
// relaxcheck has a row for, each line is one of that row's writes; a difference is the offline
// check and the device disagreeing, and the device is the one to believe. PATCH_SOURCE takes
// another build of the file, which is how a change to it is compared with what it replaces.
//
// The patches land in this process's private copy of the cache pages and go with it. Nothing in
// the probe calls into Swift, so the patched code never runs.
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef PATCH_SOURCE
#define PATCH_SOURCE "../shim/swift_witness_patch.c"
#endif
#include PATCH_SOURCE

static uint32_t *before;
static const uint32_t *live;
static size_t live_words;
static intptr_t slide;

__attribute__((constructor(101))) static void snapshot(void) {
	for (uint32_t i = 0; i < _dyld_image_count(); i++) {
		const char *name = _dyld_get_image_name(i);
		size_t len = name ? strlen(name) : 0;
		size_t suffix = strlen(SWIFT_CORE_PATH_SUFFIX);
		if (len < suffix || strcmp(name + len - suffix, SWIFT_CORE_PATH_SUFFIX) != 0) {
			continue;
		}
		unsigned long size = 0;
		const uint8_t *text = getsectiondata(
		    (const struct mach_header_64 *)_dyld_get_image_header(i), "__TEXT", "__text", &size);
		if (!text || !(before = malloc(size))) {
			break;
		}
		live = (const uint32_t *)text;
		live_words = size / 4;
		slide = _dyld_get_image_vmaddr_slide(i);
		memcpy(before, text, size);
		fprintf(stderr, "probe: %s __text, %lu bytes, slide %#lx\n", name, size, (long)slide);
		return;
	}
	fprintf(stderr, "probe: no libswiftCore __text to copy\n");
}

int main(void) {
	if (!before) {
		return 1;
	}
	int changed = 0;
	for (size_t i = 0; i < live_words; i++) {
		if (live[i] != before[i]) {
			printf("changed %#llx %08x -> %08x\n",
			       (unsigned long long)((uintptr_t)&live[i] - (uintptr_t)slide), before[i],
			       live[i]);
			changed++;
		}
	}
	printf("%d word(s) changed\n", changed);
	return 0;
}

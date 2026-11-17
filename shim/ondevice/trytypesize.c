// A type's size and stride, read off its metadata on this OS.
//
//   trytypesize <metadata accessor Ma symbol>...
//
// A witness that returns a value has to write it, and how much it writes comes from the type's
// value witness table rather than from anything in the conformance. Charts.BuilderEmpty is the
// case that matters: it is this OS's own "no content" type, so it is what a stand-in's `body`
// should hand back, and whether that witness is a single `ret` or has to copy bytes depends on
// whether the type is zero-sized. Measured here rather than assumed from it having no visible
// stored properties.
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>

// A nominal metadata pointer has the value witness table one word behind it. The table opens with
// eight function pointers, then size, stride, flags and the extra inhabitant count.
struct vwt {
	void *fn[8];
	uint64_t size;
	uint64_t stride;
	uint32_t flags;
	uint32_t extra_inhabitants;
};

int main(int argc, char **argv) {
	setvbuf(stdout, NULL, _IONBF, 0);
	if (argc < 2) {
		fprintf(stderr, "usage: trytypesize <Ma symbol>...\n");
		return 2;
	}
	dlopen("/System/Library/Frameworks/Charts.framework/Charts", RTLD_NOW | RTLD_GLOBAL);
	dlopen("/System/Library/Frameworks/SwiftUI.framework/SwiftUI", RTLD_NOW | RTLD_GLOBAL);
	dlopen("/usr/lib/swift/libswiftCore.dylib", RTLD_NOW | RTLD_GLOBAL);

	int bad = 0;
	for (int i = 1; i < argc; i++) {
		void *acc = dlsym(RTLD_DEFAULT, argv[i]);
		if (!acc) {
			printf("  %-40s ABSENT\n", argv[i]);
			bad++;
			continue;
		}
		struct response { const void *metadata; long state; };
		struct response r = ((struct response (*)(long))acc)(0);
		if (!r.metadata) {
			printf("  %-40s no metadata\n", argv[i]);
			bad++;
			continue;
		}
		const struct vwt *v = ((const struct vwt *const *)r.metadata)[-1];
		printf("  %-40s metadata %p  size %llu stride %llu flags 0x%08x\n", argv[i], r.metadata,
		       (unsigned long long)v->size, (unsigned long long)v->stride, v->flags);
	}
	return bad ? 1 : 0;
}

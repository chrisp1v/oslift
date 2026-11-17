// A real layer's frozen stand-ins, reached the way ChatGPT's code reaches them: by a mangled name
// whose type is an indirect symbolic reference to the layer's descriptor, as an app's __got holds
// it. The binds are filled by shim/layer_binds.c and the stand-ins laid out by
// shim/frozen_witnesses.c, both compiled in, so this is the code the pack ships.
//
//   tryfrozenlayer <layer.dylib>
//
// Checks _ContainerValueWritingModifier<Bool> and ScrollPhase against what swiftc compiles into an
// app for them, and ModifiedContent<Int, _ContainerValueWritingModifier<Bool>> -- the frozen
// SwiftUI struct ChatGPT's own views put the modifier in -- as this OS's SwiftUI lays it out with the
// stand-in inside, against the same: 17 bytes, stride 24, the modifier at 8. Run against a layer
// without the records, the last is what ChatGPT met: the modifier at 8 and the struct 8 bytes long.
//
//   xcrun -sdk iphoneos clang -arch arm64 -mios-version-min=15.0 -O1 -I shim \
//       shim/ondevice/tryfrozenlayer.c shim/frozen_witnesses.c shim/layer_binds.c \
//       -L$(xcrun -sdk iphoneos --show-sdk-path)/usr/lib/swift -lswiftCore -o build/tryfrozenlayer
#include "oslift_shim.h"

#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

typedef struct {
	void *fn[8];
	size_t size, stride;
	uint32_t flags, extra_inhabitants;
	SWIFTCALL unsigned (*getEnumTag)(const void *value, const void *self);
	SWIFTCALL void (*destructiveProjectEnumData)(void *value, const void *self);
	SWIFTCALL void (*destructiveInjectEnumTag)(void *value, unsigned tag, const void *self);
} witnesses;

void oslift_fill_binds(const void *table);

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("  FAIL " __VA_ARGS__); \
                                              printf("\n"); } } while (0)

static const witnesses *vw(const void *type) {
	return ((const witnesses *const *)type)[-1];
}

// Each name's \x02 reference points at one of these, as at an app's __got entry.
static const void *modifier_slot, *phase_slot;

// A mangled name with an indirect symbolic reference to `slot` at `at`, the rest literal.
static size_t name_with_reference(char *out, const char *before, const void **slot,
                                  const char *after) {
	size_t n = strlen(before);
	memcpy(out, before, n);
	out[n] = 0x02;
	int32_t rel = (int32_t)((intptr_t)slot - (intptr_t)(out + n + 1));
	memcpy(out + n + 1, &rel, 4);
	memcpy(out + n + 5, after, strlen(after));
	return n + 5 + strlen(after);
}

static const void *resolve(const char *before, const void **slot, const char *after) {
	static char names[4][128];
	static int next;
	char *name = names[next++ & 3];
	size_t len = name_with_reference(name, before, slot, after);
	return swift_getTypeByMangledNameInContext(name, len, NULL, NULL);
}

int main(int argc, char **argv) {
	setvbuf(stdout, NULL, _IONBF, 0);
	if (argc != 2) {
		fprintf(stderr, "usage: tryfrozenlayer <layer.dylib>\n");
		return 2;
	}
	dlopen("/System/Library/Frameworks/SwiftUI.framework/SwiftUI", RTLD_NOW | RTLD_GLOBAL);
	void *h = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
	if (!h) {
		printf("dlopen FAILED: %s\n", dlerror());
		return 1;
	}
	oslift_fill_binds(dlsym(h, "oslift_layer_binds"));
	modifier_slot = dlsym(h, "$s7SwiftUI30_ContainerValueWritingModifierVMn");
	phase_slot = dlsym(h, "$s7SwiftUI11ScrollPhaseOMn");
	if (!modifier_slot || !phase_slot) {
		printf("the layer has no %s\n", modifier_slot ? "ScrollPhase" : "modifier");
		return 1;
	}

	const void *m = resolve("", &modifier_slot, "ySbG");
	CHECK(m, "_ContainerValueWritingModifier<Bool> does not resolve");
	if (m) {
		TypeNamePair n = swift_getTypeName(m, 1);
		const uint32_t *offsets = (const uint32_t *)((const void *const *)m + 3);
		printf("%.*s: %zu bytes, stride %zu, alignment %u, %u extra inhabitants, fields at %u "
		       "and %u\n", (int)n.length, n.data, vw(m)->size, vw(m)->stride,
		       (vw(m)->flags & 0xff) + 1, vw(m)->extra_inhabitants, offsets[0], offsets[1]);
		CHECK(vw(m)->size == 9 && vw(m)->stride == 16 && vw(m)->extra_inhabitants == 0x7fffffff &&
		      offsets[0] == 0 && offsets[1] == 8, "the modifier is not swiftc's 9/16 with the key "
		      "path's inhabitants");
	}

	const void *p = resolve("", &phase_slot, "");
	CHECK(p, "ScrollPhase does not resolve");
	if (p) {
		TypeNamePair n = swift_getTypeName(p, 1);
		printf("%.*s: %zu byte(s), stride %zu, %u extra inhabitants, enum witnesses %s\n",
		       (int)n.length, n.data, vw(p)->size, vw(p)->stride, vw(p)->extra_inhabitants,
		       vw(p)->flags & 0x00200000 ? "yes" : "NO");
		CHECK(vw(p)->size == 1 && vw(p)->stride == 1 && vw(p)->extra_inhabitants == 251 &&
		      (vw(p)->flags & 0x00200000), "ScrollPhase is not one byte with 251 inhabitants");
		const void *o = resolve("", &phase_slot, "Sg");
		unsigned char b[8] = {0};
		if (o && (vw(o)->flags & 0x00200000)) {
			vw(o)->destructiveInjectEnumTag(b, 1, o);
			printf("ScrollPhase?: %zu byte(s), nil stored as %u\n", vw(o)->size, b[0]);
			CHECK(vw(o)->size == 1 && b[0] == 5, "ScrollPhase? nil is not swiftc's 5");
		} else {
			CHECK(0, "ScrollPhase? does not resolve");
		}
	}

	// The frozen SwiftUI struct around the modifier, laid out by this OS from the stand-in's
	// size: what ChatGPT's code writes into with the size swiftc gave it.
	const void *mc = resolve("7SwiftUI15ModifiedContentVySi", &modifier_slot, "ySbGG");
	CHECK(mc, "ModifiedContent<Int, _ContainerValueWritingModifier<Bool>> does not resolve");
	if (mc) {
		const uint32_t *offsets = (const uint32_t *)((const void *const *)mc + 4);
		printf("ModifiedContent<Int, _ContainerValueWritingModifier<Bool>>: %zu bytes, stride %zu, "
		       "the modifier at %u (swiftc: 17, 24, 8)\n", vw(mc)->size, vw(mc)->stride,
		       offsets[1]);
		CHECK(vw(mc)->size == 17 && vw(mc)->stride == 24 && offsets[1] == 8,
		      "this OS lays ModifiedContent out otherwise than the app was compiled to");
	}
	printf("=> %s (%d failure%s)\n", failures ? "FAILED" : "ALL OK", failures,
	       failures == 1 ? "" : "s");
	return failures ? 1 : 0;
}

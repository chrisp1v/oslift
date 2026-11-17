// Reads back the class stand-ins the layer wrote, from the layer itself.
//
//   tryclasslayer <layer.dylib>
//
// The point is not that the symbols exist -- the trie would say that -- but that each descriptor
// is a class the runtime would agree is one: kind 16, a name it can follow, a parent that lands on
// the layer's module descriptor, and no vtable bit set over a trailing header that was never
// written.
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static const char *CLASSES[] = {
	"$s9MetricKit0A7ManagerCMn",
	"$s9MetricKit10SignalBarsCMn",
	"$s9MetricKit14HitchTimeRatioCMn",
	"$s9MetricKit21AveragePixelLuminanceCMn",
};

static const char *rel_string(const int32_t *field) {
	int32_t off = *field;
	if (off == 0) {
		return "(null)";
	}
	const char *p = (const char *)field + (off & ~1);
	if (off & 1) {
		p = *(const char **)p;
	}
	return p;
}

int main(int argc, char **argv) {
	if (argc < 2) {
		fprintf(stderr, "usage: tryclasslayer <layer.dylib>\n");
		return 2;
	}
	void *h = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
	if (!h) {
		printf("the layer did not load: %s\n", dlerror());
		return 1;
	}
	printf("layer loaded\n");

	unsigned ok = 0, bad = 0;
	for (unsigned i = 0; i < sizeof CLASSES / sizeof *CLASSES; i++) {
		const int32_t *d = dlsym(h, CLASSES[i]);
		if (!d) {
			printf("  MISSING %s\n", CLASSES[i]);
			bad++;
			continue;
		}
		unsigned kind = (unsigned)d[0] & 0x1f;
		unsigned vtable = ((unsigned)d[0] >> 31) & 1;
		const char *name = rel_string(&d[2]);
		const int32_t *parent = (const int32_t *)((const char *)&d[1] + d[1]);
		unsigned parent_kind = (unsigned)parent[0] & 0x1f;
		int good = kind == 16 && !vtable && parent_kind == 0 && name && *name;
		printf("  %-14s kind %2u %s  vtable %u  parent kind %u %s  name \"%s\"  "
		       "neg %d pos %d members %d fields %d\n",
		       good ? "OK" : "WRONG", kind, kind == 16 ? "Class" : "?", vtable, parent_kind,
		       parent_kind == 0 ? "(module)" : "(?)", name, d[6], d[7], d[8], d[9]);
		if (good) {
			ok++;
		} else {
			bad++;
		}
	}
	printf("class stand-ins: %u ok, %u wrong\n", ok, bad);
	return bad ? 1 : 0;
}

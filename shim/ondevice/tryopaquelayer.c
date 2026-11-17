// Looks up the opaque result types a layer answers, both ways an app does, for each way the layer
// answers one: written with `self` (mklayer_opaque.c) or re-exported to a donor of the same
// signature (mklayer_donor.c).
//
//   tryopaquelayer <layer.dylib> <pack.dylib>
//
// Built with exporttrie.c, which reads the layer's export trie for where a re-export points.
// The layer is loaded first, then the pack, whose constructor fills the layer's binds as it does
// in an app. Each case is a descriptor the 27.0 SDK adds, which the layer has to define:
//
//   * by name, as a view's body type names it: an indirect reference to the descriptor, the
//     generic arguments depth by depth, Qo_ -- "\x02<rel32>y7SwiftUI4TextV_Qo_" -- through
//     swift_getTypeByMangledNameInContext, which is where a wrong signature comes back null;
//   * by its conformance, as code holding a value of the type asks for it:
//     swift_getOpaqueTypeConformance with the key arguments a caller passes -- Self, the member's
//     own parameters, then Self's witness table and theirs -- which has to be the table the
//     runtime gives for the type it resolved to and the protocol the result conforms to.
//
// An answer written with self has to be Self itself, or for a type's own member the type. A
// donor's has to be what the donor's own descriptor gives for the same arguments, and the app's
// name has to be the donor's address, which is what dyld made of the re-export. Where no donor
// the layer's images have conforms to
// what the result does, the descriptor is left the zero word it was before donors, which a name
// has to resolve through to nothing rather than to a type.
#include "exporttrie.h"

#include <dlfcn.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char *data; size_t length; } TypeNamePair;

extern __attribute__((swiftcall)) const void *swift_getTypeByMangledNameInContext(
    const char *name, size_t length, const void *context, const void *const *generic_args);
extern __attribute__((swiftcall)) TypeNamePair swift_getTypeName(const void *type, int qualified);
extern const void *swift_conformsToProtocol(const void *type, const void *protocol);
extern __attribute__((swiftcall)) const void *swift_getOpaqueTypeConformance(
    const void *const *arguments, const void *descriptor, unsigned index);

static const struct probe {
	const char *what;
	const char *desc;           // the descriptor the app imports
	const char *args;           // its generic arguments, as the name spells them after it
	const char *self;           // Self, mangled, for a member of a protocol's extension; the
	                            //   type, for a type's own member answered with self
	const char *own[2];         // the member's own generic parameters, mangled
	const char *self_proto;     // the protocol Self conforms to there, by descriptor
	const char *own_proto[2];   //   and each of the member's own parameters
	const char *result_proto;   // the protocol the result conforms to
	int is_self;                // answered with self, rather than by a donor
	int may_fall_back;          // a zero word is right too, where no donor here conforms
} CASES[] = {
	{ "View.toolbarItemHidden(_:)",
	  "$s7SwiftUI4ViewPAAE17toolbarItemHiddenyQrSbFQOMQ", "y7SwiftUI4TextV_Qo_",
	  "7SwiftUI4TextV", { 0 }, "$s7SwiftUI4ViewMp", { 0 }, "$s7SwiftUI4ViewMp", 1, 0 },
	{ "View.glassEffect(_:in:)",
	  "$s7SwiftUI4ViewPAAE11glassEffect_2inQrAA5GlassV_qd__tAA5ShapeRd__lFQOMQ",
	  "y7SwiftUI4TextV_7SwiftUI7CapsuleVQo_",
	  "7SwiftUI4TextV", { "7SwiftUI7CapsuleV" }, "$s7SwiftUI4ViewMp", { "$s7SwiftUI5ShapeMp" },
	  "$s7SwiftUI4ViewMp", 1, 0 },
	{ "CustomizableToolbarContent.hidden(_:)",
	  "$s7SwiftUI26CustomizableToolbarContentPAAE6hiddenyQrSbFQOMQ",
	  "y7SwiftUI11ToolbarItemVySS7SwiftUI4TextVG_Qo_",
	  "7SwiftUI11ToolbarItemVySS7SwiftUI4TextVG", { 0 },
	  "$s7SwiftUI26CustomizableToolbarContentMp", { 0 },
	  "$s7SwiftUI26CustomizableToolbarContentMp", 1, 0 },
	{ "View.toolbarVerticalBehavior(_:)",
	  "$s7SwiftUI4ViewPAAE23toolbarVerticalBehavioryQrAA07ToolbareF0VFQOMQ",
	  "y7SwiftUI4TextV_Qo_",
	  "7SwiftUI4TextV", { 0 }, "$s7SwiftUI4ViewMp", { 0 }, "$s7SwiftUI4ViewMp", 0, 0 },
	// A type's own member: answered with the type itself, which takes no key arguments.
	{ "Image.widgetAccentedRenderingMode(_:)",
	  "$s7SwiftUI5ImageV9WidgetKitE27widgetAccentedRenderingModeyQrAD0dghI0VSgFQOMQ",
	  "y_Qo_", "7SwiftUI5ImageV", { 0 }, NULL, { 0 }, "$s7SwiftUI4ViewMp", 1, 0 },
	// Both `some AsyncSequence`, which the key does not say and opaque-protocols.txt does, so a
	// donor has to be one too. Speech's has one in Speech. 17.0's MetricKit has none for
	// MetricKit's, so its donor is another module's AsyncSequence -- Speech's, which this probe
	// loads -- or, with none loaded, there is none and it is the zero word: never HelpLink.body,
	// a View, which the key alone chose.
	{ "SpeechTranscriber.results",
	  "$s6Speech0A11TranscriberC7resultsQrvpQOMQ",
	  "y_Qo_", NULL, { 0 }, NULL, { 0 }, "$sSciMp", 0, 0 },
	{ "MXMetricManager.metricReports",
	  "$s9MetricKit0A7ManagerC13metricReportsQrvpQOMQ",
	  "y_Qo_", NULL, { 0 }, NULL, { 0 }, "$sSciMp", 0, 1 },
};

// The name's indirect references point here, as into an app's __got. Static, like the name, so
// each is within a 32-bit offset of it.
static const void *slot;
static char name[256];
static const struct mach_header_64 *layer_mh;

static uint64_t uleb(const uint8_t **p, const uint8_t *end) {
	uint64_t v = 0;
	for (unsigned shift = 0; *p < end; shift += 7) {
		uint8_t b = *(*p)++;
		if (shift < 64) v |= (uint64_t)(b & 0x7f) << shift;
		if (!(b & 0x80)) break;
	}
	return v;
}

// What the layer's export trie says `sym` is, where it is a re-export: the name it imports, into
// `imported`. 0 where it is not one.
static int reexport_of(const struct mach_header_64 *mh, const char *sym, char *imported,
                       size_t cap) {
	size_t size = 0;
	const uint8_t *trie = mh ? oslift_exports_of(mh, &size) : NULL;
	if (!trie) return 0;
	const uint8_t *end = trie + size, *node = trie;
	for (const char *s = sym;;) {
		const uint8_t *p = node;
		uint64_t terminal = uleb(&p, end);
		if (!*s) {
			if (!terminal || !(uleb(&p, end) & 0x08)) return 0;     // EXPORT_SYMBOL_FLAGS_REEXPORT
			uleb(&p, end);                                          // the library's ordinal
			snprintf(imported, cap, "%s", *p ? (const char *)p : sym);
			return 1;
		}
		p += terminal;
		const uint8_t *next = NULL;
		for (unsigned kids = p < end ? *p++ : 0; kids && !next; kids--) {
			const char *edge = (const char *)p;
			size_t n = strnlen(edge, (size_t)(end - p));
			p += n + 1;
			uint64_t off = uleb(&p, end);
			if (!strncmp(s, edge, n) && off < size) {
				s += n;
				next = trie + off;
			}
		}
		if (!next) return 0;
		node = next;
	}
}

// The descriptor `desc`, given the case's arguments: metadata, or NULL.
static const void *by_name(const void *desc, const char *args) {
	slot = desc;
	name[0] = 0x02;
	int32_t rel = (int32_t)((intptr_t)&slot - (intptr_t)(name + 1));
	memcpy(name + 1, &rel, 4);
	size_t n = strlen(args);
	if (5 + n >= sizeof name) return NULL;
	memcpy(name + 5, args, n);
	return swift_getTypeByMangledNameInContext(name, 5 + n, NULL, NULL);
}

static const void *type_named(const char *mangled) {
	return mangled ? swift_getTypeByMangledNameInContext(mangled, strlen(mangled), NULL, NULL)
	               : NULL;
}

static void print_type(const char *label, const void *md) {
	if (!md) {
		printf("   %-11s null\n", label);
		return;
	}
	TypeNamePair n = swift_getTypeName(md, 1);
	printf("   %-11s %.*s\n", label, (int)n.length, n.data);
}

static int run(const struct probe *c, void *layer) {
	printf("%s (%s)\n", c->what, c->is_self ? "self" : "donor");
	const char *sym = c->desc[0] == '_' ? c->desc + 1 : c->desc;
	const void *desc = dlsym(layer, sym);
	if (!desc) {
		printf("   the layer does not define it\n");
		return 1;
	}
	int bad = 0;
	const void *donor = NULL;
	char exported[4096], imported[4096];
	snprintf(exported, sizeof exported, "_%s", sym);
	if (reexport_of(layer_mh, exported, imported, sizeof imported)) {
		donor = dlsym(RTLD_DEFAULT, imported + 1);
		Dl_info info;
		printf("   re-export  %s, %s\n", imported,
		       dladdr(desc, &info) && info.dli_fname ? info.dli_fname : "in no image");
		printf("   %-11s %s\n", "bound to", donor == desc ? "the donor's address" : "ANOTHER address");
		bad += donor != desc;
	} else if (c->may_fall_back) {
		const void *md = by_name(desc, c->args);
		int zero = !*(const uint64_t *)desc;
		printf("   %-11s %s\n", "zero word", zero ? "yes" : "NO");
		print_type("by name", md);
		printf("   => %s\n", zero && !md ? "ok, no donor here conforms" : "WRONG");
		return !zero || md;
	} else if (!c->is_self) {
		printf("   not a re-export in the layer\n");
		return 1;
	}

	const void *md = by_name(desc, c->args);
	print_type("by name", md);
	bad += !md;
	const void *self = type_named(c->self);
	if (c->is_self) {
		bad += md != self;
		printf("   %-11s %s\n", "is Self", md == self ? "yes" : "NO");
	} else {
		const void *through = by_name(donor, c->args);
		bad += md != through;
		printf("   %-11s %s\n", "as donor's", md == through ? "the same metadata" : "DIFFERENT");
	}

	// Key arguments: Self and the member's own parameters, then their witness tables in order.
	const void *key[8] = { 0 };
	unsigned n = 0;
	if (c->self && c->self_proto) {
		key[n++] = self;
		for (unsigned i = 0; i < 2 && c->own[i]; i++) key[n++] = type_named(c->own[i]);
		key[n++] = swift_conformsToProtocol(self, dlsym(RTLD_DEFAULT, c->self_proto));
		for (unsigned i = 0; i < 2 && c->own[i]; i++)
			key[n++] = swift_conformsToProtocol(key[1 + i], dlsym(RTLD_DEFAULT, c->own_proto[i]));
	}
	for (unsigned i = 0; i < n; i++) bad += !key[i];
	const void *wt = md ? swift_getOpaqueTypeConformance(key, desc, 1) : NULL;
	const void *want = md ? swift_conformsToProtocol(md, dlsym(RTLD_DEFAULT, c->result_proto))
	                      : NULL;
	printf("   %-11s %p, the runtime's for the type %p: %s\n", "conformance", wt, want,
	       wt && wt == want ? "the same" : "DIFFERENT");
	bad += !wt || wt != want;
	printf("   => %s\n", bad ? "WRONG" : "ok");
	return bad != 0;
}

int main(int argc, char **argv) {
	setvbuf(stdout, NULL, _IONBF, 0);
	if (argc != 3) {
		fprintf(stderr, "usage: tryopaquelayer <layer.dylib> <pack.dylib>\n");
		return 2;
	}
	void *layer = dlopen(argv[1], RTLD_NOW | RTLD_GLOBAL);
	if (!layer || !dlopen(argv[2], RTLD_NOW | RTLD_GLOBAL)) {
		printf("dlopen FAILED: %s\n", dlerror());
		return 1;
	}
	// dyld names an image by its whole path, so a relative one is resolved before it is asked for.
	char path[PATH_MAX];
	layer_mh = oslift_loaded_image(realpath(argv[1], path) ? path : argv[1], NULL);
	unsigned failed = 0, n = sizeof CASES / sizeof *CASES;
	for (unsigned i = 0; i < n; i++) failed += run(&CASES[i], layer);
	printf("=> %u of %u right\n", n - failed, n);
	return failed != 0;
}

// Looks up types this OS cannot form -- names holding a reference the runtime's resolver turns
// down, as it turns down a layer's zero record -- and says what each lookup answered.
//
//   SDK=/opt/theos/sdks/iPhoneOS16.5.sdk
//   xcrun clang -arch arm64 -isysroot $SDK -target arm64-apple-ios15.0 -O2 -I shim \
//       -L$SDK/usr/lib/swift -lswiftCore -o build/tryunformable shim/ondevice/tryunformable.c
//   OSLIFT_PROBE_DIR=<dir> tools/runprobe.sh build/tryunformable [names|model|time|survey]
//
// and for macOS, whose runtime reads every name Swift 6 writes, so `model` and `survey` there say
// what a name means to the newer runtime:
//
//   xcrun --sdk macosx clang -O2 -I shim -L$(xcrun --sdk macosx --show-sdk-path)/usr/lib/swift \
//       -lswiftCore -o build/tryunformable-mac shim/ondevice/tryunformable.c
//
// Run as it is, the probe asks this OS's runtime alone; with OSLIFT_PROBE_ENV set to
// DYLD_INSERT_LIBRARIES=<a pack>, the pack's runtime patches and override are in place, and its
// interpose of swift_getTypeByMangledNameInContext. Each case is looked up twice: through that
// entry point, which the pack's wrapper answers, and through
// swift_getTypeByMangledNameInContextInMetadataState, which no interpose reaches -- only the
// runtime's own override does, as for the lookups the runtime makes itself.
//
//   names  the cases below, each with what it answered and whether that is the type expected,
//          then a View conformance's Body asked of swift_getAssociatedTypeWitness, as SwiftUI asks
//          for an app's. OSLIFT_PATCH=witness,lookup,demangle beside the pack leaves the override
//          out, and the Body ends in the fatalError Ice Cubes did
//   model  every name in an image's __swift5_typeref (SwiftUI's unless a path suffix is given, a
//          whole path loaded first) read and written back out by mangled_tree.h, and both looked
//          up: the answers must be the same metadata, or the reader's idea of a back-reference is
//          not the demangler's. Its retroactive conformances are not written, so a name holding
//          one says whether the runtime reads the type the same without them -- or, holding HX or
//          HO, on an OS whose demangler stops there, whether it resolves only without them. The OS
//          alone is the one to run it against. TRYUNFORMABLE_TRACE=1 prints each name's bytes
//          before it is read and its offset before it is looked up, for a name that crashes;
//          TRYUNFORMABLE_WHY=<text> prints the names not read for a reason containing <text>.
//   survey <path...>  every image loaded once the paths are: how many names hold retroactive
//          conformances, how many of those HX or HO, and those looked up as `model` does; an
//          image is named where it holds any.
//   time   microseconds per lookup of a name with no references and of one with two, through the
//          entry point no interpose reaches: run with OSLIFT_PATCH=witness,lookup,demangle in
//          OSLIFT_PROBE_ENV beside the pack for the same without the override.
//
// The pack this was measured with is the part of it type lookups go through, linked alone, since
// the whole pack does not build on every tree:
//
//   xcrun clang -dynamiclib -arch arm64 -isysroot $SDK -target arm64-apple-ios15.0 -O2 -I shim \
//       -I dyldhook -o build/liblookup.dylib shim/swift_witness_patch.c shim/mangled_rewrite.c \
//       shim/type_trace.c shim/addr_describe.c shim/swift_assoc_witness.c shim/assoc_recover.c \
//       shim/witness_dump.c -L$SDK/usr/lib/swift -lswiftCore -lobjc
//
// and put on the device beside the probe, signed and trusted as runprobe.sh does a probe.
#include <dlfcn.h>
#include <mach/mach.h>
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "mangled_tree.h"

typedef struct {
	const char *data;
	size_t length;
} TypeNamePair;
extern __attribute__((swiftcall)) const void *swift_getTypeByMangledNameInContext(
    const char *name, size_t length, const void *context, const void *const *args);
extern __attribute__((swiftcall)) const void *swift_getTypeByMangledNameInContextInMetadataState(
    size_t state, const char *name, size_t length, const void *context, const void *const *args);
extern __attribute__((swiftcall)) TypeNamePair swift_getTypeName(const void *type, int qualified);

#define SWIFTUI "/System/Library/Frameworks/SwiftUI.framework/SwiftUI"

// A layer's zero record: what a descriptor this OS lacks is answered with when nothing better is
// written, and what Ice Cubes' root view referred to.
static const uint64_t zero_record[4] __attribute__((aligned(16)));

// The slots names refer through, as an app's __got holds them, and the names, beside them so every
// offset is in reach.
static const void *slots[256];
static int nslots;
// Aligned, because an associated type's witness is a name's address with its low bit set.
static char names[64][256] __attribute__((aligned(16)));
static size_t lengths[64];

enum { HSTACK, TUPLEVIEW, TEXT, TABVIEW, MODIFIER_CONTENT, EMPTYVIEW, EMPTYMODIFIER, OPACITY,
       ZERO, EMPTY_SLOT, BODY, NDESCRIPTORS };
static const char *const symbols[NDESCRIPTORS] = {
    "$s7SwiftUI6HStackVMn", "$s7SwiftUI9TupleViewVMn", "$s7SwiftUI4TextVMn",
    "$s7SwiftUI7TabViewVMn", "$s7SwiftUI21_ViewModifier_ContentVMn", "$s7SwiftUI9EmptyViewVMn",
    "$s7SwiftUI13EmptyModifierVMn", "$s7SwiftUI4ViewPAAE7opacityyQrSdFQOMQ", NULL, NULL, NULL};
static const void *descriptor[NDESCRIPTORS];

// An opaque type descriptor as a view's `var body: some View` has one: kind 4, not generic, one
// underlying type, whose name is relative to its own field. The name is one this OS cannot form,
// and the runtime looks it up itself when the opaque type is asked for -- which is how SwiftUI gets
// an app's Body, and which no interpose reaches.
#define OPAQUE_TYPE_KIND 4u
#define CONTEXT_IS_UNIQUE 0x40u
#define ONE_UNDERLYING_TYPE (1u << 16)
// A context's parent is a relative pointer whose low bit says it leads to a pointer, which is
// how one in this probe's data reaches SwiftUI's module, further away than 32 bits go.
#define PARENT_INDIRECT 1
static int build(int which, const char *pattern);
#define BODY_NAME 62
static struct {
	uint32_t flags;
	int32_t parent;
	int32_t underlying;
} body_descriptor __attribute__((aligned(4)));
static const void *body_parent;

// A conformance's Body as SwiftUI asks for it: swift_getAssociatedTypeWitness, which resolves the
// witness from its mangled name inside the runtime. Ice Cubes' AppView: View had its root view type
// itself for that name, Int then a zero record and all, and with the reader stopping on it the
// runtime's fatalError named the witness. The witness table here has the runtime's layout -- the
// conformance descriptor, then a word per requirement, an associated type's holding its name's
// address with the low bit set -- in writable memory, where the runtime caches what it resolves.
// The conformance names View, and Text, whose metadata stands as the conforming type.
#define ASSOCIATED_TYPE_NAME_BIT 1
// A conformance's flags: its type reference leads to a pointer to the descriptor.
#define CONFORMANCE_TYPE_INDIRECT (1u << 3)
#define PROTOCOL_INDIRECT 1
#define PROTOCOL_REQUIREMENT_SIZE 8
#define WITNESS_NAME 61
#define WITNESS_EXPECTED 60
static struct {
	int32_t protocol;
	int32_t type;
	int32_t witness_table_pattern;
	uint32_t flags;
} conformance __attribute__((aligned(4)));
static const void *conformance_protocol, *conformance_type;
static const void *witness_table[64] __attribute__((aligned(16)));

typedef struct {
	const void *value;
	size_t state;
} MetadataResponse;
extern __attribute__((swiftcall)) MetadataResponse swift_getAssociatedTypeWitness(
    size_t request, void *wtable, const void *conforming_type, const void *req_base,
    const void *assoc_type);

static void describe(const char *label, const void *answer, const void *expected);

static void run_witness(void) {
	const void *view = dlsym(RTLD_DEFAULT, "$s7SwiftUI4ViewMp");
	const char *req_base = dlsym(RTLD_DEFAULT, "$s7SwiftUI4ViewTL");
	const char *body = dlsym(RTLD_DEFAULT, "$s4Body7SwiftUI4ViewPTl");
	const void *text = dlsym(RTLD_DEFAULT, "$s7SwiftUI4TextVN");
	printf("a conformance to View whose Body witness is the HStack above, as SwiftUI asks for it\n");
	size_t index = body && req_base ? (size_t)(body - req_base) / PROTOCOL_REQUIREMENT_SIZE : 0;
	if (!view || !req_base || !body || !text || !index || index >= 64 ||
	    !build(WITNESS_NAME, "{H}y{U}y{T}_Si{Z}y{T}Qo_tGG") || !build(WITNESS_EXPECTED, "{H}y{E}G")) {
		printf("  something it needs is not on this OS\n");
		return;
	}
	conformance_protocol = view;
	conformance_type = descriptor[TEXT];
	conformance.protocol =
	    (int32_t)((const char *)&conformance_protocol - (const char *)&conformance.protocol) |
	    PROTOCOL_INDIRECT;
	conformance.type = (int32_t)((const char *)&conformance_type - (const char *)&conformance.type);
	conformance.flags = CONFORMANCE_TYPE_INDIRECT;
	witness_table[0] = &conformance;
	witness_table[index] = (const void *)((uintptr_t)names[WITNESS_NAME] | ASSOCIATED_TYPE_NAME_BIT);
	const void *expected = swift_getTypeByMangledNameInContext(
	    names[WITNESS_EXPECTED], lengths[WITNESS_EXPECTED], NULL, NULL);
	MetadataResponse r = swift_getAssociatedTypeWitness(0, witness_table, text, req_base, body);
	describe("Body", r.value, expected);
}

// Builds a name from a pattern: a letter in braces is a reference through a slot to that
// descriptor (H HStack, U TupleView, T Text, B TabView, M _ViewModifier_Content, E EmptyView,
// F EmptyModifier, O View.opacity's opaque type, Z the zero record, N an empty slot, P the body
// descriptor above), anything else is copied.
static int build(int which, const char *pattern) {
	static const char letters[] = "HUTBMEFOZNP";
	char *name = names[which];
	size_t len = 0;
	for (const char *p = pattern; *p; p++) {
		if (*p != '{') {
			name[len++] = *p;
			continue;
		}
		const char *at = strchr(letters, p[1]);
		if (!at || p[2] != '}' || nslots >= 256) {
			return 0;
		}
		int d = (int)(at - letters);
		slots[nslots] = d == ZERO         ? (const void *)zero_record
		                : d == EMPTY_SLOT ? NULL
		                : d == BODY       ? (const void *)&body_descriptor
		                                  : descriptor[d];
		name[len] = 0x02;
		int32_t delta = (int32_t)((const char *)&slots[nslots] - (name + len + 1));
		memcpy(name + len + 1, &delta, sizeof(delta));
		len += 5;
		nslots++;
		p += 2;
	}
	name[len] = '\0';
	lengths[which] = len;
	return 1;
}

static void describe(const char *label, const void *answer, const void *expected) {
	if (!answer) {
		printf("  %-14s NULL%s\n", label, expected ? "  -- expected a type" : "");
		return;
	}
	TypeNamePair n = swift_getTypeName(answer, 1);
	printf("  %-14s %p %.*s%s\n", label, answer, (int)(n.length > 160 ? 160 : n.length), n.data,
	       !expected ? "  -- expected NULL" : answer == expected ? "  (the type expected)"
	                                                             : "  -- NOT the type expected");
}

struct example {
	const char *what, *name, *expected;  // expected: a name for the type a pack should answer
	int needs_pack;                      // an empty slot, which the OS alone aborts on
};

static const struct example examples[] = {
    {"Int, then a zero record", "Si{Z}", NULL, 0},
    {"HStack<TupleView<(Text, Int, a zero record's opaque type)>>", "{H}y{U}y{T}_Si{Z}y{T}Qo_tGG",
     "{H}y{E}G", 0},
    {"HStack<TupleView<(Text, Int, a zero record where a type stood)>>", "{H}y{U}y{T}_Si{Z}tGG",
     "{H}y{E}G", 0},
    {"TabView<Int, a zero record's opaque type>, Ice Cubes' shape", "{B}ySi{Z}y{T}Qo_G",
     "{B}ySi{E}G", 0},
    {"_ViewModifier_Content<a zero record's opaque type>", "{M}y{Z}y{T}Qo_G", "{M}y{F}G", 0},
    {"Array<a zero record's opaque type>, no View in sight", "Say{Z}y{T}Qo_G", NULL, 0},
    {"View.opacity's opaque type with a zero record for Self", "{O}y{Z}Qo_", "{O}y{E}Qo_", 0},
    {"HStack<Text>, nothing wrong", "{H}y{T}G", "{H}y{T}G", 0},
    {"HStack<an empty slot>", "{H}y{N}G", "{H}y{E}G", 1},
    {"a body's opaque type, its underlying type the HStack above", "{P}yQo_", "{H}y{E}G", 0},
};
#define NEXAMPLES (int)(sizeof(examples) / sizeof(examples[0]))

static int run_names(void) {
	// The pack is in the process; its override is in place unless OSLIFT_PATCH left it out.
	const char *patches = getenv("OSLIFT_PATCH");
	int inserted = dlsym(RTLD_DEFAULT, "oslift_type_lookup_override") != NULL;
	int pack = inserted && (!patches || strstr(patches, "override"));
	printf("%s\n", pack       ? "with the pack's override in place"
	               : inserted ? "with the pack, its override left out"
	                          : "this OS's runtime alone (no pack in the process)");
	if (!build(BODY_NAME, "{H}y{U}y{T}_Si{Z}y{T}Qo_tGG")) {
		return 1;
	}
	// Without a parent the runtime faults resolving it (17.0, _gatherGenericParameterCounts walking
	// the parent chain), so it gets HStack's: SwiftUI's module.
	const int32_t *hstack_parent = (const int32_t *)((const char *)descriptor[HSTACK] + 4);
	body_parent = (const char *)hstack_parent + (*hstack_parent & ~PARENT_INDIRECT);
	if (*hstack_parent & PARENT_INDIRECT) {
		body_parent = *(const void *const *)body_parent;
	}
	body_descriptor.flags = OPAQUE_TYPE_KIND | CONTEXT_IS_UNIQUE | ONE_UNDERLYING_TYPE;
	body_descriptor.parent =
	    (int32_t)((const char *)&body_parent - (const char *)&body_descriptor.parent) |
	    PARENT_INDIRECT;
	body_descriptor.underlying =
	    (int32_t)((const char *)names[BODY_NAME] - (const char *)&body_descriptor.underlying);
	for (int i = 0; i < NEXAMPLES; i++) {
		const struct example *e = &examples[i];
		printf("%s\n", e->what);
		if (!build(2 * i, e->name) || (e->expected && !build(2 * i + 1, e->expected))) {
			printf("  a descriptor it needs is not on this OS\n");
			continue;
		}
		if (e->needs_pack && !pack) {
			printf("  not asked: the runtime aborts on an empty slot\n");
			continue;
		}
		const void *expected = NULL;
		if (e->expected) {
			expected = swift_getTypeByMangledNameInContext(names[2 * i + 1], lengths[2 * i + 1],
			                                               NULL, NULL);
			if (!expected) {
				printf("  the expected type itself does not resolve\n");
			}
		}
		const void *a = swift_getTypeByMangledNameInContext(names[2 * i], lengths[2 * i], NULL,
		                                                    NULL);
		describe("InContext", a, expected);
		const void *b = swift_getTypeByMangledNameInContextInMetadataState(
		    0, names[2 * i], lengths[2 * i], NULL, NULL);
		describe("InMetadataState", b, expected);
	}
	run_witness();
	return 0;
}

static int readable(const void *at, void *into, size_t size) {
	mach_vm_size_t got = 0;
	return at && vm_read_overwrite(mach_task_self(), (vm_address_t)at, size, (vm_address_t)into,
	                               (vm_size_t *)&got) == KERN_SUCCESS && got == size;
}

// The model check's classification: what the resolver takes. Read the careful way, because a run
// of bytes in __swift5_typeref is taken for a name by where the last one ended, and SwiftUI's
// holds one, at +0x21b10 on 17.0, whose reference leads nowhere mapped.
static enum mt_ref classify(const uint8_t *marker, const void **target, void *context) {
	(void)context;
	int32_t delta;
	memcpy(&delta, marker + 1, sizeof(delta));
	const void *at = delta ? marker + 1 + delta : NULL;
	if (at && *marker == 0x02 && !readable(at, &at, sizeof(at))) {
		at = NULL;
	}
	uint32_t flags = 0;
	*target = at;
	if (!at || !readable(at, &flags, sizeof(flags))) {
		return MT_REF_UNUSABLE;
	}
	uint32_t kind = flags & 0x1F;
	return kind == 3 ? MT_REF_PROTOCOL
	       : kind == 4 ? MT_REF_OPAQUE
	       : (kind & 0x10) ? MT_REF_TYPE
	                       : MT_REF_UNUSABLE;
}

static const void *keep_everything(const void *d, int o, unsigned depth, unsigned index, void *c) {
	(void)d, (void)o, (void)depth, (void)index, (void)c;
	return NULL;
}

// Where a name in __swift5_typeref ends: references are skipped whole, since their offsets hold
// any byte, a nul included.
static size_t name_length(const char *name, const char *end) {
	size_t i = 0;
	while (name + i < end && name[i]) {
		uint8_t c = (uint8_t)name[i];
		i += (c >= 0x01 && c <= 0x17) ? 5 : (c >= 0x18 && c <= 0x1F) ? 9 : 1;
	}
	return i;
}

// What a model run counted, over one image or many.
struct model_counts {
	int names, skipped, unread, needs_context, unresolved, resolved, same, different,
	    rewritten_failed, unwritable;
	// Names holding retroactive conformances, those among them holding HX or HO, those the byte
	// scan finds HX or HO in that are not read, those that resolve only written without them, and
	// those holding HX or HO this runtime answers as they stand with another type.
	int retroactive, newer, newer_unread, only_rewritten, retroactive_same, newer_misread;
	char reasons[16][96];
	int reason_count[16], nreasons;
};

// Whether HX or HO stands in a name outside its references, as the pack's cheap scan finds it.
static int holds_newer(const char *name, size_t len) {
	int seen_hd = 0;
	for (size_t i = 0; i < len;) {
		uint8_t c = (uint8_t)name[i];
		if (c >= 0x01 && c <= 0x1F) {
			i += c <= 0x17 ? 5 : 9;
			continue;
		}
		if (mt_newer_at(name, len, i, &seen_hd)) {
			return 1;
		}
		i++;
	}
	return 0;
}

static const struct mach_header_64 *image_ending(const char *suffix, const char **image) {
	for (uint32_t i = 0; i < _dyld_image_count(); i++) {
		const char *n = _dyld_get_image_name(i);
		size_t a = strlen(n), b = strlen(suffix);
		if (a >= b && !strcmp(n + a - b, suffix)) {
			*image = n;
			return (const struct mach_header_64 *)_dyld_get_image_header(i);
		}
	}
	return NULL;
}

// Whether the part of a tree that is written out names a generic parameter: a retroactive
// conformance's can, and is not written.
static int has_parameter(const struct mt_tree *t, int n) {
	const struct mt_node *nd = &t->node[n];
	if (nd->kind == MT_LEAF) {
		return t->spelling[nd->spelling] == 'x' || t->spelling[nd->spelling] == 'q';
	}
	for (int i = 0; i < nd->count; i++) {
		int c = mt_child(t, n, i);
		if (c >= 0 && has_parameter(t, c)) {
			return 1;
		}
	}
	return 0;
}

// Every name in one image's __swift5_typeref, read, written back out and both looked up. `quiet`
// leaves out the lines about single names but those holding HX or HO, and looks up only the names
// read with retroactive conformances: a survey of every image a process loads would otherwise make
// metadata no code there was ever going to, and some of it faults.
static void model_image(const char *section, unsigned long size, struct model_counts *c,
                        int quiet) {
	static struct mt_tree tree;
	static struct mt_writer writer;
	static char out[65536];
	const char *end = section + size;
	for (const char *p = section; p < end;) {
		if (!*p) {
			p++;
			continue;
		}
		size_t len = name_length(p, end);
		const char *name = p;
		p += len + 1;
		c->names++;
		int newer = holds_newer(name, len);
		int movable = 1;
		for (size_t i = 0; i < len;) {
			uint8_t b = (uint8_t)name[i];
			if (b >= 0x01 && b <= 0x1F) {
				movable &= b == 0x01 || b == 0x02;
				i += b <= 0x17 ? 5 : 9;
			} else {
				i++;
			}
		}
		// An accessor function reference is called by the runtime with the arguments it is given,
		// which here are none.
		if (!movable) {
			c->skipped++;
			c->newer_unread += newer;
			continue;
		}
		if (getenv("TRYUNFORMABLE_TRACE")) {
			fprintf(stderr, "reading +%#lx:", (unsigned long)(name - section));
			for (size_t i = 0; i < len; i++) {
				fprintf(stderr, " %02x", (unsigned char)name[i]);
			}
			fprintf(stderr, "\n");
		}
		// Read first, and asked of the runtime only if read and free of generic parameters, which
		// with no context to substitute them from are no test of the reader.
		int read = mt_read(&tree, name, len, classify, NULL);
		int parameters = read && has_parameter(&tree, tree.root);
		c->retroactive += read && tree.retroactive;
		c->newer += read && tree.newer;
		if (!read && newer) {
			c->newer_unread++;
			if (!quiet || getenv("TRYUNFORMABLE_WHY")) {
				printf("HX or HO not read at +%#lx (%s at byte %zu)\n",
				       (unsigned long)(name - section), tree.why, tree.stopped);
			}
		}
		// A name that is one reference has nothing in it to read wrong, and a bare generic type is
		// one the runtime can crash on with no arguments (SwiftUI's at +0x2bb0, on 17.0).
		if (parameters || (read && (tree.node[tree.root].kind == MT_REFERENCE || tree.unusable))) {
			c->needs_context++;
			continue;
		}
		if (quiet && read && !tree.retroactive) {
			continue;
		}
		if (getenv("TRYUNFORMABLE_TRACE")) {
			fprintf(stderr, "+%#lx\n", (unsigned long)(name - section));
		}
		if (!read) {
			c->unread++;
			if (getenv("TRYUNFORMABLE_WHY") && strstr(tree.why, getenv("TRYUNFORMABLE_WHY"))) {
				printf("not read at +%#lx (%s):", (unsigned long)(name - section), tree.why);
				for (size_t i = 0; i < len; i++) {
					printf(" %02x", (unsigned char)name[i]);
				}
				printf("\n");
			}
			int r = 0;
			while (r < c->nreasons && strcmp(c->reasons[r], tree.why)) {
				r++;
			}
			if (r == c->nreasons && c->nreasons < 16) {
				snprintf(c->reasons[c->nreasons++], sizeof(c->reasons[0]), "%s", tree.why);
			}
			if (r < 16) {
				c->reason_count[r]++;
			}
			continue;
		}
		const void *original =
		    swift_getTypeByMangledNameInContextInMetadataState(0, name, len, NULL, NULL);
		size_t written = mt_write(&writer, &tree, out, sizeof(out), keep_everything, NULL);
		// A name whose retroactive conformances this runtime cannot read fails as it stands, and
		// its rewrite is the one asked.
		if (!original && tree.retroactive) {
			const void *again = written ? swift_getTypeByMangledNameInContextInMetadataState(
			                                  0, out, written, NULL, NULL)
			                            : NULL;
			if (again) {
				c->only_rewritten++;
				TypeNamePair a = swift_getTypeName(again, 1);
				printf("resolved only without its retroactive conformances at +%#lx%s: %.*s\n",
				       (unsigned long)(name - section), tree.newer ? " (HX or HO)" : "",
				       (int)a.length, a.data);
				continue;
			}
		}
		if (!original) {
			c->unresolved++;
			continue;
		}
		c->resolved++;
		// Every back-reference spelled out, a view type of a few kilobytes can run past the
		// references a writer holds (MT_MAX_WRITTEN_REFS); the pack then leaves it as it is.
		if (!written) {
			c->unwritable++;
			continue;
		}
		const void *again =
		    swift_getTypeByMangledNameInContextInMetadataState(0, out, written, NULL, NULL);
		if (!again) {
			c->rewritten_failed++;
			TypeNamePair a = swift_getTypeName(original, 1);
			printf("NOT RESOLVED again at +%#lx (%zu bytes written): %.*s\n",
			       (unsigned long)(name - section), written, (int)a.length, a.data);
			if (getenv("TRYUNFORMABLE_TRACE")) {
				for (size_t i = 0; i < written; i++) {
					fprintf(stderr, "%c", out[i] >= 0x20 && out[i] < 0x7F ? out[i] : '.');
				}
				fprintf(stderr, "\n");
			}
		} else if (again == original) {
			c->same++;
			c->retroactive_same += tree.retroactive > 0;
			if (tree.newer && !quiet) {
				TypeNamePair a = swift_getTypeName(original, 1);
				printf("HX or HO at +%#lx, the same type without: %.*s\n",
				       (unsigned long)(name - section), (int)a.length, a.data);
			}
		} else if (tree.newer) {
			// A demangler that stops at the HX or HO answers with the last type it read, unless
			// the pack's fix is in: the rewrite is the type, and the original no reference.
			c->newer_misread++;
			TypeNamePair a = swift_getTypeName(original, 1), b = swift_getTypeName(again, 1);
			printf("HX or HO at +%#lx: %.*s as it stands, which this runtime stops reading at the "
			       "H; %.*s without them\n", (unsigned long)(name - section), (int)a.length,
			       a.data, (int)b.length, b.data);
		} else {
			c->different++;
			TypeNamePair a = swift_getTypeName(original, 1), b = swift_getTypeName(again, 1);
			printf("DIFFERENT at +%#lx: %.*s became %.*s\n", (unsigned long)(name - section),
			       (int)a.length, a.data, (int)b.length, b.data);
		}
	}
}

static void model_summary(const struct model_counts *c) {
	printf("%d names: %d with a reference that cannot be moved, %d not read, %d with a generic "
	       "parameter, %d that do not resolve without one, %d resolved\n",
	       c->names, c->skipped, c->unread, c->needs_context, c->unresolved, c->resolved);
	printf("of the %d resolved, written back out: %d the same metadata, %d different, %d whose "
	       "rewrite did not resolve, %d too long to write\n",
	       c->resolved, c->same, c->different, c->rewritten_failed, c->unwritable);
	printf("%d read with retroactive conformances, %d of them holding HX or HO; %d resolved the "
	       "same without them, %d only without them, %d holding HX or HO as another type as they "
	       "stand; %d holding HX or HO not read\n",
	       c->retroactive, c->newer, c->retroactive_same, c->only_rewritten, c->newer_misread,
	       c->newer_unread);
	printf("not read, by why:\n");
	for (int r = 0; r < c->nreasons; r++) {
		printf("  %5d %s\n", c->reason_count[r], c->reasons[r]);
	}
}

// One image, by the end of its path; a whole path is loaded first and found by its last part,
// since dyld names an image by where its path leads (/var/jb is a link).
static int run_model(const char *suffix) {
	dlopen(SWIFTUI, RTLD_NOW);
	if (suffix[0] == '/' && strchr(suffix + 1, '/')) {
		if (!dlopen(suffix, RTLD_NOW)) {
			printf("%s\n", dlerror());
		}
		suffix = strrchr(suffix, '/');
	}
	const char *image = NULL;
	const struct mach_header_64 *mh = image_ending(suffix, &image);
	unsigned long size = 0;
	const char *section = mh ? (const char *)getsectiondata(mh, "__TEXT", "__swift5_typeref", &size)
	                         : NULL;
	if (!section) {
		printf("no __swift5_typeref in an image ending %s\n", suffix);
		return 1;
	}
	printf("%s: %lu bytes of type references\n", image, size);
	static struct model_counts c;
	model_image(section, size, &c, 0);
	model_summary(&c);
	return c.different || c.rewritten_failed;
}

// Every image loaded once each path named is: the names holding retroactive conformances, and
// HX or HO, counted, and those looked up as `model` looks them up. An image is named where it
// holds any.
static int run_survey(int count, char **paths) {
	for (int i = 0; i < count; i++) {
		if (!dlopen(paths[i], RTLD_NOW)) {
			printf("not loaded: %s\n", paths[i]);
		}
	}
	static struct model_counts total;
	int images = 0, with = 0;
	for (uint32_t i = 0; i < _dyld_image_count(); i++) {
		const struct mach_header_64 *mh = (const struct mach_header_64 *)_dyld_get_image_header(i);
		unsigned long size = 0;
		const char *section = (const char *)getsectiondata(mh, "__TEXT", "__swift5_typeref", &size);
		if (!section) {
			continue;
		}
		static struct model_counts c;
		memset(&c, 0, sizeof(c));
		model_image(section, size, &c, 1);
		images++;
		if (c.retroactive || c.newer_unread) {
			with++;
			printf("%s: %d names, %d with retroactive conformances, %d holding HX or HO (%d not "
			       "read); the same without them %d, only without them %d, different %d\n",
			       _dyld_get_image_name(i), c.names, c.retroactive, c.newer + c.newer_unread,
			       c.newer_unread, c.retroactive_same, c.only_rewritten, c.different);
		}
		total.names += c.names, total.skipped += c.skipped, total.unread += c.unread;
		total.needs_context += c.needs_context, total.unresolved += c.unresolved;
		total.resolved += c.resolved, total.same += c.same, total.different += c.different;
		total.rewritten_failed += c.rewritten_failed, total.retroactive += c.retroactive;
		total.unwritable += c.unwritable;
		total.newer += c.newer, total.newer_unread += c.newer_unread;
		total.only_rewritten += c.only_rewritten, total.retroactive_same += c.retroactive_same;
		total.newer_misread += c.newer_misread;
	}
	printf("%d images with type references, %d holding retroactive conformances\n", images, with);
	model_summary(&total);
	return total.different || total.rewritten_failed;
}

static double seconds(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

static int run_time(void) {
	if (!build(0, "SaySiG") || !build(1, "{H}y{T}G")) {
		return 1;
	}
	const int rounds = 200000;
	for (int which = 0; which < 2; which++) {
		swift_getTypeByMangledNameInContextInMetadataState(0, names[which], lengths[which], NULL,
		                                                    NULL);
		double start = seconds();
		for (int i = 0; i < rounds; i++) {
			swift_getTypeByMangledNameInContextInMetadataState(0, names[which], lengths[which],
			                                                    NULL, NULL);
		}
		double took = seconds() - start;
		printf("%-10s %d lookups in %.3f s, %.2f us each\n", which ? "{H}y{T}G" : "SaySiG",
		       rounds, took, took * 1e6 / rounds);
	}
	return 0;
}

// Where a case faults, named, since a probe run on the phone leaves no crash report.
static void fault(int sig, siginfo_t *info, void *context) {
	const ucontext_t *uc = context;
	uint64_t pc = uc->uc_mcontext->__ss.__pc, lr = uc->uc_mcontext->__ss.__lr;
	Dl_info a = {0}, b = {0};
	dladdr((const void *)pc, &a);
	dladdr((const void *)lr, &b);
	fprintf(stderr, "signal %d at %p: pc %s+%#llx lr %s+%#llx\n", sig, info->si_addr,
	        a.dli_fname ? strrchr(a.dli_fname, '/') + 1 : "?",
	        (unsigned long long)(pc - (uint64_t)a.dli_fbase),
	        b.dli_fname ? strrchr(b.dli_fname, '/') + 1 : "?",
	        (unsigned long long)(lr - (uint64_t)b.dli_fbase));
	_exit(128 + sig);
}

int main(int argc, char **argv) {
	setvbuf(stdout, NULL, _IONBF, 0);
	struct sigaction sa = {0};
	sa.sa_sigaction = fault;
	sa.sa_flags = SA_SIGINFO;
	sigaction(SIGSEGV, &sa, NULL);
	sigaction(SIGBUS, &sa, NULL);
	const char *mode = argc > 1 ? argv[1] : "names";
	if (!strcmp(mode, "model")) {
		return run_model(argc > 2 ? argv[2] : "/SwiftUI");
	}
	if (!strcmp(mode, "survey")) {
		return run_survey(argc - 2, argv + 2);
	}
	void *swiftui = dlopen(SWIFTUI, RTLD_NOW);
	for (int d = 0; d < NDESCRIPTORS; d++) {
		descriptor[d] = symbols[d] && swiftui ? dlsym(swiftui, symbols[d]) : NULL;
		if (symbols[d] && !descriptor[d]) {
			printf("no %s on this OS\n", symbols[d]);
		}
	}
	if (!strcmp(mode, "time")) {
		return run_time();
	}
	return run_names();
}

// Stored properties a newer SDK added to the end of one of the OS's own resilient structs, which an
// app's inlined SDK code lays out and this OS's type does not have room for.
//
// An app built for iOS 17 or later carries the SDK's @export(implementation) and @inlinable code
// compiled in, with every `#available(iOS 17)` folded to true against its deployment target. Where
// that code builds a value of one of the OS's resilient types as the newer layout and bit-casts it
// onto the type, unsafeBitCast's size check -- a silent brk in an optimised build -- stops the app
// on the older OS, whose type is smaller. The type's metadata is the OS's, so the shim cannot replace
// it; what it can do is lay each instantiation out with the newer properties' room at the end. The
// fields the OS reads keep their offsets (a struct's fields lie where the same tuple's do), and the
// trailing room is never read by the OS. Its value witnesses copy and destroy field by field, so the
// trailing fields are neither copied nor destroyed: one holding a reference leaks it rather than
// releasing it, and a copy has garbage there that nothing reads.
//
// It has to be done as the metadata is laid out -- in swift_initStructMetadata, which the type's
// own library calls to complete each generic instantiation -- and not later: a tuple or enclosing
// struct laid out from the old size would hold the value in a slot too small for it (SwiftUI's
// AttributeGraph stops on that: "invalid size for indirect attribute: 1033 vs 2032"). The caller
// is in the shared cache, whose calls into libswiftCore are bound directly, so an __interpose
// entry never sees them: the function itself is hooked, with the MSHookFunction the jailbreak's
// tweak loader provides (ellekit), and only on an OS older than every row's fix.
//
// The rows:
//   SwiftUI.Section (Goodnotes 7.1.36's add-page panel): iOS 17 added isExpanded, a
//   Binding<Bool>?, after header, content and footer; every initialiser builds
//   (header, content, footer, Binding<Bool>?) and bit-casts it.
// A row applies only where the type has exactly the older field count, so an OS that has the
// newer properties lays the type out itself.
#include <dlfcn.h>
#include <stdint.h>
#include <sys/sysctl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "oslift_shim.h"

// A value witness table's size, stride and flags.
#define VWT_SIZE 0x40
#define VWT_STRIDE 0x48
#define VWT_FLAGS 0x50
#define FLAG_ALIGN_MASK 0xffull
#define FLAG_NON_INLINE 0x20000ull
#define INLINE_BUFFER_BYTES 24

#define ADDRESS_MASK 0x000000FFFFFFFFFFull
#define MAX_TRAILING 2

struct trailing_fields {
	const char *image;                    // the library defining the type
	const char *descriptor;               // the struct's nominal type descriptor, as dlsym names it
	int added_in;                         // the iOS major version whose type has the fields
	size_t old_fields;                    // its stored property count on the older OSes
	const char *added[MAX_TRAILING + 1];  // the added properties' mangled types, in order
	const char *why;
	// Resolved on first use.
	const void *resolved;
	int unavailable;
};

static struct trailing_fields rows[] = {
    {"/System/Library/Frameworks/SwiftUI.framework/SwiftUI", "$s7SwiftUI7SectionVMn", 17, 3,
     {"7SwiftUI7BindingVySbGSg"}, "isExpanded (iOS 17)", NULL, 0},
};

// OSLIFT_TRACE_LAYOUT=1 says what each row decided.
static int tracing(void) {
	static int on = -1;
	if (on < 0) {
		const char *v = getenv("OSLIFT_TRACE_LAYOUT");
		on = v && v[0] == '1';
	}
	return on;
}

static uint64_t *witnesses_of(const void *metadata) {
	return (uint64_t *)((const void *const *)metadata)[-1];
}

static struct trailing_fields *row_for(const void *metadata) {
	uintptr_t descriptor = (uintptr_t)((const void *const *)metadata)[1] & ADDRESS_MASK;
	for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); i++) {
		struct trailing_fields *r = &rows[i];
		if (!r->resolved && !r->unavailable) {
			// The pack starts before dyld lists the app's libraries, so a library not loaded yet
			// is asked again later; one loaded without the type never has it.
			void *image = dlopen(r->image, RTLD_NOLOAD | RTLD_LAZY);
			if (image) {
				r->resolved = dlsym(image, r->descriptor);
				r->unavailable = !r->resolved;
			}
		}
		if (r->resolved && ((uintptr_t)r->resolved & ADDRESS_MASK) == descriptor) {
			return r;
		}
	}
	return NULL;
}

// The instantiation as the OS laid it out, then the added fields after it, each at its alignment.
static void extend(const void *metadata, struct trailing_fields *r) {
	uint64_t *vwt = witnesses_of(metadata);
	Dl_info info;
	if (dladdr(vwt, &info)) {
		// A table inside an image is a pattern's, shared by every instantiation that uses it.
		fprintf(stderr, "[oslift] layout: %s's value witnesses at %p are shared; %s not added\n",
		        r->descriptor, (void *)vwt, r->why);
		return;
	}
	uint64_t size = vwt[VWT_SIZE / 8];
	uint64_t flags = vwt[VWT_FLAGS / 8];
	uint64_t align_mask = flags & FLAG_ALIGN_MASK;
	uint64_t before = size;
	for (int i = 0; r->added[i]; i++) {
		const void *type =
		    swift_getTypeByMangledNameInContext(r->added[i], strlen(r->added[i]), NULL, NULL);
		if (!type) {
			fprintf(stderr, "[oslift] layout: no metadata for %s; %s not added\n", r->added[i],
			        r->why);
			return;
		}
		const uint64_t *field = witnesses_of(type);
		uint64_t field_mask = field[VWT_FLAGS / 8] & FLAG_ALIGN_MASK;
		size = ((size + field_mask) & ~field_mask) + field[VWT_SIZE / 8];
		if (field_mask > align_mask) {
			align_mask = field_mask;
		}
	}
	uint64_t stride = (size + align_mask) & ~align_mask;
	flags = (flags & ~FLAG_ALIGN_MASK) | align_mask;
	if (size > INLINE_BUFFER_BYTES || align_mask > 7) {
		flags |= FLAG_NON_INLINE;
	}
	vwt[VWT_SIZE / 8] = size;
	vwt[VWT_STRIDE / 8] = stride ? stride : 1;
	vwt[VWT_FLAGS / 8] = flags;
	static int said;
	if (!said || tracing()) {
		said = 1;
		fprintf(stderr, "[oslift] layout: %s laid out with %s at the end, for a newer SDK's "
		                "inlined code: %llu -> %llu bytes (%p)\n",
		        r->descriptor, r->why, (unsigned long long)before, (unsigned long long)size,
		        metadata);
	}
}

void swift_initStructMetadata(void *self, size_t layout_flags, size_t fields,
                              const void *const *field_types, uint32_t *field_offsets);

typedef void (*init_struct_fn)(void *, size_t, size_t, const void *const *, uint32_t *);
static init_struct_fn original_init_struct;

static void oslift_initStructMetadata(void *self, size_t layout_flags, size_t fields,
                                      const void *const *field_types, uint32_t *field_offsets) {
	original_init_struct(self, layout_flags, fields, field_types, field_offsets);
	struct trailing_fields *r = row_for(self);
	if (!r) {
		return;
	}
	if (fields != r->old_fields) {
		if (tracing()) {
			fprintf(stderr, "[oslift] layout: %s has %zu fields here, not %zu: left\n",
			        r->descriptor, fields, r->old_fields);
		}
		return;
	}
	extend(self, r);
}

static int os_major(void) {
	char version[32] = {0};
	size_t length = sizeof(version) - 1;
	if (sysctlbyname("kern.osproductversion", version, &length, NULL, 0) != 0) {
		return 0;
	}
	return atoi(version);
}

typedef void (*hook_fn)(void *symbol, void *replacement, void **original);

__attribute__((constructor)) static void oslift_install_layout_fixups(void) {
	int major = os_major();
	int needed = 0;
	for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); i++) {
		needed |= major && major < rows[i].added_in;
	}
	if (!needed) {
		return;
	}
	hook_fn hook = (hook_fn)dlsym(RTLD_DEFAULT, "MSHookFunction");
	if (!hook) {
		void *ellekit = dlopen("/var/jb/usr/lib/libellekit.dylib", RTLD_LAZY);
		hook = ellekit ? (hook_fn)dlsym(ellekit, "MSHookFunction") : NULL;
	}
	if (!hook) {
		fprintf(stderr, "[oslift] layout: no MSHookFunction in this process; a newer SDK's "
		                "inlined code that bit-casts onto %s will trap\n", rows[0].descriptor);
		return;
	}
	hook((void *)&swift_initStructMetadata, (void *)&oslift_initStructMetadata,
	     (void **)&original_init_struct);
	if (!original_init_struct) {
		fprintf(stderr, "[oslift] layout: swift_initStructMetadata could not be hooked\n");
	} else if (tracing()) {
		fprintf(stderr, "[oslift] layout: swift_initStructMetadata hooked (iOS %d)\n", major);
	}
}

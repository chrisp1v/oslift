// The View witness tables of Subview, SubviewsCollection and SubviewsCollectionSlice
// (subviews.swift), which an app imports as tables, WP, rather than through the conformance
// descriptors subviews.swift publishes: ChatGPT hands SubviewsCollection's to
// ForEach(subviews:content:) as the view's View table, and Subview's wherever a subview is a view
// of its own, as in `ForEach(subviews) { subview in subview }`.
//
// swiftc emits no static table for a conformance to a resilient protocol, only the witnesses and a
// descriptor naming them, so there is no table to publish under these names. Each name is an anchor
// instead -- a word of the pack's, which dyld binds the app's __got slot to -- and
// witness_table_bind.c writes the table the runtime builds from subviews.swift's own conformance
// into every slot holding one. That is the table the runtime hands anything else that asks for the
// conformance, so there is one table per conformance and not two.
//
// The anchors are plain data, not in the section the pack's stubs are in, so mklayer's
// --provided-by leaves these names to the pack instead of writing EmptyView's witnesses for them,
// as it did for the stand-ins.
//
// OSLIFT_PROVIDES: _$s7SwiftUI7SubviewVAA4ViewAAWP
// OSLIFT_PROVIDES: _$s7SwiftUI18SubviewsCollectionVAA4ViewAAWP
// OSLIFT_PROVIDES: _$s7SwiftUI23SubviewsCollectionSliceVAA4ViewAAWP
#include <stddef.h>

#define SWIFTCALL __attribute__((swiftcall))

typedef struct {
	void *anchor;
	const char *name;
	const char *metadata;
	const char *protocol;
} OsliftConformance;

void oslift_bind_conformances(const OsliftConformance *table, unsigned count);

// Explicitly initialised: a file-scope variable with no initialiser is a tentative definition,
// which the linker may make a common symbol and coalesce with another of the same name.
#define ANCHOR(name, symbol) \
	__attribute__((visibility("default"), used)) void *name __asm__(symbol) = NULL

ANCHOR(oslift_subview_view, "_$s7SwiftUI7SubviewVAA4ViewAAWP");
ANCHOR(oslift_subviews_view, "_$s7SwiftUI18SubviewsCollectionVAA4ViewAAWP");
ANCHOR(oslift_subviews_slice_view, "_$s7SwiftUI23SubviewsCollectionSliceVAA4ViewAAWP");

static const OsliftConformance oslift_subview_conformances[] = {
	{ &oslift_subview_view, "SwiftUI.Subview : SwiftUI.View",
	  "$s7SwiftUI7SubviewVN", "$s7SwiftUI4ViewMp" },
	{ &oslift_subviews_view, "SwiftUI.SubviewsCollection : SwiftUI.View",
	  "$s7SwiftUI18SubviewsCollectionVN", "$s7SwiftUI4ViewMp" },
	{ &oslift_subviews_slice_view, "SwiftUI.SubviewsCollectionSlice : SwiftUI.View",
	  "$s7SwiftUI23SubviewsCollectionSliceVN", "$s7SwiftUI4ViewMp" },
};

// A type's metadata accessor: the request in x0, the metadata and its state back in x0 and x1.
typedef struct {
	const void *metadata;
	size_t state;
} MetadataResponse;

extern SWIFTCALL MetadataResponse oslift_subview_metadata(size_t request)
	__asm__("_$s7SwiftUI7SubviewVMa");
extern SWIFTCALL MetadataResponse oslift_subviews_metadata(size_t request)
	__asm__("_$s7SwiftUI18SubviewsCollectionVMa");
extern SWIFTCALL MetadataResponse oslift_subviews_slice_metadata(size_t request)
	__asm__("_$s7SwiftUI23SubviewsCollectionSliceVMa");

__attribute__((constructor)) static void oslift_install_subview_conformances(void) {
	// Each type holds one of SwiftUI's, whose layout is SwiftUI's to say, so its metadata is laid
	// out at first access rather than written out whole. Asked for once here, complete (request 0),
	// before the binder reads it by name.
	oslift_subview_metadata(0);
	oslift_subviews_metadata(0);
	oslift_subviews_slice_metadata(0);
	oslift_bind_conformances(oslift_subview_conformances,
	    sizeof oslift_subview_conformances / sizeof *oslift_subview_conformances);
}

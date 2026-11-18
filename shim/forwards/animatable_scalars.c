// Double's Animatable witness table, which an app built for 17 imports by name (WP): an anchor the
// app's slot binds to, written with the table the runtime builds from animatable_scalars.swift's
// conformance, as subviews_conformances.c does for Subview's.
//
// OSLIFT_PROVIDES: _$sSd7SwiftUI10AnimatableAAWP
#include <stddef.h>

typedef struct {
	void *anchor;
	const char *name;
	const char *metadata;
	const char *protocol;
} OsliftConformance;

void oslift_bind_conformances(const OsliftConformance *table, unsigned count);

#define ANCHOR(name, symbol) \
	__attribute__((visibility("default"), used)) void *name __asm__(symbol) = NULL

ANCHOR(oslift_double_animatable, "_$sSd7SwiftUI10AnimatableAAWP");

static const OsliftConformance oslift_animatable_conformances[] = {
	{ &oslift_double_animatable, "Swift.Double : SwiftUI.Animatable", "$sSdN",
	  "$s7SwiftUI10AnimatableMp" },
};

__attribute__((constructor)) static void oslift_install_animatable_conformances(void) {
	oslift_bind_conformances(oslift_animatable_conformances,
	    sizeof oslift_animatable_conformances / sizeof *oslift_animatable_conformances);
}

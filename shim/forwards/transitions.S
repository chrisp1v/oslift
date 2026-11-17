// The initialisers of iOS 17's Transition values, where SwiftUI has none of its own (16.5, 15.x):
// each writes its arguments into the layer's stand-in through x8, laid out as tools/mkshim.py's
// CHOSEN_LAYOUTS says, for transitions.swift's AnyTransition(_:) to read back. Every one of these
// types is resilient, so the app makes them only through these and reads them only through
// metadata: the layout is the pack's to choose. Opacity, Identity and Slide have no fields.
//
// OSLIFT_PROVIDES: _$s7SwiftUI15ScaleTransitionV_6anchorACSd_AA9UnitPointVtcfC
// OSLIFT_PROVIDES: _$s7SwiftUI14MoveTransitionV4edgeAcA4EdgeO_tcfC
// OSLIFT_PROVIDES: _$s7SwiftUI14PushTransitionV4edgeAcA4EdgeO_tcfC
// OSLIFT_PROVIDES: _$s7SwiftUI16OffsetTransitionVyACSo6CGSizeVcfC
// OSLIFT_PROVIDES: _$s7SwiftUI17OpacityTransitionVACycfC
// OSLIFT_PROVIDES: _$s7SwiftUI18IdentityTransitionVACycfC
// OSLIFT_PROVIDES: _$s7SwiftUI15SlideTransitionVACycfC

	.text
	.p2align 2

// ScaleTransition(_ scale: Double, anchor: UnitPoint): d0, then the anchor's x and y in d1, d2.
	.globl "_$s7SwiftUI15ScaleTransitionV_6anchorACSd_AA9UnitPointVtcfC"
"_$s7SwiftUI15ScaleTransitionV_6anchorACSd_AA9UnitPointVtcfC":
	str	d0, [x8]
	stp	d1, d2, [x8, #8]
	ret

// MoveTransition(edge:) and PushTransition(edge:): the Edge, one byte, in w0.
	.globl "_$s7SwiftUI14MoveTransitionV4edgeAcA4EdgeO_tcfC"
"_$s7SwiftUI14MoveTransitionV4edgeAcA4EdgeO_tcfC":
	strb	w0, [x8]
	ret

	.globl "_$s7SwiftUI14PushTransitionV4edgeAcA4EdgeO_tcfC"
"_$s7SwiftUI14PushTransitionV4edgeAcA4EdgeO_tcfC":
	strb	w0, [x8]
	ret

// OffsetTransition(_ offset: CGSize): width and height in d0, d1.
	.globl "_$s7SwiftUI16OffsetTransitionVyACSo6CGSizeVcfC"
"_$s7SwiftUI16OffsetTransitionVyACSo6CGSizeVcfC":
	stp	d0, d1, [x8]
	ret

	.globl "_$s7SwiftUI17OpacityTransitionVACycfC"
"_$s7SwiftUI17OpacityTransitionVACycfC":
	ret

	.globl "_$s7SwiftUI18IdentityTransitionVACycfC"
"_$s7SwiftUI18IdentityTransitionVACycfC":
	ret

	.globl "_$s7SwiftUI15SlideTransitionVACycfC"
"_$s7SwiftUI15SlideTransitionVACycfC":
	ret

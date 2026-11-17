// chartXScale(domain:type:) and chartYScale(domain:type:), watched on their way into Charts so that
// a LinePlot without a domain of its own can be drawn over the chart's -- see line_plot.swift.
//
// These are not missing. Every OS oslift supports has them, and defining them here puts this
// definition in front of Charts' own for every import in the process, because the dyld hook makes
// every import a flat lookup and the pack is searched before the libraries the app links. So each
// one only passes the domain to line_plot.swift and then branches to Charts' own with every
// argument register as it found it: the domain and type addresses (x0, x1), the Self and Domain
// metadata (x2, x3), their witness tables (x4, x5), the view (x20, swiftself) and the result
// buffer (x8). x6 and x7 are carried as well, for a caller that left anything there.
//
// Written here rather than in Swift because the result is the OS's opaque type, which Swift cannot
// name, so no Swift declaration has the signature to forward with.
//
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewP6ChartsE11chartXScale6domain4typeQrqd___AD9ScaleTypeVSgtAD0I6DomainRd__lF
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewP6ChartsE11chartYScale6domain4typeQrqd___AD9ScaleTypeVSgtAD0I6DomainRd__lF
//
// Being in front is the point here, so the layer must not put Charts' own back in front of them
// (mklayer_alias.c, "this OS before the pack"):
// OSLIFT_OVERRIDES: _$s7SwiftUI4ViewP6ChartsE11chartXScale6domain4typeQrqd___AD9ScaleTypeVSgtAD0I6DomainRd__lF
// OSLIFT_OVERRIDES: _$s7SwiftUI4ViewP6ChartsE11chartYScale6domain4typeQrqd___AD9ScaleTypeVSgtAD0I6DomainRd__lF

// x0 = the axis, 0 or 1; the domain's address and its metadata are taken from x0 and x3 as the
// caller passed them. oslift_chart_scale_noted answers Charts' own function, which is called with
// everything restored. x20 to x28 survive the call by the C convention, so only the argument
// registers and x8 are saved; 96 bytes keeps sp 16-byte aligned.
.macro OSLIFT_SCALE_FORWARD axis
	stp	x29, x30, [sp, #-96]!
	mov	x29, sp
	stp	x0, x1, [sp, #16]
	stp	x2, x3, [sp, #32]
	stp	x4, x5, [sp, #48]
	stp	x6, x7, [sp, #64]
	str	x8, [sp, #80]
	mov	x2, x3
	mov	x1, x0
	mov	x0, #\axis
	bl	_oslift_chart_scale_noted
	mov	x16, x0
	ldp	x0, x1, [sp, #16]
	ldp	x2, x3, [sp, #32]
	ldp	x4, x5, [sp, #48]
	ldp	x6, x7, [sp, #64]
	ldr	x8, [sp, #80]
	ldp	x29, x30, [sp], #96
#if __arm64e__
	// dlsym's answer is signed with the A key and a zero discriminator.
	braaz	x16
#else
	br	x16
#endif
.endm

	.text
	.p2align 2

	.globl "_$s7SwiftUI4ViewP6ChartsE11chartXScale6domain4typeQrqd___AD9ScaleTypeVSgtAD0I6DomainRd__lF"
"_$s7SwiftUI4ViewP6ChartsE11chartXScale6domain4typeQrqd___AD9ScaleTypeVSgtAD0I6DomainRd__lF":
	OSLIFT_SCALE_FORWARD 0

	.globl "_$s7SwiftUI4ViewP6ChartsE11chartYScale6domain4typeQrqd___AD9ScaleTypeVSgtAD0I6DomainRd__lF"
"_$s7SwiftUI4ViewP6ChartsE11chartYScale6domain4typeQrqd___AD9ScaleTypeVSgtAD0I6DomainRd__lF":
	OSLIFT_SCALE_FORWARD 1

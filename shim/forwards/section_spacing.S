// The rest of iOS 17's list section spacing, beside section_spacing.swift's trait key: the
// environment value `listSectionSpacing` that `.listSectionSpacing(_:)` also writes, and
// ListSectionSpacing.custom(_:). ListSectionSpacing's stand-in is empty, so a value has no bytes
// and ListSectionSpacing? is its tag byte alone: 0 holds a value, 1 is nil. Both types are
// resilient to the app, so they move by address. 16.5's SwiftUI has no such environment value:
// reading it answers nil, as on 17 when nothing set it, and writing it keeps nothing. Where the OS
// has them the layer re-exports its own.
//
// OSLIFT_PROVIDES: _$s7SwiftUI17EnvironmentValuesV18listSectionSpacingAA04ListfG0VSgvg
// OSLIFT_PROVIDES: _$s7SwiftUI17EnvironmentValuesV18listSectionSpacingAA04ListfG0VSgvs
// OSLIFT_PROVIDES: _$s7SwiftUI18ListSectionSpacingV6customyAC12CoreGraphics7CGFloatVFZ

	.text
	.p2align 2

// get: the Optional through x8 -- nil.
	.globl "_$s7SwiftUI17EnvironmentValuesV18listSectionSpacingAA04ListfG0VSgvg"
"_$s7SwiftUI17EnvironmentValuesV18listSectionSpacingAA04ListfG0VSgvg":
	mov	w9, #1
	strb	w9, [x8]
	ret

// set: the new value by address in x0, owned; it holds nothing to release.
	.globl "_$s7SwiftUI17EnvironmentValuesV18listSectionSpacingAA04ListfG0VSgvs"
"_$s7SwiftUI17EnvironmentValuesV18listSectionSpacingAA04ListfG0VSgvs":
	ret

// custom(_ spacing: CGFloat): an empty value through x8, which has no bytes to write.
	.globl "_$s7SwiftUI18ListSectionSpacingV6customyAC12CoreGraphics7CGFloatVFZ"
"_$s7SwiftUI18ListSectionSpacingV6customyAC12CoreGraphics7CGFloatVFZ":
	ret

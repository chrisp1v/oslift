// iOS 17's list section spacing on an OS without it: the type ListSectionSpacing, the view trait
// key `.listSectionSpacing(_:)` writes (ListSectionSpacingTraitKey), the environment value it also
// writes, and the two modifiers themselves. section_spacing.S has the environment value's
// accessors and ListSectionSpacing.custom(_:).
//
// The modifiers are @inlinable in the SDK, so an app built for 17 or later compiles their bodies
// into its own views:
//
//     modifier(_TraitWritingModifier<ListSectionSpacingTraitKey>(value: spacing))
//         .environment(\.listSectionSpacing, spacing)
//
// and the value it builds is that ModifiedContent of a ModifiedContent. An app built against an
// older SDK calls them instead, and either one names the result type by the function's opaque
// type descriptor. So the forwards build exactly that value, of exactly those types -- this
// module's ListSectionSpacing and trait key are SwiftUI's, published under its names -- and their
// descriptors are published as SwiftUI's. A forward that answered `self` had an underlying type
// smaller than the value the app had laid out: 16.5's SwiftUI read the environment modifier from
// the wrong offset, a stack address as its key path, and the Claude app faulted retaining it.
//
// The key was a @usableFromInline internal type, outside the SDK's public interface, so the layer
// had only an empty record for it; Goodnotes 7.1.36's document options died on the null metadata
// before it was a real key. 16.5's SwiftUI writes the trait and the environment value like any
// other and nothing reads them -- the list keeps this OS's own section spacing, which is all an OS
// without listSectionSpacing can do. ListSectionSpacing is empty here, so ListSectionSpacing? is
// one tag byte, as its stand-in's was. Where the OS has them the layer re-exports its own.
//
// OSLIFT_SWIFTFLAGS: -enable-library-evolution
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftListSectionSpacingVMn _$s7SwiftUI18ListSectionSpacingVMn
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftListSectionSpacingVMa _$s7SwiftUI18ListSectionSpacingVMa
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftListSectionSpacingVN _$s7SwiftUI18ListSectionSpacingVN
// OSLIFT_ALIAS: _$s14osliftforwards32OsliftListSectionSpacingTraitKeyVMn _$s7SwiftUI26ListSectionSpacingTraitKeyVMn
// OSLIFT_ALIAS: _$s14osliftforwards32OsliftListSectionSpacingTraitKeyVMa _$s7SwiftUI26ListSectionSpacingTraitKeyVMa
// OSLIFT_ALIAS: _$s7SwiftUI17EnvironmentValuesV14osliftforwardsE24osliftListSectionSpacingAD06OsliftghI0VSgvpMV _$s7SwiftUI17EnvironmentValuesV18listSectionSpacingAA04ListfG0VSgvpMV
// OSLIFT_ALIASES_BEGIN
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE18listSectionSpacingyQrAA04ListeF0VF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE24osliftListSectionSpacingyQrAD06OsliftfgH0VFQOMQ _$s7SwiftUI4ViewPAAE18listSectionSpacingyQrAA04ListeF0VFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE18listSectionSpacingyQr12CoreGraphics7CGFloatVF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE30osliftListSectionSpacingLengthyQr12CoreGraphics7CGFloatVFQOMQ _$s7SwiftUI4ViewPAAE18listSectionSpacingyQr12CoreGraphics7CGFloatVFQOMQ
// OSLIFT_ALIASES_END
import SwiftUI

public struct OsliftListSectionSpacing {}

public struct OsliftListSectionSpacingTraitKey: _ViewTraitKey {
	public static var defaultValue: OsliftListSectionSpacing? { nil }
}

extension EnvironmentValues {
	// Its descriptor is published as listSectionSpacing's (a key path to it names it); its
	// accessors answer nil and keep nothing, as section_spacing.S's do.
	public var osliftListSectionSpacing: OsliftListSectionSpacing? {
		get { nil }
		set {}
	}
}

extension View {
	@_silgen_name("$s7SwiftUI4ViewPAAE18listSectionSpacingyQrAA04ListeF0VF")
	public func osliftListSectionSpacing(_ spacing: OsliftListSectionSpacing) -> some View {
		modifier(_TraitWritingModifier<OsliftListSectionSpacingTraitKey>(value: spacing))
			.environment(\.osliftListSectionSpacing, spacing)
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE18listSectionSpacingyQr12CoreGraphics7CGFloatVF")
	public func osliftListSectionSpacingLength(_ spacing: CGFloat) -> some View {
		osliftListSectionSpacing(OsliftListSectionSpacing())
	}
}

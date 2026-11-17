// SwiftUI.ListSectionSpacingTraitKey, the view trait iOS 17's `.listSectionSpacing(_:)` writes. The
// modifier is @inlinable, so an app built for 17 compiles
// `modifier(_TraitWritingModifier<ListSectionSpacingTraitKey>(value:))` into its own views -- and
// the key is a @usableFromInline internal type, outside the SDK's public interface, so the layer
// had only an empty record for it. No type could be formed over it, and Goodnotes 7.1.36's
// document options (the chevron beside a document's name) died on the null metadata.
//
// Here it is a real key: a type the runtime can form, conforming to _ViewTraitKey, published under
// SwiftUI's names. 16.5's SwiftUI writes the trait like any other and nothing reads it -- the list
// keeps this OS's own section spacing, which is all an OS without listSectionSpacing can do. The
// value is ListSectionSpacing?, whose stand-in is empty (no layout row), so the Optional is one
// tag byte: Optional of an empty struct is the same size, alignment and POD-ness. Where the OS has
// the key the layer re-exports its own.
//
// OSLIFT_ALIAS: _$s14osliftforwards32OsliftListSectionSpacingTraitKeyVMn _$s7SwiftUI26ListSectionSpacingTraitKeyVMn
// OSLIFT_ALIAS: _$s14osliftforwards32OsliftListSectionSpacingTraitKeyVMa _$s7SwiftUI26ListSectionSpacingTraitKeyVMa
import SwiftUI

public struct OsliftEmptyListSectionSpacing {}

public struct OsliftListSectionSpacingTraitKey: _ViewTraitKey {
	public static var defaultValue: OsliftEmptyListSectionSpacing? { nil }
}

// UIKit's Swift overlay for block-built trait collections -- UITraitCollection(mutations:) and
// modifyingTraits(_:) -- forwarded to the Objective-C methods, which trait_mutations.m installs
// where UIKit has none of its own (16.5, 15.x); the overlay does the same over UIKit's own on 17.
// The mutations closure takes `inout any UIMutableTraits`, an Objective-C protocol existential --
// one object pointer -- so it is handed the address of a variable holding the traits object.
// It is not escaping, and the Objective-C side calls it before returning.
//
// OSLIFT_PROVIDES: _$sSo17UITraitCollectionC5UIKitE9mutationsAByAC15UIMutableTraits_pzXE_tcfC
// OSLIFT_PROVIDES: _$sSo17UITraitCollectionC5UIKitE15modifyingTraitsyAByAC09UIMutableE0_pzXEF
import UIKit

private typealias OsliftTraitsBlock = @convention(block) (AnyObject) -> Void

private func osliftTraitCollection(_ receiver: AnyObject, _ selector: String,
                                   _ mutations: (UnsafeMutableRawPointer) -> Void) -> UITraitCollection {
	typealias Build = @convention(c) (AnyObject, Selector, AnyObject) -> Unmanaged<UITraitCollection>
	return withoutActuallyEscaping(mutations) { mutations in
		let block: OsliftTraitsBlock = { traits in
			var existential: AnyObject = traits
			withUnsafeMutablePointer(to: &existential) { mutations(UnsafeMutableRawPointer($0)) }
		}
		let sel = NSSelectorFromString(selector)
		let build = unsafeBitCast(receiver.method(for: sel), to: Build.self)
		return build(receiver, sel, unsafeBitCast(block, to: AnyObject.self)).takeUnretainedValue()
	}
}

// The allocating initialiser of a class's convenience init: the metatype in self, the new object
// back at +1, which returning it from Swift gives.
@_silgen_name("$sSo17UITraitCollectionC5UIKitE9mutationsAByAC15UIMutableTraits_pzXE_tcfC")
public func osliftTraitCollectionWithMutations(
    _ mutations: (UnsafeMutableRawPointer) -> Void
) -> UITraitCollection {
	osliftTraitCollection(UITraitCollection.self, "traitCollectionWithTraits:", mutations)
}

extension UITraitCollection {
	@_silgen_name("$sSo17UITraitCollectionC5UIKitE15modifyingTraitsyAByAC09UIMutableE0_pzXEF")
	public func osliftModifyingTraits(_ mutations: (UnsafeMutableRawPointer) -> Void)
	    -> UITraitCollection {
		osliftTraitCollection(self, "traitCollectionByModifyingTraits:", mutations)
	}
}

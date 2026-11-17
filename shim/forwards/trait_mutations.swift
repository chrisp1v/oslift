// UIKit's Swift overlay for block-built trait collections -- UITraitCollection(mutations:) and
// modifyingTraits(_:) -- forwarded to the Objective-C methods, which trait_mutations.m installs
// where UIKit has none of its own (16.5, 15.x); the overlay does the same over UIKit's own on 17.
// The mutations closure takes `inout any UIMutableTraits`. UIMutableTraits is a Swift protocol, so
// that is a five-word existential -- a three-word value buffer, the conformer's metadata, its
// witness table -- and the closure is handed its address. The conformer is UITraitOverrides,
// whose stand-in is one reference to the traits object (tools/mkshim.py's CHOSEN_LAYOUTS), held
// inline in the buffer, which is what trait_overrides.m's accessors read. The closure is not
// escaping, and the Objective-C side calls it before returning.
//
// OSLIFT_PROVIDES: _$sSo17UITraitCollectionC5UIKitE9mutationsAByAC15UIMutableTraits_pzXE_tcfC
// OSLIFT_PROVIDES: _$sSo17UITraitCollectionC5UIKitE15modifyingTraitsyAByAC09UIMutableE0_pzXEF
import UIKit

private typealias OsliftTraitsBlock = @convention(block) (AnyObject) -> Void

// UITraitOverrides' metadata and its UIMutableTraits conformance: the layer's stand-ins on these
// OSes, so found at run time rather than linked.
private let osliftTraitsConformer: (metadata: UnsafeRawPointer?, conformance: UnsafeRawPointer?) = {
	typealias Accessor = @convention(c) (Int) -> UnsafeRawPointer?
	let everywhere = UnsafeMutableRawPointer(bitPattern: -2)
	let metadata = dlsym(everywhere, "$s5UIKit16UITraitOverridesVMa")
	    .flatMap { unsafeBitCast($0, to: Accessor.self)(0) }
	let conformance = dlsym(everywhere, "$s5UIKit16UITraitOverridesVAA15UIMutableTraitsAAWP")
	    .map { UnsafeRawPointer($0) }
	return (metadata, conformance)
}()

// The existential the closure edits, holding traits (retained by the existential, released when
// it is destroyed after the call).
private func osliftWithTraitsExistential(_ traits: AnyObject,
                                         _ body: (UnsafeMutableRawPointer) -> Void) {
	let conformer = osliftTraitsConformer
	var existential: (UnsafeRawPointer?, Int, Int, UnsafeRawPointer?, UnsafeRawPointer?) = (
	    UnsafeRawPointer(Unmanaged.passRetained(traits).toOpaque()), 0, 0,
	    conformer.metadata, conformer.conformance)
	withUnsafeMutablePointer(to: &existential) { body(UnsafeMutableRawPointer($0)) }
	if existential.3 == conformer.metadata, let value = existential.0 {
		Unmanaged<AnyObject>.fromOpaque(value).release()
	}
}

private func osliftTraitCollection(_ receiver: AnyObject, _ selector: String,
                                   _ mutations: (UnsafeMutableRawPointer) -> Void) -> UITraitCollection {
	typealias Build = @convention(c) (AnyObject, Selector, AnyObject) -> Unmanaged<UITraitCollection>
	return withoutActuallyEscaping(mutations) { mutations in
		let block: OsliftTraitsBlock = { traits in
			osliftWithTraitsExistential(traits, mutations)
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

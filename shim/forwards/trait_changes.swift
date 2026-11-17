// UIKit's Swift overlay for iOS 17's trait change registration, on each of the four trait
// environments, forwarded to the Objective-C methods trait_changes.m installs where the OS has none
// of its own (16.5, 15.x) -- the overlay does the same over UIKit's own on iOS 17. The trait list
// is passed by address and not read (trait_changes.m runs a registration on any change); the
// result, an `any UITraitChangeRegistration`, is the registration object, one word.
//
// OSLIFT_PROVIDES: _$sSo6UIViewC5UIKitE23registerForTraitChanges_7handlerSo25UITraitChangeRegistration_pSayAC0H10Definition_pXpG_yx_So0H10CollectionCtctSo0H11EnvironmentRzlF
// OSLIFT_PROVIDES: _$sSo6UIViewC5UIKitE23registerForTraitChanges_6target6actionSo25UITraitChangeRegistration_pSayAC0I10Definition_pXpG_yp10ObjectiveC8SelectorVtF
// OSLIFT_PROVIDES: _$sSo6UIViewC5UIKitE23registerForTraitChanges_6actionSo25UITraitChangeRegistration_pSayAC0H10Definition_pXpG_10ObjectiveC8SelectorVtF
// OSLIFT_PROVIDES: _$sSo6UIViewC5UIKitE25unregisterForTraitChangesyySo25UITraitChangeRegistration_pF
// OSLIFT_PROVIDES: _$sSo16UIViewControllerC5UIKitE23registerForTraitChanges_7handlerSo25UITraitChangeRegistration_pSayAC0I10Definition_pXpG_yx_So0I10CollectionCtctSo0I11EnvironmentRzlF
// OSLIFT_PROVIDES: _$sSo16UIViewControllerC5UIKitE23registerForTraitChanges_6target6actionSo25UITraitChangeRegistration_pSayAC0J10Definition_pXpG_yp10ObjectiveC8SelectorVtF
// OSLIFT_PROVIDES: _$sSo16UIViewControllerC5UIKitE23registerForTraitChanges_6actionSo25UITraitChangeRegistration_pSayAC0I10Definition_pXpG_10ObjectiveC8SelectorVtF
// OSLIFT_PROVIDES: _$sSo16UIViewControllerC5UIKitE25unregisterForTraitChangesyySo25UITraitChangeRegistration_pF
// OSLIFT_PROVIDES: _$sSo24UIPresentationControllerC5UIKitE23registerForTraitChanges_7handlerSo25UITraitChangeRegistration_pSayAC0I10Definition_pXpG_yx_So0I10CollectionCtctSo0I11EnvironmentRzlF
// OSLIFT_PROVIDES: _$sSo24UIPresentationControllerC5UIKitE23registerForTraitChanges_6target6actionSo25UITraitChangeRegistration_pSayAC0J10Definition_pXpG_yp10ObjectiveC8SelectorVtF
// OSLIFT_PROVIDES: _$sSo24UIPresentationControllerC5UIKitE23registerForTraitChanges_6actionSo25UITraitChangeRegistration_pSayAC0I10Definition_pXpG_10ObjectiveC8SelectorVtF
// OSLIFT_PROVIDES: _$sSo24UIPresentationControllerC5UIKitE25unregisterForTraitChangesyySo25UITraitChangeRegistration_pF
// OSLIFT_PROVIDES: _$sSo13UIWindowSceneC5UIKitE23registerForTraitChanges_7handlerSo25UITraitChangeRegistration_pSayAC0I10Definition_pXpG_yx_So0I10CollectionCtctSo0I11EnvironmentRzlF
// OSLIFT_PROVIDES: _$sSo13UIWindowSceneC5UIKitE23registerForTraitChanges_6target6actionSo25UITraitChangeRegistration_pSayAC0J10Definition_pXpG_yp10ObjectiveC8SelectorVtF
// OSLIFT_PROVIDES: _$sSo13UIWindowSceneC5UIKitE23registerForTraitChanges_6actionSo25UITraitChangeRegistration_pSayAC0I10Definition_pXpG_10ObjectiveC8SelectorVtF
// OSLIFT_PROVIDES: _$sSo13UIWindowSceneC5UIKitE25unregisterForTraitChangesyySo25UITraitChangeRegistration_pF
import UIKit

private typealias OsliftHandlerBlock = @convention(block) (AnyObject, UITraitCollection) -> Void

private func osliftRegisterHandler<A: UITraitEnvironment>(
    _ owner: NSObject, _ handler: @escaping (A, UITraitCollection) -> Void
) -> AnyObject {
	typealias Register = @convention(c) (NSObject, Selector, NSArray, AnyObject) -> Unmanaged<AnyObject>
	let sel = NSSelectorFromString("registerForTraitChanges:withHandler:")
	let block: OsliftHandlerBlock = { environment, previous in
		handler(environment as! A, previous)
	}
	let register = unsafeBitCast(owner.method(for: sel), to: Register.self)
	return register(owner, sel, NSArray(), unsafeBitCast(block, to: AnyObject.self))
	    .takeUnretainedValue()
}

private func osliftRegisterTarget(_ owner: NSObject, _ target: Any, _ action: Selector) -> AnyObject {
	typealias Register = @convention(c) (NSObject, Selector, NSArray, AnyObject, Selector)
	    -> Unmanaged<AnyObject>
	let sel = NSSelectorFromString("registerForTraitChanges:withTarget:action:")
	let register = unsafeBitCast(owner.method(for: sel), to: Register.self)
	return register(owner, sel, NSArray(), target as AnyObject, action).takeUnretainedValue()
}

private func osliftRegisterAction(_ owner: NSObject, _ action: Selector) -> AnyObject {
	osliftRegisterTarget(owner, owner, action)
}

private func osliftUnregister(_ owner: NSObject, _ registration: AnyObject) {
	_ = owner.perform(NSSelectorFromString("unregisterForTraitChanges:"), with: registration)
}

extension UIView {
	@_silgen_name("$sSo6UIViewC5UIKitE23registerForTraitChanges_7handlerSo25UITraitChangeRegistration_pSayAC0H10Definition_pXpG_yx_So0H10CollectionCtctSo0H11EnvironmentRzlF")
	public func osliftRegisterForTraitChanges<A: UITraitEnvironment>(
	    _ traits: UnsafeRawPointer, handler: @escaping (A, UITraitCollection) -> Void
	) -> AnyObject {
		osliftRegisterHandler(self, handler)
	}

	@_silgen_name("$sSo6UIViewC5UIKitE23registerForTraitChanges_6target6actionSo25UITraitChangeRegistration_pSayAC0I10Definition_pXpG_yp10ObjectiveC8SelectorVtF")
	public func osliftRegisterForTraitChanges(_ traits: UnsafeRawPointer, target: Any,
	                                          action: Selector) -> AnyObject {
		osliftRegisterTarget(self, target, action)
	}

	@_silgen_name("$sSo6UIViewC5UIKitE23registerForTraitChanges_6actionSo25UITraitChangeRegistration_pSayAC0H10Definition_pXpG_10ObjectiveC8SelectorVtF")
	public func osliftRegisterForTraitChanges(_ traits: UnsafeRawPointer,
	                                          action: Selector) -> AnyObject {
		osliftRegisterAction(self, action)
	}

	@_silgen_name("$sSo6UIViewC5UIKitE25unregisterForTraitChangesyySo25UITraitChangeRegistration_pF")
	public func osliftUnregisterForTraitChanges(_ registration: AnyObject) {
		osliftUnregister(self, registration)
	}
}

extension UIViewController {
	@_silgen_name("$sSo16UIViewControllerC5UIKitE23registerForTraitChanges_7handlerSo25UITraitChangeRegistration_pSayAC0I10Definition_pXpG_yx_So0I10CollectionCtctSo0I11EnvironmentRzlF")
	public func osliftRegisterForTraitChanges<A: UITraitEnvironment>(
	    _ traits: UnsafeRawPointer, handler: @escaping (A, UITraitCollection) -> Void
	) -> AnyObject {
		osliftRegisterHandler(self, handler)
	}

	@_silgen_name("$sSo16UIViewControllerC5UIKitE23registerForTraitChanges_6target6actionSo25UITraitChangeRegistration_pSayAC0J10Definition_pXpG_yp10ObjectiveC8SelectorVtF")
	public func osliftRegisterForTraitChanges(_ traits: UnsafeRawPointer, target: Any,
	                                          action: Selector) -> AnyObject {
		osliftRegisterTarget(self, target, action)
	}

	@_silgen_name("$sSo16UIViewControllerC5UIKitE23registerForTraitChanges_6actionSo25UITraitChangeRegistration_pSayAC0I10Definition_pXpG_10ObjectiveC8SelectorVtF")
	public func osliftRegisterForTraitChanges(_ traits: UnsafeRawPointer,
	                                          action: Selector) -> AnyObject {
		osliftRegisterAction(self, action)
	}

	@_silgen_name("$sSo16UIViewControllerC5UIKitE25unregisterForTraitChangesyySo25UITraitChangeRegistration_pF")
	public func osliftUnregisterForTraitChanges(_ registration: AnyObject) {
		osliftUnregister(self, registration)
	}
}

extension UIPresentationController {
	@_silgen_name("$sSo24UIPresentationControllerC5UIKitE23registerForTraitChanges_7handlerSo25UITraitChangeRegistration_pSayAC0I10Definition_pXpG_yx_So0I10CollectionCtctSo0I11EnvironmentRzlF")
	public func osliftRegisterForTraitChanges<A: UITraitEnvironment>(
	    _ traits: UnsafeRawPointer, handler: @escaping (A, UITraitCollection) -> Void
	) -> AnyObject {
		osliftRegisterHandler(self, handler)
	}

	@_silgen_name("$sSo24UIPresentationControllerC5UIKitE23registerForTraitChanges_6target6actionSo25UITraitChangeRegistration_pSayAC0J10Definition_pXpG_yp10ObjectiveC8SelectorVtF")
	public func osliftRegisterForTraitChanges(_ traits: UnsafeRawPointer, target: Any,
	                                          action: Selector) -> AnyObject {
		osliftRegisterTarget(self, target, action)
	}

	@_silgen_name("$sSo24UIPresentationControllerC5UIKitE23registerForTraitChanges_6actionSo25UITraitChangeRegistration_pSayAC0I10Definition_pXpG_10ObjectiveC8SelectorVtF")
	public func osliftRegisterForTraitChanges(_ traits: UnsafeRawPointer,
	                                          action: Selector) -> AnyObject {
		osliftRegisterAction(self, action)
	}

	@_silgen_name("$sSo24UIPresentationControllerC5UIKitE25unregisterForTraitChangesyySo25UITraitChangeRegistration_pF")
	public func osliftUnregisterForTraitChanges(_ registration: AnyObject) {
		osliftUnregister(self, registration)
	}
}

extension UIWindowScene {
	@_silgen_name("$sSo13UIWindowSceneC5UIKitE23registerForTraitChanges_7handlerSo25UITraitChangeRegistration_pSayAC0I10Definition_pXpG_yx_So0I10CollectionCtctSo0I11EnvironmentRzlF")
	public func osliftRegisterForTraitChanges<A: UITraitEnvironment>(
	    _ traits: UnsafeRawPointer, handler: @escaping (A, UITraitCollection) -> Void
	) -> AnyObject {
		osliftRegisterHandler(self, handler)
	}

	@_silgen_name("$sSo13UIWindowSceneC5UIKitE23registerForTraitChanges_6target6actionSo25UITraitChangeRegistration_pSayAC0J10Definition_pXpG_yp10ObjectiveC8SelectorVtF")
	public func osliftRegisterForTraitChanges(_ traits: UnsafeRawPointer, target: Any,
	                                          action: Selector) -> AnyObject {
		osliftRegisterTarget(self, target, action)
	}

	@_silgen_name("$sSo13UIWindowSceneC5UIKitE23registerForTraitChanges_6actionSo25UITraitChangeRegistration_pSayAC0I10Definition_pXpG_10ObjectiveC8SelectorVtF")
	public func osliftRegisterForTraitChanges(_ traits: UnsafeRawPointer,
	                                          action: Selector) -> AnyObject {
		osliftRegisterAction(self, action)
	}

	@_silgen_name("$sSo13UIWindowSceneC5UIKitE25unregisterForTraitChangesyySo25UITraitChangeRegistration_pF")
	public func osliftUnregisterForTraitChanges(_ registration: AnyObject) {
		osliftUnregister(self, registration)
	}
}

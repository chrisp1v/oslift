// AnyTransition.init<T: Transition>(_:), iOS 17's bridge from the Transition protocol back to
// AnyTransition, where SwiftUI has none of its own (16.5, 15.x). It was a stub handing SwiftUI a
// garbage AnyTransition, and SwiftUI retained it the moment it animated a sheet in -- Goodnotes
// 7.1.36 died creating a notebook and a page, retaining 0xa.
//
// The transition arrives by address, owned, with its metadata and Transition table. Each of
// iOS 17's own transition types is the layer's stand-in, laid out by transitions.S's
// initialisers, and is told apart by its nominal type descriptor (the layer exports them); each
// becomes the AnyTransition every supported OS has for the same effect. Anything else -- an
// app's own Transition, or one these do not know -- becomes .opacity, a fade, rather than nothing.
// Transition.combined(with:) and .animation(_:) are answered with their receiver (opaque-self),
// so a combination arrives here as its first part. The value is destroyed through its own value
// witnesses, as a consumed argument is.
//
// OSLIFT_PROVIDES: _$s7SwiftUI13AnyTransitionVyACxcAA0D0RzlufC
import SwiftUI

private func osliftDescriptor(_ name: String) -> UnsafeRawPointer? {
	UnsafeRawPointer(dlsym(UnsafeMutableRawPointer(bitPattern: -2), name))  // RTLD_DEFAULT
}

private let osliftTransitionDescriptors: [String: UnsafeRawPointer] = {
	var out: [String: UnsafeRawPointer] = [:]
	for (key, symbol) in [("scale", "$s7SwiftUI15ScaleTransitionVMn"),
	                      ("opacity", "$s7SwiftUI17OpacityTransitionVMn"),
	                      ("move", "$s7SwiftUI14MoveTransitionVMn"),
	                      ("push", "$s7SwiftUI14PushTransitionVMn"),
	                      ("offset", "$s7SwiftUI16OffsetTransitionVMn"),
	                      ("identity", "$s7SwiftUI18IdentityTransitionVMn"),
	                      ("slide", "$s7SwiftUI15SlideTransitionVMn")] {
		if let d = osliftDescriptor(symbol) { out[key] = d }
	}
	return out
}()

private func osliftEdge(_ value: UnsafeMutableRawPointer) -> Edge {
	Edge(rawValue: value.load(as: Int8.self)) ?? .bottom
}

@_silgen_name("$s7SwiftUI13AnyTransitionVyACxcAA0D0RzlufC")
public func osliftAnyTransition(_ value: UnsafeMutableRawPointer, _ type: UnsafeRawPointer,
                                _ transitionTable: UnsafeRawPointer) -> AnyTransition {
	// A struct's metadata: its kind, then its nominal type descriptor.
	let descriptor = type.load(fromByteOffset: MemoryLayout<UInt>.size, as: UnsafeRawPointer?.self)
	let kind = osliftTransitionDescriptors.first { $0.value == descriptor }?.key
	let result: AnyTransition
	switch kind {
	case "scale":
		let scale = value.load(as: Double.self)
		let x = value.load(fromByteOffset: 8, as: Double.self)
		let y = value.load(fromByteOffset: 16, as: Double.self)
		result = .scale(scale: scale, anchor: UnitPoint(x: x, y: y))
	case "move":
		result = .move(edge: osliftEdge(value))
	case "push":
		if #available(iOS 16.0, *) {
			result = .push(from: osliftEdge(value))
		} else {
			result = .move(edge: osliftEdge(value))
		}
	case "offset":
		result = .offset(CGSize(width: value.load(as: Double.self),
		                        height: value.load(fromByteOffset: 8, as: Double.self)))
	case "identity":
		result = .identity
	case "slide":
		result = .slide
	default:
		result = .opacity
	}
	// The value witness table sits one word before the metadata; destroy is its second entry.
	typealias Destroy = @convention(c) (UnsafeMutableRawPointer, UnsafeRawPointer) -> Void
	let witnesses = type.load(fromByteOffset: -MemoryLayout<UInt>.size, as: UnsafeRawPointer.self)
	witnesses.load(fromByteOffset: MemoryLayout<UInt>.size, as: Destroy.self)(value, type)
	return result
}

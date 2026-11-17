// The other half of static_array_storage.c: real metadata stops the null dispatch, but a
// statically laid out array's storage class is not generic over its element type, so nothing in
// the object says what its elements are. iOS 18's `_asCocoaArray` recognises static storage and
// wraps it in a deferred NSArray generic over Element; 17.0 predates that and builds an ordinary
// deferred array, whose first reader asks the storage to bridge itself.
//
// This replacement is generic over the element type, so the type is still in hand: static storage
// is copied into ordinary storage, which does record it, and the OS's bridge is handed the copy.
// Every other array passes straight through, keeping the laziness and the zero-copy verbatim case.
import Foundation

@_silgen_name("oslift_array_storage_is_static")
private func storageIsStatic(_ array: UnsafeRawPointer) -> Int32

@_silgen_name("oslift_real_array_bridge")
private func realArrayBridge(_ array: UnsafeRawPointer,
                             _ elementMetadata: UnsafeRawPointer) -> Unmanaged<NSArray>

@_silgen_name("oslift_report_unformable_element")
private func reportUnformableElement(_ count: Int)

@_silgen_name("oslift_array_count")
private func arrayCount(_ array: UnsafeRawPointer) -> Int

extension Array {
	@_silgen_name("oslift_array_bridge_replacement")
	public func osliftBridgeToObjectiveC() -> NSArray {
		// A null element type, from a mangled-name lookup for a type this OS cannot form. The OS's
		// bridge would read "does it bridge verbatim" out of that null, so it must not be handed
		// one; an empty array is still answerable, a non-empty one is not.
		if unsafeBitCast(Element.self, to: UInt.self) == 0 {
			// From the header, because asking the array for `count` goes through the same
			// question about the element type that cannot be answered here.
			let n = arrayCount(unsafeBitCast(self, to: UnsafeRawPointer.self))
			reportUnformableElement(n)
			if n == 0 {
				return NSArray()
			}
			fatalError("oslift: an array of \(n) elements cannot be bridged, because this OS "
			           + "could not form its element type")
		}
		let elementMetadata = unsafeBitCast(Element.self, to: UnsafeRawPointer.self)
		return withExtendedLifetime(self) { () -> NSArray in
			if storageIsStatic(unsafeBitCast(self, to: UnsafeRawPointer.self)) != 0 {
				let copy = withUnsafeBufferPointer { Array($0) }
				return withExtendedLifetime(copy) {
					realArrayBridge(unsafeBitCast(copy, to: UnsafeRawPointer.self),
					                elementMetadata).takeRetainedValue()
				}
			}
			return realArrayBridge(unsafeBitCast(self, to: UnsafeRawPointer.self),
			                       elementMetadata).takeRetainedValue()
		}
	}
}

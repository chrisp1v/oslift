// _ValueTransactionModifier.init(value:transform:), behind iOS 17's View.transaction(value:_:).
// The modifier is @frozen -- a Value, then the transform closure -- so the app lays it out itself
// and the layer's stand-in has that layout (frozen-layouts.txt: g:0, then a 16-byte closure). As a
// stub the initialiser wrote nothing, and the Claude app faulted copying a closure that was never
// stored. This writes both fields, through x8, the way the original does. Where the OS has it the
// layer re-exports its own.
//
// What 16.5 does not get is the transform applied: the modifier's ViewModifier conformance is the
// layer's neutral one, so the view is drawn as without it and animations keep their own
// transactions.
//
// OSLIFT_PROVIDES: _$s7SwiftUI25_ValueTransactionModifierV5value9transformACyxGx_yAA0D0VzctcfC
import SwiftUI

// The original's layout: a frozen generic struct is laid out field by field, in order.
public struct OsliftValueTransactionModifier<Value: Equatable> {
	public var value: Value
	public var transform: (inout Transaction) -> Void
}

// The allocating initialiser of a struct: arguments owned, result through x8, the Equatable
// conformance after the metadata.
@_silgen_name("$s7SwiftUI25_ValueTransactionModifierV5value9transformACyxGx_yAA0D0VzctcfC")
public func osliftValueTransactionModifier<Value: Equatable>(
    value: __owned Value, transform: __owned @escaping (inout Transaction) -> Void
) -> OsliftValueTransactionModifier<Value> {
	OsliftValueTransactionModifier(value: value, transform: transform)
}

// SwiftUI.LazyState, the storage iOS 17's SwiftUI gives an @State whose initial value is computed
// lazily -- `@State private var controller = UISearchController(...)` and any other initial value
// the compiler does not evaluate eagerly, through State._makeStorage. 16.5's SwiftUI has no such
// type: the layer's empty stand-in left the app's view struct a 0-byte field and SwiftUI no
// DynamicProperty to install, and Goodnotes 7.1.36 trapped the first time a view read one.
//
// It is @frozen, so the app compiles its layout in: the Storage enum -- thunk, then value, the
// SDK's case order -- and an optional location. That is State<Storage>'s layout exactly (a value,
// then an optional AnyLocation), so on an OS without LazyState it is installed as one: SwiftUI
// keeps the Storage in a state box like any other, and a write replaces it with .value. The
// thunk is run once per installed state and its result kept on that state's location object, as
// iOS 17 runs it once when the property is installed; uninstalled (a view struct outside body),
// it is run on each read, as State reads its plain initial value. Published under SwiftUI's
// names; where the OS has LazyState the layer re-exports the OS's own.
//
// Library evolution, so the type is lowered as the app's code expects a resilient generic one --
// by address, its metadata alongside -- and the case tags are exported constants.
// OSLIFT_SWIFTFLAGS: -enable-library-evolution
// OSLIFT_PROVIDES: _$s7SwiftUI9LazyStateV12wrappedValueACyxGxyXA_tcfC
// OSLIFT_PROVIDES: _$s7SwiftUI9LazyStateV12wrappedValuexvg
// OSLIFT_PROVIDES: _$s7SwiftUI9LazyStateV12wrappedValuexvs
// OSLIFT_PROVIDES: _$s7SwiftUI9LazyStateV14projectedValueAA7BindingVyxGvg
// OSLIFT_ALIAS: _$s14osliftforwards15OsliftLazyStateVMn _$s7SwiftUI9LazyStateVMn
// OSLIFT_ALIAS: _$s14osliftforwards15OsliftLazyStateVMa _$s7SwiftUI9LazyStateVMa
// OSLIFT_ALIAS: _$s14osliftforwards15OsliftLazyStateV7StorageOMn _$s7SwiftUI9LazyStateV7StorageOMn
// OSLIFT_ALIAS: _$s14osliftforwards15OsliftLazyStateV7StorageOMa _$s7SwiftUI9LazyStateV7StorageOMa
// OSLIFT_ALIAS: _$s14osliftforwards15OsliftLazyStateV7StorageO5valueyAEyx_GxcAGmlFWC _$s7SwiftUI9LazyStateV7StorageO5valueyAEyx_GxcAGmlFWC
// OSLIFT_ALIAS: _$s14osliftforwards15OsliftLazyStateV7StorageO5thunkyAEyx_GxyccAGmlFWC _$s7SwiftUI9LazyStateV7StorageO5thunkyAEyx_GxyccAGmlFWC
import ObjectiveC
import SwiftUI

@frozen
public struct OsliftLazyState<Value>: DynamicProperty {
	public enum Storage {
		case thunk(() -> Value)
		case value(Value)
	}

	@usableFromInline internal var _storage: Storage
	@usableFromInline internal var _location: AnyObject?

	// The same bits as the State that SwiftUI installs for this property.
	private var installed: State<Storage> {
		unsafeBitCast(self, to: State<Storage>.self)
	}

	// iOS 27's requirement, witnessed here rather than by SwiftUI's default, which no supported OS
	// has. nil is that default's answer: no fixed storage size, so SwiftUI measures the property.
	public static var _propertyStorageSize: Int? { nil }

	public static func _makeProperty<V>(in buffer: inout _DynamicPropertyBuffer,
	                                    container: _GraphValue<V>, fieldOffset: Int,
	                                    inputs: inout _GraphInputs) {
		State<Storage>._makeProperty(in: &buffer, container: container, fieldOffset: fieldOffset,
		                             inputs: &inputs)
	}

	// LazyState.init(initialValue:), whose symbol the SDK spells as init(wrappedValue:) taking an
	// autoclosure; the closure is owned, as an initialiser's arguments are.
	@_silgen_name("$s7SwiftUI9LazyStateV12wrappedValueACyxGxyXA_tcfC")
	public static func osliftMake(initialValue thunk: __owned @escaping () -> Value)
	    -> OsliftLazyState<Value> {
		OsliftLazyState(_storage: .thunk(thunk), _location: nil)
	}

	@_silgen_name("$s7SwiftUI9LazyStateV12wrappedValuexvg")
	public func osliftWrappedValue() -> Value {
		switch installed.wrappedValue {
		case .value(let value):
			return value
		case .thunk(let make):
			return osliftLazyStateValue(at: _location, make)
		}
	}

	@_silgen_name("$s7SwiftUI9LazyStateV12wrappedValuexvs")
	public func osliftSetWrappedValue(_ newValue: __owned Value) {
		installed.wrappedValue = .value(newValue)
	}

	@_silgen_name("$s7SwiftUI9LazyStateV14projectedValueAA7BindingVyxGvg")
	public func osliftProjectedValue() -> Binding<Value> {
		Binding(get: { self.osliftWrappedValue() }, set: { self.osliftSetWrappedValue($0) })
	}

	@usableFromInline internal init(_storage: Storage, _location: AnyObject?) {
		self._storage = _storage
		self._location = _location
	}
}

private var osliftLazyStateKey: UInt8 = 0

// The thunk's value for the state installed at `location`, made once; with no location, made now.
private func osliftLazyStateValue<Value>(at location: AnyObject?, _ make: () -> Value) -> Value {
	guard let location else {
		return make()
	}
	// Kept as a closure returning it, which Swift boxes for Objective-C and casts back for any
	// Value, an Optional one included: the pack's link cannot carry a Swift class of its own.
	if let kept = objc_getAssociatedObject(location, &osliftLazyStateKey) as? () -> Value {
		return kept()
	}
	let value = make()
	let kept: () -> Value = { value }
	objc_setAssociatedObject(location, &osliftLazyStateKey, kept as AnyObject,
	                         .OBJC_ASSOCIATION_RETAIN)
	return value
}

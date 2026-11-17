// SwiftUI's iOS 17 integration with Observation, where SwiftUI has none (16.5): putting an
// @Observable object in the environment by its type -- `.environment(model)`,
// `@Environment(Model.self)`, both the optional and the required form -- and @Bindable. An app built
// for 17 or later uses them for its whole model layer: the Claude app read `Environment(Model.self)`
// through a stub and faulted on the uninitialised value.
//
// The environment holds each type's object under a key of its own, OsliftObservableKey<T>, in
// 16.5's EnvironmentValues; `.environment(object)` writes it through a key path, and
// `Environment(T.self)` is the ordinary Environment over that key path. The required form traps
// when nothing set it, as 17's does ("No Observable object of type ... found"). Bindable is a real
// property wrapper holding the object, whose dynamic members are Bindings that get and set through
// the object's key paths.
//
// Re-rendering a view when an @Observable it read changes is done in the Observation library
// (shim/oslift/Observation.swift), which sees each read: SwiftUI 16.5 does not know the protocol.
//
// The modifier's result is opaque, so its opaque type descriptor is this module's, published under
// SwiftUI's name with the function. Bindable's descriptor and accessor are too, as LazyState's are.
// Where the OS has these the layer re-exports its own.
//
// OSLIFT_SWIFTFLAGS: -enable-library-evolution
// OSLIFT_PROVIDES: _$s7SwiftUI11EnvironmentVyACyqd__SgGqd__mcADRszRld__C11Observation10ObservableRd__lufC
// OSLIFT_PROVIDES: _$s7SwiftUI11EnvironmentVyACyxGxmcRlzC11Observation10ObservableRzlufC
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE11environmentyQrqd__SgRld__C11Observation10ObservableRd__lF
// OSLIFT_PROVIDES: _$s7SwiftUI8BindableVAARlzC11Observation10ObservableRzlEyACyxGxcfC
// OSLIFT_PROVIDES: _$s7SwiftUI8BindableVAARlzC11Observation10ObservableRzlE12wrappedValueACyxGx_tcfC
// OSLIFT_PROVIDES: _$s7SwiftUI8BindableVAARlzC11Observation10ObservableRzlE14projectedValueACyxGAG_tcfC
// OSLIFT_PROVIDES: _$s7SwiftUI8BindableV12wrappedValueACyxGx_tcfC
// OSLIFT_PROVIDES: _$s7SwiftUI8BindableV12wrappedValuexvg
// OSLIFT_PROVIDES: _$s7SwiftUI8BindableV12wrappedValuexvs
// OSLIFT_PROVIDES: _$s7SwiftUI8BindableV14projectedValueACyxGvg
// OSLIFT_PROVIDES: _$s7SwiftUI8BindableVAARlzClE13dynamicMemberAA7BindingVyqd__Gs24ReferenceWritableKeyPathCyxqd__G_tcluig
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftBindableVMn _$s7SwiftUI8BindableVMn
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftBindableVMa _$s7SwiftUI8BindableVMa
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE27osliftObservableEnvironmentyQrqd__SgRld__C11Observation0F0Rd__lFQOMQ _$s7SwiftUI4ViewPAAE11environmentyQrqd__SgRld__C11Observation10ObservableRd__lFQOMQ
import Darwin
import Observation
import SwiftUI

// OSLIFT_TRACE_OBSERVATION=1: what AttributeGraph says is being evaluated when a modifier is built.
private func osliftProbeAttribute(_ what: String) {
	guard getenv("OSLIFT_TRACE_OBSERVATION")?.pointee == 0x31 else { return }
	typealias Current = @convention(c) () -> UInt32
	let ag = dlopen("/System/Library/PrivateFrameworks/AttributeGraph.framework/AttributeGraph", RTLD_NOLOAD | RTLD_LAZY)
	let current = ag.flatMap { dlsym($0, "AGGraphGetCurrentAttribute") }.map { unsafeBitCast($0, to: Current.self)() }
	typealias Subgraph = @convention(c) () -> UnsafeRawPointer?
	typealias GraphOf = @convention(c) (UnsafeRawPointer) -> UnsafeRawPointer?
	let subgraph = ag.flatMap { dlsym($0, "AGSubgraphGetCurrent") }.flatMap { unsafeBitCast($0, to: Subgraph.self)() }
	let graph = subgraph.flatMap { s in ag.flatMap { dlsym($0, "AGSubgraphGetGraph") }.flatMap { unsafeBitCast($0, to: GraphOf.self)(s) } }
	fputs("[oslift] observation: building \(what), current attribute \(current.map(String.init) ?? "?"), subgraph \(String(describing: subgraph)), graph \(String(describing: graph))\n", stderr)
}

// ---- the environment ----

public struct OsliftObservableKey<T: AnyObject>: EnvironmentKey {
	public static var defaultValue: T? { nil }
}

// A key path subscript's argument has to be Hashable; this one carries only its type.
public struct OsliftObservableID<T: AnyObject>: Hashable {
	public init() {}
}

extension EnvironmentValues {
	public subscript<T: AnyObject>(osliftObservable id: OsliftObservableID<T>) -> T? {
		get { self[OsliftObservableKey<T>.self] }
		set { self[OsliftObservableKey<T>.self] = newValue }
	}

	public subscript<T: AnyObject>(osliftRequiredObservable id: OsliftObservableID<T>) -> T {
		guard let object = self[OsliftObservableKey<T>.self] else {
			fatalError("No Observable object of type \(T.self) found. A View.environmentObject(_:) "
			           + "for \(T.self) may be missing as an ancestor of this view.")
		}
		return object
	}
}

extension Environment {
	@_silgen_name("$s7SwiftUI11EnvironmentVyACyqd__SgGqd__mcADRszRld__C11Observation10ObservableRd__lufC")
	public init<T: AnyObject & Observable>(osliftOptional objectType: T.Type) where Value == T? {
		self.init(\EnvironmentValues.[osliftObservable: OsliftObservableID<T>()])
	}
}

extension Environment where Value: AnyObject & Observable {
	@_silgen_name("$s7SwiftUI11EnvironmentVyACyxGxmcRlzC11Observation10ObservableRzlufC")
	public init(osliftRequired objectType: Value.Type) {
		self.init(\EnvironmentValues.[osliftRequiredObservable: OsliftObservableID<Value>()])
	}
}

extension View {
	@_silgen_name("$s7SwiftUI4ViewPAAE11environmentyQrqd__SgRld__C11Observation10ObservableRd__lF")
	public func osliftObservableEnvironment<T: AnyObject & Observable>(_ object: T?) -> some View {
		osliftProbeAttribute("environment(\(T.self))")
		return environment(\EnvironmentValues.[osliftObservable: OsliftObservableID<T>()], object)
	}
}

// ---- Bindable ----

@dynamicMemberLookup
@propertyWrapper
public struct OsliftBindable<Value> {
	public var wrappedValue: Value

	@_silgen_name("$s7SwiftUI8BindableV12wrappedValueACyxGx_tcfC")
	public init(wrappedValue: Value) {
		self.wrappedValue = wrappedValue
	}

	public var projectedValue: OsliftBindable<Value> {
		self
	}
}

extension OsliftBindable where Value: AnyObject & Observable {
	@_silgen_name("$s7SwiftUI8BindableVAARlzC11Observation10ObservableRzlEyACyxGxcfC")
	public init(osliftObject object: Value) {
		self.wrappedValue = object
	}

	@_silgen_name("$s7SwiftUI8BindableVAARlzC11Observation10ObservableRzlE12wrappedValueACyxGx_tcfC")
	public init(osliftWrappedValue object: Value) {
		self.wrappedValue = object
	}

	@_silgen_name("$s7SwiftUI8BindableVAARlzC11Observation10ObservableRzlE14projectedValueACyxGAG_tcfC")
	public init(osliftProjectedValue bindable: OsliftBindable<Value>) {
		self = bindable
	}
}

extension OsliftBindable where Value: AnyObject {
	public subscript<Subject>(dynamicMember keyPath: ReferenceWritableKeyPath<Value, Subject>)
	    -> Binding<Subject> {
		osliftMember(keyPath)
	}

	@_silgen_name("$s7SwiftUI8BindableVAARlzClE13dynamicMemberAA7BindingVyqd__Gs24ReferenceWritableKeyPathCyxqd__G_tcluig")
	public func osliftMember<Subject>(_ keyPath: ReferenceWritableKeyPath<Value, Subject>)
	    -> Binding<Subject> {
		let object = wrappedValue
		return Binding(get: { object[keyPath: keyPath] },
		               set: { object[keyPath: keyPath] = $0 })
	}
}

// The accessors the app calls by SwiftUI's names, beside the stored property Swift lays out.
extension OsliftBindable {
	@_silgen_name("$s7SwiftUI8BindableV12wrappedValuexvg")
	public func osliftGetWrappedValue() -> Value {
		wrappedValue
	}

	@_silgen_name("$s7SwiftUI8BindableV12wrappedValuexvs")
	public mutating func osliftSetWrappedValue(_ value: __owned Value) {
		wrappedValue = value
	}

	@_silgen_name("$s7SwiftUI8BindableV14projectedValueACyxGvg")
	public func osliftGetProjectedValue() -> OsliftBindable<Value> {
		self
	}
}

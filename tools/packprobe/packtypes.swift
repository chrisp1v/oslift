// The app's own types in the failed name, in a module of their own: a generic wrapper whose
// conformance to QueryRepresentable a third module declares, a type that never conforms, and one
// that conforms here, in its own module; and a function of an opaque result type.
import PackLib

public struct AnthropicTagged<Tag, Value> {
	public var value: Value
	public init(_ value: Value) { self.value = value }
}

public struct Message {}

public struct StoredStopPayload: QueryRepresentable {
	public var reason: String
	public init(reason: String) { self.reason = reason }
	public var queryOutput: String { reason }
	public init(queryOutput: String) { reason = queryOutput }
}

// A value whose type its callers in other modules know only as some QueryBindable.
public func opaqueText() -> some QueryBindable { "opaque" }

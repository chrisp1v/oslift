// The protocols and the cursors of swift-structured-queries and sharing-grdb, as far as the
// Claude app's failed name holds them: QueryRepresentable with an associated QueryOutput,
// QueryBindable refining it, String conforming in this module and Optional conditionally, and
// QueryPackCursor a final class over a parameter pack whose superclass is the generic cursor over
// the tuple of the pack's outputs. QueryValueCursor is the same class over one type, and QueryPack
// a struct over a pack, for a field a Mirror resolves by name.
public protocol QueryRepresentable<QueryOutput> {
	associatedtype QueryOutput
	var queryOutput: QueryOutput { get }
	init(queryOutput: QueryOutput)
}

public protocol QueryBindable: QueryRepresentable {}

extension String: QueryBindable {
	public var queryOutput: String { self }
	public init(queryOutput: String) { self = queryOutput }
}

extension Optional: QueryRepresentable where Wrapped: QueryRepresentable {
	public var queryOutput: Wrapped.QueryOutput? { self?.queryOutput }
	public init(queryOutput: Wrapped.QueryOutput?) {
		self = queryOutput.map(Wrapped.init(queryOutput:))
	}
}

open class QueryCursor<Element> {
	public init() {}
	open func element() -> Element? { nil }
}

public final class QueryPackCursor<each QueryValue: QueryRepresentable>:
	QueryCursor<(repeat (each QueryValue).QueryOutput)>
{
	let values: (repeat each QueryValue)
	public init(_ values: repeat each QueryValue) {
		self.values = (repeat each values)
	}
	public override func element() -> (repeat (each QueryValue).QueryOutput)? {
		(repeat (each values).queryOutput)
	}
}

public final class QueryValueCursor<QueryValue: QueryRepresentable>:
	QueryCursor<QueryValue.QueryOutput>
{
	let value: QueryValue
	public init(_ value: QueryValue) { self.value = value }
	public override func element() -> QueryValue.QueryOutput? { value.queryOutput }
}

public struct QueryPack<each QueryValue: QueryRepresentable> {
	public var values: (repeat each QueryValue)
	public init(_ values: repeat each QueryValue) { self.values = (repeat each values) }
}

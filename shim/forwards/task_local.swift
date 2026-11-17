// TaskLocal.withValue gained an isolation: parameter in SE-0420, and the app calls both it and the
// withValueImpl it is built on. Task-local storage is what logging, tracing and dependency-injection
// libraries carry their context in, so these sit under other people's code rather than behind an
// availability check, and a stub answers with the operation's result read out of a buffer nothing
// wrote -- for an operation that did not run.
//
// The forwards are written as ordinary calls rather than against the older symbol by name, because
// this file is compiled at the older target with availability checking left on: the isolation:
// overloads are not available there, so withValue resolves to the entry point this OS has. Dropping
// the isolation argument gives up the isolation inheritance, which is what calling it meant before
// SE-0420 added the parameter.
//
// withValueImpl is internal to the standard library and cannot be named from here, so its forward
// goes through withValue -- which is what it implements: bind the value for the duration of the
// operation. The value is taken as consuming to match the ownership the symbol was mangled with.
// OSLIFT_PROVIDES: _$ss9TaskLocalC9withValue_9operation9isolation4file4lineqd__x_qd__yYaKXEScA_pSgYiSSSutYaKlF
// OSLIFT_PROVIDES: _$ss9TaskLocalC13withValueImpl_9operation9isolation4file4lineqd__xn_qd__yYaKXEScA_pSgYiSSSutYaKlF

extension TaskLocal {
	@_silgen_name(
	    "$ss9TaskLocalC9withValue_9operation9isolation4file4lineqd__x_qd__yYaKXEScA_pSgYiSSSutYaKlF")
	public func osliftWithValue<R>(_ valueDuringOperation: Value,
	                               operation: () async throws -> R,
	                               isolation: isolated (any Actor)?,
	                               file: String,
	                               line: UInt) async throws -> R {
		try await withValue(valueDuringOperation, operation: operation, file: file, line: line)
	}

	@_silgen_name(
	    "$ss9TaskLocalC13withValueImpl_9operation9isolation4file4lineqd__xn_qd__yYaKXEScA_pSgYiSSSutYaKlF")
	public func osliftWithValueImpl<R>(_ valueDuringOperation: consuming Value,
	                                   operation: () async throws -> R,
	                                   isolation: isolated (any Actor)?,
	                                   file: String,
	                                   line: UInt) async throws -> R {
		try await withValue(valueDuringOperation, operation: operation, file: file, line: line)
	}
}

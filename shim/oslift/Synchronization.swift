// Stand-in for the Synchronization module, which iOS 17 has no library for.
//
// Every member of the real module is @_alwaysEmitIntoClient or @_transparent, so the library
// exports almost nothing but metadata: the app carries the locking code already. What it cannot
// carry is the layout of a generic instantiation -- Mutex<Value>'s offsets and size depend on
// Value -- so declaring these types IS the implementation, and the layout is the whole contract.
//
// Which makes a declaration that merely has the right name actively harmful. An empty Mutex has
// size zero, and class layout skips an empty field and leaves its offset at zero (Metadata.cpp,
// initClassFieldOffsetVector), so a class storing one gets a mutex aliased onto its own object
// header: locking it corrupts the refcount word and libplatform aborts with "os_unfair_lock is
// corrupt". Everything below is therefore transcribed attribute-for-attribute from the SDK's
// usr/lib/swift/Synchronization.swiftmodule interface, never approximated. @_rawLayout and
// @_staticExclusiveOnly are part of the layout; @frozen is what makes the offsets the client's
// to assume, which the app has already assumed.
//
// Not transcribed: atomic orderings, _AtomicNBitStorage, WordPair, and the AtomicRepresentable
// conformances of the standard types. An app that uses Atomic rather than naming it needs those,
// and the gap report names them when it does.
import Builtin
import Darwin

@frozen
@_rawLayout(like: Value, movesAsLike)
public struct _Cell<Value>: ~Copyable {
	@_alwaysEmitIntoClient @_transparent
	internal var _rawAddress: Builtin.RawPointer {
		Builtin.addressOfRawLayout(self)
	}

	@_alwaysEmitIntoClient @_transparent
	public var _address: UnsafeMutablePointer<Value> {
		UnsafeMutablePointer<Value>(_rawAddress)
	}

	@_alwaysEmitIntoClient @_transparent
	public init(_ initialValue: consuming Value) {
		_address.initialize(to: initialValue)
	}

	// Emitted into the generic value witness table this module ships, which is the one the app
	// destroys a Mutex through, so the body has to be the real one.
	@_alwaysEmitIntoClient @inlinable
	deinit {
		_address.deinitialize(count: 1)
	}
}

@frozen
@_staticExclusiveOnly
public struct _MutexHandle: ~Copyable {
	@usableFromInline
	internal let value: _Cell<os_unfair_lock>

	@_alwaysEmitIntoClient @_transparent
	public init() {
		value = _Cell(os_unfair_lock())
	}

	@_alwaysEmitIntoClient @_transparent
	internal borrowing func _lock() {
		os_unfair_lock_lock(value._address)
	}

	@_alwaysEmitIntoClient @_transparent
	internal borrowing func _tryLock() -> Bool {
		os_unfair_lock_trylock(value._address)
	}

	@_alwaysEmitIntoClient @_transparent
	internal borrowing func _unlock() {
		os_unfair_lock_unlock(value._address)
	}
}

extension _MutexHandle {
	@_alwaysEmitIntoClient @_transparent
	public borrowing func unsafeLock() {
		_lock()
	}

	@_alwaysEmitIntoClient @_transparent
	public borrowing func unsafeTryLock() -> Bool {
		_tryLock()
	}

	@_alwaysEmitIntoClient @_transparent
	public borrowing func unsafeUnlock() {
		_unlock()
	}
}

@frozen
@_staticExclusiveOnly
public struct Mutex<Value>: ~Copyable {
	@usableFromInline
	internal let handle: _MutexHandle = _MutexHandle()

	@usableFromInline
	internal let value: _Cell<Value>

	@_alwaysEmitIntoClient @_transparent
	public init(_ initialValue: consuming Value) {
		value = _Cell(initialValue)
	}
}

extension Mutex: @unchecked Sendable {}

extension Mutex {
	@_alwaysEmitIntoClient @_transparent
	public borrowing func withLock<Result, E>(
		_ body: (inout Value) throws(E) -> Result
	) throws(E) -> Result where E: Error {
		handle._lock()
		defer { handle._unlock() }
		return try body(&value._address.pointee)
	}

	@_alwaysEmitIntoClient @_transparent
	public borrowing func withLockIfAvailable<Result, E>(
		_ body: (inout Value) throws(E) -> Result
	) throws(E) -> Result? where E: Error {
		guard handle._tryLock() else { return nil }
		defer { handle._unlock() }
		return try body(&value._address.pointee)
	}
}

extension Mutex where Value == () {
	@_alwaysEmitIntoClient @_transparent
	public borrowing func _unsafeLock() {
		handle._lock()
	}

	@_alwaysEmitIntoClient @_transparent
	public borrowing func _unsafeTryLock() -> Bool {
		handle._tryLock()
	}

	@_alwaysEmitIntoClient @_transparent
	public borrowing func _unsafeUnlock() {
		handle._unlock()
	}
}

// Atomic's generic signature, not just its name: a conformance requirement on Value is what
// decides that its metadata takes a witness table alongside the type argument, so dropping the
// constraint would make the descriptor disagree with every instantiation the app emits.
public protocol AtomicRepresentable {
	associatedtype AtomicRepresentation: BitwiseCopyable
	static func encodeAtomicRepresentation(_ value: consuming Self) -> AtomicRepresentation
	static func decodeAtomicRepresentation(_ storage: consuming AtomicRepresentation) -> Self
}

@frozen
@_rawLayout(like: Value.AtomicRepresentation)
@_staticExclusiveOnly
public struct Atomic<Value: AtomicRepresentable>: ~Copyable {
	@_alwaysEmitIntoClient @_transparent
	internal var _rawAddress: Builtin.RawPointer {
		Builtin.addressOfRawLayout(self)
	}

	@_alwaysEmitIntoClient @_transparent
	internal var _address: UnsafeMutablePointer<Value.AtomicRepresentation> {
		UnsafeMutablePointer<Value.AtomicRepresentation>(_rawAddress)
	}

	@_alwaysEmitIntoClient @_transparent
	public init(_ initialValue: consuming Value) {
		_address.initialize(to: Value.encodeAtomicRepresentation(initialValue))
	}

	@_alwaysEmitIntoClient @inlinable
	deinit {
		_ = Value.decodeAtomicRepresentation(_address.move())
	}
}

extension Atomic: @unchecked Sendable {}

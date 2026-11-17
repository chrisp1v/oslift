// The standard library's pre-specializations of Array's and ContiguousArray's growth paths for
// AnyObject elements (the `...FyXl_Ts5` symbols), which arrived with iOS 17's runtime. An app built
// for iOS 18 inlines append and reserveCapacity and calls these from the inlined code, by name,
// with no availability check; 17.0 has them and 16.5 has none. Stubbed, an append never grew the
// buffer, and Goodnotes 7.1.36 faulted at 0x10 writing past it.
//
// These are what runs where the OS has none of its own. An app's import of one the OS has gets the
// OS's own from the layer (mklayer_alias.c, "this OS before the pack"); array_prespecialized.S
// branches to libswiftCore's own as well where it has one (array_prespecialized.c), for anything
// that reaches the pack's name without a layer -- a probe, a dlsym. Each body is the semantics of the inlinable
// original, written with public API at the pack's older deployment target -- where the compiler
// does not call these pre-specializations itself, so nothing here reaches its own trampoline:
//
//   - growth is _growArrayCapacity's: double, or the minimum when that is larger;
//   - reserveCapacity copies a buffer that is not unique (or not native) and grows one that is too
//     small, which is what every growth path below needs;
//   - _endMutation is a no-op outside a runtime built with COW checks;
//   - each "consume and create new" returns a fresh buffer holding the elements, the consumed one
//     released as self goes out of scope, so the element counts balance either way.
//
// Self is laid out as the buffer type: ContiguousArray<AnyObject> is its _ContiguousArrayBuffer and
// Array<AnyObject> its _ArrayBuffer, one word each, so the buffers' functions are written on the
// arrays. A constrained extension to AnyObject has no generic parameters left, which is the
// specialization's convention: self in x20, no metadata.

@inline(__always)
private func osliftGrownCapacity(_ old: Int, _ minimum: Int, _ growForAppend: Bool) -> Int {
	guard growForAppend else { return minimum }
	return old < minimum ? Swift.max(minimum, 2 &* old) : old
}

extension ContiguousArray where Element == AnyObject {
	@_silgen_name("oslift_ca_reserveCapacity")
	public mutating func osliftReserveCapacity(_ minimumCapacity: Int) {
		reserveCapacity(minimumCapacity)
	}

	@_silgen_name("oslift_ca_reserveCapacityImpl")
	public mutating func osliftReserveCapacityImpl(minimumCapacity: Int, growForAppend: Bool) {
		reserveCapacity(osliftGrownCapacity(capacity, Swift.max(minimumCapacity, count),
		                                    growForAppend))
	}

	@_silgen_name("oslift_ca_makeUniqueAndReserveCapacityIfNotUnique")
	public mutating func osliftMakeUniqueAndReserveCapacityIfNotUnique() {
		reserveCapacity(capacity > count ? capacity : osliftGrownCapacity(capacity, count + 1, true))
	}

	@_silgen_name("oslift_ca_reserveCapacityAssumingUniqueBuffer")
	public mutating func osliftReserveCapacityAssumingUniqueBuffer(oldCount: Int) {
		if oldCount &+ 1 > capacity {
			reserveCapacity(osliftGrownCapacity(capacity, oldCount &+ 1, true))
		}
	}

	@_silgen_name("oslift_ca_appendElementAssumeUniqueAndCapacity")
	public mutating func osliftAppendElementAssumeUniqueAndCapacity(_ oldCount: Int,
	                                                                newElement: __owned AnyObject) {
		append(newElement)
	}

	@_silgen_name("oslift_ca_endMutation")
	public mutating func osliftEndMutation() {
	}

	// _ContiguousArrayBuffer._consumeAndCreateNew(bufferIsUnique:minimumCapacity:growForAppend:)
	@_silgen_name("oslift_cab_consumeAndCreateNew")
	public __consuming func osliftConsumeAndCreateNew(bufferIsUnique: Bool, minimumCapacity: Int,
	                                                  growForAppend: Bool) -> ContiguousArray<AnyObject> {
		var fresh = ContiguousArray<AnyObject>()
		fresh.reserveCapacity(Swift.max(osliftGrownCapacity(capacity, minimumCapacity, growForAppend),
		                                count))
		fresh.append(contentsOf: self)
		return fresh
	}
}

extension Array where Element == AnyObject {
	@_silgen_name("oslift_a_makeUniqueAndReserveCapacityIfNotUnique")
	public mutating func osliftMakeUniqueAndReserveCapacityIfNotUnique() {
		reserveCapacity(capacity > count ? capacity : osliftGrownCapacity(capacity, count + 1, true))
	}

	@_silgen_name("oslift_a_endMutation")
	public mutating func osliftEndMutation() {
	}

	@_silgen_name("oslift_a_createNewBuffer")
	public mutating func osliftCreateNewBuffer(bufferIsUnique: Bool, minimumCapacity: Int,
	                                           growForAppend: Bool) {
		var fresh = [AnyObject]()
		fresh.reserveCapacity(Swift.max(osliftGrownCapacity(capacity, minimumCapacity, growForAppend),
		                                count))
		fresh.append(contentsOf: self)
		self = fresh
	}

	@_silgen_name("oslift_a_appendElementAssumeUniqueAndCapacity")
	public mutating func osliftAppendElementAssumeUniqueAndCapacity(_ oldCount: Int,
	                                                                newElement: __owned AnyObject) {
		append(newElement)
	}

	// _ArrayBuffer._consumeAndCreateNew(bufferIsUnique:minimumCapacity:growForAppend:)
	@_silgen_name("oslift_ab_consumeAndCreateNew")
	public __consuming func osliftConsumeAndCreateNew(bufferIsUnique: Bool, minimumCapacity: Int,
	                                                  growForAppend: Bool) -> [AnyObject] {
		var fresh = [AnyObject]()
		fresh.reserveCapacity(Swift.max(osliftGrownCapacity(capacity, minimumCapacity, growForAppend),
		                                count))
		fresh.append(contentsOf: self)
		return fresh
	}

	// _ArrayBuffer._getElementSlowPath(_:), the element of a buffer that is not a native one.
	@_silgen_name("oslift_ab_getElementSlowPath")
	public func osliftGetElementSlowPath(_ i: Int) -> AnyObject {
		self[i]
	}

	// _ArrayBuffer._copyContents(initializing:): an IndexingIterator over the buffer has the
	// iterator over the array's layout, the one word and the position.
	@_silgen_name("oslift_ab_copyContents")
	public __consuming func osliftCopyContents(
	    initializing buffer: UnsafeMutableBufferPointer<AnyObject>
	) -> (IndexingIterator<[AnyObject]>, Int) {
		_copyContents(initializing: buffer)
	}
}

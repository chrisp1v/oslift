//===----------------------------------------------------------------------===//
//
// This source file is part of the Swift.org open source project
//
// Copyright (c) 2014 - 2024 Apple Inc. and the Swift project authors
// Licensed under Apache License v2.0 with Runtime Library Exception
//
// See https://swift.org/LICENSE.txt for license information
// See https://swift.org/CONTRIBUTORS.txt for the list of Swift project authors
//
//===----------------------------------------------------------------------===//
//
// RangeSet, RangeSet.Ranges and DiscontiguousSlice, and the members of Collection,
// MutableCollection and RangeReplaceableCollection that take a RangeSet: Swift 6.0's standard
// library, iOS 18, which apps reach with no availability check. Goodnotes runs the inlined
// Collection.indices(where:) in an async job and slices a collection with the result; ChatGPT
// builds RangeSet() and inserts into it through the inlined insert(contentsOf:), which modifies
// `_ranges` in place and calls Ranges._insert(contentsOf:), then iterates `ranges` as a Collection
// and intersects two sets. Its layer had a null metadata accessor and null conformance tables
// there.
//
// The storage, the invariants and the algorithms follow the standard library's RangeSet.swift,
// RangeSetRanges.swift and DiscontiguousSlice.swift: a set keeps its ranges sorted, non-empty and
// neither overlapping nor touching, in a ContiguousArray inside Ranges, and a slice keeps its base
// and its ranges. The bodies the SDK's interface shows for the inlinable members are its own.
// None of the three types is @frozen -- all are resilient in the SDK -- so the app never lays one
// out itself: it sizes, copies and destroys them through their metadata and reaches their storage
// only through the members below, the inlinable ones included (`_ranges`' modify accessor is one).
//
// What has to match is how those members are called, and resilience decides that. The app passes
// and returns a value of these types by address and gives a generic member its Self metadata;
// swiftc lowers this module's own small structs by value instead, unless the module is built for
// library evolution, which is what the flag below is for.
// OSLIFT_SWIFTFLAGS: -enable-library-evolution
//
// Each type and member is this module's and is published under the standard library's name as
// well (the aliases at the end): a type's records are named after the type that declares them, and
// @_originallyDefinedIn cannot give them the standard library's names -- for module "Swift" it
// mangles `5Swift`, not the `s` the standard library's own symbols use. What is not here is left
// to the layer: the witness tables (swiftc emits none for a conformance to a resilient protocol;
// the apps import the descriptors), and the extensions Foundation and SwiftUI add to RangeSet,
// which are those frameworks' code. A RangeSet's type is named OsliftRangeSet, which only its
// description of the type itself shows.

public struct OsliftRangeSet<Bound: Comparable> {
	@usableFromInline
	internal var _ranges: Ranges

	public var ranges: Ranges {
		_ranges
	}

	public init() {
		_ranges = Ranges()
	}

	public init(_ range: Range<Bound>) {
		_ranges = range.isEmpty ? Ranges() : Ranges(_range: range)
	}

	public init(_ ranges: some Sequence<Range<Bound>>) {
		self.init(_ranges: Ranges(_unorderedRanges: Array(ranges)))
	}

	@usableFromInline
	internal init(_ranges: Ranges) {
		self._ranges = _ranges
		_checkInvariants()
	}

	// The original checks only in a debug build of the library.
	@usableFromInline
	internal func _checkInvariants() {}

	// Taken as given, as the original does: its callers -- indices(where:) -- build the ranges in
	// order and apart.
	@usableFromInline
	internal init(_orderedRanges ranges: [Range<Bound>]) {
		self.init(_ranges: Ranges(_ranges: ranges))
	}

	public var isEmpty: Bool {
		_ranges.isEmpty
	}

	public func contains(_ value: Bound) -> Bool {
		_ranges._contains(value)
	}

	public mutating func insert(contentsOf range: Range<Bound>) {
		if range.isEmpty {
			return
		}
		_ranges._insert(contentsOf: range)
	}

	public mutating func remove(contentsOf range: Range<Bound>) {
		if range.isEmpty {
			return
		}
		_ranges._remove(contentsOf: range)
	}
}

extension OsliftRangeSet: Equatable {
	public static func == (left: OsliftRangeSet<Bound>, right: OsliftRangeSet<Bound>) -> Bool {
		left._ranges == right._ranges
	}
}

extension OsliftRangeSet: Hashable where Bound: Hashable {
	public func hash(into hasher: inout Hasher) {
		hasher.combine(_ranges)
	}
}

extension OsliftRangeSet: Sendable where Bound: Sendable {}

extension OsliftRangeSet {
	public init<S, C>(_ indices: S, within collection: C)
	where S: Sequence, C: Collection, S.Element == C.Index, C.Index == Bound {
		self.init()
		for i in indices {
			self.insert(i, within: collection)
		}
	}

	@discardableResult
	public mutating func insert<C>(_ index: Bound, within collection: C) -> Bool
	where C: Collection, C.Index == Bound {
		if contains(index) {
			return false
		}
		return _ranges._insert(contentsOf: index ..< collection.index(after: index))
	}

	public mutating func remove<C>(_ index: Bound, within collection: C)
	where C: Collection, C.Index == Bound {
		_ranges._remove(contentsOf: index ..< collection.index(after: index))
	}

	@usableFromInline
	internal func _inverted<C>(within collection: C) -> OsliftRangeSet<Bound>
	where C: Collection, C.Index == Bound {
		let bounds = collection.startIndex ..< collection.endIndex
		return OsliftRangeSet(_ranges: _ranges._gaps(boundedBy: bounds))
	}
}

extension OsliftRangeSet {
	public mutating func formUnion(_ other: __owned OsliftRangeSet<Bound>) {
		self = union(other)
	}

	public mutating func formIntersection(_ other: OsliftRangeSet<Bound>) {
		self = intersection(other)
	}

	public mutating func formSymmetricDifference(_ other: __owned OsliftRangeSet<Bound>) {
		self = symmetricDifference(other)
	}

	public mutating func subtract(_ other: OsliftRangeSet<Bound>) {
		self = subtracting(other)
	}

	public __consuming func union(_ other: __owned OsliftRangeSet<Bound>) -> OsliftRangeSet<Bound> {
		OsliftRangeSet(_ranges: _ranges._union(other._ranges))
	}

	public __consuming func intersection(_ other: OsliftRangeSet<Bound>) -> OsliftRangeSet<Bound> {
		OsliftRangeSet(_ranges: _ranges._intersection(other._ranges))
	}

	public __consuming func symmetricDifference(_ other: __owned OsliftRangeSet<Bound>)
	    -> OsliftRangeSet<Bound> {
		union(other).subtracting(intersection(other))
	}

	public __consuming func subtracting(_ other: OsliftRangeSet<Bound>) -> OsliftRangeSet<Bound> {
		var result = self
		for range in other._ranges {
			result.remove(contentsOf: range)
		}
		return result
	}

	public func isSubset(of other: OsliftRangeSet<Bound>) -> Bool {
		intersection(other) == self
	}

	public func isSuperset(of other: OsliftRangeSet<Bound>) -> Bool {
		other.isSubset(of: self)
	}

	public func isStrictSubset(of other: OsliftRangeSet<Bound>) -> Bool {
		self != other && isSubset(of: other)
	}

	public func isStrictSuperset(of other: OsliftRangeSet<Bound>) -> Bool {
		other.isStrictSubset(of: self)
	}

	public func isDisjoint(_ other: OsliftRangeSet<Bound>) -> Bool {
		intersection(other).isEmpty
	}
}

extension OsliftRangeSet: CustomStringConvertible {
	public var description: String {
		_ranges.description
	}
}

// MARK: - Ranges

extension OsliftRangeSet {
	public struct Ranges {
		internal var _storage: ContiguousArray<Range<Bound>>

		@usableFromInline
		internal init() {
			_storage = []
		}

		@usableFromInline
		internal init(_range: Range<Bound>) {
			_storage = [_range]
		}

		@usableFromInline
		internal init(_ranges: [Range<Bound>]) {
			_storage = ContiguousArray(_ranges)
		}

		// Sorted by lower bound, the empty ones dropped and the overlapping or touching ones
		// merged.
		@usableFromInline
		internal init(_unorderedRanges: [Range<Bound>]) {
			let sorted = _unorderedRanges.filter { !$0.isEmpty }
				.sorted { $0.lowerBound < $1.lowerBound }
			var merged = ContiguousArray<Range<Bound>>()
			for range in sorted {
				if let last = merged.last, range.lowerBound <= last.upperBound {
					merged[merged.count - 1] = last.lowerBound ..< Swift.max(last.upperBound,
					                                                         range.upperBound)
				} else {
					merged.append(range)
				}
			}
			_storage = merged
		}
	}
}

extension OsliftRangeSet.Ranges {
	// The first position in `subranges[bounds]` whose range is past the split, which holds for a
	// suffix of them since they are sorted.
	internal static func _partition(_ subranges: ContiguousArray<Range<Bound>>,
	                                _ bounds: Range<Int>, _ isPast: (Range<Bound>) -> Bool) -> Int {
		var low = bounds.lowerBound, high = bounds.upperBound
		while low < high {
			let middle = low + (high - low) / 2
			if isPast(subranges[middle]) {
				high = middle
			} else {
				low = middle + 1
			}
		}
		return low
	}

	@usableFromInline
	internal func _contains(_ bound: Bound) -> Bool {
		let i = Self._partition(_storage, 0 ..< _storage.count) { $0.upperBound > bound }
		return i < _storage.count && _storage[i].lowerBound <= bound
	}

	// The positions of the ranges that overlap `range`, and with includeAdjacent those that touch
	// it too.
	@usableFromInline
	internal func _indicesOfRange(_ range: Range<Bound>,
	                              in subranges: ContiguousArray<Range<Bound>>,
	                              includeAdjacent: Bool = true) -> Range<Int> {
		let beginning = Self._partition(subranges, 0 ..< subranges.count) {
			includeAdjacent ? $0.upperBound >= range.lowerBound : $0.upperBound > range.lowerBound
		}
		let ending = Self._partition(subranges, beginning ..< subranges.count) {
			includeAdjacent ? $0.lowerBound > range.upperBound : $0.lowerBound >= range.upperBound
		}
		return beginning ..< ending
	}

	// Whether the ranges changed: a range one of them already covers is false, as it is in the
	// original. An empty one is false as well and is not stored, where the original stores it and
	// says true; its own callers never pass one.
	@usableFromInline
	@discardableResult
	internal mutating func _insert(contentsOf range: Range<Bound>) -> Bool {
		if range.isEmpty {
			return false
		}
		let indices = _indicesOfRange(range, in: _storage)
		if indices.isEmpty {
			_storage.insert(range, at: indices.lowerBound)
			return true
		}
		if indices.count == 1 && _storage[indices.lowerBound].lowerBound <= range.lowerBound
			&& range.upperBound <= _storage[indices.lowerBound].upperBound {
			return false
		}
		let lower = Swift.min(_storage[indices.lowerBound].lowerBound, range.lowerBound)
		let upper = Swift.max(_storage[indices.upperBound - 1].upperBound, range.upperBound)
		_storage.replaceSubrange(indices, with: CollectionOfOne(lower ..< upper))
		return true
	}

	@usableFromInline
	internal mutating func _remove(contentsOf range: Range<Bound>) {
		if range.isEmpty {
			return
		}
		let indices = _indicesOfRange(range, in: _storage, includeAdjacent: false)
		if indices.isEmpty {
			return
		}
		let first = _storage[indices.lowerBound], last = _storage[indices.upperBound - 1]
		var kept = ContiguousArray<Range<Bound>>()
		if first.lowerBound < range.lowerBound {
			kept.append(first.lowerBound ..< range.lowerBound)
		}
		if range.upperBound < last.upperBound {
			kept.append(range.upperBound ..< last.upperBound)
		}
		_storage.replaceSubrange(indices, with: kept)
	}

	// What of `bounds` no range covers. The original's callers pass a collection's bounds, which
	// hold every range; it traps on a range that starts before them, and for empty bounds and no
	// ranges it answers the empty range itself -- a set that says it is not empty, which macOS 27's
	// `[Int]().removingSubranges(RangeSet())` is. This clamps, and answers no range.
	@usableFromInline
	internal func _gaps(boundedBy bounds: Range<Bound>) -> OsliftRangeSet<Bound>.Ranges {
		var result = OsliftRangeSet<Bound>.Ranges()
		var low = bounds.lowerBound
		for range in _storage[_indicesOfRange(bounds, in: _storage)] {
			if low < range.lowerBound {
				result._storage.append(low ..< range.lowerBound)
			}
			low = Swift.max(low, range.upperBound)
		}
		if low < bounds.upperBound {
			result._storage.append(low ..< bounds.upperBound)
		}
		return result
	}

	@usableFromInline
	internal func _intersection(_ other: OsliftRangeSet<Bound>.Ranges)
	    -> OsliftRangeSet<Bound>.Ranges {
		var result = OsliftRangeSet<Bound>.Ranges()
		let left = _storage, right = other._storage
		var i = 0, j = 0
		while i < left.count && j < right.count {
			let lower = Swift.max(left[i].lowerBound, right[j].lowerBound)
			let upper = Swift.min(left[i].upperBound, right[j].upperBound)
			if lower < upper {
				result._storage.append(lower ..< upper)
			}
			if left[i].upperBound < right[j].upperBound {
				i += 1
			} else {
				j += 1
			}
		}
		return result
	}

	@usableFromInline
	internal func _union(_ other: OsliftRangeSet<Bound>.Ranges) -> OsliftRangeSet<Bound>.Ranges {
		if other._storage.isEmpty {
			return self
		}
		if _storage.isEmpty {
			return other
		}
		// Both are sorted, so taking the lower of the two heads each time keeps the result sorted,
		// and a head that reaches the last range taken is merged into it.
		var result = OsliftRangeSet<Bound>.Ranges()
		let left = _storage, right = other._storage
		var i = 0, j = 0
		while i < left.count || j < right.count {
			let next: Range<Bound>
			if j == right.count || (i < left.count && left[i].lowerBound <= right[j].lowerBound) {
				next = left[i]
				i += 1
			} else {
				next = right[j]
				j += 1
			}
			if let last = result._storage.last, next.lowerBound <= last.upperBound {
				result._storage[result._storage.count - 1] =
					last.lowerBound ..< Swift.max(last.upperBound, next.upperBound)
			} else {
				result._storage.append(next)
			}
		}
		return result
	}
}

extension OsliftRangeSet.Ranges: Sequence {
	public typealias Element = Range<Bound>
	public typealias Iterator = IndexingIterator<OsliftRangeSet<Bound>.Ranges>
}

extension OsliftRangeSet.Ranges: Collection {
	public typealias Index = Int
	public typealias Indices = Range<Int>
	public typealias SubSequence = Slice<OsliftRangeSet<Bound>.Ranges>

	public var startIndex: Int {
		0
	}

	public var endIndex: Int {
		_storage.count
	}

	public var count: Int {
		_storage.count
	}

	public subscript(i: Int) -> Range<Bound> {
		_storage[i]
	}
}

extension OsliftRangeSet.Ranges: RandomAccessCollection {}

extension OsliftRangeSet.Ranges: Equatable {
	public static func == (left: OsliftRangeSet<Bound>.Ranges,
	                       right: OsliftRangeSet<Bound>.Ranges) -> Bool {
		left._storage == right._storage
	}
}

extension OsliftRangeSet.Ranges: Hashable where Bound: Hashable {
	public func hash(into hasher: inout Hasher) {
		hasher.combine(_storage)
	}
}

extension OsliftRangeSet.Ranges: Sendable where Bound: Sendable {}

extension OsliftRangeSet.Ranges: CustomStringConvertible {
	public var description: String {
		_collectionDescription(self)
	}
}

// What the standard library's _makeCollectionDescription() writes, which is internal to it: each
// element as debugPrint shows it, in brackets.
internal func _collectionDescription<C: Collection>(_ elements: C) -> String {
	var result = "["
	var first = true
	for element in elements {
		if !first {
			result += ", "
		}
		first = false
		debugPrint(element, terminator: "", to: &result)
	}
	return result + "]"
}

// MARK: - DiscontiguousSlice

public struct OsliftDiscontiguousSlice<Base: Collection> {
	internal var _base: Base

	public let subranges: OsliftRangeSet<Base.Index>

	public var base: Base {
		_base
	}

	@usableFromInline
	internal init(_base: Base, subranges: OsliftRangeSet<Base.Index>) {
		self._base = _base
		self.subranges = subranges
	}

	public struct Index {
		// Which of the subranges the position is in, so that stepping past a range's end knows
		// where the next one starts without searching for it.
		internal let _rangeOffset: Int

		public let base: Base.Index
	}
}

extension OsliftDiscontiguousSlice: Sendable where Base: Sendable, Base.Index: Sendable {}

extension OsliftDiscontiguousSlice: Equatable where Base.Element: Equatable {
	public static func == (lhs: OsliftDiscontiguousSlice<Base>,
	                       rhs: OsliftDiscontiguousSlice<Base>) -> Bool {
		lhs.elementsEqual(rhs)
	}
}

extension OsliftDiscontiguousSlice: Hashable where Base.Element: Hashable {
	public func hash(into hasher: inout Hasher) {
		// The count first, as a delimiter, so that two slices one after the other hash apart.
		hasher.combine(count)
		for element in self {
			hasher.combine(element)
		}
	}
}

extension OsliftDiscontiguousSlice: CustomStringConvertible {
	public var description: String {
		_collectionDescription(self)
	}
}

// Equal and ordered by the position in the base, as the original's are.
extension OsliftDiscontiguousSlice.Index: Equatable {
	public static func == (left: OsliftDiscontiguousSlice<Base>.Index,
	                       right: OsliftDiscontiguousSlice<Base>.Index) -> Bool {
		left.base == right.base
	}
}

extension OsliftDiscontiguousSlice.Index: Hashable where Base.Index: Hashable {
	public func hash(into hasher: inout Hasher) {
		hasher.combine(base)
	}
}

extension OsliftDiscontiguousSlice.Index: Comparable {
	public static func < (left: OsliftDiscontiguousSlice<Base>.Index,
	                      right: OsliftDiscontiguousSlice<Base>.Index) -> Bool {
		left.base < right.base
	}
}

extension OsliftDiscontiguousSlice.Index: CustomStringConvertible {
	public var description: String {
		"<base: \(String(reflecting: base)), rangeOffset: \(_rangeOffset)>"
	}
}

extension OsliftDiscontiguousSlice.Index: Sendable where Base.Index: Sendable {}

extension OsliftDiscontiguousSlice: Sequence {
	public typealias Element = Base.Element
	public typealias Iterator = IndexingIterator<OsliftDiscontiguousSlice<Base>>

	public func _customContainsEquatableElement(_ element: Element) -> Bool? {
		var definite = true
		for range in subranges._ranges {
			switch _base[range]._customContainsEquatableElement(element) {
			case .some(true):
				return true
			case .some(false):
				continue
			case nil:
				definite = false
			}
		}
		return definite ? false : nil
	}

	public __consuming func _copyToContiguousArray() -> ContiguousArray<Element> {
		var result = ContiguousArray<Element>()
		for range in subranges._ranges {
			result.append(contentsOf: _base[range])
		}
		return result
	}
}

extension OsliftDiscontiguousSlice: Collection {
	public typealias SubSequence = OsliftDiscontiguousSlice<Base>
	public typealias Indices = DefaultIndices<OsliftDiscontiguousSlice<Base>>

	public var startIndex: Index {
		subranges._ranges.isEmpty ? endIndex
			: Index(_rangeOffset: 0, base: subranges._ranges[0].lowerBound)
	}

	public var endIndex: Index {
		Index(_rangeOffset: subranges._ranges.count, base: _base.endIndex)
	}

	public var count: Int {
		subranges._ranges.reduce(0) { $0 + _base.distance(from: $1.lowerBound, to: $1.upperBound) }
	}

	public var isEmpty: Bool {
		subranges.isEmpty
	}

	// Through the ranges between the two positions: what is left of the first one's range, every
	// range in between, and what comes before the second in its own.
	public func distance(from start: Index, to end: Index) -> Int {
		if end < start {
			return -distance(from: end, to: start)
		}
		let ranges = subranges._ranges
		if start._rangeOffset == end._rangeOffset {
			return _base.distance(from: start.base, to: end.base)
		}
		var d = _base.distance(from: start.base, to: ranges[start._rangeOffset].upperBound)
		var offset = start._rangeOffset + 1
		while offset < end._rangeOffset {
			d += _base.distance(from: ranges[offset].lowerBound, to: ranges[offset].upperBound)
			offset += 1
		}
		if end._rangeOffset < ranges.count {
			d += _base.distance(from: ranges[end._rangeOffset].lowerBound, to: end.base)
		}
		return d
	}

	public func index(after i: Index) -> Index {
		let ranges = subranges._ranges
		let next = _base.index(after: i.base)
		if next < ranges[i._rangeOffset].upperBound {
			return Index(_rangeOffset: i._rangeOffset, base: next)
		}
		let offset = i._rangeOffset + 1
		return offset < ranges.count
			? Index(_rangeOffset: offset, base: ranges[offset].lowerBound) : endIndex
	}

	public subscript(i: Index) -> Base.Element {
		_base[i.base]
	}

	public subscript(bounds: Range<Index>) -> OsliftDiscontiguousSlice<Base> {
		let within = OsliftRangeSet(bounds.lowerBound.base ..< bounds.upperBound.base)
		return OsliftDiscontiguousSlice(_base: _base, subranges: subranges.intersection(within))
	}

	// The slice's position for a position in the base, if a subrange holds it.
	@usableFromInline
	internal func _index(of baseIndex: Base.Index) -> Index? {
		let ranges = subranges._ranges
		let offset = OsliftRangeSet<Base.Index>.Ranges._partition(ranges._storage,
		                                                           0 ..< ranges.count) {
			$0.upperBound > baseIndex
		}
		guard offset < ranges.count && ranges[offset].lowerBound <= baseIndex else {
			return nil
		}
		return Index(_rangeOffset: offset, base: baseIndex)
	}

	public func _customIndexOfEquatableElement(_ element: Element) -> Index?? {
		var definite = true
		for (offset, range) in subranges._ranges.enumerated() {
			switch _base[range]._customIndexOfEquatableElement(element) {
			case .some(.some(let found)):
				return .some(Index(_rangeOffset: offset, base: found))
			case .some(.none):
				continue
			case .none:
				definite = false
			}
		}
		return definite ? .some(nil) : nil
	}

	public func _customLastIndexOfEquatableElement(_ element: Element) -> Index?? {
		var definite = true
		for (offset, range) in subranges._ranges.enumerated().reversed() {
			switch _base[range]._customLastIndexOfEquatableElement(element) {
			case .some(.some(let found)):
				return .some(Index(_rangeOffset: offset, base: found))
			case .some(.none):
				continue
			case .none:
				definite = false
			}
		}
		return definite ? .some(nil) : nil
	}

	// The base's checks, on the base's positions.
	public func _failEarlyRangeCheck(_ index: Index, bounds: Range<Index>) {
		_base._failEarlyRangeCheck(index.base,
		                           bounds: bounds.lowerBound.base ..< bounds.upperBound.base)
	}

	public func _failEarlyRangeCheck(_ index: Index, bounds: ClosedRange<Index>) {
		_base._failEarlyRangeCheck(index.base,
		                           bounds: bounds.lowerBound.base ... bounds.upperBound.base)
	}

	public func _failEarlyRangeCheck(_ range: Range<Index>, bounds: Range<Index>) {
		_base._failEarlyRangeCheck(range.lowerBound.base ..< range.upperBound.base,
		                           bounds: bounds.lowerBound.base ..< bounds.upperBound.base)
	}
}

extension OsliftDiscontiguousSlice: BidirectionalCollection where Base: BidirectionalCollection {
	public func index(before i: Index) -> Index {
		let ranges = subranges._ranges
		if i._rangeOffset < ranges.count && ranges[i._rangeOffset].lowerBound < i.base {
			return Index(_rangeOffset: i._rangeOffset, base: _base.index(before: i.base))
		}
		let offset = i._rangeOffset - 1
		return Index(_rangeOffset: offset, base: _base.index(before: ranges[offset].upperBound))
	}
}

extension OsliftDiscontiguousSlice where Base: MutableCollection {
	public subscript(i: Index) -> Base.Element {
		get {
			_base[i.base]
		}
		set {
			_base[i.base] = newValue
		}
	}
}

// MARK: - The collections' members

extension Collection {
	public subscript(subranges: OsliftRangeSet<Index>) -> OsliftDiscontiguousSlice<Self> {
		OsliftDiscontiguousSlice(_base: self, subranges: subranges)
	}

	public func removingSubranges(_ subranges: OsliftRangeSet<Index>)
	    -> OsliftDiscontiguousSlice<Self> {
		OsliftDiscontiguousSlice(_base: self, subranges: subranges._inverted(within: self))
	}

	public func indices(where predicate: (Element) throws -> Bool) rethrows
	    -> OsliftRangeSet<Index> {
		var result: [Range<Index>] = []
		var end = startIndex
		while let begin = try self[end...].firstIndex(where: predicate) {
			end = try self[begin...].prefix(while: predicate).endIndex
			result.append(begin ..< end)
			guard end < self.endIndex else {
				break
			}
			self.formIndex(after: &end)
		}
		return OsliftRangeSet(_orderedRanges: result)
	}
}

extension Collection where Element: Equatable {
	public func indices(of element: Element) -> OsliftRangeSet<Index> {
		indices(where: { $0 == element }) as OsliftRangeSet<Index>
	}
}

extension MutableCollection {
	// The elements of the subranges, in order, gathered at the insertion point, and every other
	// element kept in order around them: a stable partition of each side of the point.
	@discardableResult
	public mutating func moveSubranges(_ subranges: OsliftRangeSet<Index>,
	                                   to insertionPoint: Index) -> Range<Index> {
		var front: [Element] = [], moved: [Element] = [], back: [Element] = []
		var i = startIndex
		while i != endIndex {
			if subranges.contains(i) {
				moved.append(self[i])
			} else if i < insertionPoint {
				front.append(self[i])
			} else {
				back.append(self[i])
			}
			formIndex(after: &i)
		}
		var j = startIndex
		for element in front {
			self[j] = element
			formIndex(after: &j)
		}
		let lower = j
		for element in moved {
			self[j] = element
			formIndex(after: &j)
		}
		let upper = j
		for element in back {
			self[j] = element
			formIndex(after: &j)
		}
		return lower ..< upper
	}
}

extension RangeReplaceableCollection {
	public mutating func removeSubranges(_ subranges: OsliftRangeSet<Index>) {
		guard !subranges.isEmpty else {
			return
		}
		let inversion = subranges._inverted(within: self)
		var result = Self()
		for range in inversion.ranges {
			result.append(contentsOf: self[range])
		}
		self = result
	}
}

extension MutableCollection where Self: RangeReplaceableCollection {
	public mutating func removeSubranges(_ subranges: OsliftRangeSet<Index>) {
		guard let firstRange = subranges.ranges.first else {
			return
		}
		var endOfElementsToKeep = firstRange.lowerBound
		var firstUnprocessed = firstRange.upperBound
		// Each range after the first: the elements between the last range and this one move down
		// to the end of what is kept so far.
		for range in subranges.ranges.dropFirst() {
			let nextLow = range.lowerBound
			while firstUnprocessed != nextLow {
				swapAt(endOfElementsToKeep, firstUnprocessed)
				formIndex(after: &endOfElementsToKeep)
				formIndex(after: &firstUnprocessed)
			}
			firstUnprocessed = range.upperBound
		}
		// Then the elements after the last range.
		while firstUnprocessed != endIndex {
			swapAt(endOfElementsToKeep, firstUnprocessed)
			formIndex(after: &endOfElementsToKeep)
			formIndex(after: &firstUnprocessed)
		}
		removeSubrange(endOfElementsToKeep ..< endIndex)
	}
}

// MARK: - The standard library's names

// Every symbol above that the 27.0 SDK's standard library has an equivalent of, published
// under that name too, paired by what the two demangle to.
// OSLIFT_ALIAS: _$sSM14osliftforwardsE13moveSubranges_2toSny5IndexQzGAA14OsliftRangeSetVyAEG_AEtF _$sSMsE13moveSubranges_2toSny5IndexQzGs8RangeSetVyADG_ADtF
// OSLIFT_ALIAS: _$sSM14osliftforwardsSmRzrlE15removeSubrangesyyAA14OsliftRangeSetVy5IndexSlQzGF _$sSMsSmRzrlE15removeSubrangesyys8RangeSetVy5IndexSlQzGF
// OSLIFT_ALIAS: _$sSl14osliftforwardsE17removingSubrangesyAA24OsliftDiscontiguousSliceVyxGAA0D8RangeSetVy5IndexQzGF _$sSlsE17removingSubrangesys18DiscontiguousSliceVyxGs8RangeSetVy5IndexQzGF
// OSLIFT_ALIAS: _$sSl14osliftforwardsE7indices5whereAA14OsliftRangeSetVy5IndexQzGSb7ElementQzKXE_tKF _$sSlsE7indices5wheres8RangeSetVy5IndexQzGSb7ElementQzKXE_tKF
// OSLIFT_ALIAS: _$sSl14osliftforwardsEyAA24OsliftDiscontiguousSliceVyxGAA0B8RangeSetVy5IndexQzGcig _$sSlsEys18DiscontiguousSliceVyxGs8RangeSetVy5IndexQzGcig
// OSLIFT_ALIAS: _$sSl14osliftforwardsEyAA24OsliftDiscontiguousSliceVyxGAA0B8RangeSetVy5IndexQzGcipMV _$sSlsEys18DiscontiguousSliceVyxGs8RangeSetVy5IndexQzGcipMV
// OSLIFT_ALIAS: _$sSl14osliftforwardsSQ7ElementRpzrlE7indices2ofAA14OsliftRangeSetVy5IndexQzGAC_tF _$sSlsSQ7ElementRpzrlE7indices2ofs8RangeSetVy5IndexQzGAB_tF
// OSLIFT_ALIAS: _$sSm14osliftforwardsE15removeSubrangesyyAA14OsliftRangeSetVy5IndexQzGF _$sSmsE15removeSubrangesyys8RangeSetVy5IndexQzGF
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV10startIndexAC0F0Vyx_Gvg _$ss18DiscontiguousSliceV10startIndexAB0D0Vyx_Gvg
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV10startIndexAC0F0Vyx_GvpMV _$ss18DiscontiguousSliceV10startIndexAB0D0Vyx_GvpMV
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV11descriptionSSvg _$ss18DiscontiguousSliceV11descriptionSSvg
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV11descriptionSSvpMV _$ss18DiscontiguousSliceV11descriptionSSvpMV
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV20_failEarlyRangeCheck_6boundsyAC5IndexVyx_G_SNyAHGtF _$ss18DiscontiguousSliceV20_failEarlyRangeCheck_6boundsyAB5IndexVyx_G_SNyAGGtF
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV20_failEarlyRangeCheck_6boundsyAC5IndexVyx_G_SnyAHGtF _$ss18DiscontiguousSliceV20_failEarlyRangeCheck_6boundsyAB5IndexVyx_G_SnyAGGtF
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV20_failEarlyRangeCheck_6boundsySnyAC5IndexVyx_GG_AItF _$ss18DiscontiguousSliceV20_failEarlyRangeCheck_6boundsySnyAB5IndexVyx_GG_AHtF
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV22_copyToContiguousArrays0gH0Vy7ElementQzGyF _$ss18DiscontiguousSliceV22_copyToContiguousArrays0eF0Vy7ElementQzGyF
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV30_customIndexOfEquatableElementyAC0F0Vyx_GSgSg0I0QzF _$ss18DiscontiguousSliceV30_customIndexOfEquatableElementyAB0D0Vyx_GSgSg0G0QzF
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV31_customContainsEquatableElementySbSg0H0QzF _$ss18DiscontiguousSliceV31_customContainsEquatableElementySbSg0F0QzF
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV34_customLastIndexOfEquatableElementyAC0G0Vyx_GSgSg0J0QzF _$ss18DiscontiguousSliceV34_customLastIndexOfEquatableElementyAB0E0Vyx_GSgSg0H0QzF
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV4basexvg _$ss18DiscontiguousSliceV4basexvg
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV4basexvpMV _$ss18DiscontiguousSliceV4basexvpMV
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV5IndexV11descriptionSSvg _$ss18DiscontiguousSliceV5IndexV11descriptionSSvg
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV5IndexV11descriptionSSvpMV _$ss18DiscontiguousSliceV5IndexV11descriptionSSvpMV
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV5IndexV1loiySbAEyx_G_AGtFZ _$ss18DiscontiguousSliceV5IndexV1loiySbADyx_G_AFtFZ
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV5IndexV2eeoiySbAEyx_G_AGtFZ _$ss18DiscontiguousSliceV5IndexV2eeoiySbADyx_G_AFtFZ
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV5IndexV4baseADQzvg _$ss18DiscontiguousSliceV5IndexV4baseACQzvg
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV5IndexV4baseADQzvpMV _$ss18DiscontiguousSliceV5IndexV4baseACQzvpMV
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV5IndexVMa _$ss18DiscontiguousSliceV5IndexVMa
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV5IndexVMn _$ss18DiscontiguousSliceV5IndexVMn
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV5IndexVAASHADRpzrlE4hash4intoys6HasherVz_tF _$ss18DiscontiguousSliceV5IndexVsSHACRpzrlE4hash4intoys6HasherVz_tF
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV5IndexVAASHADRpzrlE9hashValueSivg _$ss18DiscontiguousSliceV5IndexVsSHACRpzrlE9hashValueSivg
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV5IndexVAASHADRpzrlE9hashValueSivpMV _$ss18DiscontiguousSliceV5IndexVsSHACRpzrlE9hashValueSivpMV
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV5IndexVyx_GSHAASHADRpzrlMc _$ss18DiscontiguousSliceV5IndexVyx_GSHsSHACRpzrlMc
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV5IndexVyx_GSLAAMc _$ss18DiscontiguousSliceV5IndexVyx_GSLsMc
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV5IndexVyx_GSQAAMc _$ss18DiscontiguousSliceV5IndexVyx_GSQsMc
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV5IndexVyx_Gs23CustomStringConvertibleAAMc _$ss18DiscontiguousSliceV5IndexVyx_Gs23CustomStringConvertiblesMc
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV5_base9subrangesACyxGx_AA0B8RangeSetVy5IndexQzGtcfC _$ss18DiscontiguousSliceV5_base9subrangesAByxGx_s8RangeSetVy5IndexQzGtcfC
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV5countSivg _$ss18DiscontiguousSliceV5countSivg
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV5countSivpMV _$ss18DiscontiguousSliceV5countSivpMV
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV5index5afterAC5IndexVyx_GAH_tF _$ss18DiscontiguousSliceV5index5afterAB5IndexVyx_GAG_tF
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV6_index2ofAC5IndexVyx_GSgAFQz_tF _$ss18DiscontiguousSliceV6_index2ofAB5IndexVyx_GSgAEQz_tF
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV7isEmptySbvg _$ss18DiscontiguousSliceV7isEmptySbvg
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV7isEmptySbvpMV _$ss18DiscontiguousSliceV7isEmptySbvpMV
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV8distance4from2toSiAC5IndexVyx_G_AItF _$ss18DiscontiguousSliceV8distance4from2toSiAB5IndexVyx_G_AHtF
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV8endIndexAC0F0Vyx_Gvg _$ss18DiscontiguousSliceV8endIndexAB0D0Vyx_Gvg
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV8endIndexAC0F0Vyx_GvpMV _$ss18DiscontiguousSliceV8endIndexAB0D0Vyx_GvpMV
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV9subrangesAA0B8RangeSetVy5IndexQzGvg _$ss18DiscontiguousSliceV9subrangess8RangeSetVy5IndexQzGvg
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceV9subrangesAA0B8RangeSetVy5IndexQzGvpMV _$ss18DiscontiguousSliceV9subrangess8RangeSetVy5IndexQzGvpMV
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceVMa _$ss18DiscontiguousSliceVMa
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceVMn _$ss18DiscontiguousSliceVMn
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceVAASH7ElementRpzrlE4hash4intoys6HasherVz_tF _$ss18DiscontiguousSliceVsSH7ElementRpzrlE4hash4intoys6HasherVz_tF
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceVAASH7ElementRpzrlE9hashValueSivg _$ss18DiscontiguousSliceVsSH7ElementRpzrlE9hashValueSivg
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceVAASH7ElementRpzrlE9hashValueSivpMV _$ss18DiscontiguousSliceVsSH7ElementRpzrlE9hashValueSivpMV
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceVAASKRzrlE5index6beforeAC5IndexVyx_GAH_tF _$ss18DiscontiguousSliceVsSKRzrlE5index6beforeAB5IndexVyx_GAG_tF
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceVAASMRzrlEy7ElementQzAC5IndexVyx_GciM _$ss18DiscontiguousSliceVsSMRzrlEy7ElementQzAB5IndexVyx_GciM
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceVAASMRzrlEy7ElementQzAC5IndexVyx_Gcig _$ss18DiscontiguousSliceVsSMRzrlEy7ElementQzAB5IndexVyx_Gcig
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceVAASMRzrlEy7ElementQzAC5IndexVyx_GcipMV _$ss18DiscontiguousSliceVsSMRzrlEy7ElementQzAB5IndexVyx_GcipMV
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceVAASMRzrlEy7ElementQzAC5IndexVyx_Gcis _$ss18DiscontiguousSliceVsSMRzrlEy7ElementQzAB5IndexVyx_Gcis
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceVAASQ7ElementRpzrlE2eeoiySbACyxG_AGtFZ _$ss18DiscontiguousSliceVsSQ7ElementRpzrlE2eeoiySbAByxG_AFtFZ
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceVy7ElementQzAC5IndexVyx_Gcig _$ss18DiscontiguousSliceVy7ElementQzAB5IndexVyx_Gcig
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceVy7ElementQzAC5IndexVyx_GcipMV _$ss18DiscontiguousSliceVy7ElementQzAB5IndexVyx_GcipMV
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceVyACyxGSnyAC5IndexVyx_GGcig _$ss18DiscontiguousSliceVyAByxGSnyAB5IndexVyx_GGcig
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceVyACyxGSnyAC5IndexVyx_GGcipMV _$ss18DiscontiguousSliceVyAByxGSnyAB5IndexVyx_GGcipMV
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceVyxGSHAASH7ElementRpzrlMc _$ss18DiscontiguousSliceVyxGSHsSH7ElementRpzrlMc
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceVyxGSKAASKRzrlMc _$ss18DiscontiguousSliceVyxGSKsSKRzrlMc
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceVyxGSQAASQ7ElementRpzrlMc _$ss18DiscontiguousSliceVyxGSQsSQ7ElementRpzrlMc
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceVyxGSTAAMc _$ss18DiscontiguousSliceVyxGSTsMc
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceVyxGSlAAMc _$ss18DiscontiguousSliceVyxGSlsMc
// OSLIFT_ALIAS: _$s14osliftforwards24OsliftDiscontiguousSliceVyxGs23CustomStringConvertibleAAMc _$ss18DiscontiguousSliceVyxGs23CustomStringConvertiblesMc
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV10isDisjointySbACyxGF _$ss8RangeSetV10isDisjointySbAByxGF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV10isSuperset2ofSbACyxG_tF _$ss8RangeSetV10isSuperset2ofSbAByxG_tF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV11descriptionSSvg _$ss8RangeSetV11descriptionSSvg
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV11descriptionSSvpMV _$ss8RangeSetV11descriptionSSvpMV
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV11subtractingyACyxGAEF _$ss8RangeSetV11subtractingyAByxGADF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV12intersectionyACyxGAEF _$ss8RangeSetV12intersectionyAByxGADF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV14_orderedRangesACyxGSaySnyxGG_tcfC _$ss8RangeSetV14_orderedRangesAByxGSaySnyxGG_tcfC
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV14isStrictSubset2ofSbACyxG_tF _$ss8RangeSetV14isStrictSubset2ofSbAByxG_tF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV16_checkInvariantsyyF _$ss8RangeSetV16_checkInvariantsyyF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV16formIntersectionyyACyxGF _$ss8RangeSetV16formIntersectionyyAByxGF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV16isStrictSuperset2ofSbACyxG_tF _$ss8RangeSetV16isStrictSuperset2ofSbAByxG_tF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV19symmetricDifferenceyACyxGAEnF _$ss8RangeSetV19symmetricDifferenceyAByxGADnF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV23formSymmetricDifferenceyyACyxGnF _$ss8RangeSetV23formSymmetricDifferenceyyAByxGnF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV2eeoiySbACyxG_AEtFZ _$ss8RangeSetV2eeoiySbAByxG_ADtFZ
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV5unionyACyxGAEnF _$ss8RangeSetV5unionyAByxGADnF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesV010_indicesOfC0_2in15includeAdjacentSnySiGSnyxG_s15ContiguousArrayVyAJGSbtF _$ss8RangeSetV6RangesV010_indicesOfA0_2in15includeAdjacentSnySiGSnyxG_s15ContiguousArrayVyAIGSbtF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesV010_unorderedE0AEyx_GSaySnyxGG_tcfC _$ss8RangeSetV6RangesV010_unorderedC0ADyx_GSaySnyxGG_tcfC
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesV10startIndexSivg _$ss8RangeSetV6RangesV10startIndexSivg
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesV10startIndexSivpMV _$ss8RangeSetV6RangesV10startIndexSivpMV
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesV11descriptionSSvg _$ss8RangeSetV6RangesV11descriptionSSvg
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesV11descriptionSSvpMV _$ss8RangeSetV6RangesV11descriptionSSvpMV
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesV13_intersectionyAEyx_GAGF _$ss8RangeSetV6RangesV13_intersectionyADyx_GAFF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesV2eeoiySbAEyx_G_AGtFZ _$ss8RangeSetV6RangesV2eeoiySbADyx_G_AFtFZ
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesV5_gaps9boundedByAEyx_GSnyxG_tF _$ss8RangeSetV6RangesV5_gaps9boundedByADyx_GSnyxG_tF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesV5countSivg _$ss8RangeSetV6RangesV5countSivg
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesV5countSivpMV _$ss8RangeSetV6RangesV5countSivpMV
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesV6_rangeAEyx_GSnyxG_tcfC _$ss8RangeSetV6RangesV6_rangeADyx_GSnyxG_tcfC
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesV6_unionyAEyx_GAGF _$ss8RangeSetV6RangesV6_unionyADyx_GAFF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesV7_insert10contentsOfSbSnyxG_tF _$ss8RangeSetV6RangesV7_insert10contentsOfSbSnyxG_tF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesV7_rangesAEyx_GSaySnyxGG_tcfC _$ss8RangeSetV6RangesV7_rangesADyx_GSaySnyxGG_tcfC
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesV7_remove10contentsOfySnyxG_tF _$ss8RangeSetV6RangesV7_remove10contentsOfySnyxG_tF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesV8endIndexSivg _$ss8RangeSetV6RangesV8endIndexSivg
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesV8endIndexSivpMV _$ss8RangeSetV6RangesV8endIndexSivpMV
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesV9_containsySbxF _$ss8RangeSetV6RangesV9_containsySbxF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesVAEyx_GycfC _$ss8RangeSetV6RangesVADyx_GycfC
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesVMa _$ss8RangeSetV6RangesVMa
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesVMn _$ss8RangeSetV6RangesVMn
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesVAASHRzrlE4hash4intoys6HasherVz_tF _$ss8RangeSetV6RangesVsSHRzrlE4hash4intoys6HasherVz_tF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesVAASHRzrlE9hashValueSivg _$ss8RangeSetV6RangesVsSHRzrlE9hashValueSivg
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesVAASHRzrlE9hashValueSivpMV _$ss8RangeSetV6RangesVsSHRzrlE9hashValueSivpMV
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesVySnyxGSicig _$ss8RangeSetV6RangesVySnyxGSicig
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesVySnyxGSicipMV _$ss8RangeSetV6RangesVySnyxGSicipMV
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesVyx_GSHAASHRzrlMc _$ss8RangeSetV6RangesVyx_GSHsSHRzrlMc
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesVyx_GSKAAMc _$ss8RangeSetV6RangesVyx_GSKsMc
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesVyx_GSQAAMc _$ss8RangeSetV6RangesVyx_GSQsMc
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesVyx_GSTAAMc _$ss8RangeSetV6RangesVyx_GSTsMc
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesVyx_GSkAAMc _$ss8RangeSetV6RangesVyx_GSksMc
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesVyx_GSlAAMc _$ss8RangeSetV6RangesVyx_GSlsMc
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6RangesVyx_Gs23CustomStringConvertibleAAMc _$ss8RangeSetV6RangesVyx_Gs23CustomStringConvertiblesMc
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6insert10contentsOfySnyxG_tF _$ss8RangeSetV6insert10contentsOfySnyxG_tF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6insert_6withinSbx_qd__t5IndexQyd__RszSlRd__lF _$ss8RangeSetV6insert_6withinSbx_qd__t5IndexQyd__RszSlRd__lF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6rangesAC6RangesVyx_Gvg _$ss8RangeSetV6rangesAB6RangesVyx_Gvg
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6rangesAC6RangesVyx_GvpMV _$ss8RangeSetV6rangesAB6RangesVyx_GvpMV
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6remove10contentsOfySnyxG_tF _$ss8RangeSetV6remove10contentsOfySnyxG_tF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV6remove_6withinyx_qd__t5IndexQyd__RszSlRd__lF _$ss8RangeSetV6remove_6withinyx_qd__t5IndexQyd__RszSlRd__lF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV7_rangesAC6RangesVyx_GvM _$ss8RangeSetV7_rangesAB6RangesVyx_GvM
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV7_rangesAC6RangesVyx_Gvg _$ss8RangeSetV7_rangesAB6RangesVyx_Gvg
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV7_rangesAC6RangesVyx_GvpMV _$ss8RangeSetV7_rangesAB6RangesVyx_GvpMV
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV7_rangesAC6RangesVyx_Gvs _$ss8RangeSetV7_rangesAB6RangesVyx_Gvs
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV7_rangesACyxGAC6RangesVyx_G_tcfC _$ss8RangeSetV7_rangesAByxGAB6RangesVyx_G_tcfC
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV7isEmptySbvg _$ss8RangeSetV7isEmptySbvg
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV7isEmptySbvpMV _$ss8RangeSetV7isEmptySbvpMV
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV8containsySbxF _$ss8RangeSetV8containsySbxF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV8isSubset2ofSbACyxG_tF _$ss8RangeSetV8isSubset2ofSbAByxG_tF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV8subtractyyACyxGF _$ss8RangeSetV8subtractyyAByxGF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV9_inverted6withinACyxGqd___t5IndexQyd__RszSlRd__lF _$ss8RangeSetV9_inverted6withinAByxGqd___t5IndexQyd__RszSlRd__lF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV9formUnionyyACyxGnF _$ss8RangeSetV9formUnionyyAByxGnF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetVACyxGycfC _$ss8RangeSetVAByxGycfC
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetVMa _$ss8RangeSetVMa
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetVMn _$ss8RangeSetVMn
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetV_6withinACyxGqd___qd_0_tc7ElementQyd__RszSTRd__SlRd_0_5IndexQyd_0_AGRSr0_lufC _$ss8RangeSetV_6withinAByxGqd___qd_0_tc7ElementQyd__RszSTRd__SlRd_0_5IndexQyd_0_AFRSr0_lufC
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetVAASHRzrlE4hash4intoys6HasherVz_tF _$ss8RangeSetVsSHRzrlE4hash4intoys6HasherVz_tF
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetVAASHRzrlE9hashValueSivg _$ss8RangeSetVsSHRzrlE9hashValueSivg
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetVAASHRzrlE9hashValueSivpMV _$ss8RangeSetVsSHRzrlE9hashValueSivpMV
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetVyACyxGSnyxGcfC _$ss8RangeSetVyAByxGSnyxGcfC
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetVyACyxGqd__cSTRd__SnyxG7ElementRtd__lufC _$ss8RangeSetVyAByxGqd__cSTRd__SnyxG7ElementRtd__lufC
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetVyxGSHAASHRzrlMc _$ss8RangeSetVyxGSHsSHRzrlMc
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetVyxGSQAAMc _$ss8RangeSetVyxGSQsMc
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftRangeSetVyxGs23CustomStringConvertibleAAMc _$ss8RangeSetVyxGs23CustomStringConvertiblesMc

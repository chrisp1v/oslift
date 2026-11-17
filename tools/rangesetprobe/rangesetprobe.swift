// Uses RangeSet, RangeSet.Ranges and DiscontiguousSlice as an app built against the iOS 18 SDK
// does, and prints one line per check: tools/rangesetprobe/run.py runs it on the phone through the
// layer and this tree's pack, and the same file built for macOS 27 prints what the standard
// library's own implementation gives.
//
//   rangesetprobe <check>
//
// Built -O, so the SDK's @inlinable members are inlined as an app's optimizer inlines them --
// insert(contentsOf:) into `_ranges`' modify accessor and Ranges._insert(contentsOf:), as in
// ChatGPT, indices(where:) into RangeSet(_orderedRanges:), as in Goodnotes. The inlinable members'
// own entry points, which an app calls where it did not inline, and the @usableFromInline ones are
// called by their symbols in "entry-points".
import Foundation

// MARK: - Entry points, by symbol

extension RangeSet {
	@_silgen_name("$ss8RangeSetV6insert10contentsOfySnyxG_tF")
	mutating func probeInsert(contentsOf range: Range<Bound>)

	@_silgen_name("$ss8RangeSetV16_checkInvariantsyyF")
	func probeCheckInvariants()

	@_silgen_name("$ss8RangeSetV9_inverted6withinAByxGqd___t5IndexQyd__RszSlRd__lF")
	func probeInverted<C: Collection>(within collection: C) -> RangeSet<Bound>
	where C.Index == Bound
}

extension RangeSet.Ranges {
	// A getter is called as a method of no arguments is.
	@_silgen_name("$ss8RangeSetV6RangesV5countSivg")
	func probeCount() -> Int

	@_silgen_name("$ss8RangeSetV6RangesV9_containsySbxF")
	func probeContains(_ bound: Bound) -> Bool

	@_silgen_name("$ss8RangeSetV6RangesV010_indicesOfA0_2in15includeAdjacentSnySiGSnyxG_s15ContiguousArrayVyAIGSbtF")
	func probeIndicesOfRange(_ range: Range<Bound>, in subranges: ContiguousArray<Range<Bound>>,
	                         includeAdjacent: Bool) -> Range<Int>

	@_silgen_name("$ss8RangeSetV6RangesV7_insert10contentsOfSbSnyxG_tF")
	mutating func probeInsert(contentsOf range: Range<Bound>) -> Bool

	@_silgen_name("$ss8RangeSetV6RangesV7_remove10contentsOfySnyxG_tF")
	mutating func probeRemove(contentsOf range: Range<Bound>)

	@_silgen_name("$ss8RangeSetV6RangesV5_gaps9boundedByADyx_GSnyxG_tF")
	func probeGaps(boundedBy bounds: Range<Bound>) -> RangeSet<Bound>.Ranges

	@_silgen_name("$ss8RangeSetV6RangesV13_intersectionyADyx_GAFF")
	func probeIntersection(_ other: RangeSet<Bound>.Ranges) -> RangeSet<Bound>.Ranges

	@_silgen_name("$ss8RangeSetV6RangesV6_unionyADyx_GAFF")
	func probeUnion(_ other: RangeSet<Bound>.Ranges) -> RangeSet<Bound>.Ranges
}

// An initialiser of a struct takes its metatype thin, which is no argument at all, so a generic
// function of the same parameters is called the same way -- with the parameters owned, which an
// initialiser's are and a function's are not unless it says so.
@_silgen_name("$ss8RangeSetV7_rangesAByxGAB6RangesVyx_G_tcfC")
func probeRangeSet<Bound: Comparable>(_ranges: __owned RangeSet<Bound>.Ranges) -> RangeSet<Bound>

@_silgen_name("$ss8RangeSetV6RangesVADyx_GycfC")
func probeRanges<Bound: Comparable>() -> RangeSet<Bound>.Ranges

@_silgen_name("$ss8RangeSetV6RangesV6_rangeADyx_GSnyxG_tcfC")
func probeRanges<Bound: Comparable>(_range: Range<Bound>) -> RangeSet<Bound>.Ranges

@_silgen_name("$ss8RangeSetV6RangesV7_rangesADyx_GSaySnyxGG_tcfC")
func probeRanges<Bound: Comparable>(_ranges: __owned [Range<Bound>]) -> RangeSet<Bound>.Ranges

@_silgen_name("$ss8RangeSetV6RangesV010_unorderedC0ADyx_GSaySnyxGG_tcfC")
func probeRanges<Bound: Comparable>(_unorderedRanges: __owned [Range<Bound>])
	-> RangeSet<Bound>.Ranges

@_silgen_name("$ss18DiscontiguousSliceV5_base9subrangesAByxGx_s8RangeSetVy5IndexQzGtcfC")
func probeSlice<Base: Collection>(_base: __owned Base, subranges: __owned RangeSet<Base.Index>)
	-> DiscontiguousSlice<Base>

extension DiscontiguousSlice {
	@_silgen_name("$ss18DiscontiguousSliceV6_index2ofAB5IndexVyx_GSgAEQz_tF")
	func probeIndex(of baseIndex: Base.Index) -> Index?
}

extension Collection {
	@_silgen_name("$sSlsE7indices5wheres8RangeSetVy5IndexQzGSb7ElementQzKXE_tKF")
	func probeIndices(where predicate: (Element) throws -> Bool) rethrows -> RangeSet<Index>
}

extension Collection where Element: Equatable {
	@_silgen_name("$sSlsSQ7ElementRpzrlE7indices2ofs8RangeSetVy5IndexQzGAB_tF")
	func probeIndices(of element: Element) -> RangeSet<Index>
}

extension RangeReplaceableCollection {
	@_silgen_name("$sSmsE15removeSubrangesyys8RangeSetVy5IndexQzGF")
	mutating func probeRemoveSubranges(_ subranges: RangeSet<Index>)
}

extension MutableCollection where Self: RangeReplaceableCollection {
	@_silgen_name("$sSMsSmRzrlE15removeSubrangesyys8RangeSetVy5IndexSlQzGF")
	mutating func probeRemoveSubranges(_ subranges: RangeSet<Index>)
}

// MARK: - Helpers

func show(_ s: RangeSet<Int>) -> String {
	show(s.ranges)
}

func show(_ r: RangeSet<Int>.Ranges) -> String {
	"[" + r.map { "\($0.lowerBound)..<\($0.upperBound)" }.joined(separator: " ") + "]"
}

// MARK: - Checks

enum Probe {
	// The initialisers and contains(_:).
	static func build() -> String {
		let empty = RangeSet<Int>()
		let one = RangeSet(3 ..< 7)
		let none = RangeSet(5 ..< 5)
		let many = RangeSet([5 ..< 8, 0 ..< 2, 1 ..< 3, 8 ..< 9, 4 ..< 4, 12 ..< 15, 11 ..< 12])
		let within = RangeSet([1, 2, 3, 7, 9, 8, 2], within: Array(0 ..< 10))
		let contains = [-1, 0, 2, 3, 5, 8, 9, 10, 11, 14, 15].map { many.contains($0) ? "y" : "n" }
		let parts: [String] = [
			"empty \(show(empty)) \(empty.isEmpty)", "one \(show(one)) \(one.isEmpty)",
			"none \(show(none)) \(none.isEmpty)", "many \(show(many))", "within \(show(within))",
			"contains \(contains.joined())",
		]
		return parts.joined(separator: " | ")
	}

	// insert(contentsOf:), inlined into `_ranges`' modify accessor and Ranges._insert, and
	// remove(contentsOf:); insert(_:within:) and remove(_:within:).
	static func edit() -> String {
		var s = RangeSet<Int>()
		var steps: [String] = []
		for range in [10 ..< 20, 0 ..< 5, 5 ..< 7, 30 ..< 40, 15 ..< 35, 50 ..< 50, 41 ..< 42] {
			s.insert(contentsOf: range)
			steps.append(show(s))
		}
		for range in [2 ..< 4, 6 ..< 12, 39 ..< 41, 20 ..< 20, 100 ..< 200, 0 ..< 2] {
			s.remove(contentsOf: range)
			steps.append(show(s))
		}
		var t = RangeSet<Int>()
		let a = Array(0 ..< 10)
		let inserted = [t.insert(3, within: a), t.insert(3, within: a), t.insert(4, within: a),
		                t.insert(2, within: a)]
		let afterInsert = show(t)
		t.remove(3, within: a)
		t.remove(9, within: a)
		return steps.joined(separator: " ") + " | within \(inserted) \(afterInsert) \(show(t))"
	}

	// `ranges` as the Collection it is.
	static func ranges() -> String {
		let s = RangeSet([0 ..< 3, 5 ..< 9, 11 ..< 15])
		let r = s.ranges
		var iterated: [String] = []
		for range in r {
			iterated.append("\(range)")
		}
		let other = RangeSet([11 ..< 15, 0 ..< 3, 5 ..< 9]).ranges
		let lengths: [Int] = r.map { $0.count }
		let equal: [Bool] = [r == other, r == RangeSet(0 ..< 3).ranges]
		let none = RangeSet<Int>()
		var parts: [String] = []
		parts.append("count \(r.count) indices \(r.indices) first \(r.first!) last \(r.last!)")
		parts.append("[1] \(r[1]) iterated \(iterated) reversed \(Array(r.reversed()))")
		parts.append("dropFirst \(Array(r.dropFirst())) lengths \(lengths)")
		parts.append("equal \(equal[0]) \(equal[1])")
		return parts.joined(separator: " ") + " | description \(r) | set \(s) | empty \(none) "
			+ "\(none.ranges.isEmpty)"
	}

	// The set algebra.
	static func algebra() -> String {
		let a = RangeSet([0 ..< 5, 9 ..< 14])
		let b = RangeSet([1 ..< 3, 4 ..< 6, 8 ..< 12])
		var f = a
		f.formUnion(b)
		let union = show(f)
		f = a
		f.formIntersection(b)
		let intersection = show(f)
		f = a
		f.formSymmetricDifference(b)
		let symmetric = show(f)
		f = a
		f.subtract(b)
		let subtracted = show(f)
		let flags = [a.isSubset(of: a.union(b)), a.isSubset(of: b),
		             a.isSuperset(of: a.intersection(b)),
		             a.intersection(b).isStrictSubset(of: a), a.isStrictSubset(of: a),
		             a.isStrictSuperset(of: a.intersection(b)), a.isDisjoint(RangeSet(20 ..< 30)),
		             a.isDisjoint(b), a == RangeSet([9 ..< 14, 0 ..< 5]), a != b]
		let flagged: String = flags.map { $0 ? "y" : "n" }.joined()
		let parts: [String] = [
			"union \(show(a.union(b))) \(union)",
			"intersection \(show(a.intersection(b))) \(show(b.intersection(a))) \(intersection)",
			"symmetric \(show(a.symmetricDifference(b))) \(symmetric)",
			"subtracting \(show(a.subtracting(b))) \(show(b.subtracting(a))) \(subtracted)",
			flagged,
		]
		return parts.joined(separator: " | ")
	}

	// Hashable and the conformances the runtime finds.
	static func runtime() -> String {
		let a = RangeSet([0 ..< 5, 9 ..< 14])
		let same = RangeSet([9 ..< 14, 0 ..< 5])
		let set: Set<RangeSet<Int>> = [a, same, RangeSet(1 ..< 2), RangeSet<Int>()]
		let numbers = Array(0 ..< 20)
		let slice = numbers[a]
		let setSlice = Set(0 ..< 10)[RangeSet<Set<Int>.Index>()]
		let casts: [Bool] = [
			(a.ranges as Any) is any RandomAccessCollection,
			(a as Any) is any Hashable,
			(a as Any) is any CustomStringConvertible,
			(slice as Any) is any BidirectionalCollection,
			(slice as Any) is any Hashable,
			(setSlice as Any) is any BidirectionalCollection,
			(slice.startIndex as Any) is any Comparable,
			(slice.startIndex as Any) is any Hashable,
		]
		let hashes: [Bool] = [a.hashValue == same.hashValue,
		                      a.ranges.hashValue == same.ranges.hashValue,
		                      slice.hashValue == numbers[same].hashValue]
		let flagged: String = casts.map { $0 ? "y" : "n" }.joined()
		let sizes: [Int] = [MemoryLayout<RangeSet<Int>>.size,
		                    MemoryLayout<RangeSet<Int>.Ranges>.size]
		let accessors: [String] = [
			accessorGives("$ss8RangeSetVMa", RangeSet<Int>.self),
			accessorGives("$ss8RangeSetV6RangesVMa", RangeSet<Int>.Ranges.self),
		]
		let parts: [String] = [
			"hash \(hashes[0]) \(hashes[1]) set \(set.count) slices \(hashes[2])",
			"casts \(flagged)",
			"size \(sizes[0]) \(sizes[1])",
			"accessors \(accessors[0]) \(accessors[1])",
		]
		return parts.joined(separator: " | ")
	}

	// Whether the metadata accessor an app imports -- ChatGPT imports RangeSet's -- hands back the
	// metadata the type's own name gives for Bound == Int. It is called as the app calls it: the
	// request in x0, Int's metadata and its Comparable table in x1 and x2, the metadata in x0.
	static func accessorGives(_ name: String, _ type: Any.Type) -> String {
		typealias Accessor = @convention(c) (Int, UnsafeRawPointer, UnsafeRawPointer)
			-> UnsafeRawPointer
		let anywhere = UnsafeMutableRawPointer(bitPattern: -2)
		guard let accessor = dlsym(anywhere, name), let comparable = dlsym(anywhere, "$sSiSLsWP")
		else { return "missing" }
		let int = unsafeBitCast(Int.self as Any.Type, to: UnsafeRawPointer.self)
		let made = unsafeBitCast(accessor, to: Accessor.self)(0, int, comparable)
		return made == unsafeBitCast(type, to: UnsafeRawPointer.self) ? "y" : "n"
	}

	// indices(where:) and indices(of:), inlined, and a collection sliced by a RangeSet.
	static func slice() -> String {
		let numbers = Array(0 ..< 20)
		let small = numbers.indices(where: { $0 < 3 || ($0 > 10 && $0 < 14) })
		let even = numbers.indices(where: { $0 % 2 == 0 })
		let sevens = [7, 1, 7, 7, 2, 7].indices(of: 7)
		let s = numbers[small]
		let inner = s[s.index(after: s.startIndex) ..< s.index(before: s.endIndex)]
		let empty = numbers[RangeSet()]
		let second = s.index(after: s.startIndex)
		let fifth = s.index(s.startIndex, offsetBy: 4)
		let sixth = s.index(s.startIndex, offsetBy: 5)
		var parts: [String] = []
		parts.append("small \(show(small)) even \(even.ranges.count) sevens \(show(sevens))")
		parts.append("\(Array(s)) count \(s.count) \(s.isEmpty) first \(s.first!) last \(s.last!)")
		parts.append("\(s)")
		parts.append("start \(s.startIndex) end \(s.endIndex)")
		let distances = [s.distance(from: second, to: fifth),
		                 s.distance(from: s.startIndex, to: sixth)]
		parts.append("distance \(distances[0]) \(distances[1])")
		parts.append("inner \(Array(inner)) \(show(inner.subranges))")
		let firstTwelve = String(describing: s.firstIndex(of: 12)?.base)
		let firstFive = String(describing: s.firstIndex(of: 5)?.base)
		let lastOne = String(describing: s.lastIndex(of: 1)?.base)
		parts.append("firstIndex \(firstTwelve) \(firstFive) lastIndex \(lastOne) contains "
			+ "\(s.contains(12)) \(s.contains(5))")
		let same = s == numbers[RangeSet([11 ..< 14, 0 ..< 3])]
		let other = s == numbers[RangeSet(0 ..< 3)]
		parts.append("base \(s.base.count) subranges \(show(s.subranges)) equal \(same) \(other)")
		let emptyEnds = empty.startIndex == empty.endIndex
		parts.append("empty \(Array(empty)) \(empty.count) \(empty.isEmpty) \(emptyEnds)")
		return parts.joined(separator: " | ")
	}

	// The subscript with a setter where the base is a MutableCollection, and a String.
	static func mutate() -> String {
		var s = Array(0 ..< 10)[RangeSet([2 ..< 4, 7 ..< 9])]
		s[s.startIndex] = 100
		s[s.index(before: s.endIndex)] *= 3
		let text = "hello, wonderful world"
		let letters = text.indices(where: { $0 == "o" || $0 == "w" })
		let picked = text[letters]
		let offsets = letters.ranges.map {
			"\(text.distance(from: text.startIndex, to: $0.lowerBound))"
		}
		return "\(Array(s)) base \(s.base) | string \(String(picked)) \(picked.count) "
			+ "\(offsets.joined(separator: " "))"
	}

	// removingSubranges, both removeSubranges (inlined) and moveSubranges.
	static func remove() -> String {
		let numbers = Array(0 ..< 10)
		let removing = numbers.removingSubranges(RangeSet([2 ..< 4, 7 ..< 8]))
		var array = numbers
		array.removeSubranges(RangeSet([2 ..< 4, 7 ..< 8, 9 ..< 10]))
		var untouched = numbers
		untouched.removeSubranges(RangeSet())
		var text = "abcdefgh"
		let i = { (n: Int) in text.index(text.startIndex, offsetBy: n) }
		let cut = RangeSet([i(1) ..< i(3), i(5) ..< i(6)])
		text.removeSubranges(cut)
		var moved = numbers
		let r = moved.moveSubranges(RangeSet([1 ..< 3, 6 ..< 8]), to: 5)
		var front = numbers
		let rf = front.moveSubranges(RangeSet([4 ..< 6, 9 ..< 10]), to: 0)
		var back = numbers
		let rb = back.moveSubranges(RangeSet([0 ..< 2]), to: 10)
		let parts: [String] = [
			"removing \(Array(removing)) \(removing.count)",
			"array \(array) untouched \(untouched.count)",
			"string \(text)",
			"moved \(moved) \(r) front \(front) \(rf) back \(back) \(rb)",
		]
		return parts.joined(separator: " | ")
	}

	// Each entry point by its symbol: the inlinable members' own, and the ones only inlinable code
	// calls.
	static func entryPoints() -> String {
		var s = RangeSet<Int>()
		s.probeInsert(contentsOf: 4 ..< 6)
		s.probeInsert(contentsOf: 0 ..< 2)
		s.probeInsert(contentsOf: 2 ..< 3)
		s.probeCheckInvariants()
		let inverted = s.probeInverted(within: Array(0 ..< 8))
		var r: RangeSet<Int>.Ranges = probeRanges()
		let inserts = [r.probeInsert(contentsOf: 10 ..< 20), r.probeInsert(contentsOf: 12 ..< 14),
		               r.probeInsert(contentsOf: 20 ..< 22), r.probeInsert(contentsOf: 5 ..< 6),
		               r.probeInsert(contentsOf: 0 ..< 3), r.probeInsert(contentsOf: 10 ..< 22)]
		let afterInsert = show(r)
		r.probeRemove(contentsOf: 15 ..< 16)
		r.probeRemove(contentsOf: 2 ..< 11)
		let made = [show(probeRanges(_range: 3 ..< 9) as RangeSet<Int>.Ranges),
		            show(probeRanges(_ranges: [0 ..< 1, 4 ..< 6]) as RangeSet<Int>.Ranges),
		            show(probeRanges(_unorderedRanges: [9 ..< 12, 0 ..< 4, 3 ..< 5, 7 ..< 7,
		                                                5 ..< 6]) as RangeSet<Int>.Ranges)]
		let x: RangeSet<Int>.Ranges = probeRanges(_ranges: [0 ..< 5, 9 ..< 14])
		let y: RangeSet<Int>.Ranges = probeRanges(_ranges: [1 ..< 3, 4 ..< 6, 8 ..< 12])
		let storage = ContiguousArray([0 ..< 5, 9 ..< 14, 20 ..< 30])
		let found = [x.probeIndicesOfRange(5 ..< 9, in: storage, includeAdjacent: true),
		             x.probeIndicesOfRange(5 ..< 9, in: storage, includeAdjacent: false),
		             x.probeIndicesOfRange(3 ..< 25, in: storage, includeAdjacent: false),
		             x.probeIndicesOfRange(40 ..< 50, in: storage, includeAdjacent: true),
		             x.probeIndicesOfRange(14 ..< 14, in: storage, includeAdjacent: true)]
		let numbers = Array(0 ..< 12)
		let sliced = probeSlice(_base: numbers, subranges: RangeSet([2 ..< 4, 8 ..< 10]))
		var rrc = "abcdef"
		let second = rrc.index(after: rrc.startIndex)
		let fourth = rrc.index(rrc.startIndex, offsetBy: 3)
		rrc.probeRemoveSubranges(RangeSet([second ..< fourth]))
		var mutable = numbers
		mutable.probeRemoveSubranges(RangeSet([0 ..< 1, 5 ..< 7]))
		let contains: [Bool] = [x.probeContains(4), x.probeContains(5), x.probeContains(9)]
		let gaps: [String] = [show(x.probeGaps(boundedBy: 0 ..< 20)),
		                      show(x.probeGaps(boundedBy: 0 ..< 14)),
		                      show(x.probeGaps(boundedBy: 6 ..< 8))]
		let at: [String] = [String(describing: sliced.probeIndex(of: 8)?.base),
		                    String(describing: sliced.probeIndex(of: 5)?.base)]
		let selected: [String] = [show(numbers.probeIndices(where: { $0 % 5 == 1 })),
		                          show([3, 3, 1, 3].probeIndices(of: 3))]
		let parts: [String] = [
			"set \(show(s)) inverted \(show(inverted))",
			"insert \(inserts) \(afterInsert) remove \(show(r))",
			"made \(made.joined(separator: " "))",
			"contains \(contains) count \(x.probeCount()) \(y.probeCount())",
			"gaps \(gaps.joined(separator: " ")) intersection "
				+ "\(show(x.probeIntersection(y))) union \(show(x.probeUnion(y)))",
			"indices \(found)",
			"set \(show(probeRangeSet(_ranges: y)))",
			"slice \(Array(sliced)) index \(at[0]) \(at[1])",
			"where \(selected[0]) of \(selected[1])",
			"removed \(rrc) \(mutable)",
		]
		return parts.joined(separator: " | ")
	}

	// Where macOS 27's own implementation traps or breaks its invariant, so its line is not the
	// reference: each answer here is checked against one worked out another way. distance(from:to:)
	// traps there when the end is endIndex, the start is not in the first subrange or the end is
	// before the start (which reversed() and a count through distance reach), Ranges._gaps on a
	// range that starts before the bounds, and the empty collection's removingSubranges is a slice
	// whose isEmpty is false.
	static func beyond() -> String {
		let numbers = Array(0 ..< 20)
		let s = numbers[RangeSet([0 ..< 3, 11 ..< 14])]
		var positions = Array(s.indices)
		positions.append(s.endIndex)
		var pairs = 0, agree = 0
		for (a, i) in positions.enumerated() {
			for (b, j) in positions.enumerated() {
				pairs += 1
				agree += s.distance(from: i, to: j) == b - a ? 1 : 0
			}
		}
		let empty = [Int]().removingSubranges(RangeSet())
		var r: RangeSet<Int>.Ranges = probeRanges(_ranges: [0 ..< 5, 9 ..< 14])
		let gaps = show(r.probeGaps(boundedBy: 2 ..< 20))
		let insertedEmpty = r.probeInsert(contentsOf: 7 ..< 7)
		let count = s.distance(from: s.startIndex, to: s.endIndex)
		let parts: [String] = [
			"distance \(agree) of \(pairs) agree with walking, count \(count) reversed "
				+ "\(Array(s.reversed()))",
			"empty removing \(empty.isEmpty) \(empty.count) \(Array(empty))",
			"gaps \(gaps)",
			"empty insert \(insertedEmpty) \(show(r))",
		]
		return parts.joined(separator: " | ")
	}

	static func run(_ check: String) -> String {
		switch check {
		case "beyond": return beyond()
		case "build": return build()
		case "edit": return edit()
		case "ranges": return ranges()
		case "algebra": return algebra()
		case "runtime": return runtime()
		case "slice": return slice()
		case "mutate": return mutate()
		case "remove": return remove()
		case "entry-points": return entryPoints()
		default: return "no such check"
		}
	}
}

@main
struct RangeSetProbe {
	static func main() {
		for check in CommandLine.arguments.dropFirst() {
			print("\(check): \(Probe.run(check))")
			fflush(stdout)
		}
		exit(0)
	}
}

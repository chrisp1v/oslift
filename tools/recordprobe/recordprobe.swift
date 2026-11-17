// Uses types the SDK adds the way an app built against it uses them, through the records a layer
// writes for them on an OS that lacks them, and prints one line per check: what came back.
//
//   recordprobe <check> [<check> ...]
//
// AttributedString.WritingDirection is a frozen enum of two cases, one byte that the app's own code
// writes; its conformances are reached through generic code, as a Set or a JSONDecoder reaches
// them, so each goes through swift_getWitnessTable and the table the layer built. MetricManager is
// a class the app names but never makes: its metadata is what the layer's accessor returns. Built
// at a 17.0 deployment target with availability checking off, so every call is the one an app
// whose deployment target is past the types' introduction makes unconditionally.
//
// The option sets are used as generic code uses an OptionSet -- made from raw values, combined,
// inserted into and taken from, written as an array literal -- through the OptionSet, SetAlgebra,
// RawRepresentable and ExpressibleByArrayLiteral tables the layer builds: HorizontalDirection.Set
// is frozen, one Int8 that is its raw value, and IntentModes has no storage at all. JointName is
// an enum whose raw value is a String, and UIShadowProperties a struct whose mirror is its own; a
// value of a stand-in without storage is the empty tuple's bytes, none.
//
// The results a built table writes through x8, with associated types read off the type's own
// members: Date.AnchoredRelativeFormatStyle formats a Date as a String, which a generic type
// constrained to exactly that -- the Claude app's LaterOnlyFormatStyle -- needs its FormatStyle
// table to say before the runtime forms it, here as a field's type a Mirror resolves by name;
// RealityKit's IKRig.JointCollection.Iterator hands back nil, through IteratorProtocol and through
// Sequence, whose Element has to be the Iterator's for code constrained to it; and WidgetKit's
// SupportedActivityFamiliesEnvironmentKey's defaultValue, a Set of a type the SDK adds, is the
// empty set. Each type is called directly once, so the gap has the member its associated types
// are read off.
//
// And the Claude app's LaterOnlyFormatStyle as it is: constrained to DiscreteFormatStyle, a
// protocol 17.0 lacks, and conforming to it, so the probe imports its requirements as the app
// does. It is formed over Date.AnchoredRelativeFormatStyle by name alone -- DiscreteHolder's
// field, which the holder's own metadata and a Mirror resolve, and its own size, which the
// probe's code asks swift_getTypeByMangledNameInContext for -- and the stand-in is cast to the
// protocol from an Any, so the probe imports nothing of that conformance: the record the runtime
// finds is the one the layer writes from the SDK's table. Then it formats through the table the
// cast hands back, whose FormatStyle is its base protocol's word.
//
// A protocol the layer writes with an associated type: Vision's RecognizeTextRequest cast to
// `any VisionRequest`, handed to code constrained to VisionRequest that reads its Result, and
// Result read by name, as the field of a generic type's [R.Result] a Mirror resolves, which has
// the runtime look the associated type up by name in the protocol's descriptor. The probe imports
// no requirement of VisionRequest's but its Result, so the gap says nothing of what Result is,
// and the table answers it with the conforming type. SwiftUI's SectionCollection, an empty
// stand-in collection, is iterated and indexed through generic code: its subscript's read
// coroutine yields a SectionConfiguration, its Indices are the empty Range<Int> and its
// SubSequence itself. And DockKit's DockAccessory.TrackingStates is iterated with `for await`
// through AsyncSequence and AsyncIteratorProtocol, whose async next() resumes with nil.
import AppIntents
import DockKit
import Foundation
import MetricKit
import RealityKit
import SwiftUI
import UIKit
import Vision
import WidgetKit

typealias Direction = AttributedString.WritingDirection
typealias Sides = HorizontalDirection.Set
typealias JointName = HumanBodyPoseObservation.JointName

func equal<T: Equatable>(_ a: T, _ b: T) -> Bool { a == b }
func hashed<T: Hashable>(_ a: T) -> Int { a.hashValue }
func cases<T: CaseIterable>(_: T.Type) -> Int { T.allCases.count }
func encoded<T: Encodable>(_ a: T) -> String {
	do { return String(decoding: try JSONEncoder().encode([a]), as: UTF8.self) }
	catch { return "threw" }
}
func decoded<T: Decodable>(_: T.Type, _ json: String) -> [T]? {
	try? JSONDecoder().decode([T].self, from: Data(json.utf8))
}
func algebra<T: OptionSet>(_: T.Type) -> String
		where T.RawValue: FixedWidthInteger, T.Element == T, T.ArrayLiteralElement == T {
	var s = T(rawValue: 5)
	let u = s.union(T(rawValue: 3)).rawValue
	let i = s.intersection(T(rawValue: 3)).rawValue
	let x = s.symmetricDifference(T(rawValue: 3)).rawValue
	let inserted = s.insert(T(rawValue: 8)).inserted
	let has = s.contains(T(rawValue: 8))
	let removed = s.remove(T(rawValue: 1)).map { "\($0.rawValue)" } ?? "nil"
	let literal: T = [T(rawValue: 1), T(rawValue: 2)]
	return "\(u) \(i) \(x) \(inserted) \(has) \(removed) \(s.rawValue) \(literal.rawValue) " +
	       "\(T().isEmpty)"
}
func raw<T: RawRepresentable>(_ t: T) -> T.RawValue { t.rawValue }
func made<T: RawRepresentable>(_: T.Type, _ r: T.RawValue) -> T? { T(rawValue: r) }
func mirrored<T: CustomReflectable>(_ t: T) -> Mirror { t.customMirror }

// The app's own kind of format style, which forms only over one whose FormatInput is Date and
// FormatOutput String.
struct LaterOnly<F: FormatStyle>: FormatStyle where F.FormatInput == Date, F.FormatOutput == String {
	let base: F
	func format(_ value: Date) -> String { "later: " + base.format(value) }
}
struct Holder { var style: LaterOnly<Date.AnchoredRelativeFormatStyle> }
func formatted<F: FormatStyle>(_ f: F, _ d: Date) -> String
		where F.FormatInput == Date, F.FormatOutput == String { f.format(d) }
struct DiscreteOnly<F: DiscreteFormatStyle>: DiscreteFormatStyle
		where F.FormatInput == Date, F.FormatOutput == String {
	let base: F
	func format(_ value: Date) -> String { "discrete: " + base.format(value) }
	func discreteInput(before input: Date) -> Date? { base.discreteInput(before: input) }
	func discreteInput(after input: Date) -> Date? { base.discreteInput(after: input) }
}
struct DiscreteHolder { var style: DiscreteOnly<Date.AnchoredRelativeFormatStyle> }
func discreteFormatted<F: DiscreteFormatStyle>(_ f: F) -> String
		where F.FormatInput == Date, F.FormatOutput == String {
	DiscreteOnly(base: f).format(Date())
}
func discreteCheck() -> String {
	let style = Date.AnchoredRelativeFormatStyle(anchor: Date())
	// No storage, as the stand-in has none: the size the holder's metadata says, which it has only
	// once its field's type forms.
	let holder = unsafeBitCast((), to: DiscreteHolder.self)
	// By its mangled name through swift_getTypeByMangledNameInContext, as the Claude app's
	// LaterOnlyFormatStyle<Date.AnchoredRelativeFormatStyle> is formed: the lookup the shim
	// reports, each requirement with it, where it finds no type.
	let size = MemoryLayout<DiscreteOnly<Date.AnchoredRelativeFormatStyle>>.size
	guard let field = Mirror(reflecting: holder).children.first?.value,
	      let base = Mirror(reflecting: field).children.first?.value else { return "no field" }
	let cast = base as? any DiscreteFormatStyle<Date, String>
	let through = cast.map { "\"\(discreteFormatted($0))\"" } ?? "nil"
	return "\(type(of: field)) \(size) \((style as Any) is any DiscreteFormatStyle) \(through)"
}
func visionName<R: VisionRequest>(_: R) -> String { String(describing: R.self) }
func resultName<R: VisionRequest>(_: R.Type) -> String { String(describing: R.Result.self) }
struct ResultBox<R: VisionRequest> { var results: [R.Result] }
// Made in generic code, so its [R.Result] is the one the table says: written where the probe knows
// R, the compiler would spell out the Result the SDK says, [RecognizedTextObservation], whose
// descriptor nothing in the probe measures a stand-in of.
func emptyBox<R: VisionRequest>(_: R.Type) -> ResultBox<R> { ResultBox(results: []) }
func described<R: VisionRequest>(_ r: R) -> String { "\"\(r.description)\" \(r == r)" }
func writtenCheck() -> String {
	let request = RecognizeTextRequest()
	let cast = (request as Any) as? any VisionRequest
	let box = emptyBox(RecognizeTextRequest.self)
	let field = Mirror(reflecting: box).children.first.map { "\(type(of: $0.value))" } ?? "none"
	// Through the base protocols' words, CustomStringConvertible's and Hashable's Equatable's.
	return "\(cast != nil) \(visionName(request)) \(resultName(RecognizeTextRequest.self)) " +
	       "\(field) \(described(request))"
}
// A protocol 17.0 lacks that refines nothing, which the layer writes: written class-bound, as it
// once was, a struct's dynamic cast to it failed, and an existential of it was one word.
func unboundCheck() -> String {
	let sizing: FormPresentationSizing = .form
	let value = sizing as Any
	let cast = value as? any PresentationSizing
	let list: [any PresentationSizing] = [sizing, sizing]
	return "\(cast != nil) \(value is any PresentationSizing) \(list.count) " +
	       "\(MemoryLayout<any PresentationSizing>.size)"
}
func elementAt<C: Collection>(_ c: C, _ i: C.Index) -> C.Element { c[i] }
func indicesOf<C: Collection>(_ c: C) -> String { "\(C.Indices.self) \(c.indices.count)" }
func sliceCount<C: Collection>(_ c: C) -> Int { c[c.startIndex..<c.endIndex].count }
func collectionCheck() -> String {
	let sections = unsafeBitCast((), to: SectionCollection.self)
	// Called directly once, so the gap has the members its Index is read off.
	let start = sections.startIndex, end = sections.endIndex
	var direct = 0
	for _ in sections { direct += 1 }
	// Generic code reads an element through the subscript's read coroutine; the collection is
	// empty, so this is the one read no loop over it makes.
	let element = elementAt(sections, sections.startIndex)
	return "\(start) \(end) \(direct) \(countAll(sections)) \(type(of: element)) " +
	       "\(indicesOf(sections)) \(sliceCount(sections)) \(sections.first == nil)"
}
func firstElement<S: AsyncSequence>(_ s: S) async throws -> S.Element? {
	var it = s.makeAsyncIterator()
	return try await it.next()
}
func countAsync<S: AsyncSequence>(_ s: S) async throws -> Int {
	var n = 0
	for try await _ in s { n += 1 }
	return n
}
func asyncCheck() -> String {
	let states = unsafeBitCast((), to: DockAccessory.TrackingStates.self)
	var line = "no answer"
	let done = DispatchSemaphore(value: 0)
	Task {
		// Called directly once, so the gap has the member its Element is read off.
		var it = states.makeAsyncIterator()
		var direct = "threw", first = "threw", count = "threw"
		do { direct = try await it.next() == nil ? "nil" : "a value" } catch {}
		do { first = try await firstElement(states) == nil ? "nil" : "a value" } catch {}
		do { count = "\(try await countAsync(states))" } catch {}
		line = "\(direct) \(first) \(count)"
		done.signal()
	}
	done.wait()
	return line
}
func nextIsNil<I: IteratorProtocol>(_ i: inout I) -> Bool {
	if case .none = i.next() { return true }
	return false
}
func countAll<S: Sequence>(_ s: S) -> Int {
	var n = 0
	for _ in s { n += 1 }
	return n
}
func countJoints<S: Sequence>(_ s: S) -> Int where S.Element == IKRig.Joint {
	var n = 0
	for _ in s { n += 1 }
	return n
}
func defaultOf<K: EnvironmentKey>(_: K.Type) -> K.Value { K.defaultValue }
func valueType<K: EnvironmentKey>(_: K.Type) -> Any.Type { K.Value.self }
func keyCheck() -> String {
	let direct: Set<WidgetKit.ActivityFamily> = SupportedActivityFamiliesEnvironmentKey.defaultValue
	let value: Set<WidgetKit.ActivityFamily> = defaultOf(SupportedActivityFamiliesEnvironmentKey.self)
	let named: String = String(describing: valueType(SupportedActivityFamiliesEnvironmentKey.self))
	let count: Int = value.count, empty: Bool = value.first == nil, directCount: Int = direct.count
	return String(count) + " " + String(empty) + " " + String(directCount) + " " + named
}

@main
struct RecordProbe {
	static func main() {
		let l = Direction.leftToRight, r = Direction.rightToLeft
		for check in CommandLine.arguments.dropFirst() {
			let line: String
			switch check {
			case "equatable":
				line = "\(equal(l, l)) \(equal(l, r)) \(equal(r, r))"
			case "hashable":
				let set: Set = [l, r, l, r]
				line = "\(set.count) \(hashed(l) == hashed(l)) \(set.contains(r))"
			case "caseiterable":
				line = "\(cases(Direction.self))"
			case "codable":
				// Compared through Equatable's table: written as `$0 == l`, the call is to the
				// enum's own == function, which is not a record.
				let back = decoded(Direction.self, "[1, 0]")
				line = "\(encoded(r)) " +
				       "\(back.map { "\($0.count) \($0.allSatisfy { equal($0, l) })" } ?? "nil")"
			case "optionset":
				// Called directly once, so the gap names the raw value's type: without it the
				// layer refuses the conformance, as it does an app that imports none.
				_ = Sides(rawValue: 0)
				line = algebra(Sides.self)
			case "optionset-empty":
				_ = IntentModes(rawValue: 0)
				line = algebra(IntentModes.self)
			case "rawvalue":
				// A String of its own storage, which init?(rawValue:) takes and has to release.
				let j = unsafeBitCast((), to: JointName.self)
				let long = String(repeating: "neck", count: 10)
				line = "\"\(raw(j))\" \(made(JointName.self, long) == nil) \(j.rawValue.count) " +
				       "\(long.count)"
			case "mirror":
				let t = unsafeBitCast((), to: UIShadowProperties.self)
				let m = Mirror(reflecting: t), own = mirrored(t)
				line = "\(m.subjectType) \(m.children.count) \(m.displayStyle == nil) " +
				       "\(own.subjectType == UIShadowProperties.self)"
			case "formatstyle":
				let style = Date.AnchoredRelativeFormatStyle(anchor: Date())
				let direct = style.format(Date())
				let holder = Holder(style: LaterOnly(base: style))
				let field = Mirror(reflecting: holder).children.first.map { "\(type(of: $0.value))" }
				line = "\(field ?? "none") \"\(formatted(style, Date()))\" " +
				       "\"\(holder.style.format(Date()))\" \"\(direct)\""
			case "iterator":
				let joints = unsafeBitCast((), to: IKRig.JointCollection.self)
				var it = joints.makeIterator()
				var direct = false
				if case .none = it.next() { direct = true }
				var again = joints.makeIterator()
				line = "\(nextIsNil(&again)) \(countAll(joints)) \(countJoints(joints)) \(direct)"
			case "key":
				line = keyCheck()
			case "discrete":
				line = discreteCheck()
			case "written":
				line = writtenCheck()
			case "unbound":
				line = unboundCheck()
			case "collection":
				line = collectionCheck()
			case "async":
				line = asyncCheck()
			case "class":
				let none: MetricManager? = nil
				let object: AnyObject = NSObject()
				let managers: [MetricManager] = []
				line = "\(String(reflecting: MetricManager.self)) \(type(of: none)) " +
				       "\(object is MetricManager) \(managers.count) " +
				       "\(ObjectIdentifier(MetricManager.self) == ObjectIdentifier(MetricManager.self))"
			default:
				line = "no such check"
			}
			print("\(check): \(line)")
		}
	}
}

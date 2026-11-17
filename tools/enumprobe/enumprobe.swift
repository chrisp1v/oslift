// Makes a case of an enum this OS does not have, the way an app built against the newer SDK makes
// one, and uses it: compares it, switches over it, puts it in an Optional and an array, prints it,
// and reads its tag through its value witnesses -- one check per use. The layer answers the type
// with a stand-in (shim/ondevice/mklayer_standin.c), whose value witnesses are the pack's enum
// table (shim/forwards/standin_enum.c). Each check prints one line, "<check>: <what the caller
// saw>", which tools/enumprobe/run.py compares with what it should be.
//
//   enumprobe <check>
//
// Built at a 17.0 deployment target with availability checking off, so nothing here asks whether
// the OS has the type. ActivityKit's ActivityStyle is iOS 18's: 17.0 has ActivityKit, and neither
// the type nor its cases.
import ActivityKit

func say(_ check: String, _ what: String) {
	print("\(check): \(what)")
}

// Out of line, so each case is made where an app's code would make it: its tag loaded from its WC
// symbol and injected through the type's value witnesses.
@inline(never) func standard() -> ActivityStyle { .standard }
@inline(never) func transient() -> ActivityStyle { .transient }

// Which branch a switch takes: getEnumTag against each case's tag. A copy listing the cases the
// other way round was the same function -- swiftc merged the two -- which tests .transient's tag
// and then .standard's, the later test winning: .standard, declared first, in either order.
@inline(never) func branch(_ style: ActivityStyle) -> String {
	switch style {
	case .standard: return "standard"
	case .transient: return "transient"
	@unknown default: return "unknown"
	}
}

// Through Equatable's witness table, as generic code compares: the conformance the layer writes.
@inline(never) func same<T: Equatable>(_ a: T, _ b: T) -> Bool {
	a == b
}

@inline(never) func isStandard(_ style: ActivityStyle) -> Bool {
	if case .standard = style { return true }
	return false
}

// The value witnesses as the runtime reads them out of the metadata: whether they have the enum
// witnesses, and what getEnumTag, at 0x58, says of a value.
func tag(of value: ActivityStyle) -> String {
	typealias GetEnumTag = @convention(c) (UnsafeRawPointer, UnsafeRawPointer) -> UInt32
	let metadata = unsafeBitCast(ActivityStyle.self as Any.Type, to: UnsafeRawPointer.self)
	let witnesses = metadata.load(fromByteOffset: -8, as: UnsafeRawPointer.self)
	let flags = witnesses.load(fromByteOffset: 0x50, as: UInt32.self)
	if flags & 0x200000 == 0 { return "no enum witnesses" }
	let getEnumTag = unsafeBitCast(witnesses.load(fromByteOffset: 0x58, as: UnsafeRawPointer.self),
	                               to: GetEnumTag.self)
	var copy = value
	return String(withUnsafePointer(to: &copy) { getEnumTag(UnsafeRawPointer($0), metadata) })
}

@main
struct EnumProbe {
	static func main() {
		let check = CommandLine.arguments.dropFirst().first ?? ""
		switch check {
		case "make":
			let style = standard()
			say(check, "made \(type(of: style))")
		case "compare":
			// Every case is the stand-in's one: any two values are equal, and match any case. Not
			// ActivityStyle's own ==, which swiftc calls by its symbol and the layer answers with a
			// stub of false.
			say(check,"\(same(standard(), standard())) \(same(standard(), transient())) " +
			    "\(isStandard(standard())) \(isStandard(transient()))")
		case "switch":
			say(check, "\(branch(standard())) \(branch(transient()))")
		case "optional":
			var style: ActivityStyle? = standard()
			let some = style != nil
			style = nil
			let none = style == nil
			style = transient()
			let unwrapped = style.map(branch) ?? "nil"
			say(check, "\(some) \(none) \(unwrapped)")
		case "array":
			let styles = [standard(), transient(), standard()]
			say(check, "\(styles.count) \(styles.filter(isStandard).count) " +
			    "\(MemoryLayout<ActivityStyle>.size) \(MemoryLayout<ActivityStyle>.stride)")
		case "describe":
			say(check, "\(standard())")
		case "tag":
			say(check, "\(tag(of: standard())) \(tag(of: transient()))")
		default:
			say("usage", "enumprobe <check>")
		}
	}
}

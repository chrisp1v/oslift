// Forms the Claude app's QueryPackCursor<AnthropicTagged<Message, String>, StoredStopPayload?>
// the ways an app does, and prints one line per check: what came back.
//
//   packprobe <check> [<check> ...]
//
// The conformance of AnthropicTagged to QueryRepresentable is declared here, in a module that is
// neither the type's (PackTypes) nor the protocol's (PackLib): a retroactive conformance, which
// swiftc spells into every name of a generic type whose requirement it meets. Swift 6 spells a
// parameter pack's conformances as a pack conformance (`HX`), which no runtime before 6.0 reads,
// and each name holding one fails whole on such a runtime: the type is never formed.
//
//   names    every name in this image's __swift5_typeref that refers to QueryPackCursor,
//            QueryValueCursor or QueryPack first, looked up by itself as the app's code looks one
//            up (swift_getTypeByMangledNameInContext): how many hold HX or HO, and what each
//            resolves to
//   pack     a QueryPackCursor made with its arguments spelled out, so its metadata comes from a
//            mangled name, and its element read through the generic superclass
//   generic  the same type formed by generic code over the pack, through the metadata accessor
//   value    QueryValueCursor over AnthropicTagged: a retroactive conformance that is not a
//            pack's, which every supported runtime reads
//   field    a struct whose field is a QueryPack over the same pack, resolved by a Mirror: the
//            runtime's own lookup of the field's name, which no interposition sees
//   opaque   QueryValueCursor over AnthropicTagged<Message, some QueryBindable>, PackTypes'
//            opaque type: its name spells the opaque type's conformance with HO, which no runtime
//            before 6.2 reads
//   unmet    two names no runtime forms, built here: QueryPackCursor over a pack of Int, which is
//            no QueryRepresentable, and QueryValueCursor over () -> Int, a function type the
//            pack's reader stops at -- nil on every runtime, and with the pack each failure said
//            with why
//
// Built at a 17.0 deployment target with the 27.0 SDK, and for macOS from the same source, whose
// runtime is the newer one.
import Darwin
import MachO
import PackLib
import PackTypes

extension AnthropicTagged: @retroactive QueryRepresentable where Value: QueryBindable {
	public var queryOutput: Value.QueryOutput { value.queryOutput }
	public init(queryOutput: Value.QueryOutput) { self.init(Value(queryOutput: queryOutput)) }
}

typealias Tagged = AnthropicTagged<Message, String>

struct Holder {
	var pack: QueryPack<Tagged, StoredStopPayload?>
}

// The runtime's entry point, as an app's code calls it: its four arguments and its result are in
// the registers a C call uses.
typealias Lookup = @convention(c) (UnsafePointer<UInt8>, UInt, UnsafeRawPointer?,
                                   UnsafeRawPointer?) -> UnsafeRawPointer?
let lookup = unsafeBitCast(dlsym(UnsafeMutableRawPointer(bitPattern: -2),
                                 "swift_getTypeByMangledNameInContext"), to: Lookup.self)

// A symbolic reference: a marker, then a 32-bit offset from the offset's own place; an absolute
// one a marker and a pointer.
let symbolic: ClosedRange<UInt8> = 0x01...0x17
let absolute: ClosedRange<UInt8> = 0x18...0x1F

func typerefNames() -> [UnsafeBufferPointer<UInt8>] {
	var size = 0
	let header = UnsafeRawPointer(#dsohandle).assumingMemoryBound(to: mach_header_64.self)
	guard let section = getsectiondata(header, "__TEXT", "__swift5_typeref", &size) else {
		return []
	}
	var names: [UnsafeBufferPointer<UInt8>] = []
	var i = 0
	while i < size {
		if section[i] == 0 {
			i += 1
			continue
		}
		let start = i
		while i < size, section[i] != 0 {
			i += symbolic.contains(section[i]) ? 5 : absolute.contains(section[i]) ? 9 : 1
		}
		names.append(UnsafeBufferPointer(start: section + start, count: i - start))
	}
	return names
}

// The descriptor a name's leading context reference leads to.
func leadingDescriptor(_ name: UnsafeBufferPointer<UInt8>) -> UnsafeRawPointer? {
	guard name.count >= 5, name[0] == 0x01 || name[0] == 0x02 else { return nil }
	let field = UnsafeRawPointer(name.baseAddress! + 1)
	let target = field + Int(field.loadUnaligned(as: Int32.self))
	return name[0] == 0x01 ? target : target.load(as: UnsafeRawPointer?.self)
}

// Whether the name holds `HX` or `HO` outside its references.
func holdsNewerConformance(_ name: UnsafeBufferPointer<UInt8>) -> Bool {
	var i = 0
	while i + 1 < name.count {
		if symbolic.contains(name[i]) || absolute.contains(name[i]) {
			i += symbolic.contains(name[i]) ? 5 : 9
			continue
		}
		if name[i] == UInt8(ascii: "H"),
		   name[i + 1] == UInt8(ascii: "X") || name[i + 1] == UInt8(ascii: "O") {
			return true
		}
		i += 1
	}
	return false
}

func names() -> String {
	let image = dlopen(nil, RTLD_NOW)
	let symbols = ["$s7PackLib05QueryA6CursorCMn", "$s7PackLib16QueryValueCursorCMn",
	               "$s7PackLib05QueryA0VMn"]
	let descriptors = symbols.compactMap { dlsym(image, $0) }
	guard descriptors.count == 3 else { return "no descriptors" }
	var lines: [String] = []
	var count = 0
	for name in typerefNames() {
		guard let d = leadingDescriptor(name),
		      descriptors.contains(UnsafeMutableRawPointer(mutating: d)) else { continue }
		let newer = holdsNewerConformance(name)
		count += newer ? 1 : 0
		let found = lookup(name.baseAddress!, UInt(name.count), nil, nil)
		let type = found.map { _typeName(unsafeBitCast($0, to: Any.Type.self)) } ?? "nil"
		lines.append("\(newer ? "new " : "")\(type)")
	}
	lines.sort()
	return "\(lines.count) names, \(count) with HX or HO: " + lines.joined(separator: " | ")
}

func describe(_ cursor: QueryCursor<(String, String?)>) -> String {
	let element = cursor.element()
	return "\(_typeName(type(of: cursor))) \(element.map { "\($0.0) \($0.1 ?? "nil")" } ?? "nil")"
}

func pack() -> String {
	let cursor = QueryPackCursor<Tagged, StoredStopPayload?>(
		Tagged("hello"), StoredStopPayload(reason: "end_turn"))
	return describe(cursor)
}

func make<each Value: QueryRepresentable>(_ values: repeat each Value) -> AnyObject {
	QueryPackCursor(repeat each values)
}

func generic() -> String {
	let made = make(Tagged("hello"), StoredStopPayload?.none)
	guard let cursor = made as? QueryCursor<(String, String?)> else {
		return "\(_typeName(type(of: made))) is not a QueryCursor<(String, String?)>"
	}
	return describe(cursor)
}

func value() -> String {
	let cursor = QueryValueCursor<Tagged>(Tagged("hello"))
	return "\(_typeName(type(of: cursor))) \(cursor.element() ?? "nil")"
}

func field() -> String {
	let holder = Holder(pack: QueryPack(Tagged("hello"), StoredStopPayload(reason: "end_turn")))
	guard let child = Mirror(reflecting: holder).children.first else { return "no field" }
	return "\(child.label ?? "?") \(_typeName(type(of: child.value)))"
}

// A name built from a descriptor and text after it: the descriptor through a slot past the
// name's end, as an app's indirect reference reaches one.
func built(_ symbol: String, _ text: String) -> String {
	guard let descriptor = dlsym(dlopen(nil, RTLD_NOW), symbol) else { return "no \(symbol)" }
	let length = 5 + text.utf8.count
	let slot = (length + 1 + 7) & ~7
	let name = UnsafeMutableRawPointer.allocate(byteCount: slot + 8, alignment: 8)
	name.initializeMemory(as: UInt8.self, repeating: 0, count: slot + 8)
	name.storeBytes(of: 0x02, as: UInt8.self)
	name.storeBytes(of: Int32(slot - 1), toByteOffset: 1, as: Int32.self)
	for (i, byte) in text.utf8.enumerated() {
		name.storeBytes(of: byte, toByteOffset: 5 + i, as: UInt8.self)
	}
	name.storeBytes(of: descriptor, toByteOffset: slot, as: UnsafeMutableRawPointer.self)
	let found = lookup(name.assumingMemoryBound(to: UInt8.self), UInt(length), nil, nil)
	return found.map { _typeName(unsafeBitCast($0, to: Any.Type.self)) } ?? "nil"
}

// The opaque type is PackTypes', whose underlying type this module cannot see, so the name says
// it and the conformance the retroactive one leans on.
func opaque() -> String {
	let cursor = QueryValueCursor(AnthropicTagged<Message, _>(opaqueText()))
	return "\(_typeName(type(of: cursor))) \(cursor.element().map { "\($0)" } ?? "nil")"
}

func unmet() -> String {
	"\(built("$s7PackLib05QueryA6CursorCMn", "ySi_QPG")) " +
		"\(built("$s7PackLib16QueryValueCursorCMn", "ySiycG"))"
}

@main
struct PackProbe {
	static func main() {
		setvbuf(stdout, nil, _IOLBF, 0)
		for check in CommandLine.arguments.dropFirst() {
			let line: String
			switch check {
			case "names": line = names()
			case "pack": line = pack()
			case "generic": line = generic()
			case "value": line = value()
			case "field": line = field()
			case "opaque": line = opaque()
			case "unmet": line = unmet()
			default: line = "no such check"
			}
			print("\(check): \(line)")
		}
	}
}

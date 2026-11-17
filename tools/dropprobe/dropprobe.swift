// Calls initialisers this OS has only without a parameter the newer SDK added, or only with one the
// newer SDK lets the app leave out, the way an app built against the newer SDK calls them, and uses
// what comes back: one check per parameter a forwarder leaves out or puts in
// (shim/ondevice/mklayer_drop.c). Each check prints one line, "<check>: <what the caller saw>",
// which tools/dropprobe/run.py compares with what it should be.
//
//   dropprobe <check>
//
// Built at a 17.0 deployment target with availability checking off, so nothing here asks whether
// the OS has the API: every call goes to the layer, as an app's call does once its own availability
// check is behind it -- or in code an app built for a newer OS never guards.
import AppIntents
import CoreSpotlight
import Foundation

func say(_ check: String, _ what: String) {
	print("\(check): \(what)")
}

// A title as the caller reads it back: its key, quoted.
func titled(_ title: LocalizedStringResource) -> String {
	"title \"\(title.key)\""
}

enum ProbeColour: String, AppEnum {
	case red, blue
	static var typeDisplayRepresentation: TypeDisplayRepresentation { "Colour" }
	static var caseDisplayRepresentations: [ProbeColour: DisplayRepresentation] {
		[.red: "Red", .blue: "Blue"]
	}
}

struct ProbeColours: DynamicOptionsProvider {
	func results() async throws -> [ProbeColour] { [.red, .blue] }
}

@main
struct DropProbe {
	static func main() {
		let check = CommandLine.arguments.dropFirst().first ?? ""
		switch check {
		case "indexing-key":
			// iOS 18's @Property(title:indexingKey:): the property 17.0's EntityProperty(title:)
			// makes, its value set and read back.
			let property = EntityProperty<String>(title: "Name", indexingKey: \.displayName)
			property.wrappedValue = "oslift"
			say(check, "\(type(of: property)) \(property.wrappedValue)")
		case "custom-indexing-key":
			// The same with a custom attribute key, which the initialiser owns: given back, it is
			// gone once the caller has let go of it too.
			weak var gone: CSCustomAttributeKey?
			let property: EntityProperty<String> = autoreleasepool {
				let key = CSCustomAttributeKey(keyName: "osliftProbe")!
				gone = key
				return EntityProperty<String>(title: "Name", customIndexingKey: key)
			}
			property.wrappedValue = "oslift"
			say(check, "\(type(of: property)) \(property.wrappedValue) " +
			    (gone == nil ? "released" : "kept"))
		case "title-property":
			// iOS 18's @Property(): 17.0's EntityProperty(title:) with the title iOS 18 gives it.
			let property = EntityProperty<String>()
			property.wrappedValue = "oslift"
			say(check, "\(type(of: property)) \(property.wrappedValue) \(titled(property.title))")
		case "title-parameter":
			// iOS 18's @Parameter(description:default:): the parameter 17.0's initialiser makes
			// with a title in x0 and the rest a register up, its default and value kept.
			let parameter = IntentParameter<String>(description: "Words", default: "default")
			parameter.wrappedValue = "oslift"
			say(check, "\(type(of: parameter)) \(titled(parameter.title)) " +
			    "\(parameter.defaultValue ?? "nil") \(parameter.wrappedValue)")
		case "title-parameter-stack":
			// Eight registers' worth, the last of which the title pushes onto the stack: the
			// range's tag byte stays in x6, the connection behaviour's address goes to the stack.
			let parameter = IntentParameter<Int>(description: "Count", default: 3,
			                                     controlStyle: .stepper, inclusiveRange: (1, 9))
			parameter.wrappedValue = 4
			say(check, "\(type(of: parameter)) \(titled(parameter.title)) " +
			    "\(parameter.defaultValue.map(String.init) ?? "nil") \(parameter.wrappedValue)")
		case "title-parameter-generic":
			// A generic one: the options provider's metadata and witness table, and the enum's
			// AppEnum table, on the stack, a word further down once the title is in.
			let parameter = IntentParameter<ProbeColour>(description: "Colour", default: .blue,
			                                             optionsProvider: ProbeColours())
			parameter.wrappedValue = .red
			say(check, "\(type(of: parameter)) \(titled(parameter.title)) " +
			    "\(parameter.defaultValue?.rawValue ?? "nil") \(parameter.wrappedValue.rawValue)")
		case "title-indexing-key":
			// iOS 18's @Property(indexingKey:): 17.0's EntityProperty(title:), the title put in
			// where the key was.
			let property = EntityProperty<String>(indexingKey: \.displayName)
			property.wrappedValue = "oslift"
			say(check, "\(type(of: property)) \(property.wrappedValue) \(titled(property.title))")
		case "title-custom-indexing-key":
			// The same with a custom key, given back.
			weak var gone: CSCustomAttributeKey?
			let property: EntityProperty<String> = autoreleasepool {
				let key = CSCustomAttributeKey(keyName: "osliftProbe")!
				gone = key
				return EntityProperty<String>(customIndexingKey: key)
			}
			property.wrappedValue = "oslift"
			say(check, "\(type(of: property)) \(property.wrappedValue) \(titled(property.title)) " +
			    (gone == nil ? "released" : "kept"))
		case "title-lifetimes":
			// Each title the forwarder makes is the initialiser's: made a thousand times, every
			// parameter is gone when the caller lets it go, and each title read after the last is
			// still whole -- nothing given back twice.
			var gone = 0
			var titles: [IntentParameter<String>] = []
			for n in 0..<1000 {
				weak var weakParameter: IntentParameter<String>?
				autoreleasepool {
					let parameter = IntentParameter<String>(description: "Words", default: "default")
					weakParameter = parameter
					if n % 100 == 0 { titles.append(parameter) }
				}
				if weakParameter == nil { gone += 1 }
			}
			let read = titles.map { titled($0.title) }
			say(check, "\(gone) gone, \(titles.count) kept, " +
			    (Set(read) == [titled("")] ? "all \(titled(""))" : "\(Set(read))"))
		default:
			say("usage", "dropprobe <check>")
		}
	}
}

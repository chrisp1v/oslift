// iOS 18's members returning `some P` that the layer answers with self on an older OS, called as an
// app built against the 27.0 SDK calls them with no availability check: a type's own member,
// Image.widgetAccentedRenderingMode(_:); members of protocols 17.0 has no descriptor of,
// MatchedTransitionSourceConfiguration's clipShape(_:) and background(_:) and
// ControlWidgetConfiguration's description(_:) and displayName(_:); and View's glassEffectID(_:in:)
// and glassEffectUnion(id:namespace:), whose Self the table had no place for.
// tools/opaqueprobe/run.py builds it against the installed SDK at a 17.0 deployment target and
// runs it on the device with the layer this tree's mklayer writes and the pack inserted.
//
//   opaqueprobe <check>
//
// A view check hosts the modified view and the same view without the modifier, each in a window
// of its own, and prints both sizes: the member answered with self has to draw the view it was
// called on, laid out as that view. A value check calls the member on a value of the probe's own
// type and prints the type of what came back, which has to be that type; and the probe's own type
// is what the opaque result's metadata, through the descriptor the layer wrote, has to give.
import SwiftUI
import UIKit
import WidgetKit

// A window per view, so the hosting view lays out as an app's would; the run loop turns long enough
// for the view's body to be resolved and drawn.
@MainActor func measured<V: View>(_ view: V) -> CGSize {
	let host = UIHostingController(rootView: view)
	let window = UIWindow(frame: CGRect(x: 0, y: 0, width: 390, height: 844))
	window.rootViewController = host
	window.isHidden = false
	host.view.layoutIfNeeded()
	RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.3))
	let size = host.sizeThatFits(in: CGSize(width: 390, height: 844))
	window.isHidden = true
	return size
}

@MainActor func laidOut<A: View, B: View>(_ modified: A, as plain: B) -> String {
	let a = measured(modified), b = measured(plain)
	func n(_ s: CGSize) -> String { String(format: "%gx%g", Double(s.width), Double(s.height)) }
	return "\(n(a)) \(a == b ? "as" : "NOT as") \(n(b))"
}

struct Glass: View {
	@Namespace var space
	var union = false

	var body: some View {
		if union {
			Text("glass").padding().glassEffectUnion(id: "a", namespace: space)
		} else {
			Text("glass").padding().glassEffectID("a", in: space)
		}
	}
}

struct TransitionSource: View {
	@Namespace var space

	var body: some View {
		Text("source").padding()
			.matchedTransitionSource(id: "a", in: space) { configuration in
				configuration.clipShape(RoundedRectangle(cornerRadius: 8)).background(.red)
			}
	}
}

// The configuration SwiftUI hands matchedTransitionSource's closure, which holds nothing and has no
// public initialiser. Made from nothing rather than declared here: a configuration of the probe's
// own would import the protocol's requirement, which an app does not, and the layer then builds no
// conformance of SwiftUI's to it, as it builds none for an app that does.
func emptyConfiguration() -> EmptyMatchedTransitionSourceConfiguration {
	unsafeBitCast((), to: EmptyMatchedTransitionSourceConfiguration.self)
}

// The probe's own control, so the members have a value to be called on that needs nothing of iOS
// 18's.
struct Control: ControlWidgetConfiguration {
	// A return of its own, so the requirement's result builder leaves it as it is.
	var body: Never { return fatalError("never asked for") }
}

let checks: [(String, @MainActor () -> String)] = [
	("widget-accented", {
		let image = Image(systemName: "star.fill")
		let accented = image.widgetAccentedRenderingMode(nil)
		return "\(type(of: accented)) "
		    + laidOut(Image(systemName: "star.fill").widgetAccentedRenderingMode(nil), as: image)
	}),
	("glass-id", { laidOut(Glass(), as: Text("glass").padding()) }),
	("glass-union", { laidOut(Glass(union: true), as: Text("glass").padding()) }),
	("transition-source", { laidOut(TransitionSource(), as: Text("source").padding()) }),
	("configuration", {
		let empty = emptyConfiguration()
		let clipped = empty.clipShape(RoundedRectangle(cornerRadius: 8))
		let filled = empty.background(.red)
		let same = type(of: clipped) == type(of: empty) && type(of: filled) == type(of: empty)
		return "\(type(of: clipped)) \(type(of: filled)), \(same ? "the" : "NOT the") type called on"
	}),
	("control", {
		let described = Control().description("a description")
		let named = Control().displayName("a name")
		return "\(type(of: described)) \(type(of: named))"
	}),
]

@MainActor func run(_ check: String) {
	for (name, body) in checks where check == "all" || check == name {
		print("\(name): \(body())")
	}
}

@main
struct Probe {
	@MainActor static func main() {
		run(CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : "all")
	}
}

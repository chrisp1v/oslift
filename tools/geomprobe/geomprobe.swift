// View.onGeometryChange(for:of:action:), both overloads, onScrollVisibilityChange, and iOS 18's
// scroll observation -- onScrollGeometryChange, both onScrollPhaseChange overloads and the types
// they hand over -- called on an older OS through the pack this tree builds and a layer mklayer
// wrote for this probe: tools/geomprobe/run.py builds it against the installed SDK at a 17.0
// deployment target and runs it on the device with the layer and that pack inserted. Built for Mac
// Catalyst, the same checks run on iOS 27's own implementation (run.py says how).
//
//   geomprobe <check>
//
// The geometry checks host a view 100 points wide that becomes 150 once it has appeared, and print
// the values its action was called with, in order: "<check>: ...". The visibility check hosts a
// scroll view with a view at its top and one at its bottom, scrolls to the bottom once they have
// appeared, and prints each view's calls in order.
//
// The scroll checks host a ScrollView 300x400, away from the window's safe area, over content 2,200
// points tall (100, 2,000, 100), and once it has appeared scroll it to the bottom without animation
// and then back to the top inside withAnimation; "|" in the output is where each scroll starts.
import SwiftUI
import UIKit

enum Calls {
	static var seen: [String] = []
}

struct Growing<Observed: View>: View {
	let observe: (AnyView) -> Observed
	@State private var width: CGFloat = 100

	var body: some View {
		observe(AnyView(Color.red.frame(width: width, height: 20)))
			.onAppear { DispatchQueue.main.asyncAfter(deadline: .now() + 0.2) { width = 150 } }
	}
}

struct TopAndBottom: View {
	var body: some View {
		ScrollViewReader { reader in
			ScrollView {
				VStack(spacing: 0) {
					Color.red.frame(height: 100).id("top")
						.onScrollVisibilityChange(threshold: 0.5) { Calls.seen.append("top \($0)") }
					Color.blue.frame(height: 2000)
					Color.green.frame(height: 100).id("bottom")
						.onScrollVisibilityChange(threshold: 0.5) { Calls.seen.append("bottom \($0)") }
				}
			}
			.onAppear {
				DispatchQueue.main.asyncAfter(deadline: .now() + 0.3) {
					Calls.seen.append("|")
					reader.scrollTo("bottom", anchor: .bottom)
				}
			}
		}
	}
}

// The scroll checks' content: 2,200 points along the axis, its ends marked for scrollTo.
struct Stripes: View {
	var axis: Axis = .vertical

	var body: some View {
		let stack = Group {
			Color.red.frame(width: 100, height: 100).id("top")
			Color.blue.frame(width: axis == .vertical ? 100 : 2000,
			                 height: axis == .vertical ? 2000 : 100)
			Color.green.frame(width: 100, height: 100).id("bottom")
		}
		if axis == .vertical {
			VStack(spacing: 0) { stack }
		} else {
			HStack(spacing: 0) { stack }
		}
	}
}

// `observed` is the scroll view with the modifier under test, 300x400 or, not framed, the window's
// size, its top under the status bar. It is scrolled to the bottom 0.4 s after appearing, then back
// to the top at 0.9 s, inside withAnimation unless `animates` is false.
struct Scrolled<Observed: View>: View {
	let observed: Observed
	var framed = true
	var animates = true

	var body: some View {
		ScrollViewReader { reader in
			observed
				.frame(width: framed ? 300 : nil, height: framed ? 400 : nil)
				.onAppear {
					DispatchQueue.main.asyncAfter(deadline: .now() + 0.4) {
						Calls.seen.append("|")
						reader.scrollTo("bottom", anchor: .bottom)
					}
					DispatchQueue.main.asyncAfter(deadline: .now() + 0.9) {
						Calls.seen.append("|")
						withAnimation(animates ? .linear(duration: 0.3) : nil) {
							reader.scrollTo("top", anchor: .top)
						}
					}
				}
		}
	}
}

func describe(_ g: ScrollGeometry) -> String {
	func n(_ v: CGFloat) -> String { String(format: "%g", Double(v)) }
	let i = g.contentInsets, r = g.visibleRect, b = g.bounds
	return "off \(n(g.contentOffset.x)),\(n(g.contentOffset.y)) "
	    + "size \(n(g.contentSize.width))x\(n(g.contentSize.height)) "
	    + "insets \(n(i.top)),\(n(i.leading)),\(n(i.bottom)),\(n(i.trailing)) "
	    + "container \(n(g.containerSize.width))x\(n(g.containerSize.height)) "
	    + "visible \(n(r.minX)),\(n(r.minY)) \(n(r.width))x\(n(r.height)) "
	    + "bounds \(n(b.minX)),\(n(b.minY)) \(n(b.width))x\(n(b.height))"
}

// Each geometry change's new offset along the axis; the first in full, and each one on which more
// than the offset changed.
func recordingGeometry<V: View>(_ view: V, along axis: Axis = .vertical) -> some View {
	view.onScrollGeometryChange(for: ScrollGeometry.self) { $0 } action: { old, new in
		var moved = old
		moved.contentOffset = new.contentOffset
		if Calls.seen.isEmpty || moved != new {
			Calls.seen.append("[\(describe(new))]")
		} else {
			let offset = axis == .vertical ? new.contentOffset.y : new.contentOffset.x
			Calls.seen.append(String(format: "%g", Double(offset)))
		}
	}
}

// Each phase change, with the offset and velocity its context hands over.
func recordingPhases<V: View>(_ view: V) -> some View {
	view.onScrollPhaseChange { old, new, context in
		let y = String(format: "%g", Double(context.geometry.contentOffset.y))
		let v = context.velocity.map { "\(String(format: "%g,%g", $0.dx, $0.dy))" } ?? "nil"
		Calls.seen.append("\(old)>\(new) at \(y) v \(v)")
	}
}

// The members of the types, from values made here.
func typesCheck() -> String {
	let insets = EdgeInsets(top: 11, leading: 13, bottom: 17, trailing: 19)
	var g = ScrollGeometry(contentOffset: CGPoint(x: 5, y: 7),
	                       contentSize: CGSize(width: 400, height: 2000), contentInsets: insets,
	                       containerSize: CGSize(width: 300, height: 500))
	var out = [describe(g), g.debugDescription]
	let original = g
	g.contentOffset = CGPoint(x: 50, y: 70)
	g.containerSize = CGSize(width: 100, height: 100)
	out.append(describe(g))
	out.append("== \(original == original) \(original == g)")
	let phases: [ScrollPhase] = [.idle, .tracking, .interacting, .decelerating, .animating]
	out.append(phases.map { "\($0.debugDescription) \($0.isScrolling)" }.joined(separator: ", "))
	let indexHashes = phases.enumerated().allSatisfy { $1.hashValue == $0.hashValue }
	out.append("hashes are the index's \(indexHashes)")
	out.append("Set \(Set(phases + phases).count)")
	return out.joined(separator: " | ")
}

// A view in a window of its own, so the hosting view lays out as an app's would; the run loop turns
// long enough for what happens after appearing to land.
@MainActor func host<V: View>(_ view: V, for seconds: TimeInterval = 1) -> String {
	Calls.seen = []
	let host = UIHostingController(rootView: view)
	#if targetEnvironment(macCatalyst)
	// A window lays out and scrolls only in a scene there, whose size is the scene's.
	let window = UIWindow(windowScene: UIApplication.shared.connectedScenes.first as! UIWindowScene)
	#else
	let window = UIWindow(frame: CGRect(x: 0, y: 0, width: 390, height: 844))
	#endif
	window.rootViewController = host
	window.isHidden = false
	host.view.layoutIfNeeded()
	RunLoop.main.run(until: Date(timeIntervalSinceNow: seconds))
	return Calls.seen.joined(separator: " ")
}

let checks: [(String, @MainActor () -> String)] = [
	("one-value", {
		host(Growing { view in
			view.onGeometryChange(for: CGFloat.self) { $0.size.width } action: { new in
				Calls.seen.append("\(new)")
			}
		})
	}),
	("old-new", {
		host(Growing { view in
			view.onGeometryChange(for: CGFloat.self) { $0.size.width } action: { old, new in
				Calls.seen.append("\(old)>\(new)")
			}
		})
	}),
	("scroll-visibility", { host(TopAndBottom()) }),
	("scroll-geometry", {
		host(Scrolled(observed: recordingGeometry(ScrollView { Stripes() })), for: 2)
	}),
	("scroll-transform", {
		host(Scrolled(observed: ScrollView { Stripes() }
			.onScrollGeometryChange(for: Bool.self) { $0.contentOffset.y > 1000 } action: {
				Calls.seen.append("\($0)>\($1)")
			}), for: 2)
	}),
	("scroll-phase", {
		host(Scrolled(observed: recordingPhases(ScrollView { Stripes() })), for: 2)
	}),
	("scroll-phase-pair", {
		host(Scrolled(observed: ScrollView { Stripes() }.onScrollPhaseChange { old, new in
			Calls.seen.append("\(old)>\(new)")
		}), for: 2)
	}),
	("scroll-margins", {
		host(Scrolled(observed: recordingGeometry(
			ScrollView { Stripes() }.contentMargins(.vertical, 30, for: .scrollContent))), for: 2)
	}),
	("scroll-rtl", {
		host(Scrolled(observed: recordingGeometry(
			ScrollView(.horizontal) { Stripes(axis: .horizontal) }
				.contentMargins(.leading, 10, for: .scrollContent)
				.environment(\.layoutDirection, .rightToLeft), along: .horizontal)), for: 2)
	}),
	("scroll-inner", {
		let inner = host(Scrolled(observed: ScrollView {
			recordingPhases(recordingGeometry(Stripes()))
		}), for: 2)
		return inner.replacingOccurrences(of: "|", with: "").trimmingCharacters(in: .whitespaces)
		    .isEmpty ? "no calls" : inner
	}),
	// The scroll view a SwiftUI frame is narrower than: it extends under the status bar.
	("scroll-window", {
		host(Scrolled(observed: recordingGeometry(ScrollView { Stripes() }), framed: false), for: 2)
	}),
	// A List, which this OS draws as a collection view rather than a HostingScrollView. Scrolled
	// without animation: 17.0 cannot animate a collection view's scroll outside an app ("Failed to
	// create work interval", with no lift and no modifier).
	("scroll-list", {
		let rows = ["top"] + (1..<39).map { "row \($0)" } + ["bottom"]
		return host(Scrolled(observed: recordingGeometry(List(rows, id: \.self) { Text($0) }),
		                     animates: false), for: 2)
	}),
	("scroll-first", {
		host(recordingGeometry(VStack {
			ScrollView { Color.red.frame(width: 100, height: 1000) }.frame(height: 200)
			ScrollView { Color.blue.frame(width: 100, height: 3000) }.frame(height: 200)
		}))
	}),
	("scroll-types", { typesCheck() }),
]

@MainActor func run(_ check: String) {
	for (name, body) in checks where check == "all" || check == name {
		print("\(name): \(body())")
	}
}

#if targetEnvironment(macCatalyst)
// On a Mac, UIKit needs an application, a scene and a bundle: run.py's docstring says how to build
// one. The checks run once the scene is up, from a timer rather than a block on the main queue,
// whose blocks -- the checks' own scrolls -- would wait behind it while its run loop turns.
final class ProbeDelegate: NSObject, UIApplicationDelegate {
	func application(_ application: UIApplication,
	                 configurationForConnecting session: UISceneSession,
	                 options: UIScene.ConnectionOptions) -> UISceneConfiguration {
		let configuration = UISceneConfiguration(name: nil, sessionRole: session.role)
		configuration.delegateClass = ProbeScene.self
		return configuration
	}
}

final class ProbeScene: NSObject, UIWindowSceneDelegate {
	func scene(_ scene: UIScene, willConnectTo session: UISceneSession,
	           options: UIScene.ConnectionOptions) {
		Timer.scheduledTimer(withTimeInterval: 0.5, repeats: false) { _ in
			MainActor.assumeIsolated {
				run(CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : "all")
			}
			exit(0)
		}
	}
}

@main
struct Probe {
	static func main() {
		UIApplicationMain(CommandLine.argc, CommandLine.unsafeArgv, nil,
		                  NSStringFromClass(ProbeDelegate.self))
	}
}
#else
@main
struct Probe {
	@MainActor static func main() {
		run(CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : "all")
	}
}
#endif

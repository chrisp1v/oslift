// iOS 18's subviews API, called on an older OS through the pack this tree builds and a layer
// mklayer wrote for this probe: tools/subviewsprobe/run.py builds it against the installed SDK at a
// 17.0 deployment target and runs it on the device with the layer and that pack inserted.
//
//   subviewsprobe <check>
//
// Each check prints one line, "<check>: ...", and a check that faults ends the process, which the
// runner reports as that check's result. The content is three Texts in a TupleView; ChatGPT's
// message row is the shape of `foreach-subviews` and `row`. `container-values` and
// `container-select` are the Claude app's drawer: each pane marked with its tab by
// .containerValue, and only the subview whose tab is selected shown.
import SwiftUI
import UIKit

struct Three: View {
	var body: some View {
		Text("one")
		Text("two")
		Text("three")
	}
}

// Where each subview was laid out, in the window, read once layout has run.
enum Frames {
	static var seen: [CGRect] = []

	static func mark<V: View>(_ view: V) -> some View {
		view.background(GeometryReader { g in
			Color.clear.onAppear { seen.append(g.frame(in: .global)) }
		})
	}

	static var summary: String {
		let sorted = seen.sorted { $0.minY < $1.minY }
		let rects = sorted.map { r in
			"(\(Int(r.minX)),\(Int(r.minY)) \(Int(r.width))x\(Int(r.height)))"
		}
		let apart = zip(sorted, sorted.dropFirst()).allSatisfy { $0.maxY <= $1.minY }
		return "\(seen.count) laid out \(rects.joined(separator: " ")), one below another \(apart)"
	}
}

// What the transform was handed, said from inside it.
enum Handed {
	static var said = ""
}

struct Collection: View {
	var body: some View {
		Group(subviews: Three()) { subviews in
			let _ = (Handed.said = "\(type(of: subviews)) count \(subviews.count), "
				+ "\(Set(subviews.map(\.id)).count) distinct ids, "
				+ "element \(type(of: subviews[0])), indices \(subviews.indices)")
			VStack {
				ForEach(subviews) { subview in subview }
			}
		}
	}
}

// ChatGPT's message row: ForEach over the collection, the type its body names.
struct Row: View {
	var body: some View {
		Group(subviews: Three()) { subviews in
			VStack {
				ForEach(subviews) { subview in Frames.mark(subview) }
			}
		}
	}
}

// ChatGPT's other shape: ForEach(subviews:) over the collection Group(subviews:) handed it.
struct ForEachSubviews: View {
	var body: some View {
		Group(subviews: Three()) { subviews in
			VStack {
				ForEach(subviews: subviews) { subview in Frames.mark(subview) }
			}
		}
	}
}

// The slice as a view: a modifier on it is put on each of its subviews.
struct Sliced: View {
	var body: some View {
		Group(subviews: Three()) { subviews in
			VStack {
				Frames.mark(subviews.dropFirst())
			}
		}
	}
}

// Container values as an app declares them: @Entry over a key of the app's own. The tab is optional
// with a nil default, as the Claude app's drawer tab is.
extension ContainerValues {
	@Entry var probeTab: Int? = nil
	@Entry var probeName: String = "none"
}

struct Tagged: View {
	var body: some View {
		Text("one").containerValue(\.probeTab, 1).containerValue(\.probeName, "a")
		Text("two").containerValue(\.probeTab, 2)
		// Under a modifier of its own: the value is still the list item's.
		Text("three").containerValue(\.probeTab, 3).containerValue(\.probeName, "c").padding(4)
	}
}

// What each subview read back, said from inside the transform.
struct ContainerRead: View {
	var body: some View {
		Group(subviews: Tagged()) { subviews in
			let _ = (Handed.said = "tabs \(subviews.map { $0.containerValues.probeTab.map(String.init) ?? "nil" }), "
				+ "names \(subviews.map { $0.containerValues.probeName })")
			VStack {
				ForEach(subviews) { subview in subview }
			}
		}
	}
}

// The drawer: only the pane whose tab is the selected one.
struct ContainerSelect: View {
	var selected: Int
	var body: some View {
		Group(subviews: Tagged()) { subviews in
			VStack {
				ForEach(subviews) { subview in
					if subview.containerValues.probeTab == selected {
						Frames.mark(subview)
					}
				}
			}
		}
	}
}

// Ink in the image, as bands of rows: a row with any opaque pixel is ink, and each run of such rows
// is one line of text.
@MainActor func bands<V: View>(_ view: V) -> String {
	let renderer = ImageRenderer(content: view.frame(width: 200, height: 200))
	renderer.scale = 1
	guard let image = renderer.cgImage else { return "no image" }
	let w = image.width, h = image.height
	var pixels = [UInt8](repeating: 0, count: w * h * 4)
	let space = CGColorSpaceCreateDeviceRGB()
	pixels.withUnsafeMutableBytes { buffer in
		let ctx = CGContext(data: buffer.baseAddress, width: w, height: h, bitsPerComponent: 8,
		                    bytesPerRow: w * 4, space: space,
		                    bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)
		ctx?.draw(image, in: CGRect(x: 0, y: 0, width: w, height: h))
	}
	var count = 0, inked = false
	for y in 0..<h {
		let row = (0..<w).contains { pixels[(y * w + $0) * 4 + 3] > 0 }
		if row && !inked { count += 1 }
		inked = row
	}
	return "\(w)x\(h), \(count) band(s) of ink"
}

// A view in a window of its own, so the hosting view lays out as an app's would; the run loop turns
// once for SwiftUI's update to land.
@MainActor func host<V: View>(_ view: V) -> String {
	Frames.seen = []
	let host = UIHostingController(rootView: view)
	let window = UIWindow(frame: CGRect(x: 0, y: 0, width: 390, height: 844))
	window.rootViewController = host
	window.isHidden = false
	host.view.layoutIfNeeded()
	RunLoop.main.run(until: Date(timeIntervalSinceNow: 1))
	host.view.layoutIfNeeded()
	var views = 0
	func walk(_ v: UIView) {
		views += 1
		v.subviews.forEach(walk)
	}
	walk(window)
	return "\(views) UIViews, \(Frames.summary)"
}

// The Body a view's conformance names, asked of the runtime as SwiftUI asks it.
func body<V: View>(_: V.Type) -> Any.Type {
	V.Body.self
}

@main
struct Probe {
	@MainActor static func main() {
		let check = CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : "all"
		let all = check == "all"
		if all || check == "collection" {
			let ink = bands(Collection())
			print("collection: \(Handed.said); rendered \(ink)")
		}
		if all || check == "typename" {
			// The lookup ChatGPT's message row aborted in: a name with the subviews types in it,
			// by string, so the runtime finds each type by its module and name.
			typealias Each = ForEach<SubviewsCollection, Subview.ID, Subview>
			let name = _mangledTypeName(Each.self) ?? "?"
			let type = _typeByName(name)
			print("typename: \(name) -> \(type.map { String(reflecting: $0) } ?? "nil"), "
			      + "is View \(type.map { $0 is any View.Type } ?? false)")
		}
		if all || check == "row-body" {
			// The same, through this probe's own body type, whose name refers to the types'
			// descriptors symbolically: the path SwiftUI takes to ChatGPT's row.
			let b = body(Row.self)
			print("row-body: \(String(reflecting: b)), is View \(b is any View.Type)")
		}
		if all || check == "row" {
			print("row: \(host(Row()))")
		}
		if all || check == "foreach-subviews" {
			print("foreach-subviews: \(host(ForEachSubviews()))")
		}
		if all || check == "slice" {
			print("slice: \(host(Sliced()))")
		}
		if all || check == "container-values" {
			let ink = bands(ContainerRead())
			print("container-values: \(Handed.said); rendered \(ink)")
		}
		if all || check == "container-select" {
			print("container-select: \(host(ContainerSelect(selected: 2)))")
		}
		if all || check == "unsplit" {
			// A view whose subviews are not a value yet: an empty collection, said once.
			let f = ForEach(subviews: Text("x")) { $0 }
			print("unsplit: \(type(of: f.data)) count \(f.data.count)")
		}
	}
}

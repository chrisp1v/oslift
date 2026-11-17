// Calls the opaque members a layer writes with `self` (mklayer_opaque.c) the way an app does:
// compiled against the SDK that declares them, so every argument goes where swiftc puts it, and the
// member has to read Self's metadata where the Mac's table says it arrives -- a register, or past
// x7 on the stack. The result's type is the layer's opaque type descriptor as the runtime resolves
// it, and its value has to be the view the member was called on; used as a View, its conformance
// is the one the descriptor's accessor hands back.
//
//   xcrun -sdk iphoneos swiftc -target arm64-apple-ios17.0 -parse-as-library \
//       -Xfrontend -disable-availability-checking -Xlinker -flat_namespace \
//       tryopaquemembers.swift -o tryopaquemembers
//   DYLD_INSERT_LIBRARIES=<layer.dylib>:<pack.dylib> tryopaquemembers
//
// Flat, because the members are imported from SwiftUI and Charts, which on 17.0 have none of them:
// a two-level lookup would not reach the layer, which in a lifted app the dyld hook makes it do.
import Charts
import SwiftUI

struct Probe: View, Equatable {
	var a: Int
	var b: String
	var body: some View { EmptyView() }
}

// Whether `result` is `given`: the same type and an equal value.
func same<T: Equatable, R>(_ what: String, _ given: T, _ result: R) -> Bool {
	let ok = R.self == T.self && (result as? T) == given
	print("\(what): \(R.self)\(ok ? "" : " -- NOT the view it was called on")")
	return ok
}

// The result used as what it was declared to be, through the conformance the descriptor gives.
func body<V: View>(of v: V) -> Any.Type { V.Body.self }
func body<C: CustomizableToolbarContent>(of c: C) -> Any.Type { C.Body.self }

@main
struct TryOpaqueMembers {
	static func main() {
		let p = Probe(a: 42, b: "self")
		var ok = true
		ok = same("toolbarItemHidden(_:), Self in x1", p, p.toolbarItemHidden(true)) && ok
		ok = same("labelIconToTitleSpacing(_:), Self in x0, the CGFloat in d0", p,
		          p.labelIconToTitleSpacing(3)) && ok
		ok = same("dismissalConfirmationDialog(_:shouldPresent:actions:message:), Self at sp+8", p,
		          p.dismissalConfirmationDialog(Text("t"), shouldPresent: true,
		                                        actions: { Text("a") }, message: { Text("m") })) && ok
		ok = same("chartZAxisLabel(_:position:alignment:spacing:), Self at sp+16", p,
		          p.chartZAxisLabel(LocalizedStringKey("z"), position: .automatic,
		                            alignment: .center, spacing: 2)) && ok
		let viewBody = body(of: p.toolbarItemHidden(true))
		print("  as a View: Body \(viewBody)")
		ok = ok && viewBody == body(of: p)

		let item = ToolbarItem(id: "i") { Text("i") }
		let hidden = item.hidden(true)
		let sameType = type(of: hidden) == type(of: item)
		print("CustomizableToolbarContent.hidden(_:), Self in x1: \(type(of: hidden))")
		let contentBody = body(of: hidden)
		print("  as CustomizableToolbarContent: Body \(contentBody)")
		ok = ok && sameType && contentBody == body(of: item)
		print(ok ? "=> all right" : "=> WRONG")
		exit(ok ? 0 : 1)
	}
}

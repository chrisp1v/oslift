// The Tab API of the iOS 18 SDK, called on an older OS through a layer mklayer wrote for this
// probe: tools/tabprobe/run.py builds it against the installed SDK at a 17.0 deployment target and
// runs it on the device with the layer and the pack inserted.
//
//   tabprobe <check>
//
// Each check prints one line, "<check>: ...", and a check that faults ends the process, which the
// runner reports as that check's result. The view is Ice Cubes' root view in shape: a TabView over
// a ForEach whose branches are badged Tabs and a sidebar-only TabSection, sidebar-adaptable.
import SwiftUI
import UIKit

enum Item: String, Hashable, Identifiable, CaseIterable {
    case home, search, profile
    var id: String { rawValue }
}

enum Pane: String, Hashable, Identifiable, CaseIterable {
    case tabs, more
    var id: String { rawValue }
}

// Smaller roots than Ice Cubes', to tell which part of it a failure is in: plain tabs, badged
// tabs, and the sidebar section alone.
struct Plain: View {
    @State var selection: Item = .home
    var body: some View {
        TabView(selection: $selection) {
            ForEach(Item.allCases) { item in
                Tab(value: item) { Text(item.rawValue) } label: { Text(item.rawValue) }
            }
        }
    }
}

struct Badged: View {
    @State var selection: Item = .home
    var body: some View {
        TabView(selection: $selection) {
            ForEach(Item.allCases) { item in
                Tab(value: item) { Text(item.rawValue) } label: { Text(item.rawValue) }.badge(2)
            }
        }
    }
}

// Ice Cubes signed out: every tab inside one sidebar-only section, which on an iPhone is the tab
// bar's whole content. Titled with a String, as Ice Cubes' sections are; a literal would take the
// LocalizedStringKey initialiser.
struct SignedOut: View {
    @State var selection: Item = .home
    let title = String("")
    var body: some View {
        TabView(selection: $selection) {
            ForEach([Pane.more]) { _ in
                TabSection(title) {
                    ForEach(Item.allCases) { item in tab(item) }
                }
                .tabPlacement(.sidebarOnly)
            }
        }
        .tabViewStyle(.sidebarAdaptable)
    }

    // Split out for the type checker, as Root's are.
    func tab(_ item: Item) -> some TabContent<Item> {
        Tab(value: item, role: item == .search ? .search : nil) {
            Text("more \(item.rawValue)")
        } label: {
            Text(item.rawValue)
        }
        .tabPlacement(.pinned)
        .badge(item == .home ? 3 : 0)
    }
}

struct Sectioned: View {
    @State var selection: Item = .home
    var body: some View {
        TabView(selection: $selection) {
            TabSection("More") {
                ForEach(Item.allCases) { item in
                    Tab(value: item) { Text(item.rawValue) } label: { Text(item.rawValue) }
                }
            }
            .tabPlacement(.sidebarOnly)
        }
    }
}

// What a TabContent's conformance answers, read through the protocol as SwiftUI reads it.
func associated<T: TabContent>(_ t: T) -> String {
    "TabValue \(T.TabValue.self), _IdentifiedView \(T._IdentifiedView.self), Body \(T.Body.self)"
}

// A view in a window of its own, so the hosting view lays out and renders as an app's would; the
// run loop turns once for SwiftUI's update to land. The tab bar's items, title/badge each.
@MainActor func host<V: View>(_ name: String, _ view: V) {
    let host = UIHostingController(rootView: view)
    let window = UIWindow(frame: CGRect(x: 0, y: 0, width: 390, height: 844))
    window.rootViewController = host
    window.isHidden = false
    host.view.layoutIfNeeded()
    RunLoop.main.run(until: Date(timeIntervalSinceNow: 1))
    host.view.layoutIfNeeded()
    var views = 0
    var items: [String] = []
    func walk(_ v: UIView) {
        views += 1
        if let bar = v as? UITabBar {
            items += (bar.items ?? []).map { "\($0.title ?? "-")/\($0.badgeValue ?? "-")" }
        }
        v.subviews.forEach(walk)
    }
    walk(window)
    print("\(name): \(views) views, tab bar items \(items)")
}

@MainActor func render<V: View>(_ name: String, _ view: V) {
    let image = ImageRenderer(content: view.frame(width: 390, height: 844)).uiImage
    print("\(name): \(image.map { "\(Int($0.size.width))x\(Int($0.size.height))" } ?? "no image")")
}

// Mirror reads a value through the OS's own reflection metadata, so it shows which fields the
// layer wrote and with what.
func fields(_ value: Any) -> String {
    let m = Mirror(reflecting: value)
    return m.children.map { "\($0.label ?? "?")=\(String(describing: $0.value).prefix(48))" }
        .joined(separator: ", ")
}

struct Root: View {
    var styled = true
    @State var selection: Item = .home
    var body: some View {
        if styled { tabs.tabViewStyle(.sidebarAdaptable) } else { tabs }
    }

    var tabs: some View {
        TabView(selection: $selection) {
            ForEach(Pane.allCases) { pane in
                if pane == .tabs {
                    ForEach(Item.allCases) { item in tab(item) }
                } else {
                    TabSection("More") {
                        ForEach(Item.allCases) { item in sidebarTab(item) }
                    }
                    .tabPlacement(.sidebarOnly)
                }
            }
        }
    }

    // Split out for the type checker, which gives up on the whole body in one expression.
    func tab(_ item: Item) -> some TabContent<Item> {
        Tab(value: item) {
            Text("content \(item.rawValue)")
        } label: {
            Label(item.rawValue, systemImage: "house")
        }
        .badge(item == .home ? 3 : 0)
    }

    func sidebarTab(_ item: Item) -> some TabContent<Item> {
        Tab(value: item, role: item == .search ? .search : nil) {
            Text("more \(item.rawValue)")
        } label: {
            Text(item.rawValue)
        }
        .tabPlacement(.pinned)
    }
}

@main
struct Probe {
    static func main() {
        let check = CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : "all"
        let all = check == "all"
        if all || check == "tab" {
            let t = Tab(value: Item.search) { Text("c") } label: { Text("l") }
            print("tab: \(type(of: t)): \(fields(t))")
        }
        if all || check == "role" {
            let t = Tab(value: Item.profile, role: .search) { Text("c") } label: { Text("l") }
            print("role: \(type(of: t)): \(fields(t))")
        }
        if all || check == "badge" {
            let t = Tab(value: Item.home) { Text("c") } label: { Text("l") }.badge(7)
            print("badge: \(type(of: t)): \(fields(t))")
        }
        if all || check == "placement" {
            let s = TabSection("s") {
                Tab(value: Item.home) { Text("c") } label: { Text("l") }
            }.tabPlacement(.sidebarOnly)
            print("placement: \(type(of: s))")
        }
        if all || check == "label" {
            let t = Tab("Home", systemImage: "house", value: Item.home) { Text("c") }
            print("label: \(type(of: t)): \(fields(t))")
        }
        if all || check == "role-label" {
            // A title that is not a literal takes the StringProtocol initialiser, whose role:
            // overload 17.0 has without the role.
            let title = String("Search")
            let t = Tab(title, systemImage: "magnifyingglass", value: Item.search, role: .search) {
                Text("c")
            }
            print("role-label: \(type(of: t)): \(fields(t))")
        }
        if all || check == "style" {
            let v = Text("x").tabViewStyle(.sidebarAdaptable)
            print("style: \(type(of: v))")
        }
        if all || check == "host" { host(check, Root()) }
        if all || check == "host-signedout" { host(check, SignedOut()) }
        if check == "plain" {
            // The same renderer over a view with nothing new in it: whether this process can render
            // at all, apart from anything the layer answers.
            let renderer = ImageRenderer(content: Text("plain").frame(width: 100, height: 40))
            let image = renderer.uiImage
            print("plain: \(image.map { "\(Int($0.size.width))x\(Int($0.size.height))" } ?? "no image")")
        }
        if all || check == "section" {
            let title = String("s")
            let s = TabSection(title) {
                ForEach(Item.allCases) { item in
                    Tab(value: item) { Text("c") } label: { Text("l") }
                }
            }
            print("section: \(type(of: s)): \(fields(s)); \(associated(s)); is TabContent \((s as Any) is any TabContent)")
        }
        if check == "render-plain" { render(check, Plain()) }
        if check == "render-styled" { render(check, Plain().tabViewStyle(.sidebarAdaptable)) }
        if check == "render-unstyled" { render(check, Root(styled: false)) }
        if check == "render-badged" { render(check, Badged()) }
        if check == "render-sectioned" { render(check, Sectioned()) }
        if all || check == "render" {
            // The view graph evaluated without a window: every body down to the tab bar, which is
            // a UIKit view the renderer draws as a placeholder.
            let renderer = ImageRenderer(content: Root().frame(width: 390, height: 844))
            let image = renderer.uiImage
            print("render: \(image.map { "\(Int($0.size.width))x\(Int($0.size.height))" } ?? "no image")")
        }
    }
}

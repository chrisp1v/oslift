// WindowGroup(id:title:lazyContent:) is a newer SDK's way to declare an app's window, and nothing
// guards it: ChatGPT 1.2026.293 calls it from its App's body. A WindowGroup comes back through the
// result buffer, which a stub never writes, so SwiftUI would retain whatever the buffer held -- a
// SIGSEGV in swift_retain under WindowGroup.body.
//
// This OS's own initialisers say the same thing: an identifier, a title, the content. So the
// newer one is answered with them, lazyContent handed over as their content -- which they may build
// sooner than the newer OS would, which is how every window on this OS is built.
//
// A static function rather than an initialiser, since only a function takes @_silgen_name, and
// the two are called alike: the metatype in self, the WindowGroup returned through x8.
// OSLIFT_PROVIDES: _$s7SwiftUI11WindowGroupV2id5title11lazyContentACyxGSSSg_AA4TextVSgxyctcfC
import SwiftUI

extension WindowGroup {
	@_silgen_name("$s7SwiftUI11WindowGroupV2id5title11lazyContentACyxGSSSg_AA4TextVSgxyctcfC")
	public static func osliftLazyWindowGroup(id: String?, title: Text?,
	                                         lazyContent: @escaping () -> Content)
	    -> WindowGroup<Content> {
		// The identifier initialisers are iOS 16; the pack is built for 15.0, which has only these.
		guard #available(iOS 16.0, *) else {
			return title.map { WindowGroup($0, content: lazyContent) }
			    ?? WindowGroup(content: lazyContent)
		}
		switch (id, title) {
		case let (id?, title?):
			return WindowGroup(title, id: id, content: lazyContent)
		case let (id?, nil):
			return WindowGroup(id: id, content: lazyContent)
		case let (nil, title?):
			return WindowGroup(title, content: lazyContent)
		case (nil, nil):
			return WindowGroup(content: lazyContent)
		}
	}
}

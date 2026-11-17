// AppShortcutsBuilder's result-builder methods, in the shapes the newer SDK declares them.
//
// These are not a degraded stand-in for anything: a result builder's buildBlock collects what it is
// handed and buildExpression wraps one value, so the bodies here are what the originals do. This OS
// has AppShortcutsBuilder, just not these two overloads, and the app was compiled against them.
//
// A stub cannot answer for either. Both return an array by value, so the caller reads a buffer the
// stub never filled and holds a count and a buffer pointer that were never written -- and these run
// when the system collects the app's shortcuts, not behind an availability check.
// OSLIFT_PROVIDES: _$s10AppIntents0A16ShortcutsBuilderO10buildBlockySayAA0A8ShortcutVGAGd_tFZ
// OSLIFT_PROVIDES: _$s10AppIntents0A16ShortcutsBuilderO15buildExpressionySayAA0A8ShortcutVGAFFZ
import AppIntents

// AppIntents is iOS 16 and the pack is built for 15.0, which has no such framework. Marked, the
// references are weak and so is the load command the linker writes, so 15.0 loads the pack; these
// two cannot work there, having no AppShortcut type to build, and need not stop the rest.
@available(iOS 16.0, *)
extension AppShortcutsBuilder {
	@_silgen_name("$s10AppIntents0A16ShortcutsBuilderO10buildBlockySayAA0A8ShortcutVGAGd_tFZ")
	public static func osliftBuildBlock(_ segments: [AppShortcut]...) -> [AppShortcut] {
		segments.flatMap { $0 }
	}

	@_silgen_name("$s10AppIntents0A16ShortcutsBuilderO15buildExpressionySayAA0A8ShortcutVGAFFZ")
	public static func osliftBuildExpression(_ shortcut: AppShortcut) -> [AppShortcut] {
		[shortcut]
	}
}

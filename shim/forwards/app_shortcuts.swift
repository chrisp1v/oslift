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
// OSLIFT_PROVIDES: _$s10AppIntents0A8ShortcutV6intent7phrases10shortTitle15systemImageNameACx_SayAA0aC6PhraseVyxGG10Foundation23LocalizedStringResourceVSSYttcAA0A6IntentRzlufC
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

// AppShortcut(intent:phrases:shortTitle:systemImageName:) with both labels non-optional, the overload
// iOS 17 added. 16.x has the same initialiser with the two optional, so this is that one with the
// values passed on: the same shortcut. As a stub it left the AppShortcut uninitialised, and the Apple
// Store app (18.0 build) faulted when buildExpression copied it. The older one is called by its
// symbol, because its systemImageName is `_const` and the compiler takes only a literal there. An
// initialiser's arguments are owned, so they are passed on owned. Where the OS has the overload the
// layer re-exports its own.
@available(iOS 16.0, *)
@_silgen_name("$s10AppIntents0A8ShortcutV6intent7phrases10shortTitle15systemImageNameACx_SayAA0aC6PhraseVyxGG10Foundation23LocalizedStringResourceVSgSSSgYttcAA0A6IntentRzlufC")
func osliftAppShortcutWithOptionals<Intent: AppIntent>(
    _ intent: __owned Intent, _ phrases: __owned [AppShortcutPhrase<Intent>],
    _ shortTitle: __owned LocalizedStringResource?, _ systemImageName: __owned String?
) -> AppShortcut

@available(iOS 16.0, *)
extension AppShortcut {
	@_silgen_name("$s10AppIntents0A8ShortcutV6intent7phrases10shortTitle15systemImageNameACx_SayAA0aC6PhraseVyxGG10Foundation23LocalizedStringResourceVSSYttcAA0A6IntentRzlufC")
	public init<Intent: AppIntent>(osliftIntent intent: __owned Intent,
	                               phrases: __owned [AppShortcutPhrase<Intent>],
	                               shortTitle: __owned LocalizedStringResource,
	                               systemImageName: __owned String) {
		self = osliftAppShortcutWithOptionals(intent, phrases, shortTitle, systemImageName)
	}
}

// GlobalActor.assertIsolated(_:file:line:), new in the iOS 17 runtime. In an optimised build --
// every App Store app -- it checks nothing and returns, so that is what it does here, rather than
// going through the layer's stub and its "missing symbol used" line. The arguments are borrowed.
// Where the OS has it the layer re-exports its own.
//
// OSLIFT_PROVIDES: _$ss11GlobalActorPsE14assertIsolated_4file4lineySSyXK_s12StaticStringVSutFZ
extension GlobalActor {
	@_silgen_name("$ss11GlobalActorPsE14assertIsolated_4file4lineySSyXK_s12StaticStringVSutFZ")
	public static func osliftAssertIsolated(_ message: @autoclosure () -> String,
	                                        file: StaticString, line: UInt) {}
}

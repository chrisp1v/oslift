// _RegexFactory.ignoreCapturesInTypedOutput(_:), the Swift 5.9 (iOS 17) runtime entry RegexBuilder's
// inlined code calls to keep a component's captures out of the typed output. Each of its uses in
// the SDK's RegexBuilder is `if #available(iOS 17) { accumulate(left, ignoreCapturesInTypedOutput(
// right)) } else { accumulate(left, right) }`, and an app built for 17 or later has the check folded
// to true. On an older runtime the else branch is the behaviour: the component as it is. So this
// answers with the child's own regex, its output type erased to Substring (Regex's output is a
// phantom parameter; the layout is the same) -- exactly what the else branch accumulates. As a stub
// it returned an uninitialised Regex, and the Claude app faulted releasing it. Where the OS has it
// the layer re-exports its own.
//
// OSLIFT_PROVIDES: _$s17_StringProcessing13_RegexFactoryV27ignoreCapturesInTypedOutputyAA0C0VySsGxAA0C9ComponentRzlF
import _StringProcessing

@available(iOS 16.0, *)
extension _RegexFactory {
	@_silgen_name("$s17_StringProcessing13_RegexFactoryV27ignoreCapturesInTypedOutputyAA0C0VySsGxAA0C9ComponentRzlF")
	public func osliftIgnoreCapturesInTypedOutput<T: RegexComponent>(_ child: T) -> Regex<Substring> {
		unsafeBitCast(child.regex, to: Regex<Substring>.self)
	}
}

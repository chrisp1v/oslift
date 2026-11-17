// iOS 17's animation completions and spring animations: withAnimation(_:completionCriteria:_:
// completion:), Transaction.addAnimationCompletion(criteria:_:), Animation.spring(_ spring:
// blendDuration:) and Animation.interpolatingSpring(_ spring:initialVelocity:). As stubs a
// completion was never called -- an app that leaves its launch screen when the fade-out finishes
// stayed on it (the Claude app) -- and a spring animation was a garbage value.
//
// 16.5's SwiftUI reports no animation's end, so a completion is called on the main queue once the
// animation has had the time SwiftUI's default spring takes to settle (its response, 0.55 s) --
// immediately where there is no animation -- which is when an app waiting on it expects to go on.
// The Spring value (iOS 17) is the layer's stand-in, whose parameters cannot be read here, so a
// spring animation is 16.5's spring with SwiftUI's default response and damping. Where the OS has
// these the layer re-exports its own.
//
// OSLIFT_PROVIDES: _$s7SwiftUI13withAnimation_18completionCriteria_0E0xAA0D0VSg_AA0d10CompletionF0VxyKXEyyctKlF
// OSLIFT_PROVIDES: _$s7SwiftUI11TransactionV22addAnimationCompletion8criteria_yAA0eF8CriteriaV_yyctF
// OSLIFT_PROVIDES: _$s7SwiftUI9AnimationV6spring_13blendDurationAcA6SpringV_SdtFZ
// OSLIFT_PROVIDES: _$s7SwiftUI9AnimationV19interpolatingSpring_15initialVelocityAcA0E0V_SdtFZ
import Dispatch
import SwiftUI

private let osliftSettleSeconds = 0.55

private func osliftAfterAnimation(_ animated: Bool, _ completion: @escaping () -> Void) {
	DispatchQueue.main.asyncAfter(deadline: .now() + (animated ? osliftSettleSeconds : 0)) {
		completion()
	}
}

// The criteria are a resilient struct, passed by address; this OS has no use for them.
@_silgen_name("$s7SwiftUI13withAnimation_18completionCriteria_0E0xAA0D0VSg_AA0d10CompletionF0VxyKXEyyctKlF")
public func osliftWithAnimation<Result>(_ animation: Animation?, completionCriteria: UnsafeRawPointer,
                                        _ body: () throws -> Result,
                                        completion: @escaping () -> Void) throws -> Result {
	let result = try withAnimation(animation, body)
	osliftAfterAnimation(animation != nil, completion)
	return result
}

extension Transaction {
	@_silgen_name("$s7SwiftUI11TransactionV22addAnimationCompletion8criteria_yAA0eF8CriteriaV_yyctF")
	public mutating func osliftAddAnimationCompletion(criteria: UnsafeRawPointer,
	                                                  _ completion: @escaping () -> Void) {
		osliftAfterAnimation(animation != nil, completion)
	}
}

// Static members of a struct: no self, the Spring by address, the Animation back in x0.
@_silgen_name("$s7SwiftUI9AnimationV6spring_13blendDurationAcA6SpringV_SdtFZ")
public func osliftSpringAnimation(_ spring: UnsafeRawPointer, blendDuration: Double) -> Animation {
	.spring(response: osliftSettleSeconds, dampingFraction: 0.825, blendDuration: blendDuration)
}

@_silgen_name("$s7SwiftUI9AnimationV19interpolatingSpring_15initialVelocityAcA0E0V_SdtFZ")
public func osliftInterpolatingSpringAnimation(_ spring: UnsafeRawPointer,
                                               initialVelocity: Double) -> Animation {
	.interpolatingSpring(stiffness: 170, damping: 26, initialVelocity: initialVelocity)
}

// Color.mix(with:by:in:) is iOS 18. Answered with a stub, its result was a zero word where a Color
// holds its provider, and ChatGPT's sidebar faulted on the first use of it. This OS mixes the two
// colours itself: each is resolved to its sRGB components through UIColor and the components and
// opacities are interpolated by the fraction, clamped to 0...1 as iOS 18 clamps it.
//
// That is the device colour space's mix. The perceptual one, iOS 18's default, bends the curve, so
// a fraction between the ends comes out a little different here; the ends are exact. A colour that
// changes with the environment -- dark mode, a tint -- is resolved in the traits current when the
// view is built, not each time it is drawn.
// OSLIFT_PROVIDES: _$s7SwiftUI5ColorV3mix4with2by2inA2C_SdAA8GradientV0C5SpaceVtF
import SwiftUI
import UIKit

extension Color {
	// The colour space's type is iOS 16; the body never touches the value, so this runs on any
	// supported OS.
	@available(iOS 16.0, *)
	@_silgen_name("$s7SwiftUI5ColorV3mix4with2by2inA2C_SdAA8GradientV0C5SpaceVtF")
	public func osliftMix(with rhs: Color, by fraction: Double,
	                      in colorSpace: Gradient.ColorSpace) -> Color {
		let t = min(max(fraction, 0), 1)
		let from = components(of: self), to = components(of: rhs)
		func mixed(_ a: CGFloat, _ b: CGFloat) -> Double { Double(a + (b - a) * CGFloat(t)) }
		return Color(.sRGB, red: mixed(from.red, to.red), green: mixed(from.green, to.green),
		             blue: mixed(from.blue, to.blue), opacity: mixed(from.alpha, to.alpha))
	}
}

private func components(of color: Color) -> (red: CGFloat, green: CGFloat, blue: CGFloat,
                                             alpha: CGFloat) {
	var c: (red: CGFloat, green: CGFloat, blue: CGFloat, alpha: CGFloat) = (0, 0, 0, 0)
	UIColor(color).getRed(&c.red, green: &c.green, blue: &c.blue, alpha: &c.alpha)
	return c
}

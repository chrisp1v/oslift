// iOS 17's resolved colours -- Color.resolve(in:), Color.Resolved's sRGB components, its
// initialiser from them, and Color(_: Color.Resolved) -- where SwiftUI has none (16.5). As stubs,
// resolve(in:) answered whatever the float registers held, and an app drawing with the result
// (the Claude app's composer) drew garbage colours.
//
// Color.Resolved is frozen: four Floats, the linear sRGB components and the opacity, passed and
// returned in s0-s3, which OsliftResolvedColor is too. An app reads linearRed and the others
// inline; red, green and blue are the gamma-encoded components, converted here. The colour is
// resolved through UIColor in a trait collection carrying the environment's colour scheme, which
// covers the system colours and an asset colour's dark appearance; contrast and other environment
// values the older API cannot pass are not considered.
//
// OSLIFT_PROVIDES: _$s7SwiftUI5ColorV7resolve2inAC8ResolvedVAA17EnvironmentValuesV_tF
// OSLIFT_PROVIDES: _$s7SwiftUI5ColorV8ResolvedV3redSfvg
// OSLIFT_PROVIDES: _$s7SwiftUI5ColorV8ResolvedV3redSfvs
// OSLIFT_PROVIDES: _$s7SwiftUI5ColorV8ResolvedV5greenSfvg
// OSLIFT_PROVIDES: _$s7SwiftUI5ColorV8ResolvedV5greenSfvs
// OSLIFT_PROVIDES: _$s7SwiftUI5ColorV8ResolvedV4blueSfvg
// OSLIFT_PROVIDES: _$s7SwiftUI5ColorV8ResolvedV4blueSfvs
// OSLIFT_PROVIDES: _$s7SwiftUI5ColorV8ResolvedV10colorSpace3red5green4blue7opacityAeC08RGBColorF0O_S4ftcfC
// OSLIFT_PROVIDES: _$s7SwiftUI5ColorVyA2C8ResolvedVcfC
import SwiftUI
import UIKit

public struct OsliftResolvedColor {
	public var linearRed: Float
	public var linearGreen: Float
	public var linearBlue: Float
	public var opacity: Float
}

private func linear(_ c: Float) -> Float {
	let m = abs(c)
	let v = m <= 0.04045 ? m / 12.92 : powf((m + 0.055) / 1.055, 2.4)
	return c < 0 ? -v : v
}

private func encoded(_ l: Float) -> Float {
	let m = abs(l)
	let v = m <= 0.0031308 ? m * 12.92 : 1.055 * powf(m, 1 / 2.4) - 0.055
	return l < 0 ? -v : v
}

extension Color {
	@_silgen_name("$s7SwiftUI5ColorV7resolve2inAC8ResolvedVAA17EnvironmentValuesV_tF")
	public func osliftResolve(in environment: EnvironmentValues) -> OsliftResolvedColor {
		let style: UIUserInterfaceStyle = environment.colorScheme == .dark ? .dark : .light
		let color = UIColor(self).resolvedColor(with: UITraitCollection(userInterfaceStyle: style))
		var r: CGFloat = 0, g: CGFloat = 0, b: CGFloat = 0, a: CGFloat = 0
		if !color.getRed(&r, green: &g, blue: &b, alpha: &a) {
			var w: CGFloat = 0
			if color.getWhite(&w, alpha: &a) {
				(r, g, b) = (w, w, w)
			}
		}
		return OsliftResolvedColor(linearRed: linear(Float(r)), linearGreen: linear(Float(g)),
		                           linearBlue: linear(Float(b)), opacity: Float(a))
	}

	@_silgen_name("$s7SwiftUI5ColorVyA2C8ResolvedVcfC")
	public init(osliftResolved resolved: OsliftResolvedColor) {
		self.init(.sRGBLinear, red: Double(resolved.linearRed), green: Double(resolved.linearGreen),
		          blue: Double(resolved.linearBlue), opacity: Double(resolved.opacity))
	}
}

extension OsliftResolvedColor {
	@_silgen_name("$s7SwiftUI5ColorV8ResolvedV10colorSpace3red5green4blue7opacityAeC08RGBColorF0O_S4ftcfC")
	public init(osliftColorSpace colorSpace: Color.RGBColorSpace, red: Float, green: Float,
	            blue: Float, opacity: Float) {
		switch colorSpace {
		case .sRGBLinear:
			self.init(linearRed: red, linearGreen: green, linearBlue: blue, opacity: opacity)
		case .displayP3:
			var r: CGFloat = 0, g: CGFloat = 0, b: CGFloat = 0, a: CGFloat = 0
			UIColor(displayP3Red: CGFloat(red), green: CGFloat(green), blue: CGFloat(blue),
			        alpha: CGFloat(opacity)).getRed(&r, green: &g, blue: &b, alpha: &a)
			self.init(linearRed: linear(Float(r)), linearGreen: linear(Float(g)),
			          linearBlue: linear(Float(b)), opacity: opacity)
		default:
			self.init(linearRed: linear(red), linearGreen: linear(green), linearBlue: linear(blue),
			          opacity: opacity)
		}
	}

	@_silgen_name("$s7SwiftUI5ColorV8ResolvedV3redSfvg")
	public func osliftRed() -> Float { encoded(linearRed) }
	@_silgen_name("$s7SwiftUI5ColorV8ResolvedV5greenSfvg")
	public func osliftGreen() -> Float { encoded(linearGreen) }
	@_silgen_name("$s7SwiftUI5ColorV8ResolvedV4blueSfvg")
	public func osliftBlue() -> Float { encoded(linearBlue) }

	@_silgen_name("$s7SwiftUI5ColorV8ResolvedV3redSfvs")
	public mutating func osliftSetRed(_ value: Float) { linearRed = linear(value) }
	@_silgen_name("$s7SwiftUI5ColorV8ResolvedV5greenSfvs")
	public mutating func osliftSetGreen(_ value: Float) { linearGreen = linear(value) }
	@_silgen_name("$s7SwiftUI5ColorV8ResolvedV4blueSfvs")
	public mutating func osliftSetBlue(_ value: Float) { linearBlue = linear(value) }
}

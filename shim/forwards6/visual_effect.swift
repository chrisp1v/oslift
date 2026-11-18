// iOS 17's visual effects -- View.visualEffect(_:), View.scrollTransition(_:axis:transition:), the
// VisualEffect protocol, EmptyVisualEffect, its modifiers (offset, opacity, blur, scaleEffect,
// colorEffect), ScrollTransitionConfiguration and ScrollTransitionPhase -- where SwiftUI has none
// (16.5). An app built for 17 uses them in its view types: the Claude app's transcript list names
// `visualEffect { content, proxy in content.offset(...) }` in its body type, which failed whole
// without them.
//
// A visual effect is a geometry- or scroll-driven render effect, which 16.5 cannot apply after
// layout; here each one leaves the view as it is: visualEffect and scrollTransition return the view
// unchanged without calling the closure, and each VisualEffect modifier returns its effect. The
// types are real ones of this module published under SwiftUI's names, as Bindable is, and so are
// the opaque type descriptors of the functions, so a body type naming them resolves.
//
// OSLIFT_SWIFTFLAGS: -enable-library-evolution
// OSLIFT_PROVIDES: _$s7SwiftUI29ScrollTransitionConfigurationV11interactiveACvgZ
// OSLIFT_PROVIDES: _$s7SwiftUI21ScrollTransitionPhaseO10isIdentitySbvg
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE12visualEffectyQrqd__AA011EmptyVisualE0V_AA13GeometryProxyVtYbcAA0gE0Rd__lF
// OSLIFT_PROVIDES: _$s7SwiftUI4ViewPAAE16scrollTransition_4axis10transitionQrAA06ScrollE13ConfigurationV_AA4AxisOSgqd__AA17EmptyVisualEffectV_AA0hE5PhaseOtYbctAA0lM0Rd__lF
// OSLIFT_PROVIDES: _$s7SwiftUI12VisualEffectPAAE6offset1x1yQr12CoreGraphics7CGFloatV_AItF
// OSLIFT_PROVIDES: _$s7SwiftUI12VisualEffectPAAE7opacityyQrSdF
// OSLIFT_PROVIDES: _$s7SwiftUI12VisualEffectPAAE4blur6radius6opaqueQr12CoreGraphics7CGFloatV_SbtF
// OSLIFT_PROVIDES: _$s7SwiftUI12VisualEffectPAAE05scaleD0_6anchorQr12CoreGraphics7CGFloatV_AA9UnitPointVtF
// OSLIFT_PROVIDES: _$s7SwiftUI12VisualEffectPAAE05colorD0_9isEnabledQrAA6ShaderV_SbtF
// OSLIFT_ALIAS: _$s14osliftforwards18OsliftVisualEffectMp _$s7SwiftUI12VisualEffectMp
// OSLIFT_ALIAS: _$s14osliftforwards23OsliftEmptyVisualEffectVMn _$s7SwiftUI17EmptyVisualEffectVMn
// OSLIFT_ALIAS: _$s14osliftforwards23OsliftEmptyVisualEffectVMa _$s7SwiftUI17EmptyVisualEffectVMa
// OSLIFT_ALIAS: _$s14osliftforwards23OsliftEmptyVisualEffectVN _$s7SwiftUI17EmptyVisualEffectVN
// OSLIFT_ALIAS: _$s14osliftforwards23OsliftEmptyVisualEffectVAA0bdE0AAMc _$s7SwiftUI17EmptyVisualEffectVAA0dE0AAMc
// OSLIFT_ALIAS: _$s14osliftforwards35OsliftScrollTransitionConfigurationVMn _$s7SwiftUI29ScrollTransitionConfigurationVMn
// OSLIFT_ALIAS: _$s14osliftforwards35OsliftScrollTransitionConfigurationVMa _$s7SwiftUI29ScrollTransitionConfigurationVMa
// OSLIFT_ALIAS: _$s14osliftforwards35OsliftScrollTransitionConfigurationVN _$s7SwiftUI29ScrollTransitionConfigurationVN
// OSLIFT_ALIAS: _$s14osliftforwards27OsliftScrollTransitionPhaseOMn _$s7SwiftUI21ScrollTransitionPhaseOMn
// OSLIFT_ALIAS: _$s14osliftforwards27OsliftScrollTransitionPhaseOMa _$s7SwiftUI21ScrollTransitionPhaseOMa
// OSLIFT_ALIAS: _$s14osliftforwards27OsliftScrollTransitionPhaseON _$s7SwiftUI21ScrollTransitionPhaseON
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE18osliftVisualEffectyQrqd__AD011OsliftEmptyfG0V_AA13GeometryProxyVtcAD0hfG0Rd__lFQOMQ _$s7SwiftUI4ViewPAAE12visualEffectyQrqd__AA011EmptyVisualE0V_AA13GeometryProxyVtYbcAA0gE0Rd__lFQOMQ
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE22osliftScrollTransition_4axis10transitionQrAD06OsliftfG13ConfigurationV_AA4AxisOSgqd__AD0J17EmptyVisualEffectV_AD0jfG5PhaseOtctAD0jnO0Rd__lFQOMQ _$s7SwiftUI4ViewPAAE16scrollTransition_4axis10transitionQrAA06ScrollE13ConfigurationV_AA4AxisOSgqd__AA17EmptyVisualEffectV_AA0hE5PhaseOtYbctAA0lM0Rd__lFQOMQ
// OSLIFT_ALIAS: _$s14osliftforwards18OsliftVisualEffectPAAE12osliftOffset1x1yQr12CoreGraphics7CGFloatV_AItFQOMQ _$s7SwiftUI12VisualEffectPAAE6offset1x1yQr12CoreGraphics7CGFloatV_AItFQOMQ
// OSLIFT_ALIAS: _$s14osliftforwards18OsliftVisualEffectPAAE13osliftOpacityyQrSdFQOMQ _$s7SwiftUI12VisualEffectPAAE7opacityyQrSdFQOMQ
// OSLIFT_ALIAS: _$s14osliftforwards18OsliftVisualEffectPAAE10osliftBlur6radius6opaqueQr12CoreGraphics7CGFloatV_SbtFQOMQ _$s7SwiftUI12VisualEffectPAAE4blur6radius6opaqueQr12CoreGraphics7CGFloatV_SbtFQOMQ
// OSLIFT_ALIAS: _$s14osliftforwards18OsliftVisualEffectPAAE011osliftScaleD0_6anchorQr12CoreGraphics7CGFloatV_7SwiftUI9UnitPointVtFQOMQ _$s7SwiftUI12VisualEffectPAAE05scaleD0_6anchorQr12CoreGraphics7CGFloatV_AA9UnitPointVtFQOMQ
// OSLIFT_ALIAS: _$s14osliftforwards18OsliftVisualEffectPAAE011osliftColorD0_9isEnabledQrAA0B13ShaderStandInV_SbtFQOMQ _$s7SwiftUI12VisualEffectPAAE05colorD0_9isEnabledQrAA6ShaderV_SbtFQOMQ
import SwiftUI

public protocol OsliftVisualEffect: Animatable {}

public struct OsliftEmptyVisualEffect: OsliftVisualEffect {
	public init() {}
}

public struct OsliftScrollTransitionConfiguration {
	public init() {}

	@_silgen_name("$s7SwiftUI29ScrollTransitionConfigurationV11interactiveACvgZ")
	public static func osliftInteractive() -> OsliftScrollTransitionConfiguration {
		OsliftScrollTransitionConfiguration()
	}
}

public enum OsliftScrollTransitionPhase {
	case topLeading, identity, bottomTrailing

	public var isIdentity: Bool {
		@_silgen_name("$s7SwiftUI21ScrollTransitionPhaseO10isIdentitySbvg")
		get { self == .identity }
	}
}

extension View {
	@_silgen_name("$s7SwiftUI4ViewPAAE12visualEffectyQrqd__AA011EmptyVisualE0V_AA13GeometryProxyVtYbcAA0gE0Rd__lF")
	public func osliftVisualEffect<T: OsliftVisualEffect>(
		_ effect: @escaping @Sendable (OsliftEmptyVisualEffect, GeometryProxy) -> T) -> some View {
		self
	}

	@_silgen_name("$s7SwiftUI4ViewPAAE16scrollTransition_4axis10transitionQrAA06ScrollE13ConfigurationV_AA4AxisOSgqd__AA17EmptyVisualEffectV_AA0hE5PhaseOtYbctAA0lM0Rd__lF")
	public func osliftScrollTransition<T: OsliftVisualEffect>(
		_ configuration: OsliftScrollTransitionConfiguration, axis: Axis?,
		transition: @escaping @Sendable (OsliftEmptyVisualEffect, OsliftScrollTransitionPhase) -> T)
		-> some View {
		self
	}
}

extension OsliftVisualEffect {
	@_silgen_name("$s7SwiftUI12VisualEffectPAAE6offset1x1yQr12CoreGraphics7CGFloatV_AItF")
	public func osliftOffset(x: CGFloat, y: CGFloat) -> some OsliftVisualEffect { self }

	@_silgen_name("$s7SwiftUI12VisualEffectPAAE7opacityyQrSdF")
	public func osliftOpacity(_ opacity: Double) -> some OsliftVisualEffect { self }

	@_silgen_name("$s7SwiftUI12VisualEffectPAAE4blur6radius6opaqueQr12CoreGraphics7CGFloatV_SbtF")
	public func osliftBlur(radius: CGFloat, opaque: Bool) -> some OsliftVisualEffect { self }

	@_silgen_name("$s7SwiftUI12VisualEffectPAAE05scaleD0_6anchorQr12CoreGraphics7CGFloatV_AA9UnitPointVtF")
	public func osliftScaleEffect(_ scale: CGFloat, anchor: UnitPoint) -> some OsliftVisualEffect { self }

	@_silgen_name("$s7SwiftUI12VisualEffectPAAE05colorD0_9isEnabledQrAA6ShaderV_SbtF")
	public func osliftColorEffect(_ shader: OsliftShaderStandIn, isEnabled: Bool) -> some OsliftVisualEffect { self }
}

// Shader is iOS 17's too; colorEffect takes it by address and never reads it here.
public struct OsliftShaderStandIn {}

// iOS 17's Animatable conformances of the scalar VectorArithmetic types -- Double, CGFloat and
// Float animate as themselves -- where SwiftUI has none (16.5). An app built for 17 asks for them
// by conformance (the Claude app's AnimatableValue<CGFloat, ...> requires `Value: Animatable`, and
// its transcript list's body type failed whole without it) and imports Double's table by name,
// which animatable_scalars.c anchors and binds to the table built from the conformance here.
//
// Compiled against shim/interfaces' SwiftUI, which declares Animatable as 16.5 does and not these
// conformances: the SDK's SwiftUI has them already, and 16.5's interface does not build with this
// compiler. On an OS that has them the runtime finds SwiftUI's record as well; both say the same.
//
// The conformance descriptors are published under SwiftUI's names too: an app that builds the table
// itself, swift_getWitnessTable over the descriptor, imports CGFloat's by name (Claude passed a
// null table for it to AnimatableValue's metadata accessor).
//
// OSLIFT_SWIFTFLAGS: -I {SHIM}/interfaces
// OSLIFT_ALIAS: _$sSd7SwiftUI10Animatable14osliftforwardsMc _$sSd7SwiftUI10AnimatableAAMc
// OSLIFT_ALIAS: _$sSf7SwiftUI10Animatable14osliftforwardsMc _$sSf7SwiftUI10AnimatableAAMc
// OSLIFT_ALIAS: _$s12CoreGraphics7CGFloatV7SwiftUI10Animatable14osliftforwardsMc _$s12CoreGraphics7CGFloatV7SwiftUI10AnimatableADMc
import CoreGraphics
import SwiftUI

extension Double: Animatable {
	public var animatableData: Double {
		get { self }
		set { self = newValue }
	}
}

extension CGFloat: Animatable {
	public var animatableData: CGFloat {
		get { self }
		set { self = newValue }
	}
}

extension Float: Animatable {
	public var animatableData: Float {
		get { self }
		set { self = newValue }
	}
}

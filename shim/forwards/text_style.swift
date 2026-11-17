// Text.foregroundStyle(_:), the Text-returning form iOS 17 added (the View modifier of the same name
// is older). The layer's stub answered it with an empty Text, so every label an app styles this way
// -- common in apps built for 17 and later -- drew nothing on 16.5. A Color is what 16.5's
// foregroundColor(_:) takes, and the other styles (a gradient, the hierarchical .secondary) have no
// Text-level form there, so the text keeps its own color rather than disappearing. Self is a Text
// passed by value, as the original's is; where the OS has the method the layer re-exports its own.
//
// OSLIFT_PROVIDES: _$s7SwiftUI4TextV15foregroundStyleyACxAA05ShapeE0RzlF
import SwiftUI

extension Text {
	@_silgen_name("$s7SwiftUI4TextV15foregroundStyleyACxAA05ShapeE0RzlF")
	public func osliftForegroundStyle<S: ShapeStyle>(_ style: S) -> Text {
		if let color = style as? Color {
			return foregroundColor(color)
		}
		return self
	}
}

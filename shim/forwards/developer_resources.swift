// What an iOS 17 asset-catalog resource is used for: UIImage(resource:), SwiftUI's Image(_:),
// Color(_:) and Label(_:image:). 16.5 has none of them, and an app built for iOS 18 reaches its
// generated resources through them with no availability check. Each resource is the layer's
// stand-in in the layout tools/mkshim.py's CHOSEN_LAYOUTS gives it (the name, then the bundle --
// developer_resources.c makes them), passed by address and owned by the callee, so its fields are
// moved out. The name-and-bundle APIs every supported OS has do the rest. Where an OS has the real
// ones the layer re-exports those instead.
//
// OSLIFT_PROVIDES: _$sSo7UIImageC5UIKitE8resourceAB21DeveloperToolsSupport13ImageResourceV_tcfC
// OSLIFT_PROVIDES: _$s7SwiftUI5ImageVyAC21DeveloperToolsSupport0C8ResourceVcfC
// OSLIFT_PROVIDES: _$s7SwiftUI5ColorVyAC21DeveloperToolsSupport0C8ResourceVcfC
// OSLIFT_PROVIDES: _$s7SwiftUI5LabelVA2A4TextVRszAA5ImageVRs_rlE_5imageACyAeGGqd___21DeveloperToolsSupport0E8ResourceVtcSyRd__lufC
// OSLIFT_PROVIDES: _$s21DeveloperToolsSupport13ImageResourceV2eeoiySbAC_ACtFZ
// OSLIFT_PROVIDES: _$s21DeveloperToolsSupport13ColorResourceV2eeoiySbAC_ACtFZ
import SwiftUI
import UIKit

// OSLIFT_TRACE_RESOURCES=1 logs each resource as it is taken and what was made of it.
private let osliftTraceResources: Bool = {
	ProcessInfo.processInfo.environment["OSLIFT_TRACE_RESOURCES"] == "1"
}()

private func osliftTrace(_ what: String, _ name: String, _ bundle: Bundle, _ result: Any) {
	guard osliftTraceResources else { return }
	let words = withUnsafeBytes(of: result) { raw in
		raw.count >= 8 ? String(raw.load(as: UInt.self), radix: 16) : "-"
	}
	FileHandle.standardError.write(
	    "[oslift] resource \(what) \"\(name)\" in \(bundle.bundleURL.lastPathComponent) -> \(words)\n"
	        .data(using: .utf8)!)
}

// The resource's fields, taken: the caller handed the value over.
private func osliftTakeResource(_ resource: UnsafeMutableRawPointer) -> (name: String,
                                                                         bundle: Bundle) {
	let name = resource.assumingMemoryBound(to: String.self).move()
	let bundle = (resource + MemoryLayout<String>.stride).assumingMemoryBound(to: Bundle.self).move()
	return (name, bundle)
}

// UIImage.init(resource:) is not failable; an asset that is not there gives an empty image rather
// than a nil the caller has no way to expect.
@_silgen_name("$sSo7UIImageC5UIKitE8resourceAB21DeveloperToolsSupport13ImageResourceV_tcfC")
public func osliftUIImageFromResource(_ resource: UnsafeMutableRawPointer) -> UIImage {
	let r = osliftTakeResource(resource)
	return UIImage(named: r.name, in: r.bundle, compatibleWith: nil) ?? UIImage()
}

@_silgen_name("$s7SwiftUI5ImageVyAC21DeveloperToolsSupport0C8ResourceVcfC")
public func osliftImageFromResource(_ resource: UnsafeMutableRawPointer) -> SwiftUI.Image {
	let r = osliftTakeResource(resource)
	let image = SwiftUI.Image(r.name, bundle: r.bundle)
	osliftTrace("Image", r.name, r.bundle, image)
	return image
}

@_silgen_name("$s7SwiftUI5ColorVyAC21DeveloperToolsSupport0C8ResourceVcfC")
public func osliftColorFromResource(_ resource: UnsafeMutableRawPointer) -> SwiftUI.Color {
	let r = osliftTakeResource(resource)
	let color = SwiftUI.Color(r.name, bundle: r.bundle)
	osliftTrace("Color", r.name, r.bundle, color)
	return color
}

// Label<Text, Image>.init(_:image:) over a StringProtocol title: the title, the resource, then the
// title's metadata and StringProtocol table -- the constrained extension fixes Label's own two
// parameters, so they are not passed -- and the Label back through x8.
@_silgen_name("$s7SwiftUI5LabelVA2A4TextVRszAA5ImageVRs_rlE_5imageACyAeGGqd___21DeveloperToolsSupport0E8ResourceVtcSyRd__lufC")
public func osliftLabelFromResource<S: StringProtocol>(
    _ title: __owned S, image resource: UnsafeMutableRawPointer
) -> SwiftUI.Label<SwiftUI.Text, SwiftUI.Image> {
	let r = osliftTakeResource(resource)
	return SwiftUI.Label {
		SwiftUI.Text(title)
	} icon: {
		SwiftUI.Image(r.name, bundle: r.bundle)
	}
}

// ImageResource and ColorResource are Equatable: the same name in the same bundle. Both values are
// borrowed, by address.
private func osliftResourcesEqual(_ a: UnsafeRawPointer, _ b: UnsafeRawPointer) -> Bool {
	let stride = MemoryLayout<String>.stride
	return a.load(as: String.self) == b.load(as: String.self) &&
	    a.load(fromByteOffset: stride, as: Bundle.self) === b.load(fromByteOffset: stride, as: Bundle.self)
}

@_silgen_name("$s21DeveloperToolsSupport13ImageResourceV2eeoiySbAC_ACtFZ")
public func osliftImageResourceEqual(_ a: UnsafeRawPointer, _ b: UnsafeRawPointer) -> Bool {
	osliftResourcesEqual(a, b)
}

@_silgen_name("$s21DeveloperToolsSupport13ColorResourceV2eeoiySbAC_ACtFZ")
public func osliftColorResourceEqual(_ a: UnsafeRawPointer, _ b: UnsafeRawPointer) -> Bool {
	osliftResourcesEqual(a, b)
}

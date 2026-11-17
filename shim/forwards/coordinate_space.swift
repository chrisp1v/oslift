// iOS 17's coordinate-space values -- `.named(_:)`, `.scrollView`, and GeometryProxy's
// frame(in: some CoordinateSpaceProtocol) and bounds(of:) -- over the CoordinateSpace enum every
// supported OS has. As stubs, frame(in: .named("x")) answered a zero rectangle, so every view an
// app placed from a named space's geometry sat at the origin with no size.
//
// NamedCoordinateSpace's stand-in is laid out as one CoordinateSpace (tools/mkshim.py's
// CHOSEN_LAYOUTS), which `.named(name)` fills with `.named(name)`; frame(in:) reads it back and
// asks this OS's frame(in: CoordinateSpace). LocalCoordinateSpace and GlobalCoordinateSpace carry
// nothing and are told apart by their type. `.scrollView` names the enclosing scroll view, which
// the older API cannot name; it answers as a name nothing declares, so frames come out global.
// bounds(of:) is new in 17 with no older form, and answers nil, as it does for a space it cannot
// find. Where the OS has the real ones the layer re-exports those.
//
// OSLIFT_PROVIDES: _$s7SwiftUI23CoordinateSpaceProtocolPA2A05NamedcD0VRszrlE5namedyAEqd__SHRd__lFZ
// OSLIFT_PROVIDES: _$s7SwiftUI23CoordinateSpaceProtocolPA2A05NamedcD0VRszrlE10scrollViewAEvgZ
// OSLIFT_PROVIDES: _$s7SwiftUI13GeometryProxyV5frame2inSo6CGRectVx_tAA23CoordinateSpaceProtocolRzlF
// OSLIFT_PROVIDES: _$s7SwiftUI13GeometryProxyV6bounds2ofSo6CGRectVSgAA20NamedCoordinateSpaceV_tF
import SwiftUI

// What a NamedCoordinateSpace is here. Five words (CoordinateSpace's AnyHashable payload), so it
// is returned through x8 as the resilient type's callers expect.
public struct OsliftNamedCoordinateSpace {
	public var space: CoordinateSpace
}

// The static members are in an extension constrained to Self == NamedCoordinateSpace, so no Self
// is passed: the name by address, then its metadata and Hashable conformance; the result by x8.
@_silgen_name("$s7SwiftUI23CoordinateSpaceProtocolPA2A05NamedcD0VRszrlE5namedyAEqd__SHRd__lFZ")
public func osliftNamedCoordinateSpace<H: Hashable>(_ name: H) -> OsliftNamedCoordinateSpace {
	OsliftNamedCoordinateSpace(space: .named(AnyHashable(name)))
}

@_silgen_name("$s7SwiftUI23CoordinateSpaceProtocolPA2A05NamedcD0VRszrlE10scrollViewAEvgZ")
public func osliftScrollViewCoordinateSpace() -> OsliftNamedCoordinateSpace {
	OsliftNamedCoordinateSpace(space: .named(AnyHashable("_oslift.scrollView")))
}

// Stands in for CoordinateSpaceProtocol, which this OS does not have, so that the conformance's
// witness table is taken where the caller passes it; it is not used.
public protocol OsliftCoordinateSpaceRequirement {}

private let osliftTraceSpaces = ProcessInfo.processInfo.environment["OSLIFT_TRACE_SPACES"] == "1"

extension GeometryProxy {
	@_silgen_name("$s7SwiftUI13GeometryProxyV5frame2inSo6CGRectVx_tAA23CoordinateSpaceProtocolRzlF")
	public func osliftFrame<T: OsliftCoordinateSpaceRequirement>(in space: T) -> CGRect {
		let space = osliftCoordinateSpace(of: space)
		let frame = self.frame(in: space)
		if osliftTraceSpaces {
			FileHandle.standardError.write("[oslift] frame(in: \(space)) -> \(frame)\n"
			    .data(using: .utf8)!)
		}
		return frame
	}

	@_silgen_name("$s7SwiftUI13GeometryProxyV6bounds2ofSo6CGRectVSgAA20NamedCoordinateSpaceV_tF")
	public func osliftBounds(of space: UnsafeRawPointer) -> CGRect? {
		nil
	}
}

private func osliftCoordinateSpace<T>(of value: T) -> CoordinateSpace {
	switch _typeName(T.self, qualified: false) {
	case "NamedCoordinateSpace":
		return withUnsafePointer(to: value) {
			UnsafeRawPointer($0).load(as: OsliftNamedCoordinateSpace.self).space
		}
	case "LocalCoordinateSpace":
		return .local
	default:
		return .global
	}
}

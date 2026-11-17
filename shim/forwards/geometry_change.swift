// View.onGeometryChange(for:of:action:) with an old and a new value is iOS 18. The layer answered it
// as `self`, which lays out right and never calls the action: ChatGPT imports it, and whatever it
// measures with it never arrived. iOS 18 builds it on _GeometryActionModifier2, which 17.0 lacks;
// 17.0 has the modifier the one-value overload is built on, _GeometryActionModifier (iOS 16), which
// calls its action with the first value and with every value that differs from the last. This
// keeps the last value it was handed and passes it as the old one.
//
// Measured on macOS 27, where both overloads are the system's: on first layout the one-value
// overload is called with the value and the old/new one with (value, value); after a change, with
// the new value and with (previous, new). So the first old value is the first value itself.
//
// The app holds the result only as an opaque value, whose underlying type the descriptor published
// here names -- this module's modifier, not iOS 18's -- so nothing in the app depends on which
// modifier it is.
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE22osliftOnGeometryChange3for2of6actionQrqd__m_qd__AA0G5ProxyVcyqd___qd__tctSQRd__lF _$s7SwiftUI4ViewPAAE16onGeometryChange3for2of6actionQrqd__m_qd__AA0E5ProxyVcyqd___qd__tctSQRd__lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE22osliftOnGeometryChange3for2of6actionQrqd__m_qd__AA0G5ProxyVcyqd___qd__tctSQRd__lFQOMQ _$s7SwiftUI4ViewPAAE16onGeometryChange3for2of6actionQrqd__m_qd__AA0E5ProxyVcyqd___qd__tctSQRd__lFQOMQ
//
// View.onScrollVisibilityChange(threshold:_:) is iOS 18, and Goodnotes and ChatGPT import it. The
// layer answered it as `self`, so its action never ran. 17.0 has everything it is made of: a
// view's frame in the nearest scroll view's space and that scroll view's bounds (iOS 17), and the
// geometry change above.
//
// Measured on macOS 27, where it is the system's: the action is called with the view's visibility
// when it first lays out and again each time that changes; a view in no scroll view is visible; and
// visibility is how much of the view's frame -- offset included -- lies within the scroll view's
// bounds, against the threshold: a 40-point view moved 30 points out of its scroll view is not
// visible at 0.9. The fraction is computed as Apple's own example for onGeometryChange computes it.
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE30osliftOnScrollVisibilityChange9threshold_QrSd_ySbctF _$s7SwiftUI4ViewPAAE24onScrollVisibilityChange9threshold_QrSd_ySbctF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE30osliftOnScrollVisibilityChange9threshold_QrSd_ySbctFQOMQ _$s7SwiftUI4ViewPAAE24onScrollVisibilityChange9threshold_QrSd_ySbctFQOMQ
//
// The scroll view's space and the GeometryProxy members that take it are 17.0's, reached only
// behind the availability check: swiftc references them weakly, and on 15.x and 16.x they bind to
// nothing and nothing calls them.
// OSLIFT_UNDEFINED: _$s7SwiftUI13GeometryProxyV5frame2inSo6CGRectVx_tAA23CoordinateSpaceProtocolRzlF
// OSLIFT_UNDEFINED: _$s7SwiftUI13GeometryProxyV6bounds2ofSo6CGRectVSgAA20NamedCoordinateSpaceV_tF
// OSLIFT_UNDEFINED: _$s7SwiftUI20NamedCoordinateSpaceVAA0dE8ProtocolAAWP
// OSLIFT_UNDEFINED: _$s7SwiftUI20NamedCoordinateSpaceVMa
// OSLIFT_UNDEFINED: _$s7SwiftUI23CoordinateSpaceProtocolPA2A05NamedcD0VRszrlE10scrollViewAEvgZ
// OSLIFT_MAY_BE_ABSENT: _$s7SwiftUI13GeometryProxyV5frame2inSo6CGRectVx_tAA23CoordinateSpaceProtocolRzlF
// OSLIFT_MAY_BE_ABSENT: _$s7SwiftUI13GeometryProxyV6bounds2ofSo6CGRectVSgAA20NamedCoordinateSpaceV_tF
// OSLIFT_MAY_BE_ABSENT: _$s7SwiftUI20NamedCoordinateSpaceVAA0dE8ProtocolAAWP
// OSLIFT_MAY_BE_ABSENT: _$s7SwiftUI20NamedCoordinateSpaceVMa
// OSLIFT_MAY_BE_ABSENT: _$s7SwiftUI23CoordinateSpaceProtocolPA2A05NamedcD0VRszrlE10scrollViewAEvgZ
import SwiftUI

extension View {
	// The SDK's generic signature, so the registers match: T's metadata and its Equatable table
	// after Self's. Sendable is a marker and passes nothing.
	@preconcurrency
	public func osliftOnGeometryChange<T: Equatable & Sendable>(
		for type: T.Type, of transform: @escaping @Sendable (GeometryProxy) -> T,
		action: @escaping (T, T) -> Void
	) -> some View {
		modifier(OsliftGeometryChange(transform: transform, action: action))
	}
}

struct OsliftGeometryChange<T: Equatable & Sendable>: ViewModifier {
	let transform: @Sendable (GeometryProxy) -> T
	let action: (T, T) -> Void
	@State private var previous = rememberingLast(T.self)

	func body(content: Content) -> some View {
		if #available(iOS 16.0, *) {
			content.modifier(_GeometryActionModifier(value: transform) { [previous] new in
				action(previous(new), new)
			})
		} else {
			// 15.x has no geometry action at all: a reader behind the view sees the same proxy,
			// and reports the first value when it appears and every change after that.
			content.background(GeometryReader { proxy in
				let value = transform(proxy)
				Color.clear
					.onAppear { [previous] in action(previous(value), value) }
					.onChange(of: value) { [previous] new in action(previous(new), new) }
			})
		}
	}
}

// A function handing back the value it was last called with -- the first time, the one it is
// called with -- and keeping the new one. Kept in @State, so it outlives the body that made it. A
// closure rather than a class because the variable it captures lives in a box the runtime
// allocates: a class declared here would need Objective-C class data the pack's link leaves out.
private func rememberingLast<T>(_: T.Type) -> (T) -> T {
	var last: T?
	return { new in
		defer { last = new }
		return last ?? new
	}
}

extension View {
	public func osliftOnScrollVisibilityChange(threshold: Double = 0.5,
	                                           _ action: @escaping (Bool) -> Void) -> some View {
		osliftOnGeometryChange(for: Bool.self) { proxy in
			isVisible(proxy, threshold: threshold)
		} action: { _, visible in
			action(visible)
		}
	}
}

// Whether at least `threshold` of the view's area lies within its scroll view's bounds. Before 17.0
// there is no scroll view space to ask, and the view counts as visible, as one outside a scroll
// view does.
private func isVisible(_ proxy: GeometryProxy, threshold: Double) -> Bool {
	guard #available(iOS 17.0, *), let bounds = proxy.bounds(of: .scrollView) else { return true }
	let frame = proxy.frame(in: .scrollView)
	let seen = frame.intersection(CGRect(origin: .zero, size: bounds.size))
	guard !seen.isNull, frame.width > 0, frame.height > 0 else { return false }
	return Double(seen.width * seen.height / (frame.width * frame.height)) >= threshold
}

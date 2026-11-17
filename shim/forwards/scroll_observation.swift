// iOS 18's scroll observation: View.onScrollGeometryChange(for:of:action:), both
// View.onScrollPhaseChange(_:) overloads, and the types they hand the app -- ScrollGeometry,
// ScrollPhase, ScrollPhaseChangeContext. Goodnotes, ChatGPT and Google Sheets import the first,
// Goodnotes and ChatGPT the second: "load more" near the end of a list, a bar hidden while
// scrolling, a button back to the bottom. The layer answered the modifiers as `self`, so no action
// ever ran, and the types with stand-ins that had no storage, whose getters returned zeros.
//
// 17.0 has no API for a scroll view's live state, but its SwiftUI draws a ScrollView or a List as a
// UIScrollView, so the modifiers read that: scroll_observer.m finds the scroll view and reports its
// state, and this file turns the report into iOS 18's values and calls the app's actions with them.
// One file for the three modifiers and the types, since each forward is a module of its own and one
// cannot call another's members.
//
// What iOS 18 does, measured on macOS 27 (AppKit) and on its UIKit implementation through Mac
// Catalyst, a ScrollView 2,200 points tall in a window 845 tall:
//
// - Each action is called once when the scroll view first lays out, the geometry one with
//   (value, value) and the phase one with (idle, idle), and then on each change of the
//   transformed value or of the phase.
// - scrollTo without animation changes the geometry only; inside withAnimation, and for UIKit's
//   own animated setContentOffset, the phase goes idle -> animating, the geometry changes once a
//   frame, and the phase goes animating -> idle after the last geometry change.
// - A drag (driven through the scroll view's delegate, which is what the phases follow there):
//   willBeginDragging -> interacting; didEndDragging without deceleration -> idle; with it ->
//   decelerating, the context's velocity being the one willEndDragging was handed, in points per
//   millisecond; didEndDecelerating -> idle. Every other change has a velocity of zero.
// - A modifier on a view with no scroll view inside it -- a view inside a scroll view's content --
//   never calls its actions; on a view with two, only the first.
// - The geometry is UIKit's: contentOffset the scroll view's (the top inset's negative at rest),
//   contentInsets its adjustedContentInset, containerSize its bounds less those insets,
//   visibleRect its bounds -- the container and the insets -- and bounds the content offset with
//   the container's size. Right to left, the horizontal offset and visible rectangle are mirrored
//   across the content (a leading inset of 10 gives an offset of 0 at rest and a visible
//   rectangle from -10).
//
// What differs here: the first calls come after the view's onAppear rather than before it (the
// scroll view is found once it is in a window); every call comes on the main queue's next turn
// rather than inside the update that caused it, so changes made in one turn are one call -- a List
// whose offset and estimated size change together; and animating -> idle comes when UIKit clears
// its flag, on 17.0 about 0.1 s after the last frame. Built against iOS 27's UIKit through Mac
// Catalyst, this file and scroll_observer.m print what iOS 27 prints for every programmatic check
// in tools/geomprobe. A drag is reported as UIKit tracks it rather than through the delegate,
// which is SwiftUI's here: a touch that does not move gives idle -> tracking -> idle, as iOS 18's
// documentation describes for iOS. No touch can be synthesised in a probe, so the drag phases
// and the velocity are not measured on a phone; under a Mac trackpad the change to interacting is
// iOS 27's, and the momentum that follows stays interacting, since UIKit drags it there.
//
// The types. None but ScrollPhase is @frozen, so an app sizes, copies and compares a
// ScrollGeometry or a context through its metadata and reads it through these members, and these
// layouts are the pack's to choose -- ScrollGeometry's is iOS 18's, five fields, 112 bytes. The
// module is built for library evolution so they are passed by address as the app passes them, and
// @_originallyDefinedIn has swiftc name every record as SwiftUI's (subviews.swift says why the
// version is the deployment target, and why each conformance is on its declaration). ScrollPhase
// is @frozen: an app switches over its five cases in declaration order and lays it out as one
// byte, which this declaration is.
// OSLIFT_SWIFTFLAGS: -enable-library-evolution
//
// The modifiers are this module's, published with their opaque result descriptors under the
// SDK's names; the types' records are SwiftUI's by their declarations.
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE28osliftOnScrollGeometryChange3for2of6actionQrqd__m_qd__AA0gH0Vcyqd___qd__tctSQRd__lF _$s7SwiftUI4ViewPAAE22onScrollGeometryChange3for2of6actionQrqd__m_qd__AA0eF0Vcyqd___qd__tctSQRd__lF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE28osliftOnScrollGeometryChange3for2of6actionQrqd__m_qd__AA0gH0Vcyqd___qd__tctSQRd__lFQOMQ _$s7SwiftUI4ViewPAAE22onScrollGeometryChange3for2of6actionQrqd__m_qd__AA0eF0Vcyqd___qd__tctSQRd__lFQOMQ
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE25osliftOnScrollPhaseChangeyQryAA0gH0O_AGtcF _$s7SwiftUI4ViewPAAE19onScrollPhaseChangeyQryAA0eF0O_AFtcF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE25osliftOnScrollPhaseChangeyQryAA0gH0O_AGtcFQOMQ _$s7SwiftUI4ViewPAAE19onScrollPhaseChangeyQryAA0eF0O_AFtcFQOMQ
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE25osliftOnScrollPhaseChangeyQryAA0gH0O_AgA0ghI7ContextVtcF _$s7SwiftUI4ViewPAAE19onScrollPhaseChangeyQryAA0eF0O_AfA0efG7ContextVtcF
// OSLIFT_ALIAS: _$s7SwiftUI4ViewP14osliftforwardsE25osliftOnScrollPhaseChangeyQryAA0gH0O_AgA0ghI7ContextVtcFQOMQ _$s7SwiftUI4ViewPAAE19onScrollPhaseChangeyQryAA0eF0O_AfA0efG7ContextVtcFQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI11ScrollPhaseO11isScrollingSbvg
// OSLIFT_PROVIDES: _$s7SwiftUI11ScrollPhaseO11isScrollingSbvpMV
// OSLIFT_PROVIDES: _$s7SwiftUI11ScrollPhaseO16debugDescriptionSSvg
// OSLIFT_PROVIDES: _$s7SwiftUI11ScrollPhaseO16debugDescriptionSSvpMV
// OSLIFT_PROVIDES: _$s7SwiftUI11ScrollPhaseO2eeoiySbAC_ACtFZ
// OSLIFT_PROVIDES: _$s7SwiftUI11ScrollPhaseO4hash4intoys6HasherVz_tF
// OSLIFT_PROVIDES: _$s7SwiftUI11ScrollPhaseO9hashValueSivg
// OSLIFT_PROVIDES: _$s7SwiftUI11ScrollPhaseO9hashValueSivpMV
// OSLIFT_PROVIDES: _$s7SwiftUI11ScrollPhaseOMa
// OSLIFT_PROVIDES: _$s7SwiftUI11ScrollPhaseOMn
// OSLIFT_PROVIDES: _$s7SwiftUI11ScrollPhaseON
// OSLIFT_PROVIDES: _$s7SwiftUI11ScrollPhaseOSHAAMc
// OSLIFT_PROVIDES: _$s7SwiftUI11ScrollPhaseOSQAAMc
// OSLIFT_PROVIDES: _$s7SwiftUI11ScrollPhaseOs28CustomDebugStringConvertibleAAMc
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryV11contentSizeSo6CGSizeVvM
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryV11contentSizeSo6CGSizeVvg
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryV11contentSizeSo6CGSizeVvpMV
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryV11contentSizeSo6CGSizeVvs
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryV11visibleRectSo6CGRectVvg
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryV11visibleRectSo6CGRectVvpMV
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryV13containerSizeSo6CGSizeVvM
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryV13containerSizeSo6CGSizeVvg
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryV13containerSizeSo6CGSizeVvpMV
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryV13containerSizeSo6CGSizeVvs
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryV13contentInsetsAA04EdgeF0VvM
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryV13contentInsetsAA04EdgeF0Vvg
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryV13contentInsetsAA04EdgeF0VvpMV
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryV13contentInsetsAA04EdgeF0Vvs
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryV13contentOffset0E4Size0E6Insets09containerG0ACSo7CGPointV_So6CGSizeVAA04EdgeH0VAKtcfC
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryV13contentOffsetSo7CGPointVvM
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryV13contentOffsetSo7CGPointVvg
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryV13contentOffsetSo7CGPointVvpMV
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryV13contentOffsetSo7CGPointVvs
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryV16debugDescriptionSSvg
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryV16debugDescriptionSSvpMV
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryV2eeoiySbAC_ACtFZ
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryV6boundsSo6CGRectVvg
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryV6boundsSo6CGRectVvpMV
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryVMa
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryVMn
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryVN
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryVSQAAMc
// OSLIFT_PROVIDES: _$s7SwiftUI14ScrollGeometryVs28CustomDebugStringConvertibleAAMc
// OSLIFT_PROVIDES: _$s7SwiftUI24ScrollPhaseChangeContextV8geometryAA0C8GeometryVvg
// OSLIFT_PROVIDES: _$s7SwiftUI24ScrollPhaseChangeContextV8geometryAA0C8GeometryVvpMV
// OSLIFT_PROVIDES: _$s7SwiftUI24ScrollPhaseChangeContextV8velocitySo8CGVectorVSgvg
// OSLIFT_PROVIDES: _$s7SwiftUI24ScrollPhaseChangeContextV8velocitySo8CGVectorVSgvpMV
// OSLIFT_PROVIDES: _$s7SwiftUI24ScrollPhaseChangeContextVMa
// OSLIFT_PROVIDES: _$s7SwiftUI24ScrollPhaseChangeContextVMn
// OSLIFT_PROVIDES: _$s7SwiftUI24ScrollPhaseChangeContextVN
//
// 15.x and 16.x get the same: everything here is in UIKit and SwiftUI from 15.0, and those
// versions' SwiftUI draws its scroll views as UIScrollViews too. The one exception is a
// requirement of UIViewRepresentable that 17.0 added with a default, which the representable's
// conformance names: referenced weakly, on 15.x and 16.x it binds to nothing, and the runtime
// passes over a requirement whose descriptor is null, as for any app built with a newer SDK.
// OSLIFT_UNDEFINED: _$s7SwiftUI19UIViewRepresentableP14_layoutOptionsyAA013_PlatformViewd6LayoutF0V0C4TypeQzFZTq
// OSLIFT_UNDEFINED: _$s7SwiftUI19UIViewRepresentablePAAE14_layoutOptionsyAA013_PlatformViewd6LayoutF0V0C4TypeQzFZ
// OSLIFT_MAY_BE_ABSENT: _$s7SwiftUI19UIViewRepresentableP14_layoutOptionsyAA013_PlatformViewd6LayoutF0V0C4TypeQzFZTq
// OSLIFT_MAY_BE_ABSENT: _$s7SwiftUI19UIViewRepresentablePAAE14_layoutOptionsyAA013_PlatformViewd6LayoutF0V0C4TypeQzFZ
import QuartzCore
import SwiftUI
import UIKit

// MARK: The types

@available(iOS 15.0, *)
@_originallyDefinedIn(module: "SwiftUI", iOS 15.0)
public struct ScrollGeometry: Equatable, Sendable, CustomDebugStringConvertible {
	var offset: CGPoint
	public var contentSize: CGSize
	public var contentInsets: EdgeInsets
	var container: CGSize
	// Stored, as iOS 18 stores it: a live geometry's is the scroll view's bounds, wider than the
	// container by the insets, where the public initialiser makes it the container.
	public internal(set) var visibleRect: CGRect

	// The offset and the container move and size the visible rectangle by as much as they change,
	// which is what iOS 18 does (measured: a container set to 100x100 on a live geometry whose
	// visible rectangle was 40x60 wider leaves it 140x160).
	public var contentOffset: CGPoint {
		get { offset }
		set {
			visibleRect.origin.x += newValue.x - offset.x
			visibleRect.origin.y += newValue.y - offset.y
			offset = newValue
		}
	}

	public var containerSize: CGSize {
		get { container }
		set {
			visibleRect.size.width += newValue.width - container.width
			visibleRect.size.height += newValue.height - container.height
			container = newValue
		}
	}

	public var bounds: CGRect {
		CGRect(origin: offset, size: container)
	}

	public init(contentOffset: CGPoint, contentSize: CGSize, contentInsets: EdgeInsets,
	            containerSize: CGSize) {
		self.init(contentOffset: contentOffset, contentSize: contentSize,
		          contentInsets: contentInsets, containerSize: containerSize,
		          visibleRect: CGRect(origin: contentOffset, size: containerSize))
	}

	init(contentOffset: CGPoint, contentSize: CGSize, contentInsets: EdgeInsets,
	     containerSize: CGSize, visibleRect: CGRect) {
		self.offset = contentOffset
		self.contentSize = contentSize
		self.contentInsets = contentInsets
		self.container = containerSize
		self.visibleRect = visibleRect
	}

	public static func == (a: ScrollGeometry, b: ScrollGeometry) -> Bool {
		a.offset == b.offset && a.contentSize == b.contentSize &&
		    a.contentInsets == b.contentInsets && a.container == b.container &&
		    a.visibleRect == b.visibleRect
	}

	// iOS 18's text, character for character.
	public var debugDescription: String {
		let i = contentInsets
		return "<ScrollGeometry: contentOffset \(offset), contentSize \(contentSize), "
		    + "contentInsets <top: \(i.top), leading: \(i.leading), bottom: \(i.bottom), "
		    + "trailing: \(i.trailing)>, containerSize \(container), visibleRect \(visibleRect)>"
	}
}

@available(iOS 15.0, *)
@_originallyDefinedIn(module: "SwiftUI", iOS 15.0)
@frozen public enum ScrollPhase: Equatable, Hashable, CustomDebugStringConvertible {
	case idle
	case tracking
	case interacting
	case decelerating
	case animating

	public var isScrolling: Bool {
		self != .idle
	}

	var index: Int {
		switch self {
		case .idle: return 0
		case .tracking: return 1
		case .interacting: return 2
		case .decelerating: return 3
		case .animating: return 4
		}
	}

	public static func == (a: ScrollPhase, b: ScrollPhase) -> Bool {
		a.index == b.index
	}

	// The case's index, as iOS 18 hashes it (measured: hash(into:) combines it, and hashValue is
	// the index's own).
	public func hash(into hasher: inout Hasher) {
		hasher.combine(index)
	}

	public var hashValue: Int {
		index.hashValue
	}

	public var debugDescription: String {
		switch self {
		case .idle: return "idle"
		case .tracking: return "tracking"
		case .interacting: return "interacting"
		case .decelerating: return "decelerating"
		case .animating: return "animating"
		}
	}
}

@available(iOS 15.0, *)
@_originallyDefinedIn(module: "SwiftUI", iOS 15.0)
public struct ScrollPhaseChangeContext {
	public let geometry: ScrollGeometry
	public let velocity: CGVector?
}

// MARK: The modifiers

extension View {
	// The SDK's generic signature, so the registers match: T's metadata and its Equatable table
	// after Self's.
	public func osliftOnScrollGeometryChange<T: Equatable>(
		for type: T.Type, of transform: @escaping (ScrollGeometry) -> T,
		action: @escaping (T, T) -> Void
	) -> some View {
		modifier(OsliftScrollGeometryChange(transform: transform, action: action))
	}

	public func osliftOnScrollPhaseChange(_ action: @escaping (ScrollPhase, ScrollPhase) -> Void)
	    -> some View {
		modifier(OsliftScrollPhaseChange { old, new, _ in action(old, new) })
	}

	public func osliftOnScrollPhaseChange(
		_ action: @escaping (ScrollPhase, ScrollPhase, ScrollPhaseChangeContext) -> Void
	) -> some View {
		modifier(OsliftScrollPhaseChange(action: action))
	}
}

struct OsliftScrollGeometryChange<T: Equatable>: ViewModifier {
	let transform: (ScrollGeometry) -> T
	let action: (T, T) -> Void
	@State private var previous = reportingChanges(T.self)

	func body(content: Content) -> some View {
		content.background(OsliftScrollObserver { [previous, transform, action] geometry, _, _ in
			let new = transform(geometry)
			if let old = previous(new) {
				action(old, new)
			}
		})
	}
}

struct OsliftScrollPhaseChange: ViewModifier {
	let action: (ScrollPhase, ScrollPhase, ScrollPhaseChangeContext) -> Void
	@State private var previous = reportingChanges(ScrollPhase.self)

	func body(content: Content) -> some View {
		content.background(OsliftScrollObserver { [previous, action] geometry, phase, velocity in
			if let old = previous(phase) {
				action(old, phase, ScrollPhaseChangeContext(geometry: geometry, velocity: velocity))
			}
		})
	}
}

// A function handing back what to report a value against: the first value itself, then the last
// one while the value differs from it, and nil while it does not. Kept in @State, so it outlives
// the body that made it; a closure over a variable rather than a class because the pack's link
// gives a class declared here no Objective-C class data.
private func reportingChanges<T: Equatable>(_: T.Type) -> (T) -> T? {
	var last: T?
	return { new in
		defer { last = new }
		guard let old = last else { return new }
		return old == new ? nil : old
	}
}

// MARK: The scroll view

// scroll_observer.m's entry points. The view comes back retained; the block is copied there.
@_silgen_name("oslift_scroll_observer_new")
private func observerNew() -> UnsafeMutableRawPointer

@_silgen_name("oslift_scroll_observer_update")
private func observerUpdate(_ view: UnsafeMutableRawPointer,
                            _ handler: @escaping @convention(block) (UnsafePointer<Double>, Int)
                                -> Void)

// The view behind the modified view that finds its scroll view and reports on it.
struct OsliftScrollObserver: UIViewRepresentable {
	let report: (ScrollGeometry, ScrollPhase, CGVector) -> Void

	func makeUIView(context: Context) -> UIView {
		Unmanaged<UIView>.fromOpaque(observerNew()).takeRetainedValue()
	}

	func updateUIView(_ view: UIView, context: Context) {
		let report = self.report
		observerUpdate(Unmanaged.passUnretained(view).toOpaque()) { state, phase in
			report(scrollGeometry(state), scrollPhase(phase),
			       CGVector(dx: state[Field.velocityX], dy: state[Field.velocityY]))
		}
	}
}

// The order scroll_observer.m writes the scroll view's state in.
private enum Field {
	static let offsetX = 0, offsetY = 1, contentWidth = 2, contentHeight = 3
	static let insetTop = 4, insetLeft = 5, insetBottom = 6, insetRight = 7
	static let boundsWidth = 8, boundsHeight = 9, velocityX = 10, velocityY = 11
	static let rightToLeft = 12
}

private func scrollGeometry(_ s: UnsafePointer<Double>) -> ScrollGeometry {
	let rightToLeft = s[Field.rightToLeft] != 0
	let left = s[Field.insetLeft], right = s[Field.insetRight]
	let top = s[Field.insetTop], bottom = s[Field.insetBottom]
	let contentSize = CGSize(width: s[Field.contentWidth], height: s[Field.contentHeight])
	let bounds = CGSize(width: s[Field.boundsWidth], height: s[Field.boundsHeight])
	let container = CGSize(width: bounds.width - left - right, height: bounds.height - top - bottom)
	var offset = CGPoint(x: s[Field.offsetX], y: s[Field.offsetY])
	var visible = CGRect(origin: offset, size: bounds)
	if rightToLeft {
		offset.x = contentSize.width - offset.x - container.width
		visible.origin.x = contentSize.width - visible.maxX
	}
	return ScrollGeometry(
		contentOffset: offset, contentSize: contentSize,
		contentInsets: EdgeInsets(top: top, leading: rightToLeft ? right : left, bottom: bottom,
		                          trailing: rightToLeft ? left : right),
		containerSize: container, visibleRect: visible)
}

private func scrollPhase(_ index: Int) -> ScrollPhase {
	switch index {
	case 1: return .tracking
	case 2: return .interacting
	case 3: return .decelerating
	case 4: return .animating
	default: return .idle
	}
}

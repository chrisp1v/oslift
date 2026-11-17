// LinePlot(x:y:domain:function:) is iOS 18 Charts, and it is the only thing Goodnotes draws a math
// graph's curves with. Nothing in the app guards it: its three call sites (0x100fa2680, 0x100fa30f8
// and 0x100fa32cc in 7.1.30) and every caller above them that a static call graph reaches run no
// availability check, because the app's deployment target of 18.6 folded the check away. A stub
// would write nothing into the plot it returned, so a plot would draw nothing at best.
// All three call sites pass domain: nil, which is why the chart's own x scale matters below.
//
// This is the iOS 17 way to plot a function: sample it and hand the samples to LineMark, which this
// OS has. Nothing about iOS 18's look is reproduced -- the marks draw however this OS's Charts draws
// a line, with whatever foregroundStyle and lineStyle the app put on the plot.
//
// The type is ours, so its layout is too: the app holds a LinePlot only through its value witness
// table, which reads the size from the metadata built here. The conformance compiles against the
// newest SDK, whose ChartContent has three iOS 26 requirements this OS lacks. Their requirement
// descriptors are left to bind to null, and 17.0's witness table instantiation skips a resilient
// witness whose requirement is null, which is what keeps the table laid out by this OS's five.
// The default implementations those three witnesses call are absent too, and nothing calls them.
// So is the iOS 26 ForEach.create the SDK's ForEach initialiser tries first, behind a check that
// stays a run-time one at this target and fails on this OS -- a pack planned from Goodnotes' gap
// defines a stub for it, one planned from the SDK does not. swiftc already references all seven
// weakly; the markers keep the link from asking the older SDK for them and keep them weak.
// OSLIFT_UNDEFINED: _$s6Charts12ChartContentP05_makebC07content6inputsAA01_bC7OutputsV7SwiftUI11_GraphValueVyxG_AA01_bC6InputsVtFZTq
// OSLIFT_UNDEFINED: _$s6Charts12ChartContentP06_chartC5Count6inputsSiSgAA01_bC6InputsV_tFZTq
// OSLIFT_UNDEFINED: _$s6Charts12ChartContentP08_collectbC07content6inputsAA01_bC14CollectOutputsVx_AA01_bcG6InputsVtFZTq
// OSLIFT_UNDEFINED: _$s6Charts12ChartContentPAAE05_makebC07content6inputsAA01_bC7OutputsV7SwiftUI11_GraphValueVyxG_AA01_bC6InputsVtFZ
// OSLIFT_UNDEFINED: _$s6Charts12ChartContentPAAE06_chartC5Count6inputsSiSgAA01_bC6InputsV_tFZ
// OSLIFT_UNDEFINED: _$s6Charts12ChartContentPAAE08_collectbC07content6inputsAA01_bC14CollectOutputsVx_AA01_bcG6InputsVtFZ
// OSLIFT_UNDEFINED: _$s7SwiftUI7ForEachVAA7Element_2IDQZRs_s12IdentifiableADRpzrlE6create_7contentACyxq_q0_Gx_q0_AHctFZ
// OSLIFT_MAY_BE_ABSENT: _$s6Charts12ChartContentP05_makebC07content6inputsAA01_bC7OutputsV7SwiftUI11_GraphValueVyxG_AA01_bC6InputsVtFZTq
// OSLIFT_MAY_BE_ABSENT: _$s6Charts12ChartContentP06_chartC5Count6inputsSiSgAA01_bC6InputsV_tFZTq
// OSLIFT_MAY_BE_ABSENT: _$s6Charts12ChartContentP08_collectbC07content6inputsAA01_bC14CollectOutputsVx_AA01_bcG6InputsVtFZTq
// OSLIFT_MAY_BE_ABSENT: _$s6Charts12ChartContentPAAE05_makebC07content6inputsAA01_bC7OutputsV7SwiftUI11_GraphValueVyxG_AA01_bC6InputsVtFZ
// OSLIFT_MAY_BE_ABSENT: _$s6Charts12ChartContentPAAE06_chartC5Count6inputsSiSgAA01_bC6InputsV_tFZ
// OSLIFT_MAY_BE_ABSENT: _$s6Charts12ChartContentPAAE08_collectbC07content6inputsAA01_bC14CollectOutputsVx_AA01_bcG6InputsVtFZ
// OSLIFT_MAY_BE_ABSENT: _$s7SwiftUI7ForEachVAA7Element_2IDQZRs_s12IdentifiableADRpzrlE6create_7contentACyxq_q0_Gx_q0_AHctFZ
//
// The records are published under the names the app imports, which leaves the layer nothing to
// write for LinePlot or FunctionLinePlotContent -- it skips whatever the pack resolves.
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftLinePlotVMn _$s6Charts8LinePlotVMn
// OSLIFT_ALIAS: _$s14osliftforwards29OsliftFunctionLinePlotContentVMn _$s6Charts23FunctionLinePlotContentVMn
// OSLIFT_ALIAS: _$s14osliftforwards14OsliftLinePlotVyxG6Charts12ChartContentAAMc _$s6Charts8LinePlotVyxGAA12ChartContentA2aERzlMc
import Charts
import Foundation
import SwiftUI

// FunctionLinePlotContent is only ever LinePlot's type argument here: the function and everything
// else a plot needs is stored in the plot. So it has no storage, as the stand-in the layer would
// otherwise write for it has none, and its ChartContent witness table stays the one
// charts_conformances.c builds, which draws nothing -- nothing reaches it to draw.
public struct OsliftFunctionLinePlotContent {}

public struct OsliftLinePlot<Content> {
	let xLabel: LocalizedStringKey
	let yLabel: LocalizedStringKey
	let domain: ClosedRange<Double>?
	let function: @Sendable (Double) -> Double
	// Which line this plot's marks belong to. LineMarks without a series are one line per chart:
	// measured on macOS 27, two groups of them drawn in red and blue came out as a single red line
	// with a stroke from the end of the first back to the start of the second. A graph with two
	// functions would be that, so every plot is its own series.
	let series: Int
}

// Unconditional, although the app asks for `<A where A: ChartContent> LinePlot<A>`: nothing here
// reads Content's conformance, and a descriptor declaring no conditional requirement ignores the
// witness table the app passes for one (see docs/charts-conformances.md, "the conditional
// requirements turn out not to be needed").
//
// iOS 16 and later, where Charts exists: the pack is built for 15.0, which has no Charts, and the
// mark builders below are 16.0 API.
@available(iOS 16.0, *)
extension OsliftLinePlot: ChartContent {
	public var body: some ChartContent {
		ForEach(OsliftFunctionSampler.points(of: function, series: series,
		                                     over: domain ?? OsliftChartScales.x(),
		                                     clippedTo: OsliftChartScales.y())) { point in
			LineMark(x: .value(xLabel, point.x), y: .value(yLabel, point.y),
			         series: .value(yLabel, point.series))
		}
	}
}

extension OsliftLinePlot where Content == OsliftFunctionLinePlotContent {
	public init(x: LocalizedStringKey, y: LocalizedStringKey, domain: ClosedRange<Double>?,
	            function: @escaping @Sendable (Double) -> Double) {
		self.xLabel = x
		self.yLabel = y
		self.domain = domain
		self.function = function
		self.series = OsliftFunctionSampler.nextSeries()
	}
}

public struct OsliftPlotPoint: Identifiable {
	public let id: Int
	public let x: Double
	public let y: Double
	// "plot.segment": a segment ends where the function is undefined or has a pole.
	public let series: String
}

public enum OsliftFunctionSampler {
	// Evenly spaced, both ends included. Measured against iOS 18's own plot on macOS 27, drawn
	// 414 pt wide at 2x -- an iPhone 11 held upright -- as the largest distance between the two
	// curves' centres in any pixel column:
	//
	//                         129       257      513
	//   sin x, x^3/50, e^x  0.5-1 px  0.5-1 px  0.5 px
	//   sin 5x (16 waves)     8 px      3 px     1 px
	//   tan x, 1/x, poles    17-26 px   6-8 px  1-2 px
	//
	// and as what it costs, four plots on one chart rendered on the Mac: 6.8, 10.7 and 17.4 ms,
	// against 3.4 ms for iOS 18's. 257 keeps an ordinary graph within a pixel and spends the error
	// where a curve is too steep or too dense to read at that width, for 60% of 513's time --
	// every point is a LineMark, and this OS's Charts lays out and draws each one. It is odd so
	// that the middle of the domain is a sample: a viewport centred on 0 then evaluates x = 0
	// exactly, where 1/x has its pole and |x| its corner.
	public static let samples = 257
	// Halvings spent finding out whether a sign change is a root or a pole. Twenty narrow it to a
	// millionth of the step, which is past any difference a screen can show.
	static let bisections = 20

	private static let lock = NSLock()
	private static var counter = 0

	static func nextSeries() -> Int {
		lock.lock()
		defer { lock.unlock() }
		counter &+= 1
		return counter
	}

	/// The polyline that draws `f` over `domain`, split wherever it must not be joined.
	///
	/// A non-finite value is a hole, which is what iOS 18's plot makes of a function that returns
	/// NaN there. A sign change between two neighbouring samples is either a root or a pole, and
	/// the two are told apart by halving the step towards the change: towards a root the values
	/// shrink, towards a pole they grow past both ends. A pole ends one segment and starts the next,
	/// each extended along the asymptote until it leaves `clip` -- or, with no y scale known,
	/// until it is as far out as the furthest regular sample, so that an automatic y scale is not
	/// stretched by it. Joined instead, tan(x) would draw a vertical stroke at every asymptote,
	/// which iOS 18's plot does not.
	public static func points(of f: (Double) -> Double, series: Int, over domain: ClosedRange<Double>,
	                          clippedTo clip: ClosedRange<Double>?,
	                          samples n: Int = samples) -> [OsliftPlotPoint] {
		let lo = domain.lowerBound, hi = domain.upperBound
		guard lo.isFinite, hi.isFinite, lo < hi, n >= 2 else {
			return []
		}
		var xs = [Double](), ys = [Double]()
		xs.reserveCapacity(n)
		ys.reserveCapacity(n)
		for i in 0..<n {
			// The last sample is the upper bound exactly, not whatever lo + i * step rounds to.
			let x = i == n - 1 ? hi : lo + (hi - lo) * Double(i) / Double(n - 1)
			xs.append(x)
			ys.append(f(x))
		}
		let furthest = ys.lazy.filter { $0.isFinite }.map { abs($0) }.max() ?? 0
		let outside: (Double) -> Bool = clip.map { c in { $0 < c.lowerBound || $0 > c.upperBound } }
			?? { abs($0) >= furthest }

		var out = [OsliftPlotPoint]()
		out.reserveCapacity(n + 8)
		var segment = 0, open = false
		func add(_ x: Double, _ y: Double) {
			out.append(OsliftPlotPoint(id: out.count, x: x, y: y, series: "\(series).\(segment)"))
			open = true
		}
		func close() {
			if open {
				segment += 1
				open = false
			}
		}
		for i in 0..<n {
			let defined = ys[i].isFinite
			let before = i > 0 && ys[i - 1].isFinite
			if i > 0 && defined != before,
			   let edge = edge(of: f, defined: before ? xs[i - 1] : xs[i],
			                   undefined: before ? xs[i] : xs[i - 1], outside: outside) {
				add(edge.x, edge.y)
			}
			guard defined else {
				close()
				continue
			}
			if before,
			   let pole = pole(of: f, from: xs[i - 1], ys[i - 1], to: xs[i], ys[i], outside: outside) {
				if let left = pole.left {
					add(left.x, left.y)
				}
				close()
				if let right = pole.right {
					add(right.x, right.y)
				}
			}
			add(xs[i], ys[i])
		}
		return out
	}

	/// The point nearest `undefined` at which `f` is still defined, or the first one on the way
	/// there that is already out of view, past which nothing nearer would show.
	static func edge(of f: (Double) -> Double, defined: Double, undefined: Double,
	                 outside: (Double) -> Bool) -> (x: Double, y: Double)? {
		var d = defined, u = undefined
		var last: (x: Double, y: Double)?
		for _ in 0..<bisections {
			let m = d + (u - d) / 2
			let fm = f(m)
			if fm.isFinite {
				d = m
				last = (m, fm)
				if outside(fm) {
					break
				}
			} else {
				u = m
			}
		}
		return last
	}

	/// Whether `f` changes sign between a and b through a pole rather than a root, and if so the
	/// last points on either side to draw the curve's arms to.
	static func pole(of f: (Double) -> Double, from a: Double, _ fa: Double, to b: Double,
	                 _ fb: Double, outside: (Double) -> Bool)
	    -> (left: (x: Double, y: Double)?, right: (x: Double, y: Double)?)? {
		guard (fa < 0 && fb > 0) || (fa > 0 && fb < 0) else {
			return nil
		}
		var lo = a, flo = fa, hi = b, fhi = fb
		var left: (x: Double, y: Double)?, right: (x: Double, y: Double)?
		var undefined = false
		for _ in 0..<bisections {
			let m = lo + (hi - lo) / 2
			let fm = f(m)
			guard fm.isFinite else {
				undefined = true
				break
			}
			if (fm < 0) == (flo < 0) {
				lo = m
				flo = fm
				if left == nil && outside(fm) {
					left = (m, fm)
				}
			} else {
				hi = m
				fhi = fm
				if right == nil && outside(fm) {
					right = (m, fm)
				}
			}
		}
		guard undefined || min(abs(flo), abs(fhi)) > max(abs(fa), abs(fb)) else {
			return nil
		}
		return (left, right)
	}
}

// The x domain a plot without one of its own is drawn over, and the y domain its arms are taken
// out of view through. iOS 18's plot reads the chart's scales; a ChartContent on this OS cannot --
// its body is handed nothing and this OS's Charts has no environment for it -- so chart_scales.S
// watches the app set them, through chartXScale(domain:type:) and chartYScale(domain:type:), and
// passes each domain here before forwarding the call to Charts.
//
// What that cannot do is say which chart a domain belongs to. It is the most recent one, which is
// the right one for a chart laid out after the code that built it ran -- Goodnotes builds its graph's
// Chart and sets both scales, as ClosedRange<Double> read from its viewport, in one function
// (0x100f9edc0 in 7.1.30) -- and the wrong one for a chart laid out again while another chart was
// being built in between. Without any, a plot is drawn over -10...10, which is what iOS 18's plot
// measured to use on macOS 27 with no domain and no x scale.
enum OsliftChartScales {
	private static let lock = NSLock()
	private static var xDomain: ClosedRange<Double>?
	private static var yDomain: ClosedRange<Double>?

	static func x() -> ClosedRange<Double> {
		lock.lock()
		defer { lock.unlock() }
		return xDomain ?? -10...10
	}

	static func y() -> ClosedRange<Double>? {
		lock.lock()
		defer { lock.unlock() }
		return yDomain
	}

	// A ScaleDomain this cannot read as numbers -- categories, dates, the automatic one -- clears
	// what was there, so a plot never takes another chart's range for one it was not given.
	static func note(axis: Int, domain: UnsafeRawPointer, type: Any.Type) {
		var range: ClosedRange<Double>?
		if type == ClosedRange<Double>.self {
			range = domain.load(as: ClosedRange<Double>.self)
		} else if type == ClosedRange<Float>.self {
			let r = domain.load(as: ClosedRange<Float>.self)
			range = Double(r.lowerBound)...Double(r.upperBound)
		} else if type == ClosedRange<CGFloat>.self {
			let r = domain.load(as: ClosedRange<CGFloat>.self)
			range = Double(r.lowerBound)...Double(r.upperBound)
		} else if type == ClosedRange<Int>.self {
			let r = domain.load(as: ClosedRange<Int>.self)
			range = Double(r.lowerBound)...Double(r.upperBound)
		}
		lock.lock()
		defer { lock.unlock() }
		if axis == 0 {
			xDomain = range
		} else {
			yDomain = range
		}
	}
}

// Called by chart_scales.S with the arguments of chartXScale(domain:type:) or
// chartYScale(domain:type:) still in their registers: the domain's address, and its type's
// metadata, which is the Domain generic parameter. Answers the function to forward the call to.
@_cdecl("oslift_chart_scale_noted")
public func osliftChartScaleNoted(_ axis: Int, _ domain: UnsafeRawPointer,
                                  _ type: UnsafeRawPointer) -> UnsafeRawPointer {
	OsliftChartScales.note(axis: axis, domain: domain,
	                       type: unsafeBitCast(type, to: Any.Type.self))
	return OsliftChartScales.original(axis)
}

extension OsliftChartScales {
	static let names = [
		"$s7SwiftUI4ViewP6ChartsE11chartXScale6domain4typeQrqd___AD9ScaleTypeVSgtAD0I6DomainRd__lF",
		"$s7SwiftUI4ViewP6ChartsE11chartYScale6domain4typeQrqd___AD9ScaleTypeVSgtAD0I6DomainRd__lF",
	]
	static let originals = names.map(lookUp)

	// Charts' own, asked of Charts' image by handle: a flat lookup finds the definition
	// chart_scales.S puts in front of it, because this pack is searched first. RTLD_NEXT -- the
	// images loaded after this one -- is the fallback for a Charts at another path. Either answer
	// is refused if it is in this image, since forwarding to it would call itself until the stack
	// ran out. Looked up once, by the first chart that sets a scale, so Charts is loaded by then.
	static func lookUp(_ name: String) -> UnsafeRawPointer? {
		var own = Dl_info()
		let here = dladdr(#dsohandle, &own) != 0 ? own.dli_fbase : nil
		let charts = dlopen("/System/Library/Frameworks/Charts.framework/Charts",
		                    RTLD_LAZY | RTLD_NOLOAD)
		for fn in [charts.flatMap { dlsym($0, name) },
		           dlsym(UnsafeMutableRawPointer(bitPattern: -1), name)] {
			var info = Dl_info()
			if let fn, dladdr(fn, &info) != 0, info.dli_fbase != here {
				return UnsafeRawPointer(fn)
			}
		}
		return nil
	}

	static func original(_ axis: Int) -> UnsafeRawPointer {
		guard let fn = originals[axis] else {
			// Unreachable from a caller that links Charts, and there is no call to make without it.
			fatalError("oslift: Charts does not export \(names[axis])")
		}
		return fn
	}
}

// iOS only so that the rest of this file also builds for macOS, whose Charts has the real LinePlot
// to test the sampling against -- and where this name would replace it.
#if os(iOS)
// The initialiser the app calls, under its own name. Static rather than an init because that is
// what @_silgen_name can be put on; the two lower the same way here, the metatype being thin and
// the generic parameter fixed by the constraint, so neither is passed. What does differ is
// ownership: an initialiser consumes its arguments and an ordinary function borrows them, so the
// parameters say __owned. Borrowed, this would retain the strings and the closure context once
// more on top of the reference the app hands over and never releases -- a leak per plot per update.
extension OsliftLinePlot where Content == OsliftFunctionLinePlotContent {
	// OSLIFT_PROVIDES: _$s6Charts8LinePlotVA2A08FunctionbC7ContentVRszlE1x1y6domain8functionACyAEG7SwiftUI18LocalizedStringKeyV_AMSNySdGSgS2dYbctcfC
	@_silgen_name("$s6Charts8LinePlotVA2A08FunctionbC7ContentVRszlE1x1y6domain8functionACyAEG7SwiftUI18LocalizedStringKeyV_AMSNySdGSgS2dYbctcfC")
	public static func osliftMake(x: __owned LocalizedStringKey, y: __owned LocalizedStringKey,
	                              domain: ClosedRange<Double>?,
	                              function: __owned @escaping @Sendable (Double) -> Double)
	    -> OsliftLinePlot<OsliftFunctionLinePlotContent> {
		OsliftLinePlot(x: x, y: y, domain: domain, function: function)
	}
}
#endif

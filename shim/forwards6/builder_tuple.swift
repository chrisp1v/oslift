// Charts.BuilderTuple is what the iOS 18 builders make of a block with two or more lines in it, and
// a Goodnotes graph is made of such blocks: its chart's content (0x100f9f520 in 7.1.30), the block
// that builds its plots (0x100fa02e0), each plot with its highlight (0x100fa2778), and its axis
// marks (0x100fa0df4). Every builder that makes one is @_alwaysEmitIntoClient, so the app carries
// its own copy, and the #available(iOS 18) in it folded to true against the app's deployment target
// of 18.6: nothing on that path checks the OS.
//
// This OS has no BuilderTuple at all, and everything in a graph sits in one. Conformances that only
// borrowed Charts.BuilderEmpty's witnesses, as charts_conformances.c's one table does, would keep
// the first call from branching to a small address and draw nothing: a graph would be its frame and
// nothing else, whatever the plots inside it did.
//
// Here it is a real type with the SDK's frozen layout -- one stored tuple of the pack, so the app's
// inlined `BuilderTuple(elements:)` writes into storage the size the metadata says -- and its two
// conformances hand Charts the elements the way this OS's own builders would: folded by
// buildPartialBlock(accumulated:next:), which iOS 16 and 17 build blocks with and which ends in
// Charts' BuilderPair, erased at each step because each step's type differs.
//
// Both conformances are unconditional and cast each element to the protocol instead. The app asks
// for `<each A where A: P> BuilderTuple<Pack{repeat A}> : P` and passes a pack of witness tables for
// that requirement; a descriptor declaring no conditional requirement ignores them, which is the
// shape measured to instantiate (docs/charts-conformances.md), whereas a pack-shaped conditional
// requirement is something nothing here has watched this OS's runtime process. Every element is one
// the app's builder already required to conform, so no cast fails.
//
// In forwards6 because a pack-generic type needs the 17.0 runtime: on 16.5 an app cannot form one
// of these in the first place.
//
// The iOS 26 ChartContent requirements, and the iOS 18 AxisMark one, are absent here for the same
// reason as in line_plot.swift: their requirement descriptors bind to null and the witnesses for
// them are skipped. _collectAxisMark is written out because AxisMark gives it no default; it
// forwards to AnyAxisMark's, which is what it would do where the requirement exists.
// OSLIFT_UNDEFINED: _$s6Charts8AxisMarkP08_collectbC0yAA01_bC14CollectOutputsVx_AA01_bcE6InputsVtFZTq
// OSLIFT_UNDEFINED: _$s6Charts11AnyAxisMarkV08_collectcD0yAA01_cD14CollectOutputsVAC_AA01_cdF6InputsVtFZ
// OSLIFT_UNDEFINED: _$s6Charts12ChartContentP05_makebC07content6inputsAA01_bC7OutputsV7SwiftUI11_GraphValueVyxG_AA01_bC6InputsVtFZTq
// OSLIFT_UNDEFINED: _$s6Charts12ChartContentP06_chartC5Count6inputsSiSgAA01_bC6InputsV_tFZTq
// OSLIFT_UNDEFINED: _$s6Charts12ChartContentP08_collectbC07content6inputsAA01_bC14CollectOutputsVx_AA01_bcG6InputsVtFZTq
// OSLIFT_UNDEFINED: _$s6Charts12ChartContentPAAE05_makebC07content6inputsAA01_bC7OutputsV7SwiftUI11_GraphValueVyxG_AA01_bC6InputsVtFZ
// OSLIFT_UNDEFINED: _$s6Charts12ChartContentPAAE06_chartC5Count6inputsSiSgAA01_bC6InputsV_tFZ
// OSLIFT_UNDEFINED: _$s6Charts12ChartContentPAAE08_collectbC07content6inputsAA01_bC14CollectOutputsVx_AA01_bcG6InputsVtFZ
// OSLIFT_MAY_BE_ABSENT: _$s6Charts8AxisMarkP08_collectbC0yAA01_bC14CollectOutputsVx_AA01_bcE6InputsVtFZTq
// OSLIFT_MAY_BE_ABSENT: _$s6Charts11AnyAxisMarkV08_collectcD0yAA01_cD14CollectOutputsVAC_AA01_cdF6InputsVtFZ
// OSLIFT_MAY_BE_ABSENT: _$s6Charts12ChartContentP05_makebC07content6inputsAA01_bC7OutputsV7SwiftUI11_GraphValueVyxG_AA01_bC6InputsVtFZTq
// OSLIFT_MAY_BE_ABSENT: _$s6Charts12ChartContentP06_chartC5Count6inputsSiSgAA01_bC6InputsV_tFZTq
// OSLIFT_MAY_BE_ABSENT: _$s6Charts12ChartContentP08_collectbC07content6inputsAA01_bC14CollectOutputsVx_AA01_bcG6InputsVtFZTq
// OSLIFT_MAY_BE_ABSENT: _$s6Charts12ChartContentPAAE05_makebC07content6inputsAA01_bC7OutputsV7SwiftUI11_GraphValueVyxG_AA01_bC6InputsVtFZ
// OSLIFT_MAY_BE_ABSENT: _$s6Charts12ChartContentPAAE06_chartC5Count6inputsSiSgAA01_bC6InputsV_tFZ
// OSLIFT_MAY_BE_ABSENT: _$s6Charts12ChartContentPAAE08_collectbC07content6inputsAA01_bC14CollectOutputsVx_AA01_bcG6InputsVtFZ
//
// Looking a pack-generic type up by mangled name goes through swift_getTypeByMangledNameInContext2,
// which swift_runtime_v2.c already answers on an OS without it.
//
// OSLIFT_ALIAS: _$s14osliftforwards18OsliftBuilderTupleVMn _$s6Charts12BuilderTupleVMn
// OSLIFT_ALIAS: _$s14osliftforwards18OsliftBuilderTupleVyxxQp_QPG6Charts12ChartContentAAMc _$s6Charts12BuilderTupleVyxxQp_QPGAA12ChartContentAARvzAaERzlMc
// OSLIFT_ALIAS: _$s14osliftforwards18OsliftBuilderTupleVyxxQp_QPG6Charts8AxisMarkAAMc _$s6Charts12BuilderTupleVyxxQp_QPGAA8AxisMarkAARvzAaERzlMc
import Charts
import SwiftUI

public struct OsliftBuilderTuple<each T> {
	public var elements: (repeat each T)

	public init(elements: (repeat each T)) {
		self.elements = elements
	}
}

extension OsliftBuilderTuple: ChartContent {
	public var body: AnyChartContent {
		var parts = [AnyChartContent]()
		for element in repeat each elements {
			if let content = element as? any ChartContent {
				parts.append(AnyChartContent(content))
			}
		}
		guard var folded = parts.first else {
			return AnyChartContent(ChartContentBuilder.buildBlock())
		}
		for next in parts.dropFirst() {
			folded = AnyChartContent(ChartContentBuilder.buildPartialBlock(accumulated: folded,
			                                                               next: next))
		}
		return folded
	}
}

extension OsliftBuilderTuple: AxisMark {
	var folded: AnyAxisMark {
		var parts = [AnyAxisMark]()
		for element in repeat each elements {
			if let mark = element as? any AxisMark {
				parts.append(AnyAxisMark(mark))
			}
		}
		guard var folded = parts.first else {
			return AnyAxisMark(AxisMarkBuilder.buildBlock())
		}
		for next in parts.dropFirst() {
			folded = AnyAxisMark(AxisMarkBuilder.buildPartialBlock(accumulated: folded, next: next))
		}
		return folded
	}

	public static func _layoutAxisMark(_ content: Self, _ inputs: _AxisMarkLayoutInputs) {
		AnyAxisMark._layoutAxisMark(content.folded, inputs)
	}

	public static func _renderAxisMark(_ content: Self, _ inputs: _AxisMarkRenderInputs)
	    -> _AxisMarkRenderOutputs {
		AnyAxisMark._renderAxisMark(content.folded, inputs)
	}

	@available(iOS 18.0, macOS 15.0, *)
	public static func _collectAxisMark(_ content: Self, _ inputs: _AxisMarkCollectInputs)
	    -> _AxisMarkCollectOutputs {
		AnyAxisMark._collectAxisMark(content.folded, inputs)
	}
}

// iOS 18's subviews API -- Group(subviews:transform:), SubviewsCollection, Subview,
// ForEach(subviews:content:) -- on the variadic view tree every supported OS has, which is what
// the API wraps. ChatGPT lays out a message row as `Group(subviews: content) { subviews in ... }`
// with `ForEach(subviews)` inside: the row's body type names `ForEach<SubviewsCollection,
// Subview.ID, Subview>`, and with the layer's empty stand-ins, which have no conformances, the
// runtime aborted resolving it ("subject type x does not conform to protocol
// RandomAccessCollection") the moment a message was sent.
//
// A Group(subviews:) is a _VariadicView.Tree over its content, whose multi-view root hands the
// children to the transform. A SubviewsCollection is those children, a Subview one of them and a
// Subview.ID that child's id. None of the types is @frozen in the SDK, so an app sizes, copies
// and destroys them through their metadata and reads them only through the members and
// conformances here, which makes these layouts sound:
//
//   Subview                     _VariadicView_Children.Element
//   Subview.ID                  the element's id, an AnyHashable
//   SubviewsCollection          _VariadicView_Children
//   SubviewsCollectionSlice     the children and the bounds, whose indices are the base's, as a
//                               SubSequence's are
//   ForEachSubviewCollection    the subviews, in an Array
//   GroupElementsOfContent      the content and the transform
//
// @_originallyDefinedIn has swiftc mangle each type, its members and its conformances as
// SwiftUI's, so the records are published under the SDK's own names with nothing aliased, and the
// type descriptors' parent is a module context named SwiftUI, which is where the runtime looks
// when it resolves `7SwiftUI18SubviewsCollectionV` by name. Its version is the type's availability,
// the pack's deployment target: a later one, as the SDK's 18.2 is, would also export a
// `$ld$hide$os<version>$` symbol for every name and every version in between. Every conformance is
// declared on its type: one in an extension is this module's extension of SwiftUI's type, mangled
// `...VAA4View14osliftforwardsMc`, a name no app imports. The module is built for library
// evolution, so the types are passed by address as the app passes them (range_set.swift says why
// that matters).
// OSLIFT_SWIFTFLAGS: -enable-library-evolution
//
// The View conformances are the SDK's: Body is Never, and each type makes its graph from the value
// it wraps, through that value's own conformance. Through its witness table rather than by name:
// _VariadicView_Children makes itself as a single view by a witness the SDK's interface does not
// show, and called by name on the concrete type, swiftc binds the default the interface does show.
// The witness tables an app imports for these conformances (WP) are subviews_conformances.c's.
//
// ForEach(subviews:content:) is answered only for a view whose subviews are already a value. Its
// result is 17.0's own ForEach over a ForEachSubviewCollection, which that ForEach iterates as a
// collection made when the initialiser runs; the subviews of an arbitrary view exist only once a
// variadic tree has made that view's list in the graph, after the initialiser has returned. The
// subviews of a SubviewsCollection, a slice of one or a Subview are its own elements, so those are
// answered exactly -- ChatGPT's two call sites pass the collection Group(subviews:) handed them.
// Any other view gets an empty collection, said once per type: nothing where its subviews would
// be, rather than the unwritten result the layer's stub left. The section API (Group(sections:),
// ForEach(sections:), SectionConfiguration) is left to the layer: ChatGPT's ForEach(sections:)
// takes an app view, the same case. Subview.containerValues is answered below, with container
// values themselves.
//
// OSLIFT_PROVIDES: _$s7SwiftUI18SubviewsCollectionV10startIndexSivg
// OSLIFT_PROVIDES: _$s7SwiftUI18SubviewsCollectionV10startIndexSivpMV
// OSLIFT_PROVIDES: _$s7SwiftUI18SubviewsCollectionV13_makeViewList4view6inputsAA01_fG7OutputsVAA11_GraphValueVyACG_AA01_fG6InputsVtFZ
// OSLIFT_PROVIDES: _$s7SwiftUI18SubviewsCollectionV14_viewListCount6inputsSiSgAA05_ViewfG6InputsV_tFZ
// OSLIFT_PROVIDES: _$s7SwiftUI18SubviewsCollectionV5index5afterS2i_tF
// OSLIFT_PROVIDES: _$s7SwiftUI18SubviewsCollectionV5index6beforeS2i_tF
// OSLIFT_PROVIDES: _$s7SwiftUI18SubviewsCollectionV8endIndexSivg
// OSLIFT_PROVIDES: _$s7SwiftUI18SubviewsCollectionV8endIndexSivpMV
// OSLIFT_PROVIDES: _$s7SwiftUI18SubviewsCollectionVAA4ViewAAMc
// OSLIFT_PROVIDES: _$s7SwiftUI18SubviewsCollectionVMa
// OSLIFT_PROVIDES: _$s7SwiftUI18SubviewsCollectionVMn
// OSLIFT_PROVIDES: _$s7SwiftUI18SubviewsCollectionVN
// OSLIFT_PROVIDES: _$s7SwiftUI18SubviewsCollectionVSKAAMc
// OSLIFT_PROVIDES: _$s7SwiftUI18SubviewsCollectionVSTAAMc
// OSLIFT_PROVIDES: _$s7SwiftUI18SubviewsCollectionVSkAAMc
// OSLIFT_PROVIDES: _$s7SwiftUI18SubviewsCollectionVSlAAMc
// OSLIFT_PROVIDES: _$s7SwiftUI18SubviewsCollectionVyAA0cD5SliceVSnySiGcig
// OSLIFT_PROVIDES: _$s7SwiftUI18SubviewsCollectionVyAA0cD5SliceVSnySiGcipMV
// OSLIFT_PROVIDES: _$s7SwiftUI18SubviewsCollectionVyAA7SubviewVSicig
// OSLIFT_PROVIDES: _$s7SwiftUI18SubviewsCollectionVyAA7SubviewVSicipMV
// OSLIFT_PROVIDES: _$s7SwiftUI22GroupElementsOfContentV4bodyQrvg
// OSLIFT_PROVIDES: _$s7SwiftUI22GroupElementsOfContentV4bodyQrvpMV
// OSLIFT_PROVIDES: _$s7SwiftUI22GroupElementsOfContentV4bodyQrvpQOMQ
// OSLIFT_PROVIDES: _$s7SwiftUI22GroupElementsOfContentVMa
// OSLIFT_PROVIDES: _$s7SwiftUI22GroupElementsOfContentVMn
// OSLIFT_PROVIDES: _$s7SwiftUI22GroupElementsOfContentVyxq_GAA4ViewAAMc
// OSLIFT_PROVIDES: _$s7SwiftUI23SubviewsCollectionSliceV10startIndexSivg
// OSLIFT_PROVIDES: _$s7SwiftUI23SubviewsCollectionSliceV10startIndexSivpMV
// OSLIFT_PROVIDES: _$s7SwiftUI23SubviewsCollectionSliceV13_makeViewList4view6inputsAA01_gH7OutputsVAA11_GraphValueVyACG_AA01_gH6InputsVtFZ
// OSLIFT_PROVIDES: _$s7SwiftUI23SubviewsCollectionSliceV14_viewListCount6inputsSiSgAA05_ViewgH6InputsV_tFZ
// OSLIFT_PROVIDES: _$s7SwiftUI23SubviewsCollectionSliceV8endIndexSivg
// OSLIFT_PROVIDES: _$s7SwiftUI23SubviewsCollectionSliceV8endIndexSivpMV
// OSLIFT_PROVIDES: _$s7SwiftUI23SubviewsCollectionSliceVAA4ViewAAMc
// OSLIFT_PROVIDES: _$s7SwiftUI23SubviewsCollectionSliceVMa
// OSLIFT_PROVIDES: _$s7SwiftUI23SubviewsCollectionSliceVMn
// OSLIFT_PROVIDES: _$s7SwiftUI23SubviewsCollectionSliceVN
// OSLIFT_PROVIDES: _$s7SwiftUI23SubviewsCollectionSliceVSKAAMc
// OSLIFT_PROVIDES: _$s7SwiftUI23SubviewsCollectionSliceVSTAAMc
// OSLIFT_PROVIDES: _$s7SwiftUI23SubviewsCollectionSliceVSkAAMc
// OSLIFT_PROVIDES: _$s7SwiftUI23SubviewsCollectionSliceVSlAAMc
// OSLIFT_PROVIDES: _$s7SwiftUI23SubviewsCollectionSliceVyACSnySiGcig
// OSLIFT_PROVIDES: _$s7SwiftUI23SubviewsCollectionSliceVyACSnySiGcipMV
// OSLIFT_PROVIDES: _$s7SwiftUI23SubviewsCollectionSliceVyAA7SubviewVSicig
// OSLIFT_PROVIDES: _$s7SwiftUI23SubviewsCollectionSliceVyAA7SubviewVSicipMV
// OSLIFT_PROVIDES: _$s7SwiftUI24ForEachSubviewCollectionV10startIndexSivg
// OSLIFT_PROVIDES: _$s7SwiftUI24ForEachSubviewCollectionV10startIndexSivpMV
// OSLIFT_PROVIDES: _$s7SwiftUI24ForEachSubviewCollectionV8endIndexSivg
// OSLIFT_PROVIDES: _$s7SwiftUI24ForEachSubviewCollectionV8endIndexSivpMV
// OSLIFT_PROVIDES: _$s7SwiftUI24ForEachSubviewCollectionVMa
// OSLIFT_PROVIDES: _$s7SwiftUI24ForEachSubviewCollectionVMn
// OSLIFT_PROVIDES: _$s7SwiftUI24ForEachSubviewCollectionVyAA0E0VSicig
// OSLIFT_PROVIDES: _$s7SwiftUI24ForEachSubviewCollectionVyAA0E0VSicipMV
// OSLIFT_PROVIDES: _$s7SwiftUI24ForEachSubviewCollectionVyxGSKAAMc
// OSLIFT_PROVIDES: _$s7SwiftUI24ForEachSubviewCollectionVyxGSTAAMc
// OSLIFT_PROVIDES: _$s7SwiftUI24ForEachSubviewCollectionVyxGSkAAMc
// OSLIFT_PROVIDES: _$s7SwiftUI24ForEachSubviewCollectionVyxGSlAAMc
// OSLIFT_PROVIDES: _$s7SwiftUI5GroupV8subviews9transformACyAA0C17ElementsOfContentVyqd__qd_0_GGqd___qd_0_AA18SubviewsCollectionVctcAHRszAA4ViewRd__AaLRd_0_r0_lufC
// OSLIFT_PROVIDES: _$s7SwiftUI7ForEachV8subviews7contentACyAA0cD17SubviewCollectionVyq0_GAA0G0V2IDVq0_Gqd___q0_AJctcAHRszALRs_AA4ViewR0_AaNRd__lufC
// OSLIFT_PROVIDES: _$s7SwiftUI7SubviewV13_makeViewList4view6inputsAA01_eF7OutputsVAA11_GraphValueVyACG_AA01_eF6InputsVtFZ
// OSLIFT_PROVIDES: _$s7SwiftUI7SubviewV2IDV2eeoiySbAE_AEtFZ
// OSLIFT_PROVIDES: _$s7SwiftUI7SubviewV2IDV4hash4intoys6HasherVz_tF
// OSLIFT_PROVIDES: _$s7SwiftUI7SubviewV2IDV9hashValueSivg
// OSLIFT_PROVIDES: _$s7SwiftUI7SubviewV2IDV9hashValueSivpMV
// OSLIFT_PROVIDES: _$s7SwiftUI7SubviewV2IDVMa
// OSLIFT_PROVIDES: _$s7SwiftUI7SubviewV2IDVMn
// OSLIFT_PROVIDES: _$s7SwiftUI7SubviewV2IDVN
// OSLIFT_PROVIDES: _$s7SwiftUI7SubviewV2IDVSHAAMc
// OSLIFT_PROVIDES: _$s7SwiftUI7SubviewV2IDVSQAAMc
// OSLIFT_PROVIDES: _$s7SwiftUI7SubviewV2idAC2IDVvg
// OSLIFT_PROVIDES: _$s7SwiftUI7SubviewV2idAC2IDVvpMV
// OSLIFT_PROVIDES: _$s7SwiftUI7SubviewV9_makeView4view6inputsAA01_E7OutputsVAA11_GraphValueVyACG_AA01_E6InputsVtFZ
// OSLIFT_PROVIDES: _$s7SwiftUI7SubviewVAA4ViewAAMc
// OSLIFT_PROVIDES: _$s7SwiftUI7SubviewVMa
// OSLIFT_PROVIDES: _$s7SwiftUI7SubviewVMn
// OSLIFT_PROVIDES: _$s7SwiftUI7SubviewVN
// OSLIFT_PROVIDES: _$s7SwiftUI7SubviewVs12IdentifiableAAMc
import Foundation
import SwiftUI

@available(iOS 15.0, *)
@_originallyDefinedIn(module: "SwiftUI", iOS 15.0)
public struct Subview: View, Identifiable {
	let element: _VariadicView.Children.Element

	init(_ element: _VariadicView.Children.Element) {
		self.element = element
	}

	public struct ID: Hashable {
		let base: AnyHashable
	}

	public var id: ID {
		ID(base: element.id)
	}

	// Declared here rather than in an extension, which would be this module's and mangle the
	// getter under its name. ContainerValues is below, with the rest of the container values.
	public var containerValues: ContainerValues {
		ContainerValues(element: element)
	}

	public typealias Body = Never

	public var body: Never {
		fatalError("oslift: Subview is a primitive view and has no body")
	}

	public static func _makeView(view: _GraphValue<Subview>, inputs: _ViewInputs) -> _ViewOutputs {
		OsliftWitness.makeView(view[\.element], inputs)
	}

	public static func _makeViewList(view: _GraphValue<Subview>, inputs: _ViewListInputs)
	    -> _ViewListOutputs {
		OsliftWitness.makeViewList(view[\.element], inputs)
	}

	public static func _viewListCount(inputs: _ViewListCountInputs) -> Int? {
		OsliftWitness.viewListCount(_VariadicView.Children.Element.self, inputs)
	}
}

@available(iOS 15.0, *)
@_originallyDefinedIn(module: "SwiftUI", iOS 15.0)
public struct SubviewsCollection: RandomAccessCollection, View {
	let children: _VariadicView.Children

	public typealias SubSequence = SubviewsCollectionSlice
	public typealias Body = Never

	public var startIndex: Int {
		children.startIndex
	}

	public var endIndex: Int {
		children.endIndex
	}

	public func index(after i: Int) -> Int {
		i + 1
	}

	public func index(before i: Int) -> Int {
		i - 1
	}

	public subscript(index: Int) -> Subview {
		Subview(children[index])
	}

	public subscript(bounds: Range<Int>) -> SubviewsCollectionSlice {
		SubviewsCollectionSlice(children: children, within: startIndex..<endIndex, bounds: bounds)
	}

	public var body: Never {
		fatalError("oslift: SubviewsCollection is a primitive view and has no body")
	}

	public static func _makeView(view: _GraphValue<SubviewsCollection>, inputs: _ViewInputs)
	    -> _ViewOutputs {
		OsliftWitness.makeView(view[\.children], inputs)
	}

	public static func _makeViewList(view: _GraphValue<SubviewsCollection>,
	                                 inputs: _ViewListInputs) -> _ViewListOutputs {
		OsliftWitness.makeViewList(view[\.children], inputs)
	}

	public static func _viewListCount(inputs: _ViewListCountInputs) -> Int? {
		OsliftWitness.viewListCount(_VariadicView.Children.self, inputs)
	}
}

@available(iOS 15.0, *)
@_originallyDefinedIn(module: "SwiftUI", iOS 15.0)
public struct SubviewsCollectionSlice: RandomAccessCollection, View {
	let children: _VariadicView.Children
	let bounds: Range<Int>

	// A range outside the collection is the caller's mistake, and trapping on it here is what any
	// slice does; reading past the children would hand back an element of nothing.
	init(children: _VariadicView.Children, within: Range<Int>, bounds: Range<Int>) {
		precondition(bounds.clamped(to: within) == bounds, "subviews slice out of bounds")
		self.children = children
		self.bounds = bounds
	}

	public typealias SubSequence = SubviewsCollectionSlice
	public typealias Body = Never

	public var startIndex: Int {
		bounds.lowerBound
	}

	public var endIndex: Int {
		bounds.upperBound
	}

	public subscript(index: Int) -> Subview {
		precondition(bounds.contains(index), "subview index out of bounds")
		return Subview(children[index])
	}

	public subscript(bounds: Range<Int>) -> SubviewsCollectionSlice {
		SubviewsCollectionSlice(children: children, within: self.bounds, bounds: bounds)
	}

	// The children cannot be cut to a range, so a slice is drawn as its subviews one after another,
	// each the child it is.
	var each: ForEach<SubviewsCollectionSlice, Subview.ID, Subview> {
		ForEach(self) { $0 }
	}

	public var body: Never {
		fatalError("oslift: SubviewsCollectionSlice is a primitive view and has no body")
	}

	public static func _makeView(view: _GraphValue<SubviewsCollectionSlice>, inputs: _ViewInputs)
	    -> _ViewOutputs {
		OsliftWitness.makeView(view[\.each], inputs)
	}

	public static func _makeViewList(view: _GraphValue<SubviewsCollectionSlice>,
	                                 inputs: _ViewListInputs) -> _ViewListOutputs {
		OsliftWitness.makeViewList(view[\.each], inputs)
	}

	public static func _viewListCount(inputs: _ViewListCountInputs) -> Int? {
		OsliftWitness.viewListCount(ForEach<SubviewsCollectionSlice, Subview.ID, Subview>.self,
		                            inputs)
	}
}

// The tree's root: it hands the children to the transform and is the transform's result, as many
// views as that makes.
struct OsliftSubviewsRoot<Content: View>: _VariadicView_MultiViewRoot {
	let transform: (SubviewsCollection) -> Content

	func body(children: _VariadicView.Children) -> Content {
		transform(SubviewsCollection(children: children))
	}
}

@available(iOS 15.0, *)
@_originallyDefinedIn(module: "SwiftUI", iOS 15.0)
public struct GroupElementsOfContent<Subviews: View, Content: View>: View {
	let subviews: Subviews
	let transform: (SubviewsCollection) -> Content

	public var body: some View {
		_VariadicView.Tree(OsliftSubviewsRoot(transform: transform)) { subviews }
	}
}

// The initialisers the app calls, under their own names. Static functions, which is what
// @_silgen_name can be put on: the metatype is thin and the result type's parameter is fixed by the
// constraint, so neither is passed, and the rest -- the result through x8, the view, the closure,
// then each parameter's metadata and View table -- lowers as the initialiser does, read off both in
// the IR. __owned because an initialiser consumes its arguments.
extension Group {
	@_silgen_name("$s7SwiftUI5GroupV8subviews9transformACyAA0C17ElementsOfContentVyqd__qd_0_GGqd___qd_0_AA18SubviewsCollectionVctcAHRszAA4ViewRd__AaLRd_0_r0_lufC")
	public static func osliftMake<Base: View, Result: View>(
		subviews view: __owned Base,
		transform: __owned @escaping (SubviewsCollection) -> Result
	) -> Group<GroupElementsOfContent<Base, Result>>
	where Content == GroupElementsOfContent<Base, Result> {
		Group { GroupElementsOfContent(subviews: view, transform: transform) }
	}
}

@available(iOS 15.0, *)
@_originallyDefinedIn(module: "SwiftUI", iOS 15.0)
public struct ForEachSubviewCollection<Content: View>: RandomAccessCollection {
	let subviews: [Subview]

	public var startIndex: Int {
		subviews.startIndex
	}

	public var endIndex: Int {
		subviews.endIndex
	}

	public subscript(index: Int) -> Subview {
		subviews[index]
	}
}

extension ForEach {
	@_silgen_name("$s7SwiftUI7ForEachV8subviews7contentACyAA0cD17SubviewCollectionVyq0_GAA0G0V2IDVq0_Gqd___q0_AJctcAHRszALRs_AA4ViewR0_AaNRd__lufC")
	public static func osliftMake<V: View>(
		subviews view: __owned V,
		content: __owned @escaping (Subview) -> Content
	) -> ForEach<ForEachSubviewCollection<Content>, Subview.ID, Content>
	where Data == ForEachSubviewCollection<Content>, ID == Subview.ID, Content: View {
		let subviews: [Subview]
		if let all = view as? SubviewsCollection {
			subviews = Array(all)
		} else if let some = view as? SubviewsCollectionSlice {
			subviews = Array(some)
		} else if let one = view as? Subview {
			subviews = [one]
		} else {
			OsliftUnsplitViews.report(V.self)
			subviews = []
		}
		return ForEach(ForEachSubviewCollection(subviews: subviews), content: content)
	}
}

// Said once per type of view, since a body runs at every update.
enum OsliftUnsplitViews {
	private static let lock = NSLock()
	private static var reported = Set<ObjectIdentifier>()

	static func report(_ type: Any.Type) {
		lock.lock()
		defer { lock.unlock() }
		if reported.insert(ObjectIdentifier(type)).inserted {
			fputs("[oslift] ForEach(subviews:) of \(type) shows nothing: this OS has the subviews "
			      + "of a view only inside a variadic tree, after the ForEach is made\n", stderr)
		}
	}
}

// A view's static requirements asked of its own conformance. Generic, so the call is to the
// requirement through the OS's witness table, which a specialisation keeps: SwiftUI's tables are
// not visible to this module's optimiser, so it has nothing to resolve the call against.
enum OsliftWitness {
	static func makeView<V: View>(_ view: _GraphValue<V>, _ inputs: _ViewInputs) -> _ViewOutputs {
		V._makeView(view: view, inputs: inputs)
	}

	static func makeViewList<V: View>(_ view: _GraphValue<V>, _ inputs: _ViewListInputs)
	    -> _ViewListOutputs {
		V._makeViewList(view: view, inputs: inputs)
	}

	static func viewListCount<V: View>(_: V.Type, _ inputs: _ViewListCountInputs) -> Int? {
		V._viewListCount(inputs: inputs)
	}
}

// ---- container values ----
//
// iOS 18's container values, on the same variadic tree. An app marks a view with
// `.containerValue(\.key, value)` and a container reads it back from the view's subview,
// `subview.containerValues.key`; each `key` is the app's own, declared by @Entry as a property of
// ContainerValues over a private ContainerValueKey. The Claude app's drawer marks each pane with its
// tab and shows the subview whose tab is selected: with the layer's stand-ins every read was the
// key's default, no pane matched, and the main pane was empty.
//
// iOS 18 keeps the values among a view's traits, which every supported OS has: a list item's
// traits are what a _VariadicView child carries. A trait is keyed by a type, though, and the
// modifier knows only a key path into ContainerValues; and two traits of one key type on one view
// leave the outer one. So the modifier runs the key path against a ContainerValues of its own: the
// app's setter calls the subscript with its key type, and the subscript writes a trait keyed by
// OsliftContainerValueTrait<that key>. Every key has its own trait, so values written to one view
// for different keys all stay; a read of a subview asks its child for the same trait, and a key
// never written reads as its default, as on iOS 18.
//
// ContainerValues is not @frozen in the SDK, so an app has one only through these members. It holds
// an optional closure that is nil for no values, so a ContainerValues of zeros -- a typed default's,
// SectionConfiguration.containerValues being the layer's -- reads every key as its default.
// _ContainerValueWritingModifier is @frozen, and the app builds it inline from containerValue(_:_:):
// its two fields are laid out as the SDK has them. tag(for:) and hasTag(_:) answer no tag: the
// trait a tag is kept in is internal to this OS's SwiftUI, and none of the five apps imports either.
//
// OSLIFT_PROVIDES: _$s5Value7SwiftUI09ContainerA3KeyPTl
// OSLIFT_PROVIDES: _$s7SwiftUI15ContainerValuesV3tag3forxSgxm_tSHRzlF
// OSLIFT_PROVIDES: _$s7SwiftUI15ContainerValuesV6hasTagySbxSHRzlF
// OSLIFT_PROVIDES: _$s7SwiftUI15ContainerValuesVMa
// OSLIFT_PROVIDES: _$s7SwiftUI15ContainerValuesVMn
// OSLIFT_PROVIDES: _$s7SwiftUI15ContainerValuesVN
// OSLIFT_PROVIDES: _$s7SwiftUI15ContainerValuesVy5ValueQzxmcAA0cE3KeyRzluiM
// OSLIFT_PROVIDES: _$s7SwiftUI15ContainerValuesVy5ValueQzxmcAA0cE3KeyRzluig
// OSLIFT_PROVIDES: _$s7SwiftUI15ContainerValuesVy5ValueQzxmcAA0cE3KeyRzluis
// OSLIFT_PROVIDES: _$s7SwiftUI17ContainerValueKeyMp
// OSLIFT_PROVIDES: _$s7SwiftUI17ContainerValueKeyP07defaultD00D0QzvgZTj
// OSLIFT_PROVIDES: _$s7SwiftUI17ContainerValueKeyP07defaultD00D0QzvgZTq
// OSLIFT_PROVIDES: _$s7SwiftUI17ContainerValueKeyTL
// OSLIFT_PROVIDES: _$s7SwiftUI30_ContainerValueWritingModifierVMa
// OSLIFT_PROVIDES: _$s7SwiftUI30_ContainerValueWritingModifierVMn
// OSLIFT_PROVIDES: _$s7SwiftUI30_ContainerValueWritingModifierVyxGAA04ViewF0AAMc
// OSLIFT_PROVIDES: _$s7SwiftUI7SubviewV15containerValuesAA09ContainerE0Vvg
// OSLIFT_PROVIDES: _$s7SwiftUI7SubviewV15containerValuesAA09ContainerE0VvpMV

@available(iOS 15.0, *)
@_originallyDefinedIn(module: "SwiftUI", iOS 15.0)
public protocol ContainerValueKey {
	associatedtype Value
	static var defaultValue: Value { get }
}

// The trait one key's value is kept in.
struct OsliftContainerValueTrait<Key: ContainerValueKey>: _ViewTraitKey {
	static var defaultValue: Key.Value {
		Key.defaultValue
	}
}

// What a ContainerValues holds: the subview it reads, and what was written to it -- each value by
// its key, and the trait writes that put the same values on a view, in the order they were made.
struct OsliftContainerValuesState {
	var element: _VariadicView.Children.Element?
	var written: [ObjectIdentifier: Any] = [:]
	var traitWrites: [(AnyView) -> AnyView] = []
}

@available(iOS 15.0, *)
@_originallyDefinedIn(module: "SwiftUI", iOS 15.0)
public struct ContainerValues {
	// The state, held by a closure: a value that is nil as zeros, since a thick function's nil is
	// its null pointer, and kept on the heap as Swift's own -- the pack links no Swift class, whose
	// Objective-C class data the merged link cannot place. It is never mutated, only replaced.
	var state: (() -> OsliftContainerValuesState)?

	init() {
		state = nil
	}

	init(element: _VariadicView.Children.Element) {
		let state = OsliftContainerValuesState(element: element)
		self.state = { state }
	}

	public subscript<Key: ContainerValueKey>(key: Key.Type) -> Key.Value {
		get {
			// The entry is unwrapped before it is cast: a key whose Value is itself optional would
			// take a missing entry, cast as? to that optional, as a written nil, and never reach the
			// subview's trait.
			guard let current = state?() else { return Key.defaultValue }
			if let written = current.written[ObjectIdentifier(key)] {
				return written as! Key.Value
			}
			if let element = current.element {
				return element[OsliftContainerValueTrait<Key>.self]
			}
			return Key.defaultValue
		}
		set {
			var next = state?() ?? OsliftContainerValuesState()
			next.written[ObjectIdentifier(key)] = newValue
			next.traitWrites.append { view in
				AnyView(view._trait(OsliftContainerValueTrait<Key>.self, newValue))
			}
			state = { next }
		}
	}

	public func tag<V: Hashable>(for type: V.Type) -> V? {
		nil
	}

	public func hasTag<V: Hashable>(_ tag: V) -> Bool {
		false
	}

	// `view` with the traits the writes to this value make.
	func applyingTraits<V: View>(to view: V) -> AnyView {
		(state?().traitWrites ?? []).reduce(AnyView(view)) { view, write in write(view) }
	}
}

@available(iOS 15.0, *)
@_originallyDefinedIn(module: "SwiftUI", iOS 15.0)
@frozen
public struct _ContainerValueWritingModifier<Value>: ViewModifier {
	public var keyPath: WritableKeyPath<ContainerValues, Value>
	public var value: Value

	@inlinable
	public init(keyPath: WritableKeyPath<ContainerValues, Value>, value: Value) {
		self.keyPath = keyPath
		self.value = value
	}

	public func body(content: Content) -> some View {
		var values = ContainerValues()
		values[keyPath: keyPath] = value
		return values.applyingTraits(to: content)
	}
}

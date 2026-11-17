// CGRect gained Hashable after this OS, in CoreGraphics, so there is no such conformance here to
// find: a Set<CGRect> metadata lookup answers null and the caller reads a witness table out of it.
//
// The conformance cannot be written for CGRect itself -- the SDK this builds against already has
// one, so Swift calls a second redundant -- so it is written for a struct with CGRect's layout and
// cgrect_hashable.c registers the result as CGRect's. A witness is handed a pointer to the value
// and the metadata separately, and four Doubles are four Doubles either way.
//
// Hashable is resilient and comes from another module, so Swift describes this conformance with
// resilient witnesses rather than a flat table, which is what makes the descriptor worth copying:
// the runtime builds the table from it.
import CoreGraphics

// There is no canonical descriptor for CGRect to point a conformance at: it is a C struct, so
// Swift emits its nominal type descriptor into whichever module extends it. Extending it here with
// a protocol of our own is what puts `$sSo6CGRectVMn` in this image for cgrect_hashable.c to name.
public protocol OsliftAnchor {}

extension CGRect: OsliftAnchor {}

public struct OsliftCGRect: Hashable {
	public var originX: Double
	public var originY: Double
	public var sizeWidth: Double
	public var sizeHeight: Double
}

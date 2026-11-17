// UITraitCollection's iOS 17 generic subscript, `traitCollection[trait: T.self]`, where UIKit has
// none of its own (16.5); trait_values.m does the work. The value (T.Value, generic) is returned
// through x8, the collection is self in x20, and the arguments are the trait's metatype, then T's
// metadata and its UITraitDefinition conformance. The entry passes them all to C as arguments.
// oslift_call_static_getter calls a static getter witness the Swift way: the result through x8,
// the metatype as self in x20, then Self's metadata and conformance.
//
// OSLIFT_PROVIDES: _$sSo17UITraitCollectionC5UIKitEy5ValueQzxmcAC0A10DefinitionRzluig

	.text
	.p2align 2

	.globl "_$sSo17UITraitCollectionC5UIKitEy5ValueQzxmcAC0A10DefinitionRzluig"
"_$sSo17UITraitCollectionC5UIKitEy5ValueQzxmcAC0A10DefinitionRzluig":
	// (metatype x0, T x1, conformance x2) -> C (metatype, T, conformance, out, collection)
	mov	x3, x8
	mov	x4, x20
	b	_oslift_trait_collection_value

// void oslift_call_static_getter(witness x0, out x1, Self x2, conformance x3)
	.globl _oslift_call_static_getter
_oslift_call_static_getter:
	stp	x29, x30, [sp, #-32]!
	mov	x29, sp
	str	x20, [sp, #16]
	mov	x16, x0
	mov	x8, x1
	mov	x20, x2
	mov	x0, x2
	mov	x1, x3
	blr	x16
	ldr	x20, [sp, #16]
	ldp	x29, x30, [sp], #32
	ret

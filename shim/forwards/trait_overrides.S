// `traitOverrides { get set }` on a view controller, a presentation controller, a view and a
// window scene, where UIKit has none of its own (16.5, 15.x); trait_overrides.m does the work.
// UITraitOverrides is a resilient UIKit struct, so an app moves it by address: the getter writes
// the value through x8, and the setter is handed the address of a value it takes (owns) in x0.
// The receiver is self, in x20. Each entry passes them to a C function, as (receiver, address).
//
// OSLIFT_PROVIDES: _$sSo16UIViewControllerC5UIKitE14traitOverridesAC07UITraitE0Vvg
// OSLIFT_PROVIDES: _$sSo16UIViewControllerC5UIKitE14traitOverridesAC07UITraitE0Vvs
// OSLIFT_PROVIDES: _$sSo24UIPresentationControllerC5UIKitE14traitOverridesAC07UITraitE0Vvg
// OSLIFT_PROVIDES: _$sSo24UIPresentationControllerC5UIKitE14traitOverridesAC07UITraitE0Vvs
// OSLIFT_PROVIDES: _$sSo6UIViewC5UIKitE14traitOverridesAC07UITraitD0Vvg
// OSLIFT_PROVIDES: _$sSo6UIViewC5UIKitE14traitOverridesAC07UITraitD0Vvs
// OSLIFT_PROVIDES: _$sSo13UIWindowSceneC5UIKitE14traitOverridesAC07UITraitE0Vvg
// OSLIFT_PROVIDES: _$sSo13UIWindowSceneC5UIKitE14traitOverridesAC07UITraitE0Vvs

	.text
	.p2align 2

.macro GETTER name
	.globl "\name"
"\name":
	mov	x1, x8
	mov	x0, x20
	b	_oslift_trait_overrides_get_into
.endm

.macro SETTER name
	.globl "\name"
"\name":
	mov	x1, x0
	mov	x0, x20
	b	_oslift_trait_overrides_set_from
.endm

	GETTER "_$sSo16UIViewControllerC5UIKitE14traitOverridesAC07UITraitE0Vvg"
	SETTER "_$sSo16UIViewControllerC5UIKitE14traitOverridesAC07UITraitE0Vvs"
	GETTER "_$sSo24UIPresentationControllerC5UIKitE14traitOverridesAC07UITraitE0Vvg"
	SETTER "_$sSo24UIPresentationControllerC5UIKitE14traitOverridesAC07UITraitE0Vvs"
	GETTER "_$sSo6UIViewC5UIKitE14traitOverridesAC07UITraitD0Vvg"
	SETTER "_$sSo6UIViewC5UIKitE14traitOverridesAC07UITraitD0Vvs"
	GETTER "_$sSo13UIWindowSceneC5UIKitE14traitOverridesAC07UITraitE0Vvg"
	SETTER "_$sSo13UIWindowSceneC5UIKitE14traitOverridesAC07UITraitE0Vvs"

// iOS 17's trait overrides -- `traitOverrides` on a view controller, a presentation controller, a
// view and a window scene -- and the UIMutableTraits accessors for the traits every supported OS
// has (`traits.horizontalSizeClass = .compact` and the like), where UIKit has none of its own
// (16.5, 15.x). An app built for iOS 18 sets them without an availability check; as stubs, the
// overrides did nothing and every read answered zero.
//
// A UITraitOverrides is laid out as one reference to an OsliftMutableTraits (tools/mkshim.py's
// CHOSEN_LAYOUTS), so the accessors find the traits at the start of the value they are handed.
// Reading `traitOverrides` makes a fresh one over the receiver's recorded overrides, which keeps a
// copy a value, as UITraitOverrides is; writing it back records them and puts them in force the
// way the older API can:
//   - a view controller with a parent: its parent's setOverrideTraitCollection:forChild..., merged
//     over an override the app set itself; one without a parent yet, when it gets one;
//   - a presented view controller, or a presentation controller: overrideTraitCollection;
//   - a view or a window scene: recorded and read back, but not in force -- 16.5 has no per-view
//     or per-scene override (said once in the log).
// The `modify` accessors (`...VvM`) are not provided; an app that reaches one gets the layer's stub.
// The traitOverrides entry points themselves are in trait_overrides.S (the value moves by address).
//
// The accessors are generic over the UIMutableTraits conformer: its value by address in x20, its
// metadata and conformance after the arguments. A conformer other than UITraitOverrides -- which
// on these OSes only the pack makes, here and in trait_mutations.swift -- is answered with zero.
//
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE18userInterfaceIdiomSo06UIUsereF0Vvg
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE18userInterfaceIdiomSo06UIUsereF0Vvs
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE18userInterfaceStyleSo06UIUsereF0Vvg
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE18userInterfaceStyleSo06UIUsereF0Vvs
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE18userInterfaceLevelSo06UIUsereF0Vvg
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE18userInterfaceLevelSo06UIUsereF0Vvs
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE15layoutDirectionSo024UITraitEnvironmentLayoutE0Vvg
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE15layoutDirectionSo024UITraitEnvironmentLayoutE0Vvs
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE12displayScale12CoreGraphics7CGFloatVvg
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE12displayScale12CoreGraphics7CGFloatVvs
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE19horizontalSizeClassSo015UIUserInterfaceeF0Vvg
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE19horizontalSizeClassSo015UIUserInterfaceeF0Vvs
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE17verticalSizeClassSo015UIUserInterfaceeF0Vvg
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE17verticalSizeClassSo015UIUserInterfaceeF0Vvs
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE20forceTouchCapabilitySo07UIForceeF0Vvg
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE20forceTouchCapabilitySo07UIForceeF0Vvs
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE12displayGamutSo09UIDisplayE0Vvg
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE12displayGamutSo09UIDisplayE0Vvs
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE21accessibilityContrastSo015UIAccessibilityE0Vvg
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE21accessibilityContrastSo015UIAccessibilityE0Vvs
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE16legibilityWeightSo012UILegibilityE0Vvg
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE16legibilityWeightSo012UILegibilityE0Vvs
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE16activeAppearanceSo021UIUserInterfaceActiveE0Vvg
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE16activeAppearanceSo021UIUserInterfaceActiveE0Vvs
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE28preferredContentSizeCategorySo09UIContentfG0avg
// OSLIFT_PROVIDES: _$s5UIKit15UIMutableTraitsPAAE28preferredContentSizeCategorySo09UIContentfG0avs
#import <UIKit/UIKit.h>
#import <dlfcn.h>
#import <objc/runtime.h>
#import <stdint.h>

#import "trait_objects.h"

#define SWIFTCALL __attribute__((swiftcall))
// clang has no swift_self; swift_context is the parameter attribute that lowers to x20 (swiftself).
#define SWIFTSELF __attribute__((swift_context))
#define ADDRESS_MASK 0x0000007FFFFFFFFFull

static char overrides_key;   // the receiver's recorded overrides (a UITraitCollection)
static char pushed_key;      // what was last put in force for a view controller
static char custom_key;      // the receiver's recorded overrides of an app's own traits

// ---------------------------------------------------------------------------------------------
// Putting overrides in force.

static UITraitCollection *empty_collection(void) {
	return [UITraitCollection traitCollectionWithTraitsFromCollections:@[]];
}

static void push_to_parent(UIViewController *vc, UITraitCollection *traits) {
	UIViewController *parent = vc.parentViewController;
	if (parent) {
		UITraitCollection *existing = [parent overrideTraitCollectionForChildViewController:vc];
		UITraitCollection *pushed = objc_getAssociatedObject(vc, &pushed_key);
		UITraitCollection *merged = traits;
		if (existing && existing != pushed) {
			merged = [UITraitCollection traitCollectionWithTraitsFromCollections:@[existing, traits]];
		}
		objc_setAssociatedObject(vc, &pushed_key, merged, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
		[parent setOverrideTraitCollection:merged forChildViewController:vc];
	} else if (vc.presentingViewController && vc.presentationController) {
		vc.presentationController.overrideTraitCollection = traits;
	}
}

// A view controller whose overrides were set before it had a parent gets them when it does.
static IMP original_did_move;

static void did_move(UIViewController *self, SEL _cmd, UIViewController *parent) {
	((void (*)(id, SEL, id))original_did_move)(self, _cmd, parent);
	UITraitCollection *traits = objc_getAssociatedObject(self, &overrides_key);
	if (traits && parent) {
		push_to_parent(self, traits);
	}
}

static void watch_parent_changes(void) {
	static dispatch_once_t once;
	dispatch_once(&once, ^{
		Method m = class_getInstanceMethod([UIViewController class],
		                                   @selector(didMoveToParentViewController:));
		original_did_move = method_setImplementation(m, (IMP)did_move);
	});
}

static void put_in_force(id owner, UITraitCollection *traits) {
	if ([owner isKindOfClass:[UIViewController class]]) {
		watch_parent_changes();
		push_to_parent(owner, traits);
	} else if ([owner isKindOfClass:[UIPresentationController class]]) {
		((UIPresentationController *)owner).overrideTraitCollection = traits;
	} else {
		static int said;
		if (!said++) {
			fprintf(stderr, "[oslift] traitOverrides on a %s are recorded but not in force: this "
			                "OS has no per-view or per-scene trait override\n",
			        object_getClassName(owner));
		}
	}
}

// ---------------------------------------------------------------------------------------------
// traitOverrides { get set }: a fresh value at +1 over the recorded overrides; the new value taken
// (released here once read).

static id overrides_get(id owner) {
	UITraitCollection *traits = objc_getAssociatedObject(owner, &overrides_key);
	OsliftMutableTraits *value = oslift_mutable_traits_new(traits ?: empty_collection());
	NSDictionary *custom = objc_getAssociatedObject(owner, &custom_key);
	if (custom) {
		value->_custom = [custom mutableCopy];
	}
	return value;
}

static void overrides_set(id owner, id value) {
	if ([value isKindOfClass:[OsliftMutableTraits class]]) {
		UITraitCollection *traits = ((OsliftMutableTraits *)value)->_current;
		objc_setAssociatedObject(owner, &overrides_key, traits, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
		objc_setAssociatedObject(owner, &custom_key, ((OsliftMutableTraits *)value)->_custom,
		                         OBJC_ASSOCIATION_COPY_NONATOMIC);
		put_in_force(owner, traits);
	}
	[value release];
}

// trait_overrides.S's entry points: the receiver, and the address the value goes to (+1) or is
// taken from (owned, consumed here).
__attribute__((visibility("default"))) void oslift_trait_overrides_get_into(id owner, id *out) {
	*out = overrides_get(owner);
}

__attribute__((visibility("default"))) void oslift_trait_overrides_set_from(id owner, id *value) {
	overrides_set(owner, *value);
}

// ---------------------------------------------------------------------------------------------
// UIMutableTraits' trait accessors.

static OsliftMutableTraits *traits_in(const void *Self, void *value, const char *trait) {
	static const void *overrides;
	if (!overrides) {
		overrides = dlsym(RTLD_DEFAULT, "$s5UIKit16UITraitOverridesVMn");
	}
	const void *descriptor = Self ? ((const void *const *)Self)[1] : NULL;
	if (overrides && descriptor &&
	    ((uintptr_t)descriptor & ADDRESS_MASK) == ((uintptr_t)overrides & ADDRESS_MASK)) {
		id object = *(id *)value;
		return [object isKindOfClass:[OsliftMutableTraits class]] ? object : nil;
	}
	static int said;
	if (!said++) {
		fprintf(stderr, "[oslift] UIMutableTraits.%s on a conformer this OS cannot edit; it "
		                "answers zero and drops what is set\n", trait);
	}
	return nil;
}

#define TRAIT(Type, getter, Setter, getsym, setsym)                                            \
	SWIFTCALL Type oslift_trait_get_##getter(const void *Self, const void *conformance,        \
	                                         void *value SWIFTSELF) __asm__(getsym);           \
	SWIFTCALL Type oslift_trait_get_##getter(const void *Self, const void *conformance,        \
	                                         void *value SWIFTSELF) {                          \
		OsliftMutableTraits *traits = traits_in(Self, value, #getter);                      \
		return traits ? [traits getter] : (Type)0;                                          \
	}                                                                                          \
	SWIFTCALL void oslift_trait_set_##getter(Type new_value, const void *Self,                 \
	                                         const void *conformance, void *value SWIFTSELF)   \
	    __asm__(setsym);                                                                       \
	SWIFTCALL void oslift_trait_set_##getter(Type new_value, const void *Self,                 \
	                                         const void *conformance, void *value SWIFTSELF) { \
		[traits_in(Self, value, #getter) set##Setter:new_value];                            \
	}

#define P "_$s5UIKit15UIMutableTraitsPAAE"
TRAIT(UIUserInterfaceIdiom, userInterfaceIdiom, UserInterfaceIdiom,
      P "18userInterfaceIdiomSo06UIUsereF0Vvg", P "18userInterfaceIdiomSo06UIUsereF0Vvs")
TRAIT(UIUserInterfaceStyle, userInterfaceStyle, UserInterfaceStyle,
      P "18userInterfaceStyleSo06UIUsereF0Vvg", P "18userInterfaceStyleSo06UIUsereF0Vvs")
TRAIT(UIUserInterfaceLevel, userInterfaceLevel, UserInterfaceLevel,
      P "18userInterfaceLevelSo06UIUsereF0Vvg", P "18userInterfaceLevelSo06UIUsereF0Vvs")
TRAIT(UITraitEnvironmentLayoutDirection, layoutDirection, LayoutDirection,
      P "15layoutDirectionSo024UITraitEnvironmentLayoutE0Vvg",
      P "15layoutDirectionSo024UITraitEnvironmentLayoutE0Vvs")
TRAIT(CGFloat, displayScale, DisplayScale, P "12displayScale12CoreGraphics7CGFloatVvg",
      P "12displayScale12CoreGraphics7CGFloatVvs")
TRAIT(UIUserInterfaceSizeClass, horizontalSizeClass, HorizontalSizeClass,
      P "19horizontalSizeClassSo015UIUserInterfaceeF0Vvg",
      P "19horizontalSizeClassSo015UIUserInterfaceeF0Vvs")
TRAIT(UIUserInterfaceSizeClass, verticalSizeClass, VerticalSizeClass,
      P "17verticalSizeClassSo015UIUserInterfaceeF0Vvg",
      P "17verticalSizeClassSo015UIUserInterfaceeF0Vvs")
TRAIT(UIForceTouchCapability, forceTouchCapability, ForceTouchCapability,
      P "20forceTouchCapabilitySo07UIForceeF0Vvg", P "20forceTouchCapabilitySo07UIForceeF0Vvs")
TRAIT(UIDisplayGamut, displayGamut, DisplayGamut, P "12displayGamutSo09UIDisplayE0Vvg",
      P "12displayGamutSo09UIDisplayE0Vvs")
TRAIT(UIAccessibilityContrast, accessibilityContrast, AccessibilityContrast,
      P "21accessibilityContrastSo015UIAccessibilityE0Vvg",
      P "21accessibilityContrastSo015UIAccessibilityE0Vvs")
TRAIT(UILegibilityWeight, legibilityWeight, LegibilityWeight,
      P "16legibilityWeightSo012UILegibilityE0Vvg", P "16legibilityWeightSo012UILegibilityE0Vvs")
TRAIT(UIUserInterfaceActiveAppearance, activeAppearance, ActiveAppearance,
      P "16activeAppearanceSo021UIUserInterfaceActiveE0Vvg",
      P "16activeAppearanceSo021UIUserInterfaceActiveE0Vvs")

// The content size category is a string: answered at +1, and the new one taken owned.
SWIFTCALL id oslift_trait_get_size_category(const void *Self, const void *conformance,
                                            void *value SWIFTSELF)
    __asm__(P "28preferredContentSizeCategorySo09UIContentfG0avg");
SWIFTCALL id oslift_trait_get_size_category(const void *Self, const void *conformance,
                                            void *value SWIFTSELF) {
	OsliftMutableTraits *traits = traits_in(Self, value, "preferredContentSizeCategory");
	return [(traits ? traits.preferredContentSizeCategory : UIContentSizeCategoryUnspecified)
	    retain];
}

SWIFTCALL void oslift_trait_set_size_category(id new_value, const void *Self,
                                              const void *conformance, void *value SWIFTSELF)
    __asm__(P "28preferredContentSizeCategorySo09UIContentfG0avs");
SWIFTCALL void oslift_trait_set_size_category(id new_value, const void *Self,
                                              const void *conformance, void *value SWIFTSELF) {
	[traits_in(Self, value, "preferredContentSizeCategory")
	    setPreferredContentSizeCategory:new_value];
	[new_value release];
}
#undef P

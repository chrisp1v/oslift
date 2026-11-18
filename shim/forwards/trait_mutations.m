// iOS 17's block-built trait collections, +[UITraitCollection traitCollectionWithTraits:] and
// -[UITraitCollection traitCollectionByModifyingTraits:], where UIKit has none of its own (16.5,
// 15.x): the block is handed an object conforming to UIMutableTraits, edits it, and the collection
// that comes back has those traits. Goodnotes 7.1.36 sent the first one and died on
// "unrecognized selector". trait_mutations.swift forwards the Swift overlay (init(mutations:),
// modifyingTraits(_:)) here.
//
// Built from what every supported OS has: one collection per trait, +traitCollectionWith...:, and
// +traitCollectionWithTraitsFromCollections:, the later collection winning. Each trait the older
// API can express is real -- its getter answers the value in effect, its setter records a
// one-trait collection over the base -- and every other UIMutableTraits member (the generic
// value-for-trait accessors, custom traits, the iOS 17-and-later traits) answers zero or nil and
// its setter is accepted and dropped, as there is no older trait to carry it.
#import <UIKit/UIKit.h>
#import <dlfcn.h>
#import <objc/runtime.h>

#import "trait_objects.h"

@implementation OsliftMutableTraits

- (void)dealloc {
	[_current release];
	[_custom release];
	[super dealloc];
}

- (void)apply:(UITraitCollection *)trait {
	UITraitCollection *next =
	    [UITraitCollection traitCollectionWithTraitsFromCollections:@[_current, trait]];
	[_current release];
	_current = [next retain];
}

#define OSLIFT_TRAIT(Type, getter, Setter, constructor)                                        \
	- (Type)getter {                                                                        \
		return _current.getter;                                                             \
	}                                                                                       \
	- (void)set##Setter:(Type)value {                                                       \
		[self apply:[UITraitCollection constructor:value]];                                 \
	}

OSLIFT_TRAIT(UIUserInterfaceIdiom, userInterfaceIdiom, UserInterfaceIdiom,
             traitCollectionWithUserInterfaceIdiom)
OSLIFT_TRAIT(UIUserInterfaceStyle, userInterfaceStyle, UserInterfaceStyle,
             traitCollectionWithUserInterfaceStyle)
OSLIFT_TRAIT(UITraitEnvironmentLayoutDirection, layoutDirection, LayoutDirection,
             traitCollectionWithLayoutDirection)
OSLIFT_TRAIT(CGFloat, displayScale, DisplayScale, traitCollectionWithDisplayScale)
OSLIFT_TRAIT(UIUserInterfaceSizeClass, horizontalSizeClass, HorizontalSizeClass,
             traitCollectionWithHorizontalSizeClass)
OSLIFT_TRAIT(UIUserInterfaceSizeClass, verticalSizeClass, VerticalSizeClass,
             traitCollectionWithVerticalSizeClass)
OSLIFT_TRAIT(UIForceTouchCapability, forceTouchCapability, ForceTouchCapability,
             traitCollectionWithForceTouchCapability)
OSLIFT_TRAIT(UIContentSizeCategory, preferredContentSizeCategory, PreferredContentSizeCategory,
             traitCollectionWithPreferredContentSizeCategory)
OSLIFT_TRAIT(UIDisplayGamut, displayGamut, DisplayGamut, traitCollectionWithDisplayGamut)
OSLIFT_TRAIT(UIAccessibilityContrast, accessibilityContrast, AccessibilityContrast,
             traitCollectionWithAccessibilityContrast)
OSLIFT_TRAIT(UIUserInterfaceLevel, userInterfaceLevel, UserInterfaceLevel,
             traitCollectionWithUserInterfaceLevel)
OSLIFT_TRAIT(UILegibilityWeight, legibilityWeight, LegibilityWeight,
             traitCollectionWithLegibilityWeight)
OSLIFT_TRAIT(UIUserInterfaceActiveAppearance, activeAppearance, ActiveAppearance,
             traitCollectionWithActiveAppearance)

// Any other UIMutableTraits member: a setter that takes its value and keeps nothing, a getter
// that answers zero (nil for an object). One IMP serves every shape: the arguments are ignored and
// x0 is the result for an integer, a BOOL and an object alike.
static id oslift_mutable_traits_nothing(id self, SEL _cmd) {
	return nil;
}

+ (BOOL)resolveInstanceMethod:(SEL)sel {
	const char *name = sel_getName(sel);
	BOOL setter = strncmp(name, "set", 3) == 0;
	class_addMethod(self, sel, (IMP)oslift_mutable_traits_nothing, setter ? "v@:@" : "@@:");
	return YES;
}

@end

OsliftMutableTraits *oslift_mutable_traits_new(UITraitCollection *base) {
	OsliftMutableTraits *traits = [[OsliftMutableTraits alloc] init];
	traits->_current = [base retain];
	return traits;
}

// The collection a block makes, starting from base.
static UITraitCollection *build(UITraitCollection *base, void (^mutations)(id)) {
	OsliftMutableTraits *traits = oslift_mutable_traits_new(base);
	if (mutations) {
		mutations(traits);
	}
	UITraitCollection *result = [[traits->_current retain] autorelease];
	[traits release];
	return result;
}

static UITraitCollection *with_traits(id self, SEL _cmd, void (^mutations)(id)) {
	return build([UITraitCollection traitCollectionWithTraitsFromCollections:@[]], mutations);
}

static UITraitCollection *by_modifying(UITraitCollection *self, SEL _cmd, void (^mutations)(id)) {
	return build(self, mutations);
}

static BOOL uikit_implements(Class cls, SEL sel) {
	Method method = class_getInstanceMethod(cls, sel);
	Dl_info info;
	return method && dladdr((const void *)method_getImplementation(method), &info) &&
	       info.dli_fname && strstr(info.dli_fname, "/UIKitCore");
}

__attribute__((constructor)) static void oslift_install_trait_mutations(void) {
	Class cls = [UITraitCollection class];
	SEL with = @selector(traitCollectionWithTraits:);
	SEL modifying = @selector(traitCollectionByModifyingTraits:);
	if (uikit_implements(object_getClass(cls), with)) {
		return;
	}
	class_replaceMethod(object_getClass(cls), with, (IMP)with_traits, "@@:@?");
	class_replaceMethod(cls, modifying, (IMP)by_modifying, "@@:@?");
	fprintf(stderr, "[oslift] trait collections built from blocks: +traitCollectionWithTraits: and "
	                "-traitCollectionByModifyingTraits: over this OS's per-trait collections\n");
}

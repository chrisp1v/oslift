// The object that stands for UIKit's iOS 17 mutable traits on an OS without them: a block-built
// trait collection's argument (trait_mutations.m), and the value inside a UITraitOverrides
// (trait_overrides.m, whose stand-in is laid out as this one reference -- tools/mkshim.py's
// CHOSEN_LAYOUTS). It holds the collection the edits so far make; each older trait's getter
// answers it, each setter layers a one-trait collection over it.
#import <UIKit/UIKit.h>

@interface OsliftMutableTraits : NSObject {
	@public
	UITraitCollection *_current;
	// An app's own traits set through the typed subscripts (trait_typed.m): the trait's metadata
	// (an NSNumber of its address) to its value (an NSNumber). Nil until one is set.
	NSMutableDictionary *_custom;
}
- (void)apply:(UITraitCollection *)trait;
// The traits the older API can express (trait_mutations.m implements each getter and setter).
@property(nonatomic) UIUserInterfaceIdiom userInterfaceIdiom;
@property(nonatomic) UIUserInterfaceStyle userInterfaceStyle;
@property(nonatomic) UITraitEnvironmentLayoutDirection layoutDirection;
@property(nonatomic) CGFloat displayScale;
@property(nonatomic) UIUserInterfaceSizeClass horizontalSizeClass;
@property(nonatomic) UIUserInterfaceSizeClass verticalSizeClass;
@property(nonatomic) UIForceTouchCapability forceTouchCapability;
@property(nonatomic, copy) UIContentSizeCategory preferredContentSizeCategory;
@property(nonatomic) UIDisplayGamut displayGamut;
@property(nonatomic) UIAccessibilityContrast accessibilityContrast;
@property(nonatomic) UIUserInterfaceLevel userInterfaceLevel;
@property(nonatomic) UILegibilityWeight legibilityWeight;
@property(nonatomic) UIUserInterfaceActiveAppearance activeAppearance;
@end

// A new traits object, at +1, over base (retained).
OsliftMutableTraits *oslift_mutable_traits_new(UITraitCollection *base);

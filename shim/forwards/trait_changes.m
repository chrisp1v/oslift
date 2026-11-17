// iOS 17's trait change registration -- -registerForTraitChanges:withHandler:, ...withTarget:action:,
// ...withAction: and -unregisterForTraitChanges: on every trait environment (UIView,
// UIViewController, UIPresentationController, UIWindowScene) -- where the OS has none of its own:
// 16.5 and 15.x. iOS 17 deprecated -traitCollectionDidChange: in its favour, so an app built for
// iOS 18 registers for every appearance change this way and never overrides the old method; with
// the layer's stub its handlers never ran, and the Swift overlay's result was garbage
// (trait_changes.swift forwards that overlay here, so Objective-C and Swift callers share this).
//
// Built on what every supported OS has: -traitCollectionDidChange:, which UIKit sends each of these
// on every change, is wrapped -- per class, the first time anything registers -- to run the
// registrations stored on the object after UIKit's own implementation. Coarser than iOS 17 in one
// way: the traits a registration names are not compared one by one (16.5 has no UITraitDefinition
// classes to name them by), so a handler runs on any change of the trait collection, which is what
// an app's handler re-reading its traits is written to tolerate. A subclass that overrides
// -traitCollectionDidChange: without calling super hides the change, as it would from UIKit.
//
// Installed only where the selector is not UIKit's own: the method stand-ins (objc_standins.x) may
// have added an empty one, which these replace; an OS whose UIKit implements it is left alone.
#import <UIKit/UIKit.h>
#import <dlfcn.h>
#import <objc/message.h>
#import <objc/runtime.h>

@interface OsliftTraitChangeRegistration : NSObject <NSCopying>
@property (nonatomic, copy) void (^handler)(id environment, UITraitCollection *previous);
@end

@implementation OsliftTraitChangeRegistration
- (id)copyWithZone:(NSZone *)zone {
	return [self retain];
}
- (void)dealloc {
	[_handler release];
	[super dealloc];
}
@end

static char registrations_key;

static NSMutableArray *registrations_of(id object, BOOL create) {
	NSMutableArray *list = objc_getAssociatedObject(object, &registrations_key);
	if (!list && create) {
		list = [NSMutableArray array];
		objc_setAssociatedObject(object, &registrations_key, list, OBJC_ASSOCIATION_RETAIN);
	}
	return list;
}

// The original -traitCollectionDidChange: of each class wrapped, by class.
static NSMutableDictionary *wrapped_originals;

static void run_registrations(id self, UITraitCollection *previous) {
	if (!previous) {
		return;  // the first trait collection, which iOS 17 does not report as a change
	}
	UITraitCollection *now = [(id<UITraitEnvironment>)self traitCollection];
	if ([now isEqual:previous]) {
		return;
	}
	NSArray *list = [[registrations_of(self, NO) copy] autorelease];
	for (OsliftTraitChangeRegistration *registration in list) {
		registration.handler(self, previous);
	}
}

// Wraps cls's -traitCollectionDidChange: once. The wrapper looks the original up by the class it is
// installed on rather than capturing it, so a subclass that calls super reaches its superclass's.
static void wrap_trait_change(Class cls) {
	@synchronized([OsliftTraitChangeRegistration class]) {
		if (!wrapped_originals) {
			wrapped_originals = [[NSMutableDictionary alloc] init];
		}
		NSValue *key = [NSValue valueWithPointer:(__bridge const void *)cls];
		if (wrapped_originals[key]) {
			return;
		}
		SEL sel = @selector(traitCollectionDidChange:);
		Method method = class_getInstanceMethod(cls, sel);
		if (!method) {
			return;
		}
		IMP original = method_getImplementation(method);
		wrapped_originals[key] = [NSValue valueWithPointer:(const void *)original];
		IMP wrapper = imp_implementationWithBlock(^(id self, UITraitCollection *previous) {
			((void (*)(id, SEL, UITraitCollection *))original)(self, sel, previous);
			run_registrations(self, previous);
		});
		class_replaceMethod(cls, sel, wrapper, method_getTypeEncoding(method));
	}
}

// The trait environment class among the four that object is, for the wrapper to go on.
static Class environment_class(id object) {
	Class roots[] = {[UIView class], [UIViewController class], [UIPresentationController class],
	                 NSClassFromString(@"UIWindowScene")};
	for (size_t i = 0; i < sizeof(roots) / sizeof(roots[0]); i++) {
		if (roots[i] && [object isKindOfClass:roots[i]]) {
			return roots[i];
		}
	}
	return Nil;
}

static id register_handler(id self, void (^handler)(id, UITraitCollection *)) {
	Class root = environment_class(self);
	if (root) {
		wrap_trait_change(root);
	}
	OsliftTraitChangeRegistration *registration =
	    [[[OsliftTraitChangeRegistration alloc] init] autorelease];
	registration.handler = handler;
	[registrations_of(self, YES) addObject:registration];
	return registration;
}

static id register_with_handler(id self, SEL _cmd, NSArray *traits,
                                void (^handler)(id, UITraitCollection *)) {
	return register_handler(self, handler);
}

// An action takes up to two arguments, the environment and the previous traits; extra ones are
// ignored by a method that takes fewer.
static id register_with_target(id self, SEL _cmd, NSArray *traits, id target, SEL action) {
	__unsafe_unretained id weak_target = target;  // the caller keeps its target, as UIKit's does
	return register_handler(self, ^(id environment, UITraitCollection *previous) {
		((void (*)(id, SEL, id, UITraitCollection *))objc_msgSend)(weak_target, action,
		                                                           environment, previous);
	});
}

static id register_with_action(id self, SEL _cmd, NSArray *traits, SEL action) {
	return register_with_target(self, _cmd, traits, self, action);
}

static void unregister(id self, SEL _cmd, id registration) {
	[registrations_of(self, NO) removeObjectIdenticalTo:registration];
}

// Whether cls's implementation of sel is UIKit's own -- an OS that has the API.
static BOOL uikit_implements(Class cls, SEL sel) {
	Method method = class_getInstanceMethod(cls, sel);
	Dl_info info;
	return method && dladdr((const void *)method_getImplementation(method), &info) &&
	       info.dli_fname && strstr(info.dli_fname, "/UIKitCore");
}

__attribute__((constructor)) static void oslift_install_trait_changes(void) {
	Class classes[] = {[UIView class], [UIViewController class], [UIPresentationController class],
	                   NSClassFromString(@"UIWindowScene")};
	struct {
		SEL sel;
		IMP imp;
		const char *types;
	} methods[] = {
	    {@selector(registerForTraitChanges:withHandler:), (IMP)register_with_handler, "@@:@@?"},
	    {@selector(registerForTraitChanges:withTarget:action:), (IMP)register_with_target,
	     "@@:@@:"},
	    {@selector(registerForTraitChanges:withAction:), (IMP)register_with_action, "@@:@:"},
	    {@selector(unregisterForTraitChanges:), (IMP)unregister, "v@:@"},
	};
	unsigned installed = 0;
	for (size_t c = 0; c < sizeof(classes) / sizeof(classes[0]); c++) {
		if (!classes[c] || uikit_implements(classes[c], methods[0].sel)) {
			continue;
		}
		for (size_t m = 0; m < sizeof(methods) / sizeof(methods[0]); m++) {
			class_replaceMethod(classes[c], methods[m].sel, methods[m].imp, methods[m].types);
			installed++;
		}
	}
	if (installed) {
		fprintf(stderr, "[oslift] trait change registration: %u method(s) on this OS's trait "
		                "environments, over -traitCollectionDidChange:\n", installed);
	}
}

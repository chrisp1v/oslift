// iOS 18's tab API -- UITab, UITabGroup, UISearchTab, and UITabBarController's initWithTabs:,
// tabs, selectedTab and tabForIdentifier: -- and iOS 26's UITabAccessory, where UIKit has none of
// them (16.5, 17.0). An app built for 18 builds its tab bar from tabs with no availability check:
// the Apple Store app (18.0 build) formed [UITab]? from a class that was not there and died on the
// null metadata. The layer leaves a missing class nil, which is right for an app that tests a weak
// class first; one that cannot test gets these real classes from the pack.
//
// The tab bar stays UIKit's own: the root tabs become the controller's viewControllers, each the
// view controller its tab's provider makes, with the tab's title, image and badge on its
// tabBarItem, and selection goes through selectedIndex. A group stands in the bar as its own view
// controller if its provider makes one, else as its selected (or default, or first) child's. A
// search tab carries the system search item, as on 18. The 18 delegate methods are called from the
// older ones UIKit sends. What 16.5's tab bar cannot show is kept and not drawn: the sidebar, the
// bottom accessory, subtitles, placements. Every class and method here is installed only where
// UIKit does not have it.
//
// Without ARC, like the rest of the shim.
//
// OSLIFT_PROVIDES: _OBJC_CLASS_$_UITab
// OSLIFT_PROVIDES: _OBJC_METACLASS_$_UITab
// OSLIFT_PROVIDES: _OBJC_CLASS_$_UITabGroup
// OSLIFT_PROVIDES: _OBJC_METACLASS_$_UITabGroup
// OSLIFT_PROVIDES: _OBJC_CLASS_$_UISearchTab
// OSLIFT_PROVIDES: _OBJC_METACLASS_$_UISearchTab
// OSLIFT_PROVIDES: _OBJC_CLASS_$_UITabAccessory
// OSLIFT_PROVIDES: _OBJC_METACLASS_$_UITabAccessory
#import <UIKit/UIKit.h>
#import <dlfcn.h>
#import <objc/message.h>
#import <objc/runtime.h>

typedef UIViewController * (^OsliftTabProvider)(id tab);

static char tab_key;          // a view controller's tab
static char tabs_key;         // a tab bar controller's root tabs
static char accessory_key;    // its bottom accessory
static char selected_key;     // the tab it last reported selected, for previousTab

@class UITabGroup;

@interface UITab : NSObject {
	NSString *_identifier;
	OsliftTabProvider _provider;
	UIViewController *_viewController;
}
@property(nonatomic, copy) NSString *title;
@property(nonatomic, retain) UIImage *image;
@property(nonatomic, retain) UIImage *selectedImage;
@property(nonatomic, copy) NSString *subtitle;
@property(nonatomic, copy) NSString *badgeValue;
@property(nonatomic, assign) NSInteger preferredPlacement;
@property(nonatomic, retain) id userInfo;
@property(nonatomic, assign, getter=isEnabled) BOOL enabled;
@property(nonatomic, assign, getter=isHidden) BOOL hidden;
@property(nonatomic, assign, getter=isHiddenByDefault) BOOL hiddenByDefault;
@property(nonatomic, assign) BOOL allowsHiding;
@property(nonatomic, copy) NSString *accessibilityIdentifier;
@property(nonatomic, assign) UITabGroup *parent;              // weak
@property(nonatomic, assign) UITabBarController *tabBarController;  // weak
@end

@interface UITabGroup : UITab
@property(nonatomic, copy) NSArray *children;
@property(nonatomic, retain) UITab *selectedChild;
@property(nonatomic, copy) NSString *defaultChildIdentifier;
@property(nonatomic, assign) BOOL allowsReordering;
@property(nonatomic, copy) NSArray *displayOrderIdentifiers;
@property(nonatomic, retain) UINavigationController *managingNavigationController;
@property(nonatomic, copy) NSArray *sidebarActions;
@property(nonatomic, assign) NSInteger sidebarAppearance;
@property(nonatomic, assign) BOOL isSidebarDestination;
@property(nonatomic, assign, getter=isCollapsedByDefault) BOOL collapsedByDefault;
@end

@interface UISearchTab : UITab
@property(nonatomic, assign) BOOL automaticallyActivatesSearch;
@end

@interface UITabAccessory : NSObject
@property(nonatomic, retain, readonly) UIView *contentView;
@end

// ---------------------------------------------------------------------------------------------

@implementation UITab

- (instancetype)initWithTitle:(NSString *)title
                        image:(UIImage *)image
                   identifier:(NSString *)identifier
       viewControllerProvider:(OsliftTabProvider)provider {
	if ((self = [super init])) {
		_title = [title copy];
		_image = [image retain];
		_identifier = [identifier copy];
		_provider = [provider copy];
		_enabled = YES;
		_allowsHiding = YES;
	}
	return self;
}

- (void)dealloc {
	[_title release];
	[_image release];
	[_selectedImage release];
	[_subtitle release];
	[_badgeValue release];
	[_userInfo release];
	[_accessibilityIdentifier release];
	[_identifier release];
	[_provider release];
	if (_viewController) {
		objc_setAssociatedObject(_viewController, &tab_key, nil, OBJC_ASSOCIATION_ASSIGN);
	}
	[_viewController release];
	[super dealloc];
}

- (NSString *)identifier {
	return _identifier;
}

- (UITabGroup *)managingTabGroup {
	return self.parent;
}

- (BOOL)hasVisiblePlacement {
	return !self.hidden;
}

// The item the tab bar shows for this tab, kept in step with the tab.
- (void)osliftUpdateItem {
	UITabBarItem *item = _viewController.tabBarItem;
	if (!item) {
		return;
	}
	item.title = self.title;
	item.image = self.image;
	if (self.selectedImage) {
		item.selectedImage = self.selectedImage;
	}
	item.badgeValue = self.badgeValue;
	item.enabled = self.enabled;
	item.accessibilityIdentifier = self.accessibilityIdentifier;
}

- (UIViewController *)viewController {
	if (!_viewController && _provider) {
		_viewController = [_provider(self) retain];
		if (_viewController) {
			objc_setAssociatedObject(_viewController, &tab_key, self, OBJC_ASSOCIATION_ASSIGN);
			[self osliftUpdateItem];
		}
	}
	return _viewController;
}

#define OSLIFT_TAB_SETTER(Type, name, Name, retainer)                                          \
	-(void)set##Name : (Type)value {                                                       \
		if (_##name != value) {                                                            \
			[_##name release];                                                         \
			_##name = [value retainer];                                                \
		}                                                                                  \
		[self osliftUpdateItem];                                                           \
	}
OSLIFT_TAB_SETTER(NSString *, title, Title, copy)
OSLIFT_TAB_SETTER(UIImage *, image, Image, retain)
OSLIFT_TAB_SETTER(UIImage *, selectedImage, SelectedImage, retain)
OSLIFT_TAB_SETTER(NSString *, badgeValue, BadgeValue, copy)

- (void)setEnabled:(BOOL)enabled {
	_enabled = enabled;
	[self osliftUpdateItem];
}

- (void)setHidden:(BOOL)hidden {
	BOOL changed = _hidden != hidden;
	_hidden = hidden;
	UITabBarController *bar = self.tabBarController;
	if (changed && bar) {
		NSArray *tabs = ((id (*)(id, SEL))objc_msgSend)(bar, @selector(tabs));
		((void (*)(id, SEL, id))objc_msgSend)(bar, @selector(setTabs:), tabs);
	}
}

- (NSString *)description {
	return [NSString stringWithFormat:@"<%@ %p %@ \"%@\">", self.class, self, _identifier, _title];
}

@end

// ---------------------------------------------------------------------------------------------

@implementation UITabGroup

- (instancetype)initWithTitle:(NSString *)title
                        image:(UIImage *)image
                   identifier:(NSString *)identifier
                     children:(NSArray *)children
       viewControllerProvider:(OsliftTabProvider)provider {
	if ((self = [super initWithTitle:title image:image identifier:identifier
	          viewControllerProvider:provider])) {
		self.children = children;
	}
	return self;
}

- (void)dealloc {
	for (UITab *child in _children) {
		child.parent = nil;
	}
	[_children release];
	[_selectedChild release];
	[_defaultChildIdentifier release];
	[_displayOrderIdentifiers release];
	[_managingNavigationController release];
	[_sidebarActions release];
	[super dealloc];
}

- (void)setChildren:(NSArray *)children {
	for (UITab *child in _children) {
		child.parent = nil;
	}
	[_children release];
	_children = [children copy];
	for (UITab *child in _children) {
		child.parent = self;
	}
}

- (NSArray *)displayOrder {
	return self.children;
}

- (UITab *)tabForIdentifier:(NSString *)identifier {
	for (UITab *child in self.children) {
		if ([child.identifier isEqualToString:identifier]) {
			return child;
		}
		if ([child isKindOfClass:[UITabGroup class]]) {
			UITab *found = [(UITabGroup *)child tabForIdentifier:identifier];
			if (found) {
				return found;
			}
		}
	}
	return nil;
}

// The child the group stands for in a tab bar.
- (UITab *)osliftShownChild {
	if (self.selectedChild) {
		return self.selectedChild;
	}
	if (self.defaultChildIdentifier) {
		UITab *child = [self tabForIdentifier:self.defaultChildIdentifier];
		if (child) {
			return child;
		}
	}
	return self.children.firstObject;
}

- (UIViewController *)viewController {
	UIViewController *own = [super viewController];
	if (own) {
		return own;
	}
	UIViewController *child = [self osliftShownChild].viewController;
	if (child) {
		// The bar shows the group, not the child.
		child.tabBarItem.title = self.title;
		child.tabBarItem.image = self.image;
		child.tabBarItem.badgeValue = self.badgeValue;
	}
	return child;
}

@end

// ---------------------------------------------------------------------------------------------

@implementation UISearchTab

+ (NSString *)identifier {
	return @"com.apple.UIKit.UISearchTab";
}

- (instancetype)initWithViewControllerProvider:(OsliftTabProvider)provider {
	return [super initWithTitle:nil image:nil identifier:[UISearchTab identifier]
	     viewControllerProvider:provider];
}

- (void)osliftUpdateItem {
	UIViewController *vc = _viewController;
	if (vc && vc.tabBarItem.tag != 0x5e) {
		UITabBarItem *item = [[UITabBarItem alloc] initWithTabBarSystemItem:UITabBarSystemItemSearch
		                                                               tag:0x5e];
		vc.tabBarItem = item;
		[item release];
	}
	vc.tabBarItem.badgeValue = self.badgeValue;
}

@end

// ---------------------------------------------------------------------------------------------

@implementation UITabAccessory {
	UIView *_contentView;
}

- (instancetype)initWithContentView:(UIView *)contentView {
	if ((self = [super init])) {
		_contentView = [contentView retain];
	}
	return self;
}

- (void)dealloc {
	[_contentView release];
	[super dealloc];
}

- (UIView *)contentView {
	return _contentView;
}

@end

// ---------------------------------------------------------------------------------------------
// UITabBarController.

static NSArray *root_tabs(UITabBarController *self) {
	return objc_getAssociatedObject(self, &tabs_key) ?: @[];
}

// The root tab a view controller in the bar belongs to.
static UITab *root_tab_for(UITabBarController *self, UIViewController *vc) {
	for (UITab *tab in root_tabs(self)) {
		if (!tab.hidden && tab.viewController == vc) {
			return tab;
		}
	}
	return objc_getAssociatedObject(vc, &tab_key);
}

static void set_tabs_animated(UITabBarController *self, SEL _cmd, NSArray *tabs, BOOL animated) {
	(void)_cmd;
	for (UITab *tab in root_tabs(self)) {
		tab.tabBarController = nil;
	}
	objc_setAssociatedObject(self, &tabs_key, [[tabs copy] autorelease],
	                         OBJC_ASSOCIATION_RETAIN_NONATOMIC);
	NSMutableArray *vcs = [NSMutableArray array];
	for (UITab *tab in tabs) {
		tab.tabBarController = self;
		if (tab.hidden) {
			continue;
		}
		UIViewController *vc = tab.viewController;
		if (vc) {
			[vcs addObject:vc];
		}
	}
	[self setViewControllers:vcs animated:animated];
}

static void set_tabs(UITabBarController *self, SEL _cmd, NSArray *tabs) {
	set_tabs_animated(self, _cmd, tabs, NO);
}

static NSArray *get_tabs(UITabBarController *self, SEL _cmd) {
	(void)_cmd;
	return root_tabs(self);
}

static id init_with_tabs(UITabBarController *self, SEL _cmd, NSArray *tabs) {
	(void)_cmd;
	self = [self initWithNibName:nil bundle:nil];
	if (self) {
		set_tabs_animated(self, NULL, tabs, NO);
	}
	return self;
}

static UITab *get_selected_tab(UITabBarController *self, SEL _cmd) {
	(void)_cmd;
	UIViewController *vc = self.selectedViewController;
	return vc ? root_tab_for(self, vc) : nil;
}

static void set_selected_tab(UITabBarController *self, SEL _cmd, UITab *tab) {
	(void)_cmd;
	// A child of a group is shown by selecting the group with that child.
	UITab *root = tab;
	while (root.parent) {
		root.parent.selectedChild = root;
		root = root.parent;
	}
	UIViewController *vc = root.viewController;
	if (vc && [self.viewControllers containsObject:vc]) {
		self.selectedViewController = vc;
		objc_setAssociatedObject(self, &selected_key, tab, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
	}
}

static UITab *tab_for_identifier(UITabBarController *self, SEL _cmd, NSString *identifier) {
	(void)_cmd;
	for (UITab *tab in root_tabs(self)) {
		if ([tab.identifier isEqualToString:identifier]) {
			return tab;
		}
		if ([tab isKindOfClass:[UITabGroup class]]) {
			UITab *found = [(UITabGroup *)tab tabForIdentifier:identifier];
			if (found) {
				return found;
			}
		}
	}
	return nil;
}

static UITabAccessory *get_accessory(UITabBarController *self, SEL _cmd) {
	(void)_cmd;
	return objc_getAssociatedObject(self, &accessory_key);
}

static void set_accessory(UITabBarController *self, SEL _cmd, UITabAccessory *accessory) {
	(void)_cmd;
	objc_setAssociatedObject(self, &accessory_key, accessory, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

static void set_accessory_animated(UITabBarController *self, SEL _cmd, UITabAccessory *accessory,
                                   BOOL animated) {
	(void)animated;
	set_accessory(self, _cmd, accessory);
}

static UITab *vc_tab(UIViewController *self, SEL _cmd) {
	(void)_cmd;
	return objc_getAssociatedObject(self, &tab_key);
}

// ---------------------------------------------------------------------------------------------
// The 18 delegate methods, from the older ones UIKit sends. Added to the delegate's class when the
// delegate is set, only where it has the newer method and not the older one.

static BOOL bridge_should_select(id self, SEL _cmd, UITabBarController *controller,
                                 UIViewController *vc) {
	(void)_cmd;
	UITab *tab = root_tab_for(controller, vc);
	if (!tab) {
		return YES;
	}
	return ((BOOL (*)(id, SEL, id, id))objc_msgSend)(
	    self, @selector(tabBarController:shouldSelectTab:), controller, tab);
}

static void bridge_did_select(id self, SEL _cmd, UITabBarController *controller,
                              UIViewController *vc) {
	(void)_cmd;
	UITab *tab = root_tab_for(controller, vc);
	if (!tab) {
		return;
	}
	UITab *previous = [[objc_getAssociatedObject(controller, &selected_key) retain] autorelease];
	objc_setAssociatedObject(controller, &selected_key, tab, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
	((void (*)(id, SEL, id, id, id))objc_msgSend)(
	    self, @selector(tabBarController:didSelectTab:previousTab:), controller, tab, previous);
}

static void bridge_delegate(id delegate) {
	if (!delegate) {
		return;
	}
	Class cls = object_getClass(delegate);
	if ([delegate respondsToSelector:@selector(tabBarController:shouldSelectTab:)] &&
	    ![delegate respondsToSelector:@selector(tabBarController:shouldSelectViewController:)]) {
		class_addMethod(cls, @selector(tabBarController:shouldSelectViewController:),
		                (IMP)bridge_should_select, "B@:@@");
	}
	if ([delegate respondsToSelector:@selector(tabBarController:didSelectTab:previousTab:)] &&
	    ![delegate respondsToSelector:@selector(tabBarController:didSelectViewController:)]) {
		class_addMethod(cls, @selector(tabBarController:didSelectViewController:),
		                (IMP)bridge_did_select, "v@:@@");
	}
}

static IMP original_set_delegate;

static void set_delegate(UITabBarController *self, SEL _cmd, id delegate) {
	bridge_delegate(delegate);
	((void (*)(id, SEL, id))original_set_delegate)(self, _cmd, delegate);
}

// ---------------------------------------------------------------------------------------------

static BOOL uikit_implements(Class cls, SEL sel) {
	Method method = class_getInstanceMethod(cls, sel);
	Dl_info info;
	return method && dladdr((const void *)method_getImplementation(method), &info) &&
	       info.dli_fname && strstr(info.dli_fname, "/UIKitCore");
}

// Over the method stand-in table's answer of zero, where it got there first; never over UIKit's.
static void install(Class cls, SEL sel, IMP imp, const char *types) {
	if (!uikit_implements(cls, sel)) {
		class_replaceMethod(cls, sel, imp, types);
	}
}

__attribute__((constructor)) static void oslift_install_tabs(void) {
	// UIKit's own on 18 and later. Asked by name, not through this file's class: a lifted launch
	// runs this before the runtime has read the pack's class list, when the name finds nothing.
	Class uikit = objc_getClass("UITabGroup");
	Dl_info info;
	if (uikit && dladdr((const void *)uikit, &info) && info.dli_fname &&
	    strstr(info.dli_fname, "/UIKitCore")) {
		return;
	}
	Class bar = [UITabBarController class];
	install(bar, @selector(initWithTabs:), (IMP)init_with_tabs, "@@:@");
	install(bar, @selector(tabs), (IMP)get_tabs, "@@:");
	install(bar, @selector(setTabs:), (IMP)set_tabs, "v@:@");
	install(bar, @selector(setTabs:animated:), (IMP)set_tabs_animated, "v@:@B");
	install(bar, @selector(selectedTab), (IMP)get_selected_tab, "@@:");
	install(bar, @selector(setSelectedTab:), (IMP)set_selected_tab, "v@:@");
	install(bar, @selector(tabForIdentifier:), (IMP)tab_for_identifier, "@@:@");
	install(bar, @selector(bottomAccessory), (IMP)get_accessory, "@@:");
	install(bar, @selector(setBottomAccessory:), (IMP)set_accessory, "v@:@");
	install(bar, @selector(setBottomAccessory:animated:), (IMP)set_accessory_animated, "v@:@B");
	install([UIViewController class], @selector(tab), (IMP)vc_tab, "@@:");
	Method m = class_getInstanceMethod(bar, @selector(setDelegate:));
	original_set_delegate = method_setImplementation(m, (IMP)set_delegate);
	fprintf(stderr, "[oslift] tabs: UITab, UITabGroup, UISearchTab, UITabAccessory and "
	                "UITabBarController's tab methods over this OS's view controller tab bar\n");
}

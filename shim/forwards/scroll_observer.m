// The UIKit half of scroll_observation.swift: a view placed behind the modified view that finds the
// scroll view the modifier applies to and reports that scroll view's state -- its geometry and its
// phase -- to a block, each time either may have changed. Objective-C because the forwards cannot
// declare a Swift class (the pack's link gives one no Objective-C class data), and every piece here
// -- a view, a gesture recognizer, a display link's and a key-value observer's target -- is one.
//
// Which scroll view. iOS 18 applies onScrollGeometryChange and onScrollPhaseChange to the first
// scroll view in the modified view's hierarchy, and to none for a view with no scroll view inside
// it, even one that is itself inside a scroll view (measured: such a view's actions never run).
// 17.0's SwiftUI draws a ScrollView or a List as a UIScrollView of its own (HostingScrollView, a
// collection or table view), but nothing in UIKit says which SwiftUI view a UIKit view belongs to.
// What does is the frame: this view is the modified view's background, so it has the modified
// view's frame, and a scroll view inside the modified view lies within it. The search walks up from
// here and, at each ancestor, depth first in subview order through what that ancestor holds, takes
// the first scroll view that SwiftUI made (a class of SwiftUI's own, not a text view) whose frame,
// less the safe area it extends under, lies within this one's. It stops at an enclosing scroll view
// or a view controller's root view.
//
// How that can fail: a scroll view of a sibling laid over the modified view, entirely within its
// frame, is taken for one inside it; a scroll view that SwiftUI draws larger than its frame other
// than under the safe area is missed; and a scroll view inside the modified view but hosted by a
// UIKit view of the app's (a representable) is never taken, as iOS 18 would not take it either.
// Until one is found nothing is reported, which is what iOS 18 does for a view with none. The
// search runs when this view lands in a window or is laid out, when SwiftUI updates it, and on a
// timer while nothing is found (backing off to every 2 s); the same timer drops a scroll view that
// has left the window, which is how a ScrollView swapped for another is followed.
//
// What it reports. The state below, read off the scroll view: KVO of the scroll view's offset,
// size, insets, frame and bounds, so a geometry change is reported as UIKit makes it, once per
// frame while scrolling. The phase is UIKit's own state, which is what iOS 18's phases are named
// after: interacting while dragging, tracking while touched and not yet dragging, decelerating
// (which includes the bounce back), animating while UIKit animates the offset -- 17.0's SwiftUI
// animates a programmatic scroll, scrollTo inside withAnimation, that way (measured) -- and idle
// otherwise. Leaving a phase moves no offset, so while the phase is not idle a display link reads
// it every frame until it is. A touch that has not moved the content moves nothing either: a
// gesture recognizer on the scroll view that fails as soon as a touch begins starts the display
// link, and fails so that it takes no part in recognising anything.
//
// The velocity is reported with the change to decelerating and is zero otherwise, as iOS 18
// reports it (measured on its UIKit implementation, through Mac Catalyst: the velocity
// scrollViewWillEndDragging was handed, in points per millisecond, at the change to decelerating;
// zero at every other change). That delegate belongs to SwiftUI here, so the velocity is the pan
// gesture's when it ends, which UIKit documents in points per second along the finger: divided by
// 1,000 and turned to the offset's direction, and zero along an axis the content cannot scroll.
// UIKit's own -_verticalVelocity was not used: on Mac Catalyst it read 745 where the delegate was
// handed 0.53.
//
// Memory is managed by hand: the pack's Objective-C is not compiled with ARC.
#import <UIKit/UIKit.h>
#import <UIKit/UIGestureRecognizerSubclass.h>
#import <QuartzCore/QuartzCore.h>
#import <objc/message.h>
#import <objc/runtime.h>
#import <string.h>

#define OSLIFT_HIDDEN __attribute__((visibility("hidden")))

// What the block is handed, in this order; scroll_observation.swift reads it by these indices.
enum {
	OSLScrollOffsetX,
	OSLScrollOffsetY,
	OSLScrollContentWidth,
	OSLScrollContentHeight,
	OSLScrollInsetTop,      // adjustedContentInset, which is what iOS 18 reports as contentInsets
	OSLScrollInsetLeft,
	OSLScrollInsetBottom,
	OSLScrollInsetRight,
	OSLScrollBoundsWidth,
	OSLScrollBoundsHeight,
	OSLScrollVelocityX,
	OSLScrollVelocityY,
	OSLScrollRightToLeft,   // 1 when the scroll view lays out right to left
	OSLScrollStateCount
};

// ScrollPhase's cases, in their declaration order.
enum {
	OSLPhaseIdle,
	OSLPhaseTracking,
	OSLPhaseInteracting,
	OSLPhaseDecelerating,
	OSLPhaseAnimating,
};

// Reports held for the next turn of the main queue; more phase changes than this in one turn keep
// the last.
enum { OSLPendingLimit = 8 };

typedef void (^OSLScrollHandler)(const double *state, long phase);

static void *OSLScrollKVOContext = &OSLScrollKVOContext;

// A C array: an array literal would be an NSConstantArray, a class not every supported OS has.
static NSString *const observedKeys[] = {
	@"contentOffset", @"contentSize", @"contentInset", @"frame", @"bounds",
};

OSLIFT_HIDDEN @interface OSLiftScrollObserverView : UIView
- (void)touchesDidBegin;
- (void)tick;
- (void)resolve;
@end

// Starts the display link when a touch begins on the scroll view, and fails at once, so that it
// never recognises, delays or cancels anything.
OSLIFT_HIDDEN @interface OSLiftScrollTouchWatcher : UIGestureRecognizer <UIGestureRecognizerDelegate>
@property (nonatomic, assign) OSLiftScrollObserverView *observer;
@end

@implementation OSLiftScrollTouchWatcher

- (instancetype)init {
	if ((self = [super initWithTarget:nil action:NULL])) {
		self.cancelsTouchesInView = NO;
		self.delaysTouchesBegan = NO;
		self.delaysTouchesEnded = NO;
		self.delegate = self;
	}
	return self;
}

- (void)touchesBegan:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
	[self.observer touchesDidBegin];
	self.state = UIGestureRecognizerStateFailed;
}

- (BOOL)canPreventGestureRecognizer:(UIGestureRecognizer *)other {
	return NO;
}

- (BOOL)canBePreventedByGestureRecognizer:(UIGestureRecognizer *)other {
	return NO;
}

- (BOOL)gestureRecognizer:(UIGestureRecognizer *)recognizer
    shouldRecognizeSimultaneouslyWithGestureRecognizer:(UIGestureRecognizer *)other {
	return YES;
}

@end

// The display link's target. A display link retains its target, and the observer stops it when
// it is detached, so the link holds this and this does not hold the observer.
OSLIFT_HIDDEN @interface OSLiftScrollTicker : NSObject
@property (nonatomic, assign) OSLiftScrollObserverView *observer;
@end

@implementation OSLiftScrollTicker

- (void)tick:(CADisplayLink *)link {
	[self.observer tick];
}

@end

static BOOL sendsBool(id object, const char *name) {
	SEL sel = sel_registerName(name);
	return [object respondsToSelector:sel] && ((BOOL (*)(id, SEL))objc_msgSend)(object, sel);
}

// Whether UIKit is animating the offset: public from 17.4, and the same flag under its older
// private name on 15.0, 16.5 and 17.0.
static BOOL isAnimatingScroll(UIScrollView *scrollView) {
	SEL public = sel_registerName("isScrollAnimating");
	if ([scrollView respondsToSelector:public])
		return ((BOOL (*)(id, SEL))objc_msgSend)(scrollView, public);
	return sendsBool(scrollView, "_isAnimatingScroll");
}

static long phaseOf(UIScrollView *scrollView) {
	if (scrollView.isDragging)
		return OSLPhaseInteracting;
	if (scrollView.isTracking)
		return OSLPhaseTracking;
	if (scrollView.isDecelerating)
		return OSLPhaseDecelerating;
	if (isAnimatingScroll(scrollView))
		return OSLPhaseAnimating;
	return OSLPhaseIdle;
}

// The velocity the content was let go with, in points per millisecond along the offset, which is
// what scrollViewWillEndDragging is handed.
static CGPoint releaseVelocity(UIScrollView *scrollView) {
	CGPoint finger = [scrollView.panGestureRecognizer velocityInView:scrollView];
	UIEdgeInsets insets = scrollView.adjustedContentInset;
	CGSize bounds = scrollView.bounds.size, content = scrollView.contentSize;
	BOOL alongX = scrollView.alwaysBounceHorizontal ||
	              content.width + insets.left + insets.right > bounds.width;
	BOOL alongY = scrollView.alwaysBounceVertical ||
	              content.height + insets.top + insets.bottom > bounds.height;
	return CGPointMake(alongX ? -finger.x / 1000 : 0, alongY ? -finger.y / 1000 : 0);
}

// A class SwiftUI defines: its scroll views, and the list views it builds on UIKit's. By the
// framework's directory, which a Mac's versioned bundle (Mac Catalyst, where this was compared with
// iOS 27's own) has too.
static BOOL isSwiftUIs(Class cls) {
	for (; cls; cls = class_getSuperclass(cls)) {
		const char *image = class_getImageName(cls);
		if (image && strstr(image, "/SwiftUI.framework/"))
			return YES;
	}
	return NO;
}

static BOOL isSwiftUIScrollView(UIView *view) {
	return [view isKindOfClass:[UIScrollView class]] && ![view isKindOfClass:[UITextView class]] &&
	       isSwiftUIs(object_getClass(view));
}

// The part of the scroll view that is the SwiftUI view's own frame, in window coordinates: a
// scroll view extends under the safe area it insets its content from.
static CGRect ownFrame(UIScrollView *scrollView) {
	CGRect frame = UIEdgeInsetsInsetRect(scrollView.bounds, scrollView.safeAreaInsets);
	return [scrollView convertRect:frame toView:nil];
}

// The first scroll view SwiftUI made under `root`, in subview order and depth first, whose own
// frame lies within `area`; `skip` is the branch already searched. A scroll view that is not
// taken is not searched into: what it holds belongs to it.
static UIScrollView *firstScrollView(UIView *root, UIView *skip, CGRect area) {
	for (UIView *view in root.subviews) {
		if (view == skip || view.hidden)
			continue;
		if ([view isKindOfClass:[UIScrollView class]]) {
			UIScrollView *scrollView = (UIScrollView *)view;
			if (isSwiftUIScrollView(scrollView) &&
			    CGRectContainsRect(CGRectInset(area, -1, -1), ownFrame(scrollView)))
				return scrollView;
			continue;
		}
		UIScrollView *found = firstScrollView(view, nil, area);
		if (found)
			return found;
	}
	return nil;
}

@implementation OSLiftScrollObserverView {
	OSLScrollHandler _handler;
	UIScrollView *_scrollView;
	OSLiftScrollTouchWatcher *_watcher;
	OSLiftScrollTicker *_ticker;
	CADisplayLink *_link;
	double _last[OSLScrollStateCount];
	long _lastPhase;
	BOOL _reported;
	CGPoint _velocity;
	int _touchFrames;
	int _misses;
	BOOL _checkScheduled;
	double _pending[OSLPendingLimit][OSLScrollStateCount];
	long _pendingPhase[OSLPendingLimit];
	int _pendingCount;
	BOOL _deliveryScheduled;
}

- (instancetype)initWithFrame:(CGRect)frame {
	if ((self = [super initWithFrame:frame])) {
		self.userInteractionEnabled = NO;
		self.accessibilityElementsHidden = YES;
		self.backgroundColor = nil;
	}
	return self;
}

- (void)dealloc {
	[self detach];
	[_handler release];
	[super dealloc];
}

- (void)setHandler:(OSLScrollHandler)handler {
	OSLScrollHandler old = _handler;
	_handler = [handler copy];
	[old release];
}

- (void)didMoveToWindow {
	[super didMoveToWindow];
	if (!self.window) {
		[self detach];
		return;
	}
	// The scroll view may not be in the window yet: SwiftUI adds the views of one update in an
	// order of its own.
	[self resolve];
	[self scheduleCheck];
}

- (void)layoutSubviews {
	[super layoutSubviews];
	[self resolve];
}

// Attaches to the scroll view the modifier applies to, or keeps the one it has while that is
// still in this window, and reports.
- (void)resolve {
	UIWindow *window = self.window;
	if (!window || !_handler) {
		[self detach];
		return;
	}
	if (_scrollView && _scrollView.window == window) {
		[self report];
		return;
	}
	[self detach];
	UIScrollView *found = [self findScrollView];
	if (found) {
		_misses = 0;
		[self attach:found];
	} else {
		_misses++;
	}
}

- (UIScrollView *)findScrollView {
	CGRect area = [self convertRect:self.bounds toView:nil];
	if (CGRectIsEmpty(area))
		return nil;
	UIView *searched = self;
	for (UIView *ancestor = self.superview; ancestor; ancestor = ancestor.superview) {
		if ([ancestor isKindOfClass:[UIScrollView class]])
			return nil;
		UIScrollView *found = firstScrollView(ancestor, searched, area);
		if (found || [ancestor.nextResponder isKindOfClass:[UIViewController class]])
			return found;
		searched = ancestor;
	}
	return nil;
}

// While this view is in a window: every 0.5 s while attached, to drop a scroll view that has left
// it, and backing off to every 2 s while nothing is found.
- (void)scheduleCheck {
	if (_checkScheduled || !self.window)
		return;
	_checkScheduled = YES;
	double delay = _scrollView ? 0.5 : MIN(0.25 * (1 << MIN(_misses, 3)), 2.0);
	dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(delay * NSEC_PER_SEC)),
	               dispatch_get_main_queue(), ^{
		self->_checkScheduled = NO;
		if (!self.window)
			return;
		[self resolve];
		[self scheduleCheck];
	});
}

- (void)attach:(UIScrollView *)scrollView {
	_scrollView = [scrollView retain];
	for (size_t i = 0; i < sizeof observedKeys / sizeof *observedKeys; i++)
		[scrollView addObserver:self forKeyPath:observedKeys[i] options:0
		                context:OSLScrollKVOContext];
	[scrollView.panGestureRecognizer addTarget:self action:@selector(panned:)];
	_watcher = [[OSLiftScrollTouchWatcher alloc] init];
	_watcher.observer = self;
	[scrollView addGestureRecognizer:_watcher];
	[self report];
}

- (void)detach {
	[self stopTicking];
	if (!_scrollView)
		return;
	for (size_t i = 0; i < sizeof observedKeys / sizeof *observedKeys; i++)
		[_scrollView removeObserver:self forKeyPath:observedKeys[i] context:OSLScrollKVOContext];
	[_scrollView.panGestureRecognizer removeTarget:self action:@selector(panned:)];
	_watcher.observer = nil;
	[_scrollView removeGestureRecognizer:_watcher];
	[_watcher release];
	_watcher = nil;
	[_scrollView release];
	_scrollView = nil;
}

- (void)observeValueForKeyPath:(NSString *)keyPath ofObject:(id)object
                        change:(NSDictionary *)change context:(void *)context {
	if (context != OSLScrollKVOContext) {
		[super observeValueForKeyPath:keyPath ofObject:object change:change context:context];
		return;
	}
	[self report];
}

- (void)panned:(UIPanGestureRecognizer *)pan {
	switch (pan.state) {
	case UIGestureRecognizerStateEnded:
	case UIGestureRecognizerStateCancelled:
		_velocity = releaseVelocity(_scrollView);
		break;
	default:
		_velocity = CGPointZero;
	}
	[self report];
}

- (void)touchesDidBegin {
	// isTracking is set as the scroll view takes the touch, which may be after this.
	_touchFrames = 3;
	[self startTicking];
}

- (void)startTicking {
	if (_link || !_scrollView)
		return;
	_ticker = [[OSLiftScrollTicker alloc] init];
	_ticker.observer = self;
	_link = [[CADisplayLink displayLinkWithTarget:_ticker selector:@selector(tick:)] retain];
	[_link addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];
}

- (void)stopTicking {
	[_link invalidate];
	[_link release];
	_link = nil;
	_ticker.observer = nil;
	[_ticker release];
	_ticker = nil;
}

- (void)tick {
	if (_touchFrames > 0)
		_touchFrames--;
	[self report];
}

- (void)report {
	if (!_scrollView || !_handler)
		return;
	UIScrollView *scrollView = _scrollView;
	long phase = phaseOf(scrollView);
	UIEdgeInsets insets = scrollView.adjustedContentInset;
	CGPoint velocity = phase == OSLPhaseDecelerating ? _velocity : CGPointZero;
	double state[OSLScrollStateCount] = {
		[OSLScrollOffsetX] = scrollView.contentOffset.x,
		[OSLScrollOffsetY] = scrollView.contentOffset.y,
		[OSLScrollContentWidth] = scrollView.contentSize.width,
		[OSLScrollContentHeight] = scrollView.contentSize.height,
		[OSLScrollInsetTop] = insets.top,
		[OSLScrollInsetLeft] = insets.left,
		[OSLScrollInsetBottom] = insets.bottom,
		[OSLScrollInsetRight] = insets.right,
		[OSLScrollBoundsWidth] = scrollView.bounds.size.width,
		[OSLScrollBoundsHeight] = scrollView.bounds.size.height,
		[OSLScrollVelocityX] = velocity.x,
		[OSLScrollVelocityY] = velocity.y,
		[OSLScrollRightToLeft] = scrollView.effectiveUserInterfaceLayoutDirection ==
		                         UIUserInterfaceLayoutDirectionRightToLeft,
	};
	if (phase == OSLPhaseIdle && _touchFrames == 0)
		[self stopTicking];
	else
		[self startTicking];
	if (_reported && phase == _lastPhase && memcmp(state, _last, sizeof state) == 0)
		return;
	_reported = YES;
	_lastPhase = phase;
	memcpy(_last, state, sizeof state);
	[self enqueue:state phase:phase];
}

// The block runs the app's actions, which may change state that SwiftUI is in the middle of
// updating -- a KVO change arrives inside whatever set the offset, SwiftUI's own updates among
// them -- so reports are delivered on the main queue's next turn, in order. Geometry changes in one
// phase that arrive within one turn are one report, the last; a change of phase is its own.
- (void)enqueue:(const double *)state phase:(long)phase {
	if (_pendingCount == 0 || _pendingPhase[_pendingCount - 1] != phase) {
		if (_pendingCount == OSLPendingLimit)
			_pendingCount--;
		_pendingCount++;
	}
	memcpy(_pending[_pendingCount - 1], state, sizeof _pending[0]);
	_pendingPhase[_pendingCount - 1] = phase;
	if (_deliveryScheduled)
		return;
	_deliveryScheduled = YES;
	dispatch_async(dispatch_get_main_queue(), ^{
		[self deliver];
	});
}

- (void)deliver {
	_deliveryScheduled = NO;
	int count = _pendingCount;
	double pending[OSLPendingLimit][OSLScrollStateCount];
	long phases[OSLPendingLimit];
	memcpy(pending, _pending, sizeof pending);
	memcpy(phases, _pendingPhase, sizeof phases);
	_pendingCount = 0;
	// The block may change what the app shows, and with it this view and its block.
	OSLScrollHandler handler = [_handler retain];
	for (int i = 0; i < count && handler; i++)
		handler(pending[i], phases[i]);
	[handler release];
}

@end

// For scroll_observation.swift, which calls these by name. The view comes back retained.
OSLIFT_HIDDEN void *oslift_scroll_observer_new(void) {
	return [[OSLiftScrollObserverView alloc] initWithFrame:CGRectZero];
}

// Sets the block the observer reports to and looks for the scroll view again: SwiftUI calls this
// on each update of the modifier, which is also when what the modifier holds may have changed.
OSLIFT_HIDDEN void oslift_scroll_observer_update(void *view, OSLScrollHandler handler) {
	OSLiftScrollObserverView *observer = (OSLiftScrollObserverView *)view;
	[observer setHandler:handler];
	[observer resolve];
}

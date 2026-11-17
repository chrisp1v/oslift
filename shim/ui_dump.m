// Logs what an app has on screen: its scenes, their windows, each window's root view controller
// and what that presents, and the views under it. Enabled by OSLIFT_DUMP_UI=<seconds>, after which
// the dump runs once on the main queue, and once more as long again later; with any value, also
// whenever the Darwin notification com.oslift.dump-ui is posted (`notifyutil -p com.oslift.dump-ui`
// or the probes' notifypost), for what is on screen at a moment of the user's choosing.
//
// An app that launches and stays blank -- running, busy on the network, nothing drawn and nothing
// in its accessibility tree -- says nothing in any log of why: the question is what it has put on
// screen, and a hosting controller's class names its root view's type. UIKit is reached by name
// and key-value coding rather than linked: the pack loads into every lifted process, and needs no
// load command for a framework only this report uses.
//
// Without ARC, like the rest of the shim; everything here is autoreleased in the pool the main
// queue drains.
#import <Foundation/Foundation.h>

#include "oslift_shim.h"

#include <CoreGraphics/CoreGraphics.h>
#include <dispatch/dispatch.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <notify.h>
#include <stdio.h>
#include <stdlib.h>

// Views deeper or more numerous than this are counted, not listed.
#define DUMP_DEPTH 24
#define DUMP_VIEWS 600

static unsigned oslift_dumped_views;

static id oslift_value(id object, NSString *key) {
	@try {
		return [object valueForKey:key];
	} @catch (NSException *e) {
		return nil;
	}
}

// What SwiftUI drew inside a hosting view: it draws into layers, not subviews, so a hosting view's
// frame and subviews say nothing about whether its content is there. Each layer's class, frame,
// opacity and whether it has contents or a background, as deep and as many as the views.
static unsigned oslift_dumped_layers;

static void oslift_dump_layer(id layer, unsigned depth) {
	if (!layer || oslift_dumped_layers++ >= DUMP_VIEWS) {
		return;
	}
	NSArray *sublayers = oslift_value(layer, @"sublayers");
	fprintf(stderr, "[oslift] ui %*slayer %s %s opacity %s%s%s%s, %lu sublayer(s)\n",
	        (int)(2 * depth), "", NSStringFromClass([layer class]).UTF8String,
	        [[oslift_value(layer, @"frame") description] UTF8String] ?: "?",
	        [[oslift_value(layer, @"opacity") description] UTF8String] ?: "?",
	        [oslift_value(layer, @"hidden") boolValue] ? " hidden" : "",
	        oslift_value(layer, @"contents") ? " contents" : "",
	        oslift_value(layer, @"backgroundColor") ? " background" : "",
	        (unsigned long)sublayers.count);
	if (depth >= 2 * DUMP_DEPTH) {
		return;
	}
	for (id sublayer in sublayers) {
		oslift_dump_layer(sublayer, depth + 1);
	}
}

static void oslift_dump_swiftui(id view) {
	if (![NSStringFromClass([view class]) containsString:@"HostingView"]) {
		return;
	}
	fprintf(stderr, "[oslift] ui   layers SwiftUI drew in %s:\n",
	        NSStringFromClass([view class]).UTF8String);
	oslift_dumped_layers = 0;
	oslift_dump_layer(oslift_value(view, @"layer"), 3);
}

static void oslift_dump_view(id view, unsigned depth) {
	if (!view) {
		return;
	}
	oslift_dump_swiftui(view);
	if (oslift_dumped_views++ >= DUMP_VIEWS) {
		if (oslift_dumped_views == DUMP_VIEWS + 1) {
			fprintf(stderr, "[oslift] ui   ... more views not listed\n");
		}
		return;
	}
	NSArray *subviews = oslift_value(view, @"subviews");
	id frame = oslift_value(view, @"frame");
	id hidden = oslift_value(view, @"hidden");
	id alpha = oslift_value(view, @"alpha");
	// A label's or a button's text, which says which control a row is.
	id text = [view respondsToSelector:NSSelectorFromString(@"text")] ? oslift_value(view, @"text")
	                                                                   : nil;
	fprintf(stderr, "[oslift] ui %*s%s %s%s alpha %s, %lu subview(s)%s%s%s\n", (int)(2 * depth), "",
	        NSStringFromClass([view class]).UTF8String, [[frame description] UTF8String] ?: "?",
	        [hidden boolValue] ? " hidden" : "", [[alpha description] UTF8String] ?: "?",
	        (unsigned long)subviews.count, text ? " \"" : "",
	        text ? [[text description] UTF8String] : "", text ? "\"" : "");
	// A collection or table view's delegate, and which of the callbacks that decide a long-press
	// it implements: whether the app means a long-press to open a menu or to start a drag.
	if ([view isKindOfClass:NSClassFromString(@"UICollectionView")] ||
	    [view isKindOfClass:NSClassFromString(@"UITableView")]) {
		id delegate = oslift_value(view, @"delegate");
		static const char *const callbacks[] = {
		    "collectionView:contextMenuConfigurationForItemsAtIndexPaths:point:",
		    "collectionView:contextMenuConfigurationForItemAtIndexPath:point:",
		    "tableView:contextMenuConfigurationForRowAtIndexPath:point:",
		    "collectionView:itemsForBeginningDragSession:atIndexPath:",
		};
		fprintf(stderr, "[oslift] ui %*s  delegate %s:", (int)(2 * depth), "",
		        delegate ? NSStringFromClass([delegate class]).UTF8String : "none");
		for (size_t i = 0; delegate && i < sizeof(callbacks) / sizeof(callbacks[0]); i++) {
			if ([delegate respondsToSelector:sel_registerName(callbacks[i])]) {
				fprintf(stderr, " %s", callbacks[i]);
			}
		}
		id drag = oslift_value(view, @"dragDelegate");
		fprintf(stderr, " | dragDelegate %s\n",
		        drag ? NSStringFromClass([drag class]).UTF8String : "none");
	}
	// What the view answers touches with besides its own code: a context menu, a drag, a pointer.
	NSArray *interactions = [view respondsToSelector:NSSelectorFromString(@"interactions")]
	                            ? oslift_value(view, @"interactions") : nil;
	for (id interaction in interactions) {
		fprintf(stderr, "[oslift] ui %*s  + %s\n", (int)(2 * depth), "",
		        NSStringFromClass([interaction class]).UTF8String);
	}
	if (depth >= DUMP_DEPTH) {
		return;
	}
	for (id subview in subviews) {
		oslift_dump_view(subview, depth + 1);
	}
}

static void oslift_dump_controller(id controller, unsigned depth) {
	if (!controller) {
		return;
	}
	fprintf(stderr, "[oslift] ui %*scontroller %s\n", (int)(2 * depth), "",
	        NSStringFromClass([controller class]).UTF8String);
	for (id child in oslift_value(controller, @"childViewControllers")) {
		oslift_dump_controller(child, depth + 1);
	}
	id presented = oslift_value(controller, @"presentedViewController");
	if (presented) {
		fprintf(stderr, "[oslift] ui %*spresents:\n", (int)(2 * depth), "");
		oslift_dump_controller(presented, depth + 1);
	}
}

static void oslift_dump_ui(void) {
	Class application = NSClassFromString(@"UIApplication");
	id app = application ? [application valueForKey:@"sharedApplication"] : nil;
	if (!app) {
		fprintf(stderr, "[oslift] ui: no UIApplication in this process\n");
		return;
	}
	NSSet *scenes = oslift_value(app, @"connectedScenes");
	fprintf(stderr, "[oslift] ui: %lu connected scene(s)\n", (unsigned long)scenes.count);
	for (id scene in scenes) {
		fprintf(stderr, "[oslift] ui scene %s, activation state %s\n",
		        NSStringFromClass([scene class]).UTF8String,
		        [[oslift_value(scene, @"activationState") description] UTF8String] ?: "?");
		NSArray *windows = [scene respondsToSelector:NSSelectorFromString(@"windows")]
		                   ? oslift_value(scene, @"windows") : nil;
		for (id window in windows) {
			fprintf(stderr, "[oslift] ui  window %s key %d\n",
			        NSStringFromClass([window class]).UTF8String,
			        [oslift_value(window, @"keyWindow") boolValue]);
			oslift_dump_controller(oslift_value(window, @"rootViewController"), 2);
			oslift_dumped_views = 0;
			oslift_dump_view(window, 2);
		}
	}
	fflush(stderr);
}

// com.oslift.probe-menu: asks each collection view's delegate for the context menu of its second
// item, as UIKit does on a long-press, and logs the configuration and the menu its action provider
// makes -- for an app whose long-press lifts an item and then shows nothing.
static void oslift_probe_menus(id view) {
	if ([view isKindOfClass:NSClassFromString(@"UICollectionView")]) {
		id delegate = oslift_value(view, @"delegate");
		SEL single = sel_registerName("collectionView:contextMenuConfigurationForItemAtIndexPath:point:");
		NSInteger sections = ((NSInteger (*)(id, SEL))objc_msgSend)(
		    view, sel_registerName("numberOfSections"));
		NSInteger section = -1;
		for (NSInteger k = 0; k < sections && section < 0; k++) {
			if (((NSInteger (*)(id, SEL, NSInteger))objc_msgSend)(
			        view, sel_registerName("numberOfItemsInSection:"), k) > 0) {
				section = k;
			}
		}
		if (!delegate || section < 0 || ![delegate respondsToSelector:single]) {
			fprintf(stderr, "[oslift] menu probe: %s skipped (delegate %s, %ld section(s), "
			                "first with items %ld)\n",
			        NSStringFromClass([view class]).UTF8String,
			        delegate ? NSStringFromClass([delegate class]).UTF8String : "none",
			        (long)sections, (long)section);
		} else {
			id path = ((id (*)(id, SEL, NSInteger, NSInteger))objc_msgSend)(
			    NSClassFromString(@"NSIndexPath"), sel_registerName("indexPathForItem:inSection:"), 0,
			    section);
			// The item's centre, where a long-press on it lands.
			id attributes = ((id (*)(id, SEL, id))objc_msgSend)(
			    view, sel_registerName("layoutAttributesForItemAtIndexPath:"), path);
			CGPoint centre = attributes ? ((CGPoint (*)(id, SEL))objc_msgSend)(
			                                  attributes, sel_registerName("center"))
			                            : CGPointMake(10, 10);
			fprintf(stderr, "[oslift] menu probe: item %ld/0 at (%.0f, %.0f)\n", (long)section,
			        centre.x, centre.y);
			id config = ((id (*)(id, SEL, id, id, CGPoint))objc_msgSend)(delegate, single, view, path,
			                                                           centre);
			fprintf(stderr, "[oslift] menu probe: %s -> %s\n",
			        NSStringFromClass([delegate class]).UTF8String,
			        config ? [[config description] UTF8String] : "nil");
			// An RxCocoa proxy answers for every method it can forward; whose the method really is.
			id forward = [delegate respondsToSelector:NSSelectorFromString(@"_forwardToDelegate")]
			                 ? oslift_value(delegate, @"_forwardToDelegate") : nil;
			if (forward) {
				static const char *const menus[] = {
				    "collectionView:contextMenuConfigurationForItemAtIndexPath:point:",
				    "collectionView:contextMenuConfigurationForItemsAtIndexPaths:point:",
				    "collectionView:contextMenuConfiguration:highlightPreviewForItemAtIndexPath:",
				};
				fprintf(stderr, "[oslift] menu probe: forwards to %s:",
				        NSStringFromClass([forward class]).UTF8String);
				for (size_t i = 0; i < sizeof(menus) / sizeof(menus[0]); i++) {
					fprintf(stderr, " %s=%d", menus[i],
					        (int)[forward respondsToSelector:sel_registerName(menus[i])]);
				}
				fprintf(stderr, "\n");
			}
			id provider = config ? oslift_value(config, @"actionProvider") : nil;
			if (provider) {
				id menu = ((id (^)(id))provider)(@[]);
				fprintf(stderr, "[oslift] menu probe: menu %s\n",
				        menu ? [[menu description] UTF8String] : "nil");
			}
		}
	}
	for (id subview in oslift_value(view, @"subviews")) {
		oslift_probe_menus(subview);
	}
}

__attribute__((constructor)) static void oslift_ui_dump_init(void) {
	const char *v = getenv("OSLIFT_DUMP_UI");
	if (!v || !*v) {
		return;
	}
	int token;
	notify_register_dispatch("com.oslift.dump-ui", &token, dispatch_get_main_queue(), ^(int t) {
		(void)t;
		@autoreleasepool {
			oslift_dump_ui();
		}
	});
	int probe;
	notify_register_dispatch("com.oslift.probe-menu", &probe, dispatch_get_main_queue(), ^(int t) {
		(void)t;
		@autoreleasepool {
			Class application = NSClassFromString(@"UIApplication");
			id app = application ? [application valueForKey:@"sharedApplication"] : nil;
			NSSet *scenes = oslift_value(app, @"connectedScenes");
			fprintf(stderr, "[oslift] menu probe: %lu scene(s)\n", (unsigned long)scenes.count);
			for (id scene in scenes) {
				NSArray *windows = [scene respondsToSelector:NSSelectorFromString(@"windows")]
				                   ? oslift_value(scene, @"windows") : nil;
				for (id window in windows) {
					oslift_probe_menus(window);
				}
			}
			fflush(stderr);
		}
	});
	long seconds = strtol(v, NULL, 10);
	if (seconds <= 0) {
		return;
	}
	for (long k = 1; k <= 2; k++) {
		dispatch_after(dispatch_time(DISPATCH_TIME_NOW, k * seconds * (int64_t)NSEC_PER_SEC),
		               dispatch_get_main_queue(), ^{
			@autoreleasepool {
				oslift_dump_ui();
			}
		});
	}
}

// Logs what an app has on screen: its scenes, their windows, each window's root view controller
// and what that presents, and the views under it. Enabled by OSLIFT_DUMP_UI=<seconds>, after which
// the dump runs once on the main queue, and once more as long again later.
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

#include <dispatch/dispatch.h>
#include <stdio.h>
#include <stdlib.h>

// Views deeper or more numerous than this are counted, not listed.
#define DUMP_DEPTH 12
#define DUMP_VIEWS 160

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
	fprintf(stderr, "[oslift] ui %*s%s %s%s alpha %s, %lu subview(s)\n", (int)(2 * depth), "",
	        NSStringFromClass([view class]).UTF8String, [[frame description] UTF8String] ?: "?",
	        [hidden boolValue] ? " hidden" : "", [[alpha description] UTF8String] ?: "?",
	        (unsigned long)subviews.count);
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

__attribute__((constructor)) static void oslift_ui_dump_init(void) {
	const char *v = getenv("OSLIFT_DUMP_UI");
	long seconds = v ? strtol(v, NULL, 10) : 0;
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

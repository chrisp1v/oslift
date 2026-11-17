// Says why -[CAMetalLayer nextDrawable] came back nil.
//
// "returning nil because allocation failed" is CoreAnimation's own message and it names none of the
// reasons: a drawable size of zero, a size past what the device can make a texture of, a pixel
// format the device does not have, no device on the layer at all, or every drawable already handed
// out and not yet presented. The app logs thousands of these while a document renders and none at
// all while it sits idle, so it is the rendering path and not the launch path, and which of those
// five it is decides whether oslift caused it.
//
// The layer's own state answers that, so the call is wrapped and the state read on a nil return.
//
// Logos with the internal generator, which hooks through the ObjC runtime alone: the shim is
// injected into every lifted app and must not make Substrate a load-time dependency.
%config(generator=internal)

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>
// Declarations only: every UIKit class is reached by message or %c(), so UIKit does not become a
// load-time dependency of the shim.
#import <UIKit/UIKit.h>

#include <objc/runtime.h>
#include <stdio.h>
#include <stdlib.h>

// Every frame fails while this is happening, and a line per frame buries the rest of the log. The
// first is what matters, and after that only a reminder that it is still going.
#define FIRST_REPORTS 3
#define THEN_EVERY 500

// Whose layer it is. A size says nothing about which part of the app asked for frames; the view
// that owns the layer, and what it sits in, does. Main thread only, as UIKit is: a frame is asked
// for on a render thread, where reading the hierarchy races whatever the app is changing in it.
static void report_owner(CAMetalLayer *layer, unsigned long n) {
	id owner = layer.delegate;
	UIView *view = [owner isKindOfClass:%c(UIView)] ? owner : nil;
	if (!view) {
		fprintf(stderr, "[oslift]    #%lu's layer belongs to no view (delegate %s)\n", n,
		        owner ? class_getName(object_getClass(owner)) : "none");
	}
	for (unsigned depth = 0; view && depth < 12; depth++, view = view.superview) {
		CGRect frame = view.frame;
		fprintf(stderr, "[oslift]    %*s%s %.0fx%.0f%s%s\n", (int)depth * 2, "",
		        class_getName(object_getClass(view)), frame.size.width, frame.size.height,
		        view.hidden ? " hidden" : "", view.window ? "" : " (in no window)");
	}
	fflush(stderr);
}

static void report(CAMetalLayer *layer) {
	// Atomic, since every layer that fails asks from its own render thread.
	static unsigned long failures;
	unsigned long n = __atomic_add_fetch(&failures, 1, __ATOMIC_RELAXED);
	if (n > FIRST_REPORTS && n % THEN_EVERY != 0) {
		return;
	}
	CGSize size = layer.drawableSize;
	CGRect bounds = layer.bounds;
	// The device is what would have made the texture; its name says whether there is one at all.
	id<MTLDevice> device = layer.device;
	const char *device_name = device ? (device.name.UTF8String ?: "unnamed") : "none";
	fprintf(stderr, "[oslift] nextDrawable nil (#%lu) on %s: drawableSize %.0fx%.0f, bounds "
	                "%.0fx%.0f, scale %.2f, pixelFormat %lu, maximumDrawableCount %ld, opaque %d, "
	                "device %s\n",
	        n, class_getName(object_getClass(layer)), size.width, size.height, bounds.size.width,
	        bounds.size.height, layer.contentsScale, (unsigned long)layer.pixelFormat,
	        (long)layer.maximumDrawableCount, (int)layer.opaque, device_name);
	fflush(stderr);
	// Only for the first reports: the hierarchy does not change between two failing frames. The
	// block retains the layer until the walk has run.
	if (n > FIRST_REPORTS) {
		return;
	}
	if (NSThread.isMainThread) {
		report_owner(layer, n);
	} else {
		dispatch_async(dispatch_get_main_queue(), ^{
			report_owner(layer, n);
		});
	}
}

%group DrawableReport

%hook CAMetalLayer

- (id<CAMetalDrawable>)nextDrawable {
	id<CAMetalDrawable> drawable = %orig;
	if (!drawable) {
		report(self);
	}
	return drawable;
}

%end

%end

// CAMetalLayer is in QuartzCore, which is up before any of this runs, so a constructor is early
// enough -- unlike the Metal device hook beside it, whose class comes from a driver bundle. %c()
// looks the class up rather than referencing it, so QuartzCore does not become a load-time
// dependency of the shim either.
%ctor {
	if (!getenv("OSLIFT_DRAWABLE_REPORT")) {
		return;
	}
	if (!%c(CAMetalLayer)) {
		fprintf(stderr, "[oslift] no CAMetalLayer to wrap nextDrawable on\n");
		return;
	}
	%init(DrawableReport);
	fprintf(stderr, "[oslift] reporting why nextDrawable returns nil\n");
	fflush(stderr);
}

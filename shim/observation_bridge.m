// The AttributeGraph attribute whose body is being evaluated, for re-rendering a view when an
// @Observable it read changes on a SwiftUI that does not know Observation (16.x).
//
// SwiftUI 16.5 evaluates a view's body inside AttributeGraph's "without update" scope -- the
// update in progress is cleared (AGGraphClearUpdate) for the call and put back after
// (AGGraphSetUpdate) -- so a read made in a body finds no current attribute, and the Observation
// library (shim/oslift/Observation.swift) could not tell which view read it: the Claude app's root
// body reads AppModel.phase, and it stayed on its launch screen when the phase changed. Here both
// are hooked, and the attribute current just before the clear is kept on a per-thread stack until
// the update is put back: oslift_observed_body_attribute answers the innermost.
//
// Hooked through MSHookFunction (the jailbreak's ellekit), as SwiftUI's calls into AttributeGraph
// are bound inside the shared cache; only on an OS before 17, whose SwiftUI tracks Observation
// itself.
//
// An attribute invalidated outside an update is only marked: 16.5's SwiftUI runs its graph when a
// hosting view lays out, and nothing asks it to. oslift_observation_needs_update asks every SwiftUI
// hosting view on screen for a layout pass, in which SwiftUI updates its graph, re-evaluates the
// invalidated bodies and draws what changed. Without ARC, like the rest of the shim.
#import <UIKit/UIKit.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/sysctl.h>
#include <string.h>
#import <objc/runtime.h>

#define AG_NIL_ATTRIBUTE 2u
#define MAX_DEPTH 64

typedef const void *(*clear_update_fn)(void);
typedef void (*set_update_fn)(const void *);
typedef uint32_t (*current_attribute_fn)(void);
typedef void (*hook_fn)(void *, void *, void **);

static clear_update_fn original_clear;
static set_update_fn original_set;
static current_attribute_fn current_attribute;

struct outer_stack {
	uint32_t depth;
	uint32_t attribute[MAX_DEPTH];
};

static pthread_key_t stack_key;

static struct outer_stack *stack_of_thread(void) {
	struct outer_stack *s = pthread_getspecific(stack_key);
	if (!s) {
		s = calloc(1, sizeof *s);
		pthread_setspecific(stack_key, s);
	}
	return s;
}

static const void *hooked_clear(void) {
	struct outer_stack *s = stack_of_thread();
	uint32_t attribute = current_attribute ? current_attribute() : AG_NIL_ATTRIBUTE;
	if (s && s->depth < MAX_DEPTH) {
		s->attribute[s->depth] = attribute;
	}
	if (s) {
		s->depth++;
	}
	return original_clear();
}

static void hooked_set(const void *update) {
	struct outer_stack *s = pthread_getspecific(stack_key);
	if (s && s->depth) {
		s->depth--;
	}
	original_set(update);
}

// The attribute whose update cleared the innermost "without update" scope this thread is in, or
// AttributeGraph's nil attribute outside one.
__attribute__((visibility("default"))) uint32_t oslift_observed_body_attribute(void) {
	struct outer_stack *s = pthread_getspecific(stack_key);
	for (uint32_t i = s ? s->depth : 0; i > 0; i--) {
		if (i - 1 < MAX_DEPTH && s->attribute[i - 1] != AG_NIL_ATTRIBUTE) {
			return s->attribute[i - 1];
		}
	}
	return AG_NIL_ATTRIBUTE;
}

static int os_major(void) {
	char version[32] = {0};
	size_t length = sizeof(version) - 1;
	return sysctlbyname("kern.osproductversion", version, &length, NULL, 0) == 0 ? atoi(version) : 0;
}

__attribute__((constructor)) static void oslift_install_observation_bridge(void) {
	int major = os_major();
	if (!major || major >= 17) {
		return;
	}
	void *ag = dlopen("/System/Library/PrivateFrameworks/AttributeGraph.framework/AttributeGraph",
	                  RTLD_LAZY);
	void *clear = ag ? dlsym(ag, "AGGraphClearUpdate") : NULL;
	void *set = ag ? dlsym(ag, "AGGraphSetUpdate") : NULL;
	current_attribute = ag ? (current_attribute_fn)dlsym(ag, "AGGraphGetCurrentAttribute") : NULL;
	hook_fn hook = (hook_fn)dlsym(RTLD_DEFAULT, "MSHookFunction");
	if (!hook) {
		void *ellekit = dlopen("/var/jb/usr/lib/libellekit.dylib", RTLD_LAZY);
		hook = ellekit ? (hook_fn)dlsym(ellekit, "MSHookFunction") : NULL;
	}
	if (!clear || !set || !current_attribute || !hook) {
		fprintf(stderr, "[oslift] observation bridge not installed (AttributeGraph %p, hook %p): "
		                "views will not re-render when an @Observable they read changes\n",
		        ag, (void *)hook);
		return;
	}
	pthread_key_create(&stack_key, free);
	hook(clear, (void *)hooked_clear, (void **)&original_clear);
	hook(set, (void *)hooked_set, (void **)&original_set);
	if (!original_clear || !original_set) {
		fprintf(stderr, "[oslift] observation bridge: AttributeGraph's update scope not hooked\n");
	}
}

// A hosting view renders through SwiftUI's _BenchmarkHost._renderForTest(interval:) -- the
// synchronous render SwiftUI's own tests drive, which updates the graph (re-evaluating what was
// invalidated) and draws. Its conformance is the hosting view's own, found at run time; the
// protocol's dispatch thunk is SwiftUI's export.
#define SWIFTCALL __attribute__((swiftcall))
#define SWIFTSELF __attribute__((swift_context))
typedef const void *(*conforms_fn)(const void *type, const void *protocol);
typedef SWIFTCALL void (*render_fn)(double interval, const void *Self, const void *conformance,
                                    void *self SWIFTSELF);

static void render(UIView *view) {
	static conforms_fn conforms;
	static const void *protocol;
	static render_fn render_for_test;
	if (!render_for_test) {
		conforms = (conforms_fn)dlsym(RTLD_DEFAULT, "swift_conformsToProtocol");
		protocol = dlsym(RTLD_DEFAULT, "$s7SwiftUI14_BenchmarkHostMp");
		render_for_test =
		    (render_fn)dlsym(RTLD_DEFAULT, "$s7SwiftUI14_BenchmarkHostP14_renderForTest8intervalySd_tFTj");
		if (!conforms || !protocol || !render_for_test) {
			return;
		}
	}
	const void *type = object_getClass(view);
	const void *conformance = conforms(type, protocol);
	if (getenv("OSLIFT_TRACE_OBSERVATION")) {
		fprintf(stderr, "[oslift] observation bridge: render %s, conformance %p\n",
		        object_getClassName(view), conformance);
	}
	if (conformance) {
		render_for_test(0, type, conformance, view);
	} else {
		[view setNeedsLayout];
	}
}

static void needs_layout(UIView *view) {
	if (strstr(object_getClassName(view), "_UIHostingView")) {
		render(view);
	}
	for (UIView *subview in view.subviews) {
		needs_layout(subview);
	}
}

// Renders are coalesced to one per main run-loop turn, never re-entered, and capped: more than
// RENDER_BURST in a second is a body that changes what it reads (an invalidation loop), and then
// this stops forcing renders for a while and leaves the views to SwiftUI's own updates.
#define RENDER_BURST 30
static int render_scheduled, rendering, renders_this_second;
static double paused_until;
static double second_started;

static void render_all(void);

// After invalidating: one render of every SwiftUI hosting view, on the main queue.
__attribute__((visibility("default"))) void oslift_observation_needs_update(void) {
	if (render_scheduled) {
		return;
	}
	render_scheduled = 1;
	dispatch_async(dispatch_get_main_queue(), ^{
		render_scheduled = 0;
		render_all();
	});
}

static void render_all(void) {
	double now = CFAbsoluteTimeGetCurrent();
	if (rendering || now < paused_until) {
		return;
	}
	if (now - second_started > 1) {
		second_started = now;
		renders_this_second = 0;
	}
	if (++renders_this_second > RENDER_BURST) {
		paused_until = now + 5;
		fprintf(stderr, "[oslift] observation bridge: more than %d forced renders in a second -- a "
		                "body changing what it reads; forced renders paused for 5 s\n", RENDER_BURST);
		return;
	}
	rendering = 1;
	for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) {
		if (![scene isKindOfClass:[UIWindowScene class]]) {
			continue;
		}
		for (UIWindow *window in ((UIWindowScene *)scene).windows) {
			needs_layout(window);
		}
	}
	rendering = 0;
}

// OSLift launch hook -- the half that makes a too-new app start.
//
// An app built for a newer iOS links frameworks this OS lacks and imports symbols its named
// libraries do not export. Absent frameworks and dylibs are supplied by path redirection here;
// missing symbols are dyld's job, and a two-level import pinned to a cache-resident library
// cannot be redirected at all, so dyld itself is patched in the suspended process by
// oslift_liftd. This file arranges both: the environment, and the suspension.
//
// Only apps whose MinimumOSVersion asks for it are suspended. Suspending every launch would
// make every app on the device depend on the daemon being alive.
#import <Foundation/Foundation.h>
#include <notify.h>
#include <sys/syslimits.h>

#include "OSLiftPrefs.h"
#import "PrivateAPI.h"
#include "oslift_layer.h"
#include "oslift_needslift.h"

// The directories themselves are oslift_layer.h's, so that what the app is told and what the
// daemon builds into cannot drift apart.
#define OSLIFT_FRAMEWORKS @OSLIFT_STANDIN_FRAMEWORKS
#define OSLIFT_LIBS @OSLIFT_STANDIN_LIBS
// Stand-ins the device generated for libraries this OS has no file for, which the package cannot
// ship because which ones are missing is only known on the OS that is missing them. Separate
// directory so an upgrade replaces only the shipped set.
//
// Named whether or not they hold anything, unlike the shipped ones, which are checked once (see
// OSLiftLibraryMirror): the daemon writes into them while the device is running, so whether they
// are empty is a different answer before and after the first layer build, and "empty" cached in
// SpringBoard before it would leave the path off every launch until a respring. The cost of
// naming an empty one is one failed probe per library dyld resolves.
#define OSLIFT_GENERATED_LIBS @OSLIFT_STANDIN_GEN
#define OSLIFT_GENERATED_FRAMEWORKS @OSLIFT_STANDIN_GEN "/Frameworks"
#define OSLIFT_SHIM @OSLIFT_SHIM_PATH

#define OSLIFT_STDERR @"/var/mobile/Library/Logs/oslift-stderr.log"
#define OSLIFT_EXTRA_ENV @OSLIFT_LIB "/extra-env"

// Seconds added to the launch watchdog, to cover the daemon noticing the suspended process,
// hooking it and resuming it.
#define OSLIFT_WATCHDOG_EXTENSION 20.0

@interface FBProcessExecutionContext (OSLift)
// Set on a launch that needs the lift: the bundle path when it is known, @YES when it is not.
@property (nonatomic, strong) id oslift_needsLift;
@end

// From 17.0's -[RBLaunchdJobManager
// _addAppPropertiesToData:forIdentity:context:actualIdentity:error:]:
//
//     v104 = [launchContext executionOptions];
//     if ((v104 & 1) != 0 && (v104 & 4) == 0)
//         xpc_dictionary_set_bool(job, "WaitForDebugger", 1);
//
// Bit 2 is not a veto in its own right. Its caller, _generateDataWithIdentity:, reads the same
// bit to make the launch one that only builds the app's dyld closure ("Launching %@ to build
// DYLD closure", DYLD_JUST_BUILD_CLOSURE in the job), and the veto above follows from that. 16.5
// has the same code; 15.0 does both in one function and clears bits 0 and 1 itself when bit 2 is
// set. Such a launch is left as it is: clearing bit 2 would turn it into a real one, stopped for
// the daemon and then resumed. FBProcessExecutionContext's own waitForDebugger is not this switch
// and does nothing for an app launch.
#define OSLIFT_EXEC_OPTION_WAIT_FOR_DEBUGGER 1ULL
#define OSLIFT_EXEC_OPTION_JUST_BUILD_CLOSURE 4ULL

// Whether the user lets oslift touch this app's launches: the global switch, then the app's own.
// Asked on each launch rather than once per boot, so a change in Settings reaches SpringBoard
// without a respring; the reader makes asking cheap.
static BOOL OSLiftAllowed(NSString *bundleID) {
	return bundleID.length && oslift_pref_enabled() &&
	       oslift_pref_app_enabled((__bridge CFStringRef)bundleID);
}

// nil when nothing is staged in `dir`: an empty mirror would only prepend a useless directory
// to every search dyld does.
static NSString *OSLiftMirrorIfPopulated(NSString *dir) {
	NSArray *entries = [NSFileManager.defaultManager contentsOfDirectoryAtPath:dir error:nil];
	return entries.count > 0 ? dir : nil;
}

static NSString *OSLiftFrameworkMirror(void) {
	static NSString *cached;
	static dispatch_once_t once;
	dispatch_once(&once, ^{ cached = OSLiftMirrorIfPopulated(OSLIFT_FRAMEWORKS); });
	return cached;
}

static NSString *OSLiftLibraryMirror(void) {
	static NSString *cached;
	static dispatch_once_t once;
	dispatch_once(&once, ^{ cached = OSLiftMirrorIfPopulated(OSLIFT_LIBS); });
	return cached;
}

// Appends `value` to a colon-separated variable, leaving it alone if already present.
static void OSLiftAppendPath(NSMutableDictionary *env, NSString *key, NSString *value) {
	if (!value) {
		return;
	}
	NSString *existing = env[key];
	if (![existing isKindOfClass:NSString.class]) {
		existing = nil;
	}
	if (existing && [[existing componentsSeparatedByString:@":"] containsObject:value]) {
		return;
	}
	env[key] = existing.length ? [existing stringByAppendingFormat:@":%@", value] : value;
}

// The bundle path a lifted app was resolved from, so the layer can be named without asking
// LaunchServices a second time.
static NSMutableDictionary<NSString *, NSString *> *OSLiftBundlePaths(void) {
	static NSMutableDictionary<NSString *, NSString *> *paths;
	static dispatch_once_t once;
	dispatch_once(&once, ^{ paths = [NSMutableDictionary dictionary]; });
	return paths;
}

static BOOL OSLiftResolveNeedsLift(NSString *bundleID) {
	LSApplicationProxy *proxy = [%c(LSApplicationProxy) applicationProxyForIdentifier:bundleID];
	NSURL *url = proxy.bundleURL;
	NSMutableDictionary *paths = OSLiftBundlePaths();
	@synchronized(paths) {
		// Removed rather than left as it was, so a path that has gone is not judged again on every
		// launch: no path is what OSLiftBundleUnchanged takes as nothing to recheck.
		paths[bundleID] = url.fileURL ? url.path : nil;
	}
	if (!url.fileURL) {
		return NO;
	}

	char minimum[64] = "";
	BOOL needs = oslift_bundle_needs_lift(url.fileSystemRepresentation, minimum,
	                                      sizeof(minimum)) ? YES : NO;
	if (needs) {
		NSLog(@"[oslift] %@ needs lifting (MinimumOSVersion %s > %s)", bundleID, minimum,
		      oslift_system_version());
	}
	return needs;
}

// Whether the bundle a verdict for `bundleID` was taken from is still where it was. An update
// installs into a new bundle container (docs/ondevice-records.md), so a bundle that is gone is an
// app that changed. One with no path recorded had no bundle on disk to judge, and stays as judged.
static BOOL OSLiftBundleUnchanged(NSString *bundleID) {
	NSMutableDictionary *paths = OSLiftBundlePaths();
	NSString *path = nil;
	@synchronized(paths) {
		path = paths[bundleID];
	}
	return !path || [NSFileManager.defaultManager fileExistsAtPath:path];
}

// Cached by identifier, because -executionOptions asks on every launch on the system and the
// LSApplicationProxy lookup is far too expensive to repeat there. A verdict lasts only as long as
// its bundle: kept for the life of the process, it would say no for an app updated to a build that
// needs lifting, and for one that already did would name a bundle that is gone, and so no layer.
static BOOL OSLiftAppNeedsLift(NSString *bundleID) {
	if (!bundleID.length) {
		return NO;
	}
	static NSMutableDictionary<NSString *, NSNumber *> *cache;
	static dispatch_once_t once;
	dispatch_once(&once, ^{ cache = [NSMutableDictionary dictionary]; });
	NSNumber *known = nil;
	@synchronized(cache) {
		known = cache[bundleID];
	}
	if (known && OSLiftBundleUnchanged(bundleID)) {
		return known.boolValue;
	}

	BOOL needs = OSLiftResolveNeedsLift(bundleID);
	@synchronized(cache) {
		cache[bundleID] = @(needs);
	}
	return needs;
}

// Extra variables for lifted launches, KEY=VALUE per line, blank lines and # comments ignored.
// Read per launch rather than cached: the point of the file is to change a diagnostic between
// two launches, and caching it would mean a respring for every change.
static void OSLiftApplyExtraEnvironment(NSMutableDictionary *env) {
	NSString *text = [NSString stringWithContentsOfFile:OSLIFT_EXTRA_ENV
	                                           encoding:NSUTF8StringEncoding
	                                              error:nil];
	for (NSString *rawLine in [text componentsSeparatedByString:@"\n"]) {
		NSString *line =
		    [rawLine stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceCharacterSet];
		if (!line.length || [line hasPrefix:@"#"]) {
			continue;
		}
		NSRange eq = [line rangeOfString:@"="];
		if (eq.location == NSNotFound || eq.location == 0) {
			continue;
		}
		env[[line substringToIndex:eq.location]] = [line substringFromIndex:eq.location + 1];
	}
}

static NSDictionary *OSLiftLiftedEnvironment(NSDictionary *env, NSString *bundlePath) {
	NSMutableDictionary *m = env ? [env mutableCopy] : [NSMutableDictionary dictionary];

	// dyld honours these even for a sandboxed App Store app, because Dopamine patches
	// dyld4::ProcessConfig::Security::getAMFI to return 0xff. They resolve only paths absent
	// from the shared cache; a cache-resident library is the dyld hook's problem instead.
	OSLiftAppendPath(m, @"DYLD_FRAMEWORK_PATH", OSLiftFrameworkMirror());
	OSLiftAppendPath(m, @"DYLD_LIBRARY_PATH", OSLiftLibraryMirror());
	// After the shipped set, so a stand-in that ships wins over one generated earlier for the
	// same library. Both are inert where the OS has the library: the shared cache answers first
	// and neither path is consulted.
	OSLiftAppendPath(m, @"DYLD_LIBRARY_PATH", OSLIFT_GENERATED_LIBS);
	OSLiftAppendPath(m, @"DYLD_FRAMEWORK_PATH", OSLIFT_GENERATED_FRAMEWORKS);

	OSLiftApplyExtraEnvironment(m);

	// The generated layer goes in ahead of the shim, so its records win where it has one. What is
	// named is the bundle's link, which the daemon points at the layer it builds or finds while
	// the process is suspended, before dyld has opened anything; which layer that is is the
	// daemon's to know. A link that never appears costs the launch nothing -- dyld skips an insert
	// library it cannot open.
	char layer[PATH_MAX] = "";
	if (bundlePath.length &&
	    oslift_layer_link(bundlePath.fileSystemRepresentation, layer, sizeof(layer))) {
		OSLiftAppendPath(m, @"DYLD_INSERT_LIBRARIES", @(layer));
	}
	// The stand-ins only this app needs -- an OS library it links by @rpath that its bundle leaves
	// out -- through a link the daemon points the same way. Named whether or not it exists, for
	// the reason the generated directories are.
	char libs[PATH_MAX] = "";
	if (bundlePath.length &&
	    oslift_layer_libs(bundlePath.fileSystemRepresentation, libs, sizeof(libs))) {
		OSLiftAppendPath(m, @"DYLD_LIBRARY_PATH", @(libs));
	}

	// The shim must be in the loader set for dyld's flat lookup to reach it, and that flat
	// lookup is what the hook falls back to when a two-level lookup fails.
	if ([NSFileManager.defaultManager fileExistsAtPath:OSLIFT_SHIM]) {
		OSLiftAppendPath(m, @"DYLD_INSERT_LIBRARIES", OSLIFT_SHIM);
	}
	return m;
}

// --- app extensions ---
//
// An app extension (a widget, a share or notification service, and the rest) is launched not by
// FrontBoard but by its host through ExtensionKit or PlugInKit, and runningboardd submits its job
// to launchd with an overlay rather than the app's full job data. That path reads neither the launch
// context's executionOptions (so there is no WaitForDebugger to suspend it for the daemon) nor
// _additionalEnvironment (so the app hooks above never reach it) -- which is why extensions were
// never lifted. What it does carry to the process is the overlay's XPCService.EnvironmentVariables.
// So a lifted extension's environment goes there, and in place of the suspension it is given a gate
// in dyld (OSLIFT_GATE, oslift_gate.h): DYLD_PRINT_TO_FILE names a FIFO the daemon holds, and dyld's
// open of it blocks before any import is bound, which is the window the daemon hooks dyld in.

// The extension's own executable, from the overlay the host built: its XPCService.ProgramArguments
// name it, and the launch context may also carry it. nil when none names an .appex that needs
// lifting and the user allows.
static NSString *OSLiftExtensionExecutable(RBSLaunchContext *context, NSDictionary *overlay) {
	NSMutableArray<NSString *> *candidates = [NSMutableArray array];
	id service = overlay[@"XPCService"];
	if ([service isKindOfClass:NSDictionary.class]) {
		id args = service[@"ProgramArguments"];
		if ([args isKindOfClass:NSArray.class] && [args count] &&
		    [args[0] isKindOfClass:NSString.class]) {
			[candidates addObject:args[0]];
		}
	}
	NSString *executable = [context executablePath];
	if (executable.length) {
		[candidates addObject:executable];
	}
	NSString *override = [context _overrideExecutablePath];
	if (override.length) {
		[candidates addObject:override];
	}
	for (NSString *exec in candidates) {
		char bundle[PATH_MAX];
		char app[PATH_MAX];
		if (!oslift_bundle_of_executable(exec.fileSystemRepresentation, bundle, sizeof(bundle)) ||
		    !oslift_extension_app(bundle, app, sizeof(app)) ||
		    !oslift_launch_needs_lift(bundle, NULL, 0, NULL, 0)) {
			continue;
		}
		// The user's switch: the global one, then the containing app's -- turning an app off turns
		// its extensions off with it, since they run on its layer. Asked by bundle identifier, read
		// straight from the app's Info.plist rather than through LaunchServices.
		char app_id[256];
		if (!oslift_pref_enabled() ||
		    (oslift_bundle_identifier(app, app_id, sizeof(app_id)) &&
		     !oslift_pref_app_enabled((__bridge CFStringRef)@(app_id)))) {
			return nil;
		}
		return @(bundle);
	}
	return nil;
}

// The overlay with a lifted extension's environment merged into its XPCService.EnvironmentVariables:
// the same DYLD_* an app of this bundle would get (keyed, like the app's, on the bundle the daemon
// then points the links for -- here the extension's own), plus the gate. Everything else in the
// overlay is left as the host built it.
static NSDictionary *OSLiftLiftedOverlay(NSDictionary *overlay, NSString *extBundlePath) {
	NSMutableDictionary *result = [overlay mutableCopy] ?: [NSMutableDictionary dictionary];
	id service = result[@"XPCService"];
	NSMutableDictionary *mutableService =
	    [service isKindOfClass:NSDictionary.class] ? [service mutableCopy]
	                                               : [NSMutableDictionary dictionary];
	id existing = mutableService[@"EnvironmentVariables"];
	NSDictionary *env =
	    [existing isKindOfClass:NSDictionary.class] ? existing : [NSDictionary dictionary];
	NSMutableDictionary *lifted = [OSLiftLiftedEnvironment(env, extBundlePath) mutableCopy];
	// The gate: the daemon holds this FIFO, so dyld's open blocks until the daemon has hooked the
	// process and lets it go. Named only here, because only an extension needs it -- an app comes up
	// suspended instead.
	lifted[@"DYLD_PRINT_TO_FILE"] = @OSLIFT_GATE;
	char stderr_path[PATH_MAX];
	if (oslift_extension_stderr(extBundlePath.fileSystemRepresentation, stderr_path,
	                            sizeof(stderr_path))) {
		lifted[@OSLIFT_STDERR_ENV] = @(stderr_path);
	}
	mutableService[@"EnvironmentVariables"] = lifted;
	result[@"XPCService"] = mutableService;
	return result;
}

%group frontboard

%hook FBProcessExecutionContext

%property (nonatomic, strong) id oslift_needsLift;

// setIdentity: is the one call every launch makes, so the decision is taken here and recorded
// on the context; setEnvironment: may be called later, earlier, or not at all.
- (void)setIdentity:(RBSProcessIdentity *)identity {
	%orig;
	if (![identity isEmbeddedApplication]) {
		return;
	}
	NSString *bundleID = [identity embeddedApplicationIdentifier];
	if (!OSLiftAllowed(bundleID) || !OSLiftAppNeedsLift(bundleID)) {
		return;
	}

	NSString *bundlePath = nil;
	NSMutableDictionary *paths = OSLiftBundlePaths();
	@synchronized(paths) {
		bundlePath = paths[bundleID];
	}
	self.oslift_needsLift = bundlePath ?: @YES;
	// Through the setEnvironment: hook below, which lifts it now that the mark is set -- building
	// it here as well would lift it twice.
	[self setEnvironment:[self environment]];

	// Buys the daemon time to notice the suspended process, hook it and resume it before
	// FrontBoard gives up on the launch. The suspension itself is requested by the
	// RBSLaunchContext hook below.
	[self setWatchdogExtension:OSLIFT_WATCHDOG_EXTENSION];

	notify_post(OSLIFT_LAUNCH_NOTIFICATION);
}

- (void)setEnvironment:(NSDictionary *)environment {
	id mark = self.oslift_needsLift;
	if (mark) {
		environment = OSLiftLiftedEnvironment(environment,
		                                      [mark isKindOfClass:NSString.class] ? mark : nil);
	}
	%orig(environment);
}

%end

%end

// The bundle of a launch that is one of ours, or nil; the empty string for one whose bundle is not
// known. Called from getters that run for every launch on the system, so it rules out everything
// that is not an app in two message sends before doing any work, the preferences are a
// shared-memory check unless they changed, and the verdict itself is cached per bundle.
static NSString *OSLiftContextLiftedBundle(RBSLaunchContext *context) {
	RBSProcessIdentity *identity = [context identity];
	if (![identity isEmbeddedApplication]) {
		return nil;
	}
	NSString *bundleID = [identity embeddedApplicationIdentifier];
	if (!OSLiftAllowed(bundleID)) {
		return nil;
	}
	// The executable path is enough to find the bundle and avoids asking LaunchServices
	// anything from inside runningboardd. Apps launched by identity alone have none, so fall
	// back to the identifier.
	NSString *executable = [context executablePath];
	if (executable.length) {
		char bundle[PATH_MAX];
		if (!oslift_bundle_of_executable(executable.fileSystemRepresentation, bundle,
		                                 sizeof(bundle)) ||
		    !oslift_bundle_needs_lift(bundle, NULL, 0)) {
			return nil;
		}
		return @(bundle);
	}
	if (!OSLiftAppNeedsLift(bundleID)) {
		return nil;
	}
	NSMutableDictionary *paths = OSLiftBundlePaths();
	@synchronized(paths) {
		return paths[bundleID] ?: @"";
	}
}

static BOOL OSLiftContextNeedsLift(RBSLaunchContext *context) {
	return OSLiftContextLiftedBundle(context) != nil;
}

%group runningboard

%hook RBSLaunchContext

// launchd opens these as root before the exec, so the app's sandbox does not apply. This is
// the only way to read what a lifted app writes to stderr, which is where the Swift runtime
// prints the reason it aborts. FBProcessExecutionContext's standardErrorURL does not reach the
// launchd job.
- (NSString *)standardErrorPath {
	return OSLiftContextNeedsLift(self) ? OSLIFT_STDERR : %orig;
}

- (NSString *)standardOutputPath {
	return OSLiftContextNeedsLift(self) ? OSLIFT_STDERR : %orig;
}

// The job's environment, for every launch rather than only those FrontBoard makes. The launchd
// job's EnvironmentVariables are built from this alone, and FrontBoard's execution context is the
// only thing that fills it with ours; runningboardd also launches apps by itself -- prewarming one,
// or waking it in the background -- and such a launch was suspended for the daemon
// (executionOptions, below) but came up without the stand-in paths. ChatGPT, prewarmed after a
// userspace reboot, stopped in dyld on MarketplaceKit. Appending is idempotent, so a launch
// FrontBoard already lifted keeps its environment as it was.
- (NSDictionary *)_additionalEnvironment {
	NSDictionary *environment = %orig;
	NSString *bundle = OSLiftContextLiftedBundle(self);
	if (!bundle) {
		return environment;
	}
	return OSLiftLiftedEnvironment(environment, bundle.length ? bundle : nil);
}

// runningboardd reads this to decide whether the launchd job gets WaitForDebugger, which is
// what leaves the process stopped with dyld mapped and not yet running. It is asked for every
// launch on the system, so nothing here may log or do real work on the common path: a respring
// launches hundreds of processes at once and a per-launch log wedges the device into a loop.
- (unsigned long long)executionOptions {
	unsigned long long options = %orig;
	if ((options & OSLIFT_EXEC_OPTION_JUST_BUILD_CLOSURE) || !OSLiftContextNeedsLift(self)) {
		return options;
	}
	return options | OSLIFT_EXEC_OPTION_WAIT_FOR_DEBUGGER;
}

// The overlay RBLaunchdJobManager submits a lifted extension's job with. Unlike the app getters
// above this is not on the common launch path -- it is asked once per extension launch, in
// _createAndSubmitExtensionJob -- so the work of resolving the bundle is affordable here. For an
// extension that needs lifting and the user allows, its DYLD_* and the gate go into the overlay's
// environment; everything else is left as the host built it.
- (NSDictionary *)extensionOverlay {
	NSDictionary *overlay = %orig;
	if (![overlay isKindOfClass:NSDictionary.class]) {
		return overlay;
	}
	NSString *bundle = OSLiftExtensionExecutable(self, overlay);
	if (!bundle) {
		return overlay;
	}
	NSLog(@"[oslift] lifting extension at %@", bundle);
	// Wakes the daemon's fast polling, as the app launch does: the extension is about to block in
	// dyld on the gate, and the sooner the daemon finds it there the shorter that block.
	notify_post(OSLIFT_LAUNCH_NOTIFICATION);
	return OSLiftLiftedOverlay(overlay, bundle);
}

%end

%end

%ctor {
	if (%c(FBProcessExecutionContext)) {
		%init(frontboard);
		NSLog(@"[oslift] launch hook active");
	}
	// Present in SpringBoard as well as runningboardd. Hooking it in both is harmless and
	// means the bit is set whichever side's getter ends up feeding the launchd job.
	if (%c(RBSLaunchContext)) {
		%init(runningboard);
		NSLog(@"[oslift] launch context hook active");
	}
}

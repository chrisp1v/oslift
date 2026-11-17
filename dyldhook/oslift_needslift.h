// The one predicate both halves of oslift turn on: does this app bundle declare an OS version
// newer than the one it is about to run on?
#ifndef OSLIFT_NEEDSLIFT_H
#define OSLIFT_NEEDSLIFT_H

#include <CoreFoundation/CoreFoundation.h>
#include <stdbool.h>
#include <stddef.h>

// Posted by the SpringBoard half when it marks a launch, waited on by the daemon.
#define OSLIFT_LAUNCH_NOTIFICATION "com.oslift.launch"

// Posted by the installd half when an app's version gate is consulted, which is the first moment
// a newly installed bundle can be seen. Carries no identity: the daemon walks the bundles itself,
// the same way it does for apps that were already installed when the tweak arrived.
#define OSLIFT_PREBUILD_NOTIFICATION "com.oslift.prebuild"

// Where iOS records its version. Read for the version, and its mtime keys the layer cache so that
// an OS update is a different entry.
#define OSLIFT_SYSTEM_VERSION_PLIST "/System/Library/CoreServices/SystemVersion.plist"

// This device's ProductVersion, or "" if it could not be read.
const char *oslift_system_version(void);

// Dotted versions compared component by component, numerically, so "17.0" sorts below "18.6":
// negative, zero or positive as `a` is below, equal to or above `b`. A missing component counts as
// zero, which makes "18" and "18.0" equal.
int oslift_version_compare(const char *a, const char *b);

// The CFBundleIdentifier of `bundle_path` (a .app directory), from its Info.plist in either the
// binary or the XML format.
bool oslift_bundle_identifier(const char *bundle_path, char *out, size_t out_size);

// The path of `bundle_path`'s main executable: the bundle directory joined to its Info.plist's
// CFBundleExecutable, which is the name iOS launches. Only a bundle whose Info.plist has no such key
// gets the folder's name less ".app", which is CFBundle's own fallback. False when Info.plist cannot
// be read, the key is not a plain file name, or the path does not fit.
bool oslift_bundle_executable(const char *bundle_path, char *out, size_t out_size);

// True when `bundle_path` (a .app or .appex directory) declares a MinimumOSVersion this device
// does not meet. False when the key is absent, so an app that does not ask for a newer OS is left
// alone. `minimum_out` receives the declared version for logging, and may be NULL.
bool oslift_bundle_needs_lift(const char *bundle_path, char *minimum_out, size_t minimum_size);

// Strips the executable name off a main executable path to give its bundle directory. iOS puts
// an app's main executable at its bundle root, and an app extension's at the root of its .appex.
bool oslift_bundle_of_executable(const char *exec_path, char *out, size_t out_size);

// Whether `bundle` is an app extension: an .appex directly inside an app's PlugIns (PlugInKit) or
// Extensions (ExtensionKit) directory. `app_out`, which may be NULL, receives that .app.
bool oslift_extension_app(const char *bundle, char *app_out, size_t app_size);

// Whether a launch of `bundle`, an .app or an app extension, is lifted, and on whose layer.
//
// An app is lifted when its own MinimumOSVersion is above this OS. An extension is lifted when its
// own is, or its containing app's is: it loads the app's Frameworks, which are built for the app's
// floor, so the ChatGPT widget's own executable is not what stops in dyld -- its ChatGPT.framework
// is, on MarketplaceKit. The layer is always the containing app's, built over the whole bundle,
// extensions included (osliftgap walks PlugIns and Extensions), and so a superset of what any one
// process of it imports. `app_out` receives that app's bundle; `minimum_out` the newer of the two
// declared versions, for logging. Either may be NULL.
bool oslift_launch_needs_lift(const char *bundle, char *app_out, size_t app_size,
                              char *minimum_out, size_t minimum_size);

#endif

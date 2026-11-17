// The preferences every part of oslift reads, written down once: the domain, its keys, their
// defaults, and the one reader and writer they all go through. Both tweaks read "enabled", so a
// default restated in each would let them disagree about whether oslift is on; and a process
// that read the domain once would keep a switch changed in Settings from taking effect until it
// restarted, SpringBoard until a respring.
#ifndef OSLIFT_PREFS_H
#define OSLIFT_PREFS_H

#include <CoreFoundation/CoreFoundation.h>
#include <stdbool.h>

#define OSLIFT_DOMAIN CFSTR("com.oslift.oslift")

// Posted after any key is written. Each process keeps the domain cached and reads it again only
// once this has been posted since, so a change reaches SpringBoard and runningboardd on the next
// launch without a respring, and costs nothing on launches when nothing changed.
#define OSLIFT_PREFS_NOTIFICATION "com.oslift.oslift/prefs"

#define OSLIFT_PREF_ENABLED CFSTR("enabled")
#define OSLIFT_PREF_ENABLED_DEFAULT true

// The OS version the App Store is told a buy request comes from.
#define OSLIFT_PREF_VERSION CFSTR("version")
#define OSLIFT_PREF_VERSION_DEFAULT CFSTR("18.7")

// Whether update checks are spoofed too, not only buy requests.
#define OSLIFT_PREF_UPDATES CFSTR("updates")
#define OSLIFT_PREF_UPDATES_DEFAULT false

// Whether one app is lifted, keyed by this prefix and its bundle identifier. Unset means yes, so
// an app is lifted from its first launch and turning it off is the user's decision. Only the
// launch is affected: its layer is still built, so turning it back on costs no build.
#define OSLIFT_PREF_APP_PREFIX "app:"
#define OSLIFT_PREF_APP_DEFAULT true

CF_EXTERN_C_BEGIN

// The stored value of `key`, or a switch's default when it is unset. NULL for an unset key that has
// no default, and for an unset version: its text field shows the default as a placeholder, which a
// value would hide. For the Settings pane; everything else wants the typed readers below, which
// also apply the defaults to a value of the wrong type.
CFPropertyListRef oslift_pref_copy(CFStringRef key) CF_RETURNS_RETAINED;

bool oslift_pref_enabled(void);
bool oslift_pref_updates(void);

// The version to claim: one to three dot-separated numbers, after trimming whitespace. Anything
// else, which the store would not parse, is the default instead.
CFStringRef oslift_pref_copy_version(void) CF_RETURNS_RETAINED;

// The key that holds whether `bundle_id` is lifted.
CFStringRef oslift_pref_copy_app_key(CFStringRef bundle_id) CF_RETURNS_RETAINED;

// That app's own switch, without the global one.
bool oslift_pref_app_enabled(CFStringRef bundle_id);

// Writes `key` (NULL removes it) and posts OSLIFT_PREFS_NOTIFICATION. Only the Settings pane
// writes.
void oslift_pref_set(CFStringRef key, CFPropertyListRef value);

CF_EXTERN_C_END

#endif

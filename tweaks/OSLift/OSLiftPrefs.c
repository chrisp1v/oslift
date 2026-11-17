// The one reader and writer of oslift's preferences, compiled into every process that reads them:
// appstored, SpringBoard, runningboardd and the Settings pane.
//
// The domain is read whole and kept until OSLIFT_PREFS_NOTIFICATION says it changed. The check is
// notify_check on a notify_register_check token, which reads a word of shared memory rather than
// asking cfprefsd anything, so runningboardd can afford it on every app launch. C and
// CoreFoundation, like oslift_needslift.c, so the daemon could link it without Objective-C.
#include "OSLiftPrefs.h"

#include <ctype.h>
#include <notify.h>
#include <pthread.h>
#include <string.h>
#include <unistd.h>

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static CFDictionaryRef g_snapshot;
static int g_token = NOTIFY_TOKEN_INVALID;
static bool g_registration_tried;

// Settings writes the domain as mobile, and runningboardd, which reads it, runs as root: iOS
// 15.0's com.apple.runningboardd.plist names no UserName. Read as the current user there, the
// domain is root's, which nothing writes, so turning oslift off left runningboardd still asking
// launchd to suspend the app. Everyone else reads as themselves, as before.
static CFStringRef prefs_user(void) {
	return geteuid() == 0 ? CFSTR("mobile") : kCFPreferencesCurrentUser;
}

// The whole domain as of the last change notified. If the notification cannot be registered the
// domain is read once and kept, which is what SpringBoard did before this existed: stale until a
// respring, but never a cfprefsd round trip on every launch.
static CFDictionaryRef copy_snapshot(void) {
	pthread_mutex_lock(&g_lock);
	if (!g_registration_tried) {
		g_registration_tried = true;
		if (notify_register_check(OSLIFT_PREFS_NOTIFICATION, &g_token) != NOTIFY_STATUS_OK) {
			g_token = NOTIFY_TOKEN_INVALID;
		}
	}
	int changed = 0;
	if (g_token != NOTIFY_TOKEN_INVALID &&
	    notify_check(g_token, &changed) != NOTIFY_STATUS_OK) {
		changed = 0;
	}
	if (changed || !g_snapshot) {
		CFStringRef user = prefs_user();
		CFPreferencesSynchronize(OSLIFT_DOMAIN, user, kCFPreferencesAnyHost);
		CFDictionaryRef fresh =
		    CFPreferencesCopyMultiple(NULL, OSLIFT_DOMAIN, user, kCFPreferencesAnyHost);
		if (!fresh) {
			fresh = CFDictionaryCreate(NULL, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks,
			                           &kCFTypeDictionaryValueCallBacks);
		}
		if (g_snapshot) {
			CFRelease(g_snapshot);
		}
		g_snapshot = fresh;
	}
	CFDictionaryRef snapshot = CFRetain(g_snapshot);
	pthread_mutex_unlock(&g_lock);
	return snapshot;
}

static CFPropertyListRef copy_stored(CFStringRef key) {
	CFDictionaryRef snapshot = copy_snapshot();
	CFPropertyListRef value = CFDictionaryGetValue(snapshot, key);
	if (value) {
		CFRetain(value);
	}
	CFRelease(snapshot);
	return value;
}

static bool has_app_prefix(CFStringRef key) {
	return CFStringHasPrefix(key, CFSTR(OSLIFT_PREF_APP_PREFIX));
}

// A boolean as -[NSString boolValue] and -[NSNumber boolValue] would read it, so a value written
// with `defaults write` as a string or a number means what it says.
static bool as_bool(CFPropertyListRef value, bool fallback) {
	if (!value) {
		return fallback;
	}
	CFTypeID type = CFGetTypeID(value);
	if (type == CFBooleanGetTypeID()) {
		return CFBooleanGetValue(value);
	}
	if (type == CFNumberGetTypeID()) {
		double n = 0;
		CFNumberGetValue(value, kCFNumberDoubleType, &n);
		return n != 0;
	}
	if (type == CFStringGetTypeID()) {
		// NSString's rule: skip spaces, a sign and leading zeroes, then Y, T or a nonzero digit.
		char text[32] = "";
		CFStringGetCString(value, text, sizeof(text), kCFStringEncodingUTF8);
		const char *c = text;
		while (isspace((unsigned char)*c)) {
			c++;
		}
		if (*c == '+' || *c == '-') {
			c++;
		}
		while (*c == '0') {
			c++;
		}
		return *c != '\0' && strchr("YyTt123456789", *c) != NULL;
	}
	return fallback;
}

CFPropertyListRef oslift_pref_copy(CFStringRef key) {
	CFPropertyListRef stored = copy_stored(key);
	if (stored) {
		return stored;
	}
	if (CFEqual(key, OSLIFT_PREF_ENABLED)) {
		return CFRetain(OSLIFT_PREF_ENABLED_DEFAULT ? kCFBooleanTrue : kCFBooleanFalse);
	}
	if (CFEqual(key, OSLIFT_PREF_UPDATES)) {
		return CFRetain(OSLIFT_PREF_UPDATES_DEFAULT ? kCFBooleanTrue : kCFBooleanFalse);
	}
	if (has_app_prefix(key)) {
		return CFRetain(OSLIFT_PREF_APP_DEFAULT ? kCFBooleanTrue : kCFBooleanFalse);
	}
	return NULL;
}

static bool pref_bool(CFStringRef key, bool fallback) {
	CFPropertyListRef value = copy_stored(key);
	bool result = as_bool(value, fallback);
	if (value) {
		CFRelease(value);
	}
	return result;
}

bool oslift_pref_enabled(void) {
	return pref_bool(OSLIFT_PREF_ENABLED, OSLIFT_PREF_ENABLED_DEFAULT);
}

bool oslift_pref_updates(void) {
	return pref_bool(OSLIFT_PREF_UPDATES, OSLIFT_PREF_UPDATES_DEFAULT);
}

// One to three groups of digits separated by dots, and nothing else.
static bool is_version(const char *s) {
	for (int parts = 1;; parts++) {
		if (!isdigit((unsigned char)*s)) {
			return false;
		}
		while (isdigit((unsigned char)*s)) {
			s++;
		}
		if (*s == '\0') {
			return parts <= 3;
		}
		if (*s != '.') {
			return false;
		}
		s++;
	}
}

CFStringRef oslift_pref_copy_version(void) {
	CFPropertyListRef value = copy_stored(OSLIFT_PREF_VERSION);
	CFStringRef result = NULL;
	if (value && CFGetTypeID(value) == CFStringGetTypeID()) {
		CFMutableStringRef trimmed = CFStringCreateMutableCopy(NULL, 0, value);
		CFStringTrimWhitespace(trimmed);
		char text[32];
		if (CFStringGetCString(trimmed, text, sizeof(text), kCFStringEncodingUTF8) &&
		    is_version(text)) {
			result = trimmed;
		} else {
			CFRelease(trimmed);
		}
	}
	if (value) {
		CFRelease(value);
	}
	return result ? result : CFRetain(OSLIFT_PREF_VERSION_DEFAULT);
}

CFStringRef oslift_pref_copy_app_key(CFStringRef bundle_id) {
	return CFStringCreateWithFormat(NULL, NULL, CFSTR(OSLIFT_PREF_APP_PREFIX "%@"), bundle_id);
}

bool oslift_pref_app_enabled(CFStringRef bundle_id) {
	if (!bundle_id) {
		return OSLIFT_PREF_APP_DEFAULT;
	}
	CFStringRef key = oslift_pref_copy_app_key(bundle_id);
	bool enabled = pref_bool(key, OSLIFT_PREF_APP_DEFAULT);
	CFRelease(key);
	return enabled;
}

// The writer drops its own snapshot as well as posting, because notifyd marks the token changed
// only when it gets round to the post: on macOS, one run of 30 writes each read straight back in
// the same process read 7 stale, which in the Settings pane is a switch that flips back.
void oslift_pref_set(CFStringRef key, CFPropertyListRef value) {
	CFStringRef user = prefs_user();
	CFPreferencesSetValue(key, value, OSLIFT_DOMAIN, user, kCFPreferencesAnyHost);
	CFPreferencesSynchronize(OSLIFT_DOMAIN, user, kCFPreferencesAnyHost);
	pthread_mutex_lock(&g_lock);
	if (g_snapshot) {
		CFRelease(g_snapshot);
		g_snapshot = NULL;
	}
	pthread_mutex_unlock(&g_lock);
	notify_post(OSLIFT_PREFS_NOTIFICATION);
}

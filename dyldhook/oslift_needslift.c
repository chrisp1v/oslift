// One implementation, two callers, on purpose: the SpringBoard half decides whether to launch
// an app suspended, the daemon decides whether a suspended process is one of ours, and the two
// must never disagree. An app suspended by the tweak but declined by the daemon would never be
// resumed and would hang on its splash screen.
#include "oslift_needslift.h"

#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/syslimits.h>

#define CACHE_SLOTS 64

int oslift_version_compare(const char *a, const char *b) {
	while (*a || *b) {
		char *a_end = NULL;
		char *b_end = NULL;
		long x = strtol(a, &a_end, 10);
		long y = strtol(b, &b_end, 10);
		if (x != y) {
			return x < y ? -1 : 1;
		}
		const char *a_next = (*a_end == '.') ? a_end + 1 : a_end;
		const char *b_next = (*b_end == '.') ? b_end + 1 : b_end;
		if (a_next == a && b_next == b) {
			break; // neither side starts with a number: nothing left to compare
		}
		a = a_next;
		b = b_next;
	}
	return 0;
}

static CFDataRef copy_file_data(const char *path) {
	FILE *f = fopen(path, "rb");
	if (!f) {
		return NULL;
	}
	CFMutableDataRef data = CFDataCreateMutable(NULL, 0);
	uint8_t buf[4096];
	size_t n;
	while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
		CFDataAppendBytes(data, buf, (CFIndex)n);
	}
	fclose(f);
	return data;
}

// A plist's top-level dictionary, binary or XML, or NULL. CoreFoundation rather than Foundation
// so the daemon can use it without linking Objective-C.
static CFDictionaryRef copy_plist_dictionary(const char *plist_path) {
	CFDataRef data = copy_file_data(plist_path);
	if (!data) {
		return NULL;
	}
	CFPropertyListRef plist =
	    CFPropertyListCreateWithData(NULL, data, kCFPropertyListImmutable, NULL, NULL);
	CFRelease(data);
	if (plist && CFGetTypeID(plist) != CFDictionaryGetTypeID()) {
		CFRelease(plist);
		return NULL;
	}
	return plist;
}

static bool dictionary_string(CFDictionaryRef dict, CFStringRef key, char *out, size_t out_size) {
	CFStringRef value = CFDictionaryGetValue(dict, key);
	return value && CFGetTypeID(value) == CFStringGetTypeID() &&
	       CFStringGetCString(value, out, (CFIndex)out_size, kCFStringEncodingUTF8);
}

// One top-level string from a plist.
static bool plist_string(const char *plist_path, CFStringRef key, char *out, size_t out_size) {
	CFDictionaryRef dict = copy_plist_dictionary(plist_path);
	if (!dict) {
		return false;
	}
	bool ok = dictionary_string(dict, key, out, out_size);
	CFRelease(dict);
	return ok;
}

static char g_system_version[64];
static pthread_once_t g_system_version_once = PTHREAD_ONCE_INIT;

static void read_system_version(void) {
	if (!plist_string(OSLIFT_SYSTEM_VERSION_PLIST, CFSTR("ProductVersion"), g_system_version,
	                  sizeof(g_system_version))) {
		g_system_version[0] = '\0';
	}
}

const char *oslift_system_version(void) {
	pthread_once(&g_system_version_once, read_system_version);
	return g_system_version;
}

bool oslift_bundle_identifier(const char *bundle_path, char *out, size_t out_size) {
	char info_plist[PATH_MAX];
	if (snprintf(info_plist, sizeof(info_plist), "%s/Info.plist", bundle_path) >=
	    (int)sizeof(info_plist)) {
		return false;
	}
	return plist_string(info_plist, CFSTR("CFBundleIdentifier"), out, out_size);
}

// CFBundleExecutable first, not the folder's name less ".app": every App Store install names its
// executable that way, but nothing requires it, and a sideload that does not would otherwise get
// no layer and no gap, with nothing to say why. A present key that is not a string is a broken
// bundle rather than a missing key, so it does not fall back.
bool oslift_bundle_executable(const char *bundle_path, char *out, size_t out_size) {
	char info_plist[PATH_MAX];
	if (snprintf(info_plist, sizeof(info_plist), "%s/Info.plist", bundle_path) >=
	    (int)sizeof(info_plist)) {
		return false;
	}
	CFDictionaryRef dict = copy_plist_dictionary(info_plist);
	if (!dict) {
		return false;
	}
	char name[NAME_MAX + 1] = "";
	bool present = CFDictionaryContainsKey(dict, CFSTR("CFBundleExecutable"));
	bool named =
	    present && dictionary_string(dict, CFSTR("CFBundleExecutable"), name, sizeof(name));
	CFRelease(dict);
	if (present && !named) {
		return false;
	}
	if (!present) {
		const char *slash = strrchr(bundle_path, '/');
		const char *leaf = slash ? slash + 1 : bundle_path;
		size_t n = strlen(leaf);
		if (n <= 4 || strcmp(leaf + n - 4, ".app") != 0 || n - 4 >= sizeof(name)) {
			return false;
		}
		memcpy(name, leaf, n - 4);
		name[n - 4] = '\0';
	}
	// A name is a file in the bundle's root; anything that walks out of it is not one.
	if (!name[0] || strchr(name, '/') || strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
		return false;
	}
	return snprintf(out, out_size, "%s/%s", bundle_path, name) < (int)out_size;
}

// One entry per bundle seen, so the plist is parsed once rather than on every launch or every
// sweep of the process list. SpringBoard reaches this from more than one queue, hence the lock.
static struct {
	char bundle[PATH_MAX];
	char minimum[64];
	bool needs_lift;
} g_cache[CACHE_SLOTS];
static size_t g_cache_count;
static pthread_mutex_t g_cache_lock = PTHREAD_MUTEX_INITIALIZER;

bool oslift_bundle_needs_lift(const char *bundle_path, char *minimum_out, size_t minimum_size) {
	if (minimum_out && minimum_size) {
		minimum_out[0] = '\0';
	}
	if (!bundle_path || !*bundle_path) {
		return false;
	}

	pthread_mutex_lock(&g_cache_lock);
	for (size_t i = 0; i < g_cache_count; i++) {
		if (strcmp(g_cache[i].bundle, bundle_path) == 0) {
			bool cached = g_cache[i].needs_lift;
			if (minimum_out && minimum_size) {
				strlcpy(minimum_out, g_cache[i].minimum, minimum_size);
			}
			pthread_mutex_unlock(&g_cache_lock);
			return cached;
		}
	}
	pthread_mutex_unlock(&g_cache_lock);

	char minimum[64] = "";
	char info_plist[PATH_MAX];
	if (snprintf(info_plist, sizeof(info_plist), "%s/Info.plist", bundle_path) >=
	    (int)sizeof(info_plist)) {
		return false;
	}
	bool have_minimum =
	    plist_string(info_plist, CFSTR("MinimumOSVersion"), minimum, sizeof(minimum));

	const char *current = oslift_system_version();
	bool needs = have_minimum && *current && oslift_version_compare(minimum, current) > 0;

	if (minimum_out && minimum_size) {
		strlcpy(minimum_out, minimum, minimum_size);
	}
	// A concurrent caller may have inserted the same bundle meanwhile; a duplicate entry is
	// harmless, since both carry the same verdict.
	pthread_mutex_lock(&g_cache_lock);
	if (g_cache_count < CACHE_SLOTS && strlen(bundle_path) < sizeof(g_cache[0].bundle)) {
		strlcpy(g_cache[g_cache_count].bundle, bundle_path, sizeof(g_cache[0].bundle));
		strlcpy(g_cache[g_cache_count].minimum, minimum, sizeof(g_cache[0].minimum));
		g_cache[g_cache_count].needs_lift = needs;
		g_cache_count++;
	}
	pthread_mutex_unlock(&g_cache_lock);
	return needs;
}

bool oslift_bundle_of_executable(const char *exec_path, char *out, size_t out_size) {
	if (!exec_path) {
		return false;
	}
	const char *slash = strrchr(exec_path, '/');
	if (!slash || slash == exec_path) {
		return false;
	}
	size_t length = (size_t)(slash - exec_path);
	if (length >= out_size) {
		return false;
	}
	memcpy(out, exec_path, length);
	out[length] = '\0';
	return true;
}

static bool has_suffix(const char *s, size_t n, const char *suffix) {
	size_t k = strlen(suffix);
	return n > k && memcmp(s + n - k, suffix, k) == 0;
}

// Read off the path alone, without touching the disk: this runs in runningboardd for every
// extension launch on the system, and an Apple extension's path fails the first test.
bool oslift_extension_app(const char *bundle, char *app_out, size_t app_size) {
	if (!bundle) {
		return false;
	}
	size_t n = strlen(bundle);
	while (n > 1 && bundle[n - 1] == '/') {
		n--;
	}
	if (!has_suffix(bundle, n, ".appex")) {
		return false;
	}
	// <app>.app/<PlugIns|Extensions>/<name>.appex: the two directories above the .appex.
	const char *leaf = NULL;
	for (const char *p = bundle + n - 1; p > bundle; p--) {
		if (*p == '/') {
			leaf = p;
			break;
		}
	}
	if (!leaf) {
		return false;
	}
	const char *dir = NULL;
	for (const char *p = leaf - 1; p > bundle; p--) {
		if (*p == '/') {
			dir = p;
			break;
		}
	}
	if (!dir) {
		return false;
	}
	size_t dir_len = (size_t)(leaf - dir - 1);
	bool container = (dir_len == strlen("PlugIns") && memcmp(dir + 1, "PlugIns", dir_len) == 0) ||
	                 (dir_len == strlen("Extensions") &&
	                  memcmp(dir + 1, "Extensions", dir_len) == 0);
	size_t app_len = (size_t)(dir - bundle);
	if (!container || !has_suffix(bundle, app_len, ".app")) {
		return false;
	}
	if (app_out) {
		if (app_len >= app_size) {
			return false;
		}
		memcpy(app_out, bundle, app_len);
		app_out[app_len] = '\0';
	}
	return true;
}

bool oslift_launch_needs_lift(const char *bundle, char *app_out, size_t app_size,
                              char *minimum_out, size_t minimum_size) {
	if (minimum_out && minimum_size) {
		minimum_out[0] = '\0';
	}
	char app[PATH_MAX];
	char own[64] = "";
	bool needs = oslift_bundle_needs_lift(bundle, own, sizeof(own));
	if (oslift_extension_app(bundle, app, sizeof(app))) {
		char apps[64] = "";
		needs = oslift_bundle_needs_lift(app, apps, sizeof(apps)) || needs;
		// The newer of the two, which is the floor this process's images were built for.
		if (oslift_version_compare(apps, own) > 0) {
			strlcpy(own, apps, sizeof(own));
		}
	} else if (strlcpy(app, bundle, sizeof(app)) >= sizeof(app)) {
		return false;
	}
	if (minimum_out && minimum_size) {
		strlcpy(minimum_out, own, minimum_size);
	}
	if (needs && app_out && strlcpy(app_out, app, app_size) >= app_size) {
		return false;
	}
	return needs;
}

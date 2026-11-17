// Launches an installed app by bundle identifier, in the background by default.
//
//   tools/runprobe.sh build/oslift_launch com.goodnotesapp.x
//   tools/runprobe.sh build/oslift_launch com.goodnotesapp.x --foreground
//
//   tools/runprobe.sh build/oslift_launch com.goodnotesapp.x --url 'goodnotes6://...'
//
// uiopen and oslift_open both go through LaunchServices' foreground path, which SpringBoard
// refuses at the lock screen with FBSOpenApplicationErrorDomain code 7 ("Locked") -- so every
// respring during a test session silently costs a passcode entry. A background launch is not
// subject to that check and still execs the app, which is the part oslift is about: dyld runs,
// the layer loads, the binds are filled and the Swift runtime comes up.
//
// --url is here because oslift_open asks the person at the device to confirm, every single time.
// Its own comment claimed openSensitiveURL:withOptions: was "the same call without the prompt",
// and that was never checked: LaunchServices hands SpringBoard the URL flagged sensitive, and
// SpringBoard puts up "Open in ...?" for a human to answer. Unusable from a test loop, and
// actively rude -- it had been nagging the owner of this device for a whole session.
//
// This hands the URL to SpringBoard directly instead, through SpringBoardServices' own entry point
// for exactly that, so no part of LaunchServices sees it and nothing is flagged sensitive.
//
// Its signature is read out of the shared cache rather than recalled, because the one in
// circulation has six arguments and this one does not. SBSLaunchApplicationWithIdentifierAndURL is
// a four-argument wrapper:
//
//     mov x4, x3        ; its 4th argument becomes the callee's 5th
//     mov x3, #0
//     b   _SBSLaunchApplicationWithIdentifierAndURLAndLaunchOptions
//
// so it is (identifier, url, params, suspended), and the sibling wrapper for the no-URL case maps
// its options dictionary to that same 4th slot -- which is why passing the URL in a dictionary to
// SBSLaunchApplicationWithIdentifierAndLaunchOptions launched the app and dropped the link. Both
// symbols are exported on 17.0 and on 16.5.
//
// --url and --open-url are two different things, and the difference is the whole reason this file
// grew. SpringBoard can hand an app a URL as a *document to open* or as a *scheme activation*, and
// SBSLaunchApplicationWithIdentifierAndURL does the first: a file: URL reaches the app's import
// flow, and goodnotes5://x-callback-url/notebook/new reaches it too and is rejected as an
// unsupported file type, which is what it is. The route an app registers a scheme for is the
// second, which --open-url asks SpringBoardServices for; the URL's scheme picks the app, so the
// bundle identifier and --foreground do not apply to it.
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

typedef int (*launch_fn)(CFStringRef identifier, CFDictionaryRef options, Boolean suspended);
typedef int (*launch_url_fn)(CFStringRef identifier, CFURLRef url, CFDictionaryRef params,
                             Boolean suspended);
typedef const char *(*errstr_fn)(int error);

int main(int argc, char **argv) {
	if (argc < 2) {
		fprintf(stderr, "usage: oslift_launch <bundle id> [--foreground] [--url <url>]\n"
		                "       oslift_launch <bundle id> --open-url <url>\n");
		return 2;
	}
	bool suspended = true;
	const char *url = NULL, *scheme_url = NULL;
	for (int i = 2; i < argc; i++) {
		if (strcmp(argv[i], "--foreground") == 0) {
			suspended = false;
		} else if (strcmp(argv[i], "--url") == 0 && i + 1 < argc) {
			url = argv[++i];
		} else if (strcmp(argv[i], "--open-url") == 0 && i + 1 < argc) {
			scheme_url = argv[++i];
		} else {
			fprintf(stderr, "unknown argument: %s\n", argv[i]);
			return 2;
		}
	}

	// A scheme activation, which is what an app's registered URL route expects, through
	// SpringBoardServices' own two-argument entry point, per its disassembly:
	//
	//     _SBSOpenSensitiveURL:          mov w1, #0 ; b _SBSOpenSensitiveURLAndUnlock
	//     _SBSOpenSensitiveURLAndUnlock: (CFURLRef url, Boolean unlock)
	//
	// Tried after FBSSystemService, whose openApplication:options:clientPort:withResult: returned
	// no result in eight seconds from a process with no run loop of its own and did not launch the
	// app -- a dead end worth naming so it is not tried again.
	if (scheme_url) {
		void *sbsvc = dlopen("/System/Library/PrivateFrameworks/SpringBoardServices.framework/"
		                     "SpringBoardServices", RTLD_NOW);
		typedef int (*open_url_fn)(CFURLRef url, Boolean unlock);
		open_url_fn open_url =
		    sbsvc ? (open_url_fn)dlsym(sbsvc, "SBSOpenSensitiveURLAndUnlock") : NULL;
		CFStringRef str = CFStringCreateWithCString(NULL, scheme_url, kCFStringEncodingUTF8);
		CFURLRef u = str ? CFURLCreateWithString(NULL, str, NULL) : NULL;
		if (!open_url || !u) {
			fprintf(stderr, "SBSOpenSensitiveURLAndUnlock absent, or not a URL\n");
			return 1;
		}
		int rc = open_url(u, TRUE);
		CFRelease(u);
		CFRelease(str);
		printf("scheme-open %s: %d\n", scheme_url, rc);
		return rc == 0 ? 0 : 1;
	}

	void *sbs = dlopen("/System/Library/PrivateFrameworks/SpringBoardServices.framework/"
	                   "SpringBoardServices",
	                   RTLD_NOW);
	if (!sbs) {
		fprintf(stderr, "SpringBoardServices: %s\n", dlerror());
		return 1;
	}
	launch_fn launch = (launch_fn)dlsym(sbs, "SBSLaunchApplicationWithIdentifierAndLaunchOptions");
	errstr_fn errstr = (errstr_fn)dlsym(sbs, "SBSApplicationLaunchingErrorString");
	if (!launch) {
		fprintf(stderr, "SBSLaunchApplicationWithIdentifierAndLaunchOptions absent\n");
		return 1;
	}

	CFStringRef identifier =
	    CFStringCreateWithCString(NULL, argv[1], kCFStringEncodingUTF8);

	int result;
	bool with_url = false;
	if (url) {
		launch_url_fn launch_url =
		    (launch_url_fn)dlsym(sbs, "SBSLaunchApplicationWithIdentifierAndURL");
		CFStringRef str = CFStringCreateWithCString(NULL, url, kCFStringEncodingUTF8);
		CFURLRef u = str ? CFURLCreateWithString(NULL, str, NULL) : NULL;
		if (!launch_url || !u) {
			fprintf(stderr, "%s; launching without the deep link\n",
			        launch_url ? "not a URL" : "SBSLaunchApplicationWithIdentifierAndURL absent");
			result = launch(identifier, NULL, suspended ? TRUE : FALSE);
		} else {
			with_url = true;
			result = launch_url(identifier, u, NULL, suspended ? TRUE : FALSE);
		}
		if (u) CFRelease(u);
		if (str) CFRelease(str);
	} else {
		result = launch(identifier, NULL, suspended ? TRUE : FALSE);
	}
	CFRelease(identifier);

	printf("%s %s%s: %d%s%s\n", suspended ? "background" : "foreground", argv[1],
	       with_url ? " with url" : "", result,
	       result == 0 ? "" : " ", result == 0 ? "" : (errstr ? errstr(result) : "?"));
	return result == 0 ? 0 : 1;
}

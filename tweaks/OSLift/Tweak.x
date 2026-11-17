// Lets a newer-OS build be downloaded and installed. Launching it is OSLiftEnv's job.
//
// appstored: the buy endpoint picks the build from the "iOS/x.y" token in the User-Agent.
// installd: -[MIBundle isApplicableToCurrentOSVersionWithError:] is the MinimumOSVersion gate, and
// -[MIExtensionKitBundle validateBundleMetadataWithError:] refuses an extension point this OS
// lacks. It runs as _installd and cannot read mobile's prefs, so its hooks are unconditional.
#import <Foundation/Foundation.h>
#include <notify.h>
#include <stdio.h>
#include <unistd.h>

#include "OSLiftPrefs.h"
#import "PrivateAPI.h"
#include "oslift_needslift.h"

#define OSLog(fmt, ...) OSLiftLog([NSString stringWithFormat:fmt, ##__VA_ARGS__])

// NSLog from a daemon is easy to lose in the syslog stream, so also append to a file
// (best effort: a daemon's sandbox may refuse the write).
static void OSLiftLog(NSString *msg) {
	NSLog(@"[oslift] %@", msg);
	NSString *line = [NSString stringWithFormat:@"%@ %@[%d] %@\n", [NSDate date],
	                  NSProcessInfo.processInfo.processName, getpid(), msg];
	FILE *f = fopen("/var/mobile/Library/Logs/oslift.log", "a");
	if (f) {
		fputs(line.UTF8String, f);
		fclose(f);
	}
}

static __thread BOOL gInternalSet;

@interface NSMutableURLRequest (OSLift)
@property (nonatomic, copy) NSString *oslift_originalUserAgent;
@end

static NSString *OSLiftVersion(void) {
	return CFBridgingRelease(oslift_pref_copy_version());
}

static BOOL OSLiftIsBuyRequest(NSURLRequest *req) {
	return [req.URL.absoluteString containsString:@"MZBuy.woa/wa/buyProduct"];
}

static NSString *OSLiftFirstMatch(NSString *s, NSString *pattern) {
	NSRegularExpression *re = [NSRegularExpression regularExpressionWithPattern:pattern
	                                                                   options:0
	                                                                     error:nil];
	NSTextCheckingResult *m = [re firstMatchInString:s options:0 range:NSMakeRange(0, s.length)];
	return m && m.numberOfRanges > 1 ? [s substringWithRange:[m rangeAtIndex:1]] : nil;
}

static BOOL OSLiftIsInstalledAdamId(long long adamId) {
	LSApplicationWorkspace *workspace = [%c(LSApplicationWorkspace) defaultWorkspace];
	for (LSApplicationProxy *proxy in [workspace allInstalledApplications]) {
		if (proxy.itemID.longLongValue == adamId) {
			return YES;
		}
	}
	return NO;
}

// The body is an XML plist (or form data) carrying salableAdamId and pricingParameters.
// pricingParameters STDUPD means update, and an already-installed adamId is an update too.
static BOOL OSLiftIsUpdate(NSURLRequest *req) {
	if (!req.HTTPBody) {
		return NO;  // body not attached yet; setHTTPBody: re-evaluates
	}
	NSString *body = [[NSString alloc] initWithData:req.HTTPBody encoding:NSUTF8StringEncoding];
	if (!body) {
		return NO;
	}
	if ([body containsString:@"STDUPD"]) {
		return YES;
	}
	NSString *adam =
	    OSLiftFirstMatch(body, @"salableAdamId(?:</key>\\s*<(?:string|integer)>|=)\\s*([0-9]+)");
	return adam && OSLiftIsInstalledAdamId(adam.longLongValue);
}

static NSString *OSLiftSpoofedUA(NSString *ua, NSString *version) {
	NSRegularExpression *re =
	    [NSRegularExpression regularExpressionWithPattern:@"(iOS|iPadOS)/[0-9.]+"
	                                              options:0
	                                                error:nil];
	return [re stringByReplacingMatchesInString:ua
	                                   options:0
	                                     range:NSMakeRange(0, ua.length)
	                              withTemplate:[NSString stringWithFormat:@"$1/%@", version]];
}

// Buy requests are spoofed unless they are updates and updates are off; with updates on, every
// appstored request is spoofed so the update check reports newer builds too. The original UA is
// remembered so a buy request can be re-decided once its body (download vs update) is attached.
static NSString *OSLiftUserAgentFor(NSMutableURLRequest *req, NSString *origUA) {
	req.oslift_originalUserAgent = origUA;
	if (!oslift_pref_enabled()) {
		return origUA;
	}
	BOOL buy = OSLiftIsBuyRequest(req);
	BOOL updates = oslift_pref_updates();
	if (!buy && !updates) {
		return origUA;
	}
	if (buy && !updates && OSLiftIsUpdate(req)) {
		OSLog(@"update request, not spoofing: %@%@", req.URL.host, req.URL.path);
		return origUA;
	}
	NSString *version = OSLiftVersion();
	NSString *ua = OSLiftSpoofedUA(origUA, version);
	if (![ua isEqualToString:origUA]) {
		OSLog(@"spoofed %@ %@%@ -> iOS/%@", buy ? @"buy" : @"request", req.URL.host,
		      req.URL.path, version);
	}
	return ua;
}

// HTTP header names are case-insensitive (RFC 9110, section 5.1), and so are NSURLRequest's own
// lookups. The class test is not decoration: a nil field answers NSOrderedSame to any compare.
static BOOL OSLiftIsUserAgent(id field) {
	return [field isKindOfClass:NSString.class] &&
	       [field caseInsensitiveCompare:@"User-Agent"] == NSOrderedSame;
}

%group appstored

%hook NSMutableURLRequest

%property (nonatomic, copy) NSString *oslift_originalUserAgent;

- (void)setValue:(NSString *)value forHTTPHeaderField:(NSString *)field {
	if (!gInternalSet && value && OSLiftIsUserAgent(field)) {
		value = OSLiftUserAgentFor(self, value);
	}
	%orig(value, field);
}

// Any spelling of the name counts, as in the setter above, and the value is read back from the
// request, which already resolves which of two spellings won.
- (void)setAllHTTPHeaderFields:(NSDictionary<NSString *, NSString *> *)fields {
	%orig;
	for (id field in fields) {
		if (OSLiftIsUserAgent(field)) {
			NSString *ua = [self valueForHTTPHeaderField:@"User-Agent"];
			if (ua) {
				gInternalSet = YES;
				[self setValue:OSLiftUserAgentFor(self, ua) forHTTPHeaderField:@"User-Agent"];
				gInternalSet = NO;
			}
			break;
		}
	}
}

- (void)setHTTPBody:(NSData *)body {
	%orig;
	NSString *orig = self.oslift_originalUserAgent;
	if (orig && OSLiftIsBuyRequest(self)) {
		gInternalSet = YES;
		[self setValue:OSLiftUserAgentFor(self, orig) forHTTPHeaderField:@"User-Agent"];
		gInternalSet = NO;
	}
}

%end

%end

%group installd

%hook MIBundle

- (BOOL)isApplicableToCurrentOSVersionWithError:(NSError **)error {
	BOOL ok = %orig;
	if (!ok) {
		OSLog(@"allowing %@ (MinimumOSVersion %@)", [self identifier], [self minimumOSVersion]);
		if (error) {
			*error = nil;
		}
		// This is the first moment a bundle that will need lifting is on disk under its final
		// path, so it is where the daemon is told to build its layer -- before a launch has to
		// wait for it. Only a post: _installd can neither write the cache nor reach the
		// trustcache, and the notification carries no identity because the daemon walks the
		// bundles itself.
		notify_post(OSLIFT_PREBUILD_NOTIFICATION);
	}
	return YES;
}

%end

%end

// An app can carry ExtensionKit extensions for extension points a newer iOS added. installd checks
// each one against this OS's extension cache and fails the whole install when the point is not
// there -- ChatGPT's FinanceKitBackgroundDeliveryExtension, for com.apple.financekit.background-
// delivery, failed preflight with MIInstallerErrorDomain 142 and took the app with it. Such an
// extension can never run here: nothing on this OS calls that extension point. So for an
// extension that itself asks for a newer OS, that one refusal is waived and the app installs; any
// other validation failure stands.
%group installdExtensions

%hook MIExtensionKitBundle

- (BOOL)validateBundleMetadataWithError:(NSError **)error {
	NSError *why = nil;
	// Hoisted out of the `if`: ~/theos's logos (304e079) rejects %orig with arguments inside a
	// condition ("Invalid argument structure in %orig"); the same call, the same meaning.
	BOOL valid = %orig(&why);
	if (valid) {
		return YES;
	}
	NSString *point = [self extensionPointIdentifier];
	NSString *minimum = [self minimumOSVersion];
	NSOperatingSystemVersion v = NSProcessInfo.processInfo.operatingSystemVersion;
	NSString *running = [NSString stringWithFormat:@"%ld.%ld.%ld", (long)v.majorVersion,
	                     (long)v.minorVersion, (long)v.patchVersion];
	BOOL newer = minimum.length && [minimum compare:running
	                                         options:NSNumericSearch] == NSOrderedDescending;
	// The refusal is MIInstallerErrorDomain 142, either the error itself or the one it wraps.
	NSError *inner = why.userInfo[NSUnderlyingErrorKey];
	BOOL is142 = ([why.domain isEqualToString:@"MIInstallerErrorDomain"] && why.code == 142) ||
	             ([inner.domain isEqualToString:@"MIInstallerErrorDomain"] && inner.code == 142);
	BOOL unknownPoint = is142 && point.length && [why.description containsString:point];
	if (newer && unknownPoint) {
		OSLog(@"allowing %@: its extension point %@ is not on this OS (extension needs %@)",
		      [self identifier], point, minimum);
		return YES;
	}
	OSLog(@"not waiving %@ (point %@, needs %@, newer %d): %@ %ld, inner %@ %ld", [self identifier],
	      point, minimum, newer, why.domain, (long)why.code, inner.domain, (long)inner.code);
	if (error) {
		*error = why;
	}
	return NO;
}

%end

%end

%ctor {
	NSString *proc = NSProcessInfo.processInfo.processName;
	if ([proc isEqualToString:@"appstored"]) {
		%init(appstored);
		OSLog(@"loaded in appstored (enabled=%d version=%@ updates=%d)", oslift_pref_enabled(),
		      OSLiftVersion(), oslift_pref_updates());
	} else if ([proc isEqualToString:@"installd"]) {
		if (%c(MIBundle)) {
			%init(installd);
			OSLog(@"loaded in installd");
		} else {
			OSLog(@"installd: MIBundle not found, version gate left untouched");
		}
		if (%c(MIExtensionKitBundle)) {
			%init(installdExtensions);
		}
	}
}

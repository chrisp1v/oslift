#import "OSLRootListController.h"

#import <Preferences/PSSpecifier.h>
#include <notify.h>
#include <sys/stat.h>
#include <sys/syslimits.h>

#import "OSLReports.h"
#include "OSLiftPrefs.h"
#import "PrivateAPI.h"
#include "oslift_layer.h"

// Our own specifier property: the bundle identifier a per-app button acts on.
static NSString *const OSLBundleIDKey = @"oslBundleID";

// One app with a directory under OSLIFT_CACHE.
@interface OSLApp : NSObject
@property (nonatomic, copy) NSString *bundleID;
@property (nonatomic, copy) NSString *name;
// nil when the app is no longer installed.
@property (nonatomic, copy) NSString *bundlePath;
@end

@implementation OSLApp
@end

// The apps oslift has built a layer for: the directories under OSLIFT_CACHE holding at least one
// layer directory. The generated stand-ins, the rebuilt shader libraries and the Metal toolchain's
// download share that parent and hold none, so they are not mistaken for an app.
static NSArray<OSLApp *> *OSLAppsWithLayers(void) {
	NSFileManager *fm = NSFileManager.defaultManager;
	NSMutableArray<OSLApp *> *apps = [NSMutableArray array];
	for (NSString *entry in [fm contentsOfDirectoryAtPath:@OSLIFT_CACHE error:nil]) {
		NSString *dir = [@OSLIFT_CACHE stringByAppendingPathComponent:entry];
		BOOL hasLayer = NO;
		for (NSString *sub in [fm contentsOfDirectoryAtPath:dir error:nil]) {
			if (oslift_is_layer_dir(sub.fileSystemRepresentation)) {
				hasLayer = YES;
				break;
			}
		}
		if (!hasLayer) {
			continue;
		}
		OSLApp *app = [OSLApp new];
		app.bundleID = entry;
		LSApplicationProxy *proxy =
		    [NSClassFromString(@"LSApplicationProxy") applicationProxyForIdentifier:entry];
		NSString *path = proxy.bundleURL.path;
		app.bundlePath = path && [fm fileExistsAtPath:path] ? path : nil;
		app.name = app.bundlePath && proxy.localizedName.length ? proxy.localizedName : entry;
		[apps addObject:app];
	}
	[apps sortUsingComparator:^NSComparisonResult(OSLApp *a, OSLApp *b) {
		return [a.name localizedStandardCompare:b.name];
	}];
	return apps;
}

// The footer under an app: its identifier, the state of the layer its next launch will use, and
// that layer's coverage. The layer is named the way the daemon names it, so this shows the one
// that will be loaded rather than whichever happens to be newest.
static NSString *OSLAppStatus(OSLApp *app) {
	NSMutableArray<NSString *> *lines = [NSMutableArray arrayWithObject:app.bundleID];
	char layer[PATH_MAX];
	struct stat st;
	if (!app.bundlePath) {
		[lines addObject:@"Not installed. Remove Layers deletes what was built for it."];
	} else if (!oslift_layer_path(app.bundlePath.fileSystemRepresentation, layer, sizeof(layer))) {
		[lines addObject:@"Its Info.plist or executable cannot be read, so it has no layer."];
	} else if (stat(layer, &st) != 0 || st.st_size == 0) {
		[lines addObject:@"No layer for this version of the app, iOS and oslift yet. One is "
		                 @"built at its next launch, or now with Rebuild Layer."];
	} else {
		NSDate *built = [NSDate dateWithTimeIntervalSince1970:st.st_mtimespec.tv_sec];
		NSString *when = [NSDateFormatter localizedStringFromDate:built
		                                                dateStyle:NSDateFormatterMediumStyle
		                                                timeStyle:NSDateFormatterShortStyle];
		[lines addObject:[NSString stringWithFormat:@"Layer built %@.", when]];
		NSString *report = [[@(layer) stringByDeletingLastPathComponent]
		    stringByAppendingPathComponent:@OSLIFT_COVERAGE_FILE];
		NSString *coverage = OSLCoverageLine(report);
		if (coverage) {
			[lines addObject:coverage];
		}
	}
	return [lines componentsJoinedByString:@"\n"];
}

@implementation OSLRootListController {
	BOOL _appeared;
}

- (NSArray *)specifiers {
	if (!_specifiers) {
		NSMutableArray *specifiers =
		    [[self loadSpecifiersFromPlistName:@"Root" target:self] mutableCopy];
		NSString *defaultVersion = (__bridge NSString *)OSLIFT_PREF_VERSION_DEFAULT;
		NSUInteger appsAt = specifiers.count;
		for (NSUInteger i = 0; i < specifiers.count; i++) {
			PSSpecifier *specifier = specifiers[i];
			if ([specifier.identifier isEqualToString:@"store"]) {
				[specifier setProperty:[NSString stringWithFormat:
				                                     @"The iOS version the App Store is told a "
				                                     @"download is for, so that it offers the "
				                                     @"newer build: up to three numbers separated "
				                                     @"by dots, %@ when empty. With the switch on, "
				                                     @"update checks claim it too, so updates "
				                                     @"that need a newer iOS are offered.",
				                                     defaultVersion]
				                forKey:PSFooterTextGroupKey];
			} else if ([[specifier propertyForKey:PSKeyNameKey]
			               isEqualToString:(__bridge NSString *)OSLIFT_PREF_VERSION]) {
				[specifier setProperty:defaultVersion forKey:PSPlaceholderKey];
			} else if ([specifier.identifier isEqualToString:@"diagnostics"]) {
				appsAt = i;
			}
		}
		NSArray *apps = [self appSpecifiers];
		[specifiers insertObjects:apps
		                atIndexes:[NSIndexSet indexSetWithIndexesInRange:NSMakeRange(appsAt,
		                                                                             apps.count)]];
		_specifiers = specifiers;
	}
	return _specifiers;
}

- (NSArray<PSSpecifier *> *)appSpecifiers {
	NSArray<OSLApp *> *apps = OSLAppsWithLayers();
	if (!apps.count) {
		PSSpecifier *group = [PSSpecifier groupSpecifierWithName:@"Apps"];
		[group setProperty:@"No app has a layer yet. One is built when an app that asks for a "
		                   @"newer iOS is installed, or when it is first opened."
		            forKey:PSFooterTextGroupKey];
		return @[ group ];
	}
	NSMutableArray<PSSpecifier *> *specifiers = [NSMutableArray array];
	for (OSLApp *app in apps) {
		PSSpecifier *group = [PSSpecifier groupSpecifierWithName:app.name];
		[group setProperty:OSLAppStatus(app) forKey:PSFooterTextGroupKey];
		[specifiers addObject:group];

		if (app.bundlePath) {
			PSSpecifier *toggle =
			    [PSSpecifier preferenceSpecifierNamed:@"Lift This App"
			                                   target:self
			                                      set:@selector(setPreferenceValue:specifier:)
			                                      get:@selector(readPreferenceValue:)
			                                   detail:Nil
			                                     cell:PSSwitchCell
			                                     edit:Nil];
			NSString *key = CFBridgingRelease(
			    oslift_pref_copy_app_key((__bridge CFStringRef)app.bundleID));
			[toggle setProperty:key forKey:PSKeyNameKey];
			[specifiers addObject:toggle];
		}

		PSSpecifier *rebuild =
		    [PSSpecifier preferenceSpecifierNamed:app.bundlePath ? @"Rebuild Layer" : @"Remove Layers"
		                                   target:self
		                                      set:NULL
		                                      get:NULL
		                                   detail:Nil
		                                     cell:PSButtonCell
		                                     edit:Nil];
		rebuild.buttonAction = @selector(rebuildLayer:);
		[rebuild setProperty:app.bundleID forKey:OSLBundleIDKey];
		[specifiers addObject:rebuild];
	}
	return specifiers;
}

// Every key goes through OSLiftPrefs.c, not through Preferences' own defaults handling, so the
// pane reads the same defaults the tweaks do and every write posts OSLIFT_PREFS_NOTIFICATION.
- (id)readPreferenceValue:(PSSpecifier *)specifier {
	NSString *key = [specifier propertyForKey:PSKeyNameKey];
	if (!key) {
		return [super readPreferenceValue:specifier];
	}
	return CFBridgingRelease(oslift_pref_copy((__bridge CFStringRef)key));
}

- (void)setPreferenceValue:(id)value specifier:(PSSpecifier *)specifier {
	NSString *key = [specifier propertyForKey:PSKeyNameKey];
	if (!key) {
		[super setPreferenceValue:value specifier:specifier];
		return;
	}
	if ([value isKindOfClass:NSString.class]) {
		value = [value stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceCharacterSet];
		// An emptied field means the default, which is what an absent key reads as.
		if (![value length]) {
			value = nil;
		}
	}
	oslift_pref_set((__bridge CFStringRef)key, (__bridge CFPropertyListRef)value);

	if (value && [key isEqualToString:(__bridge NSString *)OSLIFT_PREF_VERSION]) {
		// The reader decides what is a version, so ask it rather than restate its rule here.
		NSString *claimed = CFBridgingRelease(oslift_pref_copy_version());
		if (![claimed isEqualToString:value]) {
			[self showMessage:[NSString stringWithFormat:@"“%@” is not a version like %@, so the "
			                                             @"App Store is told %@.",
			                                             value,
			                                             (__bridge NSString *)
			                                                 OSLIFT_PREF_VERSION_DEFAULT,
			                                             claimed]
			            title:@"Not a Version"
			          dismiss:nil];
		}
	}
}

// The request carries the app as oslift_layer_key() in the notification's state, the only payload
// a notification has; the daemon matches it against the directories under OSLIFT_CACHE. The alert
// in between keeps a second request from overwriting the state before the daemon has read it.
- (void)rebuildLayer:(PSSpecifier *)specifier {
	NSString *bundleID = [specifier propertyForKey:OSLBundleIDKey];
	int token = NOTIFY_TOKEN_INVALID;
	if (!bundleID.length ||
	    notify_register_check(OSLIFT_REBUILD_NOTIFICATION, &token) != NOTIFY_STATUS_OK) {
		[self showMessage:@"Could not reach the daemon's notification, so nothing was asked."
		            title:@"Not Sent"
		          dismiss:nil];
		return;
	}
	uint32_t set = notify_set_state(token, oslift_layer_key(bundleID.UTF8String));
	uint32_t posted = set == NOTIFY_STATUS_OK ? notify_post(OSLIFT_REBUILD_NOTIFICATION) : set;
	notify_cancel(token);
	if (posted != NOTIFY_STATUS_OK) {
		[self showMessage:[NSString stringWithFormat:@"The notification failed with status %u, "
		                                             @"so nothing was asked.",
		                                             posted]
		            title:@"Not Sent"
		          dismiss:nil];
		return;
	}
	__weak OSLRootListController *weakSelf = self;
	[self showMessage:@"The daemon discards the layer and, if the app is still installed, builds "
	                  @"it again, which takes a few seconds. The daemon log says when it is done."
	            title:@"Requested"
	          dismiss:^{
		            [weakSelf reloadSpecifiers];
	            }];
}

- (void)showMessage:(NSString *)message title:(NSString *)title dismiss:(void (^)(void))dismiss {
	UIAlertController *alert =
	    [UIAlertController alertControllerWithTitle:title
	                                        message:message
	                                 preferredStyle:UIAlertControllerStyleAlert];
	[alert addAction:[UIAlertAction actionWithTitle:@"OK"
	                                          style:UIAlertActionStyleDefault
	                                        handler:^(__unused UIAlertAction *action) {
		                                        if (dismiss) {
			                                        dismiss();
		                                        }
	                                        }]];
	[self presentViewController:alert animated:YES completion:nil];
}

// The app list and its footers are read from disk, which the daemon changes while the pane is
// open, so coming back to the page from the log reads them again. reloadSpecifiers drops
// _specifiers and asks -specifiers afresh: read off the disassembly of
// -[PSListController reloadSpecifiers] in the 15.0 and 17.0 caches.
- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	if (_appeared) {
		[self reloadSpecifiers];
	}
	_appeared = YES;
}

@end

// Opens a URL on the device through LaunchServices.
//
// usage: runprobe.sh build/oslift_open 'goodnotes5://x-callback-url/notebook/new'
//
// It does not avoid the "Open in ...?" confirmation, whatever openSensitiveURL:withOptions:'s name
// suggests: SpringBoard still puts it in front of a person, so a script cannot get past it. To hand
// an app a document without asking, use oslift_launch --url; to drive the app's UI, use
// tools/opendoc.py through ios-mcp.
#import <Foundation/Foundation.h>

#include <dlfcn.h>
#include <stdio.h>

// openSensitiveURL:withOptions: is in all three caches oslift supports (15.0, 16.5 and 17.0,
// class-dumped), so it is called without asking first.
@interface LSApplicationWorkspace : NSObject
+ (instancetype)defaultWorkspace;
- (BOOL)openSensitiveURL:(NSURL *)url withOptions:(NSDictionary *)options;
@end

int main(int argc, char **argv) {
	if (argc < 2) {
		fprintf(stderr, "usage: oslift_open <url>\n");
		return 2;
	}
	@autoreleasepool {
		dlopen("/System/Library/Frameworks/MobileCoreServices.framework/MobileCoreServices",
		       RTLD_NOW);
		NSURL *url = [NSURL URLWithString:@(argv[1])];
		if (!url) {
			fprintf(stderr, "not a URL: %s\n", argv[1]);
			return 2;
		}
		Class cls = NSClassFromString(@"LSApplicationWorkspace");
		if (!cls) {
			fprintf(stderr, "LSApplicationWorkspace unavailable\n");
			return 1;
		}
		BOOL opened = [[cls defaultWorkspace] openSensitiveURL:url withOptions:nil];
		printf("%s\n", opened ? "opened" : "refused");
		return opened ? 0 : 1;
	}
}

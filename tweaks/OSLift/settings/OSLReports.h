// What the Settings pane reads off disk, kept apart from the UI so it can be checked on a Mac.
#import <Foundation/Foundation.h>

// "N of M missing symbols answered, H hazards." from the coverage report at `path`, or nil when
// there is none or its first line is not the summary mklayer writes.
NSString *OSLCoverageLine(NSString *path);

// The last `maxBytes` of the file at `path`, starting at a line boundary, or a sentence saying why
// there is nothing to show.
NSString *OSLLogTail(const char *path, NSUInteger maxBytes);

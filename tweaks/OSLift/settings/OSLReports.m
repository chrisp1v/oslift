#import "OSLReports.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

// The outcomes in a coverage report that answer a symbol rather than stand in for it with a
// fallback: tools/coverage.py's ANSWERS and default:<type>, the same set the coverage gate counts,
// so the pane and the gate agree on what a layer answers. An outcome mklayer adds belongs in both;
// a typed default's word -- default:metadata, a value the pack builds from the type's metadata,
// the latest -- is counted by its prefix.
static BOOL OSLOutcomeAnswers(NSString *outcome) {
	static NSSet<NSString *> *answered;
	static dispatch_once_t once;
	dispatch_once(&once, ^{
		answered = [NSSet setWithArray:@[
			@"pack", @"os-moved", @"alias", @"shuffle", @"rotate", @"standin", @"protocol",
			@"opaque-self", @"opaque-concrete", @"opaque-donor", @"conformance", @"equivalent",
			@"memberwise", @"drop-optional", @"drop-parameter", @"insert-parameter",
			@"register-form"
		]];
	});
	return [answered containsObject:outcome] || [outcome hasPrefix:@"default:"];
}

// The report's first line is its summary on its own, the opening of the report's object:
//
//     {"summary": {"symbols": 508, "hazards": 3, "pack": 363, ...},
//
// so the line is closed and parsed rather than the whole report read. A layer built before
// reports existed has none, which is nil here and no line in the pane.
NSString *OSLCoverageLine(NSString *path) {
	FILE *f = fopen(path.fileSystemRepresentation, "r");
	if (!f) {
		return nil;
	}
	char buf[2048];
	BOOL got = fgets(buf, sizeof(buf), f) != NULL;
	fclose(f);
	NSString *line = got ? @(buf) : nil;
	line = [line stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
	if ([line hasSuffix:@","]) {
		line = [line substringToIndex:line.length - 1];
	}
	NSData *json = [[line stringByAppendingString:@"}"] dataUsingEncoding:NSUTF8StringEncoding];
	id report = json ? [NSJSONSerialization JSONObjectWithData:json options:0 error:nil] : nil;
	NSDictionary *summary = [report isKindOfClass:NSDictionary.class] ? report[@"summary"] : nil;
	if (![summary isKindOfClass:NSDictionary.class] ||
	    ![summary[@"symbols"] isKindOfClass:NSNumber.class]) {
		return nil;
	}
	NSUInteger total = [summary[@"symbols"] unsignedIntegerValue];
	NSUInteger hazards = [summary[@"hazards"] isKindOfClass:NSNumber.class]
	                         ? [summary[@"hazards"] unsignedIntegerValue]
	                         : 0;
	if (total == 0) {
		return @"Nothing it imports is missing from this iOS.";
	}
	NSUInteger answered = 0;
	for (NSString *outcome in summary) {
		if (OSLOutcomeAnswers(outcome) && [summary[outcome] isKindOfClass:NSNumber.class]) {
			answered += [summary[outcome] unsignedIntegerValue];
		}
	}
	return [NSString stringWithFormat:@"%lu of %lu missing symbols answered, %lu hazard%@.",
	                                  (unsigned long)answered, (unsigned long)total,
	                                  (unsigned long)hazards, hazards == 1 ? @"" : @"s"];
}

NSString *OSLLogTail(const char *path, NSUInteger maxBytes) {
	int fd = open(path, O_RDONLY);
	if (fd < 0) {
		return [NSString stringWithFormat:@"%s cannot be opened: %s.", path, strerror(errno)];
	}
	struct stat st;
	if (fstat(fd, &st) != 0) {
		int error = errno;
		close(fd);
		return [NSString stringWithFormat:@"%s cannot be read: %s.", path, strerror(error)];
	}
	// One byte before the cut as well, so a cut that lands on a line boundary is seen as one.
	off_t offset = st.st_size > (off_t)maxBytes ? st.st_size - (off_t)maxBytes - 1 : 0;
	NSMutableData *data = [NSMutableData dataWithLength:(NSUInteger)(st.st_size - offset)];
	ssize_t n = pread(fd, data.mutableBytes, data.length, offset);
	int error = errno;
	close(fd);
	if (n < 0) {
		return [NSString stringWithFormat:@"%s cannot be read: %s.", path, strerror(error)];
	}
	data.length = (NSUInteger)n;
	if (offset > 0) {
		// Start at the first whole line after the cut.
		const char *bytes = data.bytes;
		const char *newline = memchr(bytes, '\n', data.length);
		NSUInteger skip = newline ? (NSUInteger)(newline - bytes) + 1 : 0;
		[data replaceBytesInRange:NSMakeRange(0, skip) withBytes:NULL length:0];
	}
	if (!data.length) {
		return [NSString stringWithFormat:@"%s is empty.", path];
	}
	// The daemon's log is its own ASCII plus paths, which are UTF-8. Latin-1 decodes any byte, so
	// a stray one costs a wrong character rather than the whole page.
	return [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding]
	           ?: [[NSString alloc] initWithData:data encoding:NSISOLatin1StringEncoding];
}

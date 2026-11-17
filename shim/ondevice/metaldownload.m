// oslift_metal_download, from metaltoolchain.h. Objective-C only because NSURLSession is the
// HTTPS client iOS has; everything around it is C.
//
// The file is appended to as it arrives and the request asks for the rest of it by Range, so a
// download cut off -- by the network, by a reboot, by the daemon being restarted -- resumes where
// it stopped. What counts in the end is the SHA-256, checked against the catalog's.
#import <Foundation/Foundation.h>

#include "metaltoolchain.h"

#include <CommonCrypto/CommonDigest.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

// The longest a connection may go without delivering a byte before it counts as dropped.
#define IDLE_TIMEOUT_S 60
// Attempts in one run, each resuming from where the last stopped. A run that makes no progress at
// all stops at the first failure instead.
#define ATTEMPTS 8

@interface OSLMetalDownload : NSObject <NSURLSessionDataDelegate>
@property (nonatomic) int fd;
@property (nonatomic) uint64_t have;
// The errno of the write that failed, kept here because the one the caller would read is long
// gone by then; 0 while writing works.
@property (nonatomic) int writeError;
@property (nonatomic) NSInteger status;
@property (nonatomic, strong) NSError *error;
@property (nonatomic, strong) dispatch_semaphore_t finished;
@end

@implementation OSLMetalDownload

- (void)URLSession:(NSURLSession *)session
              dataTask:(NSURLSessionDataTask *)task
    didReceiveResponse:(NSURLResponse *)response
     completionHandler:(void (^)(NSURLSessionResponseDisposition))completionHandler {
	NSInteger status = [response isKindOfClass:[NSHTTPURLResponse class]]
	                       ? [(NSHTTPURLResponse *)response statusCode]
	                       : 0;
	self.status = status;
	if (status == 200 && self.have) {
		// The server sent the whole file rather than the range asked for: start it over.
		if (ftruncate(self.fd, 0) || lseek(self.fd, 0, SEEK_SET) < 0) {
			self.writeError = errno;
			completionHandler(NSURLSessionResponseCancel);
			return;
		}
		self.have = 0;
	}
	completionHandler(status == 200 || status == 206 ? NSURLSessionResponseAllow
	                                                 : NSURLSessionResponseCancel);
}

- (void)URLSession:(NSURLSession *)session
          dataTask:(NSURLSessionDataTask *)task
    didReceiveData:(NSData *)data {
	if (self.writeError) {
		return;
	}
	[data enumerateByteRangesUsingBlock:^(const void *bytes, NSRange range, BOOL *stop) {
		const uint8_t *p = bytes;
		size_t left = range.length;
		while (left) {
			ssize_t w = write(self.fd, p, left);
			if (w < 0 && errno == EINTR) {
				continue;
			}
			if (w <= 0) {
				// A write that took nothing and said nothing is an I/O failure all the same.
				self.writeError = w < 0 ? errno : EIO;
				*stop = YES;
				return;
			}
			p += w;
			left -= (size_t)w;
		}
		self.have += range.length;
	}];
	if (self.writeError) {
		[task cancel];
	}
}

- (void)URLSession:(NSURLSession *)session
                    task:(NSURLSessionTask *)task
    didCompleteWithError:(NSError *)error {
	self.error = error;
	dispatch_semaphore_signal(self.finished);
}

@end

static bool sha256_matches(const char *path, const char *want, char *why, size_t cap) {
	int fd = open(path, O_RDONLY);
	if (fd < 0) {
		snprintf(why, cap, "cannot read %s back: %s", path, strerror(errno));
		return false;
	}
	CC_SHA256_CTX ctx;
	CC_SHA256_Init(&ctx);
	static uint8_t piece[1 << 20];
	ssize_t n;
	while ((n = read(fd, piece, sizeof piece)) > 0) {
		CC_SHA256_Update(&ctx, piece, (CC_LONG)n);
	}
	close(fd);
	if (n < 0) {
		snprintf(why, cap, "cannot read %s back: %s", path, strerror(errno));
		return false;
	}
	unsigned char digest[CC_SHA256_DIGEST_LENGTH];
	CC_SHA256_Final(digest, &ctx);
	char hex[CC_SHA256_DIGEST_LENGTH * 2 + 1];
	for (size_t i = 0; i < sizeof digest; i++) {
		snprintf(hex + i * 2, 3, "%02x", digest[i]);
	}
	if (strcmp(hex, want)) {
		snprintf(why, cap, "the download's SHA-256 is %s, not %s", hex, want);
		return false;
	}
	return true;
}

bool oslift_metal_download(const struct oslift_metal_asset *asset, const char *path,
                           bool allow_metered, char *why, size_t cap) {
	@autoreleasepool {
		why[0] = 0;
		NSURL *url = [NSURL URLWithString:@(asset->url)];
		if (!url) {
			snprintf(why, cap, "the catalog's URL is not one: %s", asset->url);
			return false;
		}
		int fd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0644);
		if (fd < 0) {
			snprintf(why, cap, "cannot write %s: %s", path, strerror(errno));
			return false;
		}
		// What is already there is where the download resumes, so an unreadable size is a stop
		// rather than an offset made up.
		struct stat st;
		if (fstat(fd, &st)) {
			snprintf(why, cap, "cannot read %s: %s", path, strerror(errno));
			close(fd);
			return false;
		}
		uint64_t have = (uint64_t)st.st_size;
		if (have > asset->size) {
			// Longer than the asset can be: whatever this is, it is not a partial download of it.
			if (ftruncate(fd, 0)) {
				snprintf(why, cap, "cannot truncate %s: %s", path, strerror(errno));
				close(fd);
				return false;
			}
			have = 0;
		}

		NSURLSessionConfiguration *config =
		    [NSURLSessionConfiguration ephemeralSessionConfiguration];
		config.allowsCellularAccess = allow_metered;
		config.allowsExpensiveNetworkAccess = allow_metered;
		config.allowsConstrainedNetworkAccess = allow_metered;
		config.timeoutIntervalForRequest = IDLE_TIMEOUT_S;
		config.requestCachePolicy = NSURLRequestReloadIgnoringLocalCacheData;
		OSLMetalDownload *d = [OSLMetalDownload new];
		d.fd = fd;
		NSURLSession *session = [NSURLSession sessionWithConfiguration:config
		                                                      delegate:d
		                                                 delegateQueue:nil];
		bool ok = false;
		for (int attempt = 0; attempt < ATTEMPTS && have < asset->size; attempt++) {
			NSMutableURLRequest *request = [NSMutableURLRequest requestWithURL:url];
			if (have) {
				[request setValue:[NSString stringWithFormat:@"bytes=%llu-", have]
				    forHTTPHeaderField:@"Range"];
			}
			d.have = have;
			d.error = nil;
			d.status = 0;
			d.finished = dispatch_semaphore_create(0);
			uint64_t before = have;
			[[session dataTaskWithRequest:request] resume];
			dispatch_semaphore_wait(d.finished, DISPATCH_TIME_FOREVER);
			have = d.have;
			if (d.writeError) {
				snprintf(why, cap, "cannot write %s: %s", path, strerror(d.writeError));
				break;
			}
			if (d.status && d.status != 200 && d.status != 206) {
				snprintf(why, cap, "HTTP %ld from %s", (long)d.status, asset->url);
				break;
			}
			if (d.error && have == before) {
				// The session refuses cellular, expensive and constrained networks, and says so
				// as "The Internet connection appears to be offline" -- which it is not, on a
				// Personal Hotspot, where curl reached the CDN fine. The reason the system gives is
				// what is worth logging.
				NSNumber *reason = d.error.userInfo[NSURLErrorNetworkUnavailableReasonKey];
				if (reason) {
					snprintf(why, cap, "the only network is %s, and %llu MB waits for one that is "
					                   "not metered (or osliftmetal fetch --allow-metered)",
					         reason.integerValue == NSURLErrorNetworkUnavailableReasonCellular
					             ? "cellular"
					             : reason.integerValue ==
					                       NSURLErrorNetworkUnavailableReasonConstrained
					                   ? "in Low Data Mode"
					                   : "metered (a Personal Hotspot, or marked expensive)",
					         (unsigned long long)(asset->size >> 20));
				} else {
					snprintf(why, cap, "%s",
					         d.error.localizedDescription.UTF8String ?: "no error text");
				}
				break;
			}
			if (d.error) {
				fprintf(stderr, "fetch: connection dropped at %llu of %llu MB, resuming\n",
				        (unsigned long long)(have >> 20), (unsigned long long)(asset->size >> 20));
			}
		}
		[session finishTasksAndInvalidate];
		if (close(fd) && have == asset->size) {
			snprintf(why, cap, "cannot write %s: %s", path, strerror(errno));
		} else if (have == asset->size) {
			ok = sha256_matches(path, asset->sha256, why, cap);
			if (!ok) {
				// A complete file with the wrong hash cannot be resumed into the right one.
				unlink(path);
			}
		} else if (!why[0]) {
			snprintf(why, cap, "stopped at %llu of %llu bytes", (unsigned long long)have,
			         (unsigned long long)asset->size);
		}
		return ok;
	}
}

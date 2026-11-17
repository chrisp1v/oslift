// Shaders compiled for a newer Metal than this OS speaks.
//
// A .metallib records a deployment target and a language version once per function, in a VERS
// field whose 8-byte payload is four uint16, and the AIR module behind them carries its own
// version in its LLVM triple. iOS 17 refuses a newer function at pipeline creation -- not at
// library creation, which succeeds -- so the substitution has to happen before Metal parses the
// buffer, which means intercepting every way a library can be made.
//
// Relabelling those three fields is not enough: v27 AIR is a different bitcode, and the loader
// still answers "image not loaded". The daemon's osliftmetal rebuilds each library properly with
// air-opt --air-downgrade, on the device, and this serves the result. The clamp is kept as the
// fallback for a library nothing was prepared for, where passing the version gate is still better
// than failing it.
//
// What "newer" means is this OS's row of metal_limits.h, chosen at runtime, so the same shim is
// right on every OS the table has a row for.
//
// Compiled without ARC, like the rest of the shim: the hooks below answer for new-family
// selectors and pass the +1 library through untouched, which is only correct while nothing
// rewrites ownership around them. Logos with the internal generator, which hooks through the ObjC
// runtime alone: the shim is injected into every lifted app and must not make Substrate a
// load-time dependency.
%config(generator=internal)

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>

#include <dispatch/dispatch.h>
#include <fcntl.h>
#include <limits.h>
#include <objc/runtime.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "metal_prepared.h"
#include "oslift_shim.h"

// The driver's device class, which does not exist until Metal loads its driver bundle; install()
// names it once the first device has been made.
@interface MetalDevice : NSObject <MTLDevice>
@end

// This OS's row, or NULL on one older than the table, where nothing here changes anything. Its
// numbers are the ones AGXMetalA13 quotes back when it refuses a function on 17.0:
// "incompatible with this OS (0x00020006)", AIR 2.6.
static const struct oslift_metal_limits *running_limits(void) {
	static const struct oslift_metal_limits *row;
	static dispatch_once_t once;
	dispatch_once(&once, ^{
		NSOperatingSystemVersion v = [[NSProcessInfo processInfo] operatingSystemVersion];
		row = oslift_metal_limits_for((unsigned)v.majorVersion, (unsigned)v.minorVersion);
	});
	return row;
}

// A version pair lowered to the ceiling when it is newer, compared as a whole version: Metal 4.0
// on an OS whose newest language is 3.1 becomes 3.1, not 4.1.
static int clamp_pair(uint8_t *buf, uint16_t max_major, uint16_t max_minor) {
	uint16_t pair[2];
	memcpy(pair, buf, sizeof pair);
	if (!oslift_metal_pair_above(pair[0], pair[1], max_major, max_minor)) {
		return 0;
	}
	pair[0] = max_major;
	pair[1] = max_minor;
	memcpy(buf, pair, sizeof pair);
	return 1;
}

// The VERS payload is deployment target major/minor, then language major/minor. Clamping one pair
// leaves the other to refuse the function on its own, so both are needed.
static int clamp_versions(uint8_t *buf, size_t len, const struct oslift_metal_limits *row) {
	int n = 0;
	for (size_t i = 0; i + 14 <= len; i++) {
		uint16_t v[4];
		if (!oslift_metallib_vers_at(buf, len, i, row, v)) {
			continue;
		}
		int changed = clamp_pair(buf + i + 6, row->target_major, row->target_minor);
		changed |= clamp_pair(buf + i + 10, row->language_major, row->language_minor);
		n += changed;
	}
	return n;
}

static size_t digits(const uint8_t *p, const uint8_t *end, unsigned *value) {
	size_t n = 0;
	*value = 0;
	while (p + n < end && p[n] >= '0' && p[n] <= '9' && n < 2) {
		*value = *value * 10 + (unsigned)(p[n] - '0');
		n++;
	}
	return n;
}

// The string table is length-prefixed, not NUL-terminated: one triple runs straight into
// "air.static_init". So the triple is read field by field --
// air64_v<AIR>-apple-ios<major>.<minor>.0, which is the only shape the compiler was measured
// writing -- rather than to a NUL, which misses exactly the module-level ones.
//
// Only lowered, and only in place. A library built for an older OS needs nothing, and raising its
// triple would claim an AIR version its bitcode is not. A triple of another width cannot be
// replaced without moving the rest of the table, so it is left as it is.
static int clamp_triples(uint8_t *buf, size_t len, const struct oslift_metal_limits *row) {
	static const char prefix[] = "air64_v";
	static const char middle[] = "-apple-ios";
	const size_t want = strlen(row->triple);
	const unsigned air_max = row->target_major * 10u + row->target_minor;
	const uint8_t *end = buf + len;
	int n = 0;
	for (size_t i = 0; i + want <= len; i++) {
		if (memcmp(buf + i, prefix, sizeof prefix - 1) != 0) {
			continue;
		}
		const uint8_t *p = buf + i + sizeof prefix - 1;
		unsigned air, major, minor, patch;
		size_t k = digits(p, end, &air);
		if (k != 2 || p + k + sizeof middle - 1 > end ||
		    memcmp(p + k, middle, sizeof middle - 1) != 0) {
			continue;
		}
		p += k + sizeof middle - 1;
		if (!(k = digits(p, end, &major)) || p + k >= end || p[k] != '.') {
			continue;
		}
		p += k + 1;
		if (!(k = digits(p, end, &minor)) || p + k >= end || p[k] != '.') {
			continue;
		}
		p += k + 1;
		if (digits(p, end, &patch) < 1) {
			continue;
		}
		p += 1;
		size_t have = (size_t)(p - (buf + i));
		bool newer = air > air_max ||
		             oslift_metal_pair_above((uint16_t)major, (uint16_t)minor, row->os_major,
		                                     row->os_minor);
		if (newer && have == want && memcmp(buf + i, row->triple, want) != 0) {
			memcpy(buf + i, row->triple, want);
			n++;
		}
		i += have - 1;
	}
	return n;
}

// The header names a container format at 8 and the OS the library was built for at 12 and 14. The
// OS is one version, so it is compared as one: comparing the halves apart would turn a 16.5 header
// into 16.0 on a 17.0 device.
static int clamp_header(uint8_t *buf, size_t len, const struct oslift_metal_limits *row) {
	if (len < 16 || memcmp(buf, "MTLB", 4) != 0) {
		return 0;
	}
	int n = 0;
	uint16_t container;
	memcpy(&container, buf + 8, 2);
	if (container > row->container) {
		memcpy(buf + 8, &row->container, 2);
		n++;
	}
	uint16_t built_for[2];
	memcpy(built_for, buf + 12, sizeof built_for);
	if (oslift_metal_pair_above(built_for[0], built_for[1], row->os_major, row->os_minor)) {
		uint16_t os[2] = {row->os_major, row->os_minor};
		memcpy(buf + 12, os, sizeof os);
		n++;
	}
	return n;
}

// Everything the clamp lowers, every part of it run: stopping at the first part that changed
// something would leave a library whose functions were clamped with its newer triples. Zero means
// the library was already loadable and the original call stands.
struct clamped {
	int header, functions, triples;
};

static bool clamp_all(uint8_t *buf, size_t len, const struct oslift_metal_limits *row,
                      struct clamped *out) {
	out->header = clamp_header(buf, len, row);
	out->functions = clamp_versions(buf, len, row);
	out->triples = clamp_triples(buf, len, row);
	return out->header || out->functions || out->triples;
}

// The whole file, in memory: Metal keeps the dispatch_data it is handed, and the clamp writes into
// it. NULL if it cannot be read or is empty.
static uint8_t *copy_file(const char *path, size_t *len_out) {
	int fd = open(path, O_RDONLY);
	if (fd < 0) {
		return NULL;
	}
	struct stat st;
	uint8_t *copy = NULL;
	if (fstat(fd, &st) == 0 && st.st_size > 0) {
		size_t len = (size_t)st.st_size;
		void *map = mmap(NULL, len, PROT_READ, MAP_PRIVATE, fd, 0);
		if (map != MAP_FAILED) {
			copy = malloc(len);
			if (copy) {
				memcpy(copy, map, len);
				*len_out = len;
			}
			munmap(map, len);
		}
	}
	close(fd);
	return copy;
}

// The library osliftmetal rebuilt from these bytes, if it has. Only looked for when the bytes are
// too new, which keeps the hash off every library that never needed one.
static dispatch_data_t prepared_for(const uint8_t *buf, size_t len,
                                    const struct oslift_metal_limits *row) {
	char path[PATH_MAX];
	if (!oslift_metallib_too_new(buf, len, row) ||
	    !oslift_metallib_prepared_path(buf, len, row, path, sizeof path)) {
		return NULL;
	}
	size_t n = 0;
	uint8_t *copy = copy_file(path, &n);
	return copy ? dispatch_data_create(copy, n, NULL, DISPATCH_DATA_DESTRUCTOR_FREE) : NULL;
}

// Set while a library built here is on its way to the original newLibraryWithData:error:, which
// the hook on it then passes straight through: a rebuilt library is served exactly as it was made.
static __thread BOOL serving;

// +1, as the newLibrary methods it answers for are; nil when the original call should stand.
static NS_RETURNS_RETAINED id<MTLLibrary> new_library_from_path(MetalDevice *device,
                                                                const char *path,
                                                                NSError **error) {
	const struct oslift_metal_limits *row = running_limits();
	if (!path || !row) {
		return nil;
	}
	size_t len = 0;
	uint8_t *copy = copy_file(path, &len);
	if (!copy) {
		return nil;
	}
	dispatch_data_t data = prepared_for(copy, len, row);
	if (data) {
		fprintf(stderr, "[oslift] %s: served the rebuilt library\n", path);
		free(copy);
	} else {
		struct clamped c;
		if (!clamp_all(copy, len, row, &c)) {
			free(copy);
			return nil;
		}
		fprintf(stderr,
		        "[oslift] %s: no rebuilt library, clamped %d header field(s), %d function(s) and"
		        " %d triple(s) instead\n",
		        path, c.header, c.functions, c.triples);
		data = dispatch_data_create(copy, len, NULL, DISPATCH_DATA_DESTRUCTOR_FREE);
	}
	serving = YES;
	id<MTLLibrary> lib = [device newLibraryWithData:data error:error];
	serving = NO;
	dispatch_release(data);
	return lib;
}

static NS_RETURNS_RETAINED id<MTLLibrary> new_default_library(MetalDevice *device,
                                                              NSBundle *bundle,
                                                              NSError **error) {
	NSURL *url = [bundle URLForResource:@"default" withExtension:@"metallib"];
	return url ? new_library_from_path(device, url.path.UTF8String, error) : nil;
}

%group MetalLibrary

%hook MetalDevice

- (id<MTLLibrary>)newLibraryWithURL:(NSURL *)url error:(NSError **)error {
	return new_library_from_path(self, url.path.UTF8String, error) ?: %orig;
}

- (id<MTLLibrary>)newLibraryWithFile:(NSString *)path error:(NSError **)error {
	return new_library_from_path(self, path.UTF8String, error) ?: %orig;
}

// The rebuilt library is keyed on the bytes, so one an app reads into memory itself is found here
// as well as one it loads by path.
- (id<MTLLibrary>)newLibraryWithData:(dispatch_data_t)data error:(NSError **)error {
	const struct oslift_metal_limits *row = running_limits();
	if (serving || !row) {
		return %orig;
	}
	const void *bytes = NULL;
	size_t len = 0;
	dispatch_data_t flat = dispatch_data_create_map(data, &bytes, &len);
	dispatch_data_t replaced = NULL;
	if (bytes) {
		replaced = prepared_for(bytes, len, row);
		if (replaced) {
			fprintf(stderr, "[oslift] a library made from data: served the rebuilt library\n");
		} else {
			uint8_t *copy = malloc(len);
			struct clamped c;
			if (copy) {
				memcpy(copy, bytes, len);
				if (clamp_all(copy, len, row, &c)) {
					replaced = dispatch_data_create(copy, len, NULL, DISPATCH_DATA_DESTRUCTOR_FREE);
				} else {
					free(copy);
				}
			}
		}
	}
	dispatch_release(flat);
	if (!replaced) {
		return %orig;
	}
	id<MTLLibrary> lib = %orig(replaced, error);
	dispatch_release(replaced);
	return lib;
}

- (id<MTLLibrary>)newDefaultLibraryWithBundle:(NSBundle *)bundle error:(NSError **)error {
	return new_default_library(self, bundle, error) ?: %orig;
}

- (id<MTLLibrary>)newDefaultLibrary {
	return new_default_library(self, NSBundle.mainBundle, NULL) ?: %orig;
}

%end

%end

// The concrete MTLDevice class lives in a driver bundle that loads on demand, so this cannot run
// from a constructor: the class does not exist yet. Interposing the one call that produces a
// device makes the first device the trigger. Through dyld's __interpose rather than %hookf, which
// the internal generator does not have.
//
// Once, and atomically: two threads making their first device at the same moment would otherwise
// both run %init, and the second would record the first's replacement as the original, so every
// %orig would call itself.
static void install(id<MTLDevice> device) {
	if (!device) {
		return;
	}
	static dispatch_once_t once;
	__block BOOL first = NO;
	dispatch_once(&once, ^{
		first = YES;
		Class cls = object_getClass(device);
		%init(MetalLibrary, MetalDevice = cls);
		const struct oslift_metal_limits *row = running_limits();
		if (row) {
			fprintf(stderr,
			        "[oslift] Metal library substitution installed on %s, for AIR %u.%u and"
			        " language %u.%u\n",
			        class_getName(cls), row->target_major, row->target_minor, row->language_major,
			        row->language_minor);
		} else {
			fprintf(stderr,
			        "[oslift] Metal library substitution installed on %s, but this OS is older"
			        " than every row of metal_limits.h and nothing will be changed\n",
			        class_getName(cls));
		}
	});
	// After the once rather than inside it: the probe builds every pipeline it is pointed at, and
	// any other thread asking for its first device would wait on the once for all of it.
	const char *probe = getenv("OSLIFT_METAL_PROBE");
	if (first && probe) {
		oslift_metal_probe(device, probe);
	}
}

// +1, as MTLCreateSystemDefaultDevice is.
static NS_RETURNS_RETAINED id<MTLDevice> oslift_MTLCreateSystemDefaultDevice(void) {
	id<MTLDevice> device = MTLCreateSystemDefaultDevice();
	install(device);
	return device;
}

__attribute__((used, section("__DATA,__interpose"))) static const void *const
    oslift_interpose_mtl_device[2] = {(const void *)&oslift_MTLCreateSystemDefaultDevice,
                                      (const void *)&MTLCreateSystemDefaultDevice};

// Shader libraries rebuilt for the running OS: which ones need it, and where the rebuilt one is.
//
// Two sides read this. osliftmetal writes a rebuilt library into OSLIFT_METALLIBS; the shim, inside
// the app, serves it in place of the original. Header-only so that the shim carries the two
// questions and nothing of the rebuild, which spawns the Metal toolchain and has no business in
// every lifted app.
//
// A rebuilt library is named after what it was built from, not after where the original sits.
// Keyed on the path inside the bundle, two apps with a default.metallib at their root would be
// served each other's, and an app update that changed a library would be served the old one.
// Keyed on the bytes, neither can happen, and a library an app reads into memory and hands to
// newLibraryWithData: is found by the same name as one it loads by path.
#ifndef OSLIFT_METAL_PREPARED_H
#define OSLIFT_METAL_PREPARED_H

#include <CommonCrypto/CommonDigest.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "metal_limits.h"
#include "oslift_layer.h"

// Part of every name. Raised when the rebuild starts writing different bytes for the same input,
// so a library an older osliftmetal prepared is rebuilt rather than served as current.
#define OSLIFT_METALLIB_RECIPE 1u

// 128 bits of SHA-256 as hex, ".metallib" and the terminator.
#define OSLIFT_METALLIB_NAME_MAX (32 + 9 + 1)

// The VERS tag at `i`, if it is one: its payload is four uint16, the deployment target's major and
// minor and then the language's. The tag is found by scanning, and four bytes of bitcode can spell
// it, so it counts only with an 8-byte payload whose target major is the one this row speaks --
// the filter tools/metaldowngrade.py applies as `target[0] == MAX_TARGET[0]`.
static inline bool oslift_metallib_vers_at(const uint8_t *buf, size_t len, size_t i,
                                           const struct oslift_metal_limits *row,
                                           uint16_t out[4]) {
	if (i + 6 + 8 > len || memcmp(buf + i, "VERS", 4) != 0) {
		return false;
	}
	uint16_t size;
	memcpy(&size, buf + i + 4, 2);
	if (size != 8) {
		return false;
	}
	memcpy(out, buf + i + 6, 8);
	return out[0] == row->target_major;
}

static inline bool oslift_metal_pair_above(uint16_t major, uint16_t minor, uint16_t max_major,
                                           uint16_t max_minor) {
	return major > max_major || (major == max_major && minor > max_minor);
}

// True when any function records a deployment target or a language newer than `row`'s. The
// language is compared as a whole version: metaldowngrade.py compares it only within the same
// major, which lets a Metal 4.0 library through as loadable on an OS whose newest is 3.1.
static inline bool oslift_metallib_too_new(const uint8_t *buf, size_t len,
                                           const struct oslift_metal_limits *row) {
	for (size_t i = 0; i + 14 <= len; i++) {
		uint16_t v[4];
		if (!oslift_metallib_vers_at(buf, len, i, row, v)) {
			continue;
		}
		if (oslift_metal_pair_above(v[0], v[1], row->target_major, row->target_minor) ||
		    oslift_metal_pair_above(v[2], v[3], row->language_major, row->language_minor)) {
			return true;
		}
	}
	return false;
}

// The name a rebuild of `buf` for `row` is kept under. The row's versions are part of it because
// they are what the rebuild aims at: an OS update that moves to another row needs its own build,
// while two OS versions that share a row share one.
static inline void oslift_metallib_prepared_name(const uint8_t *buf, size_t len,
                                                 const struct oslift_metal_limits *row,
                                                 char name[OSLIFT_METALLIB_NAME_MAX]) {
	uint32_t salt[3] = {OSLIFT_METALLIB_RECIPE,
	                    (uint32_t)row->target_major << 16 | row->target_minor,
	                    (uint32_t)row->language_major << 16 | row->language_minor};
	CC_SHA256_CTX ctx;
	CC_SHA256_Init(&ctx);
	CC_SHA256_Update(&ctx, salt, sizeof salt);
	// CC_LONG is 32 bits, and a library can in principle be larger than that.
	for (size_t at = 0; at < len;) {
		size_t n = len - at > 0x40000000u ? 0x40000000u : len - at;
		CC_SHA256_Update(&ctx, buf + at, (CC_LONG)n);
		at += n;
	}
	unsigned char digest[CC_SHA256_DIGEST_LENGTH];
	CC_SHA256_Final(digest, &ctx);
	static const char hex[] = "0123456789abcdef";
	for (size_t i = 0; i < 16; i++) {
		name[i * 2] = hex[digest[i] >> 4];
		name[i * 2 + 1] = hex[digest[i] & 0xf];
	}
	memcpy(name + 32, ".metallib", 10);
}

// Where the shim looks for the rebuild of `buf`.
static inline bool oslift_metallib_prepared_path(const uint8_t *buf, size_t len,
                                                 const struct oslift_metal_limits *row, char *out,
                                                 size_t cap) {
	char name[OSLIFT_METALLIB_NAME_MAX];
	oslift_metallib_prepared_name(buf, len, row, name);
	int n = snprintf(out, cap, "%s/%s", OSLIFT_METALLIBS, name);
	return n > 0 && (size_t)n < cap;
}

#endif

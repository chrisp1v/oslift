// The export trie of an image this process has loaded, read where dyld reads it.
//
// oslift_exports_each hands every exported name to a callback, for a tool that has to look through
// a library's exports by something other than an exact name. mklayer_alias.c and mklayer_match.c
// walk the trie themselves, the one for the names carrying a `Yt`, the other only below a prefix.
#ifndef OSLIFT_EXPORTTRIE_H
#define OSLIFT_EXPORTTRIE_H

#include <mach-o/loader.h>
#include <stddef.h>
#include <stdint.h>

// The ULEB128 at *p, which is moved past it; one that runs into `end` stops there.
static inline uint64_t oslift_read_uleb(const uint8_t **p, const uint8_t *end) {
	uint64_t v = 0;
	for (unsigned shift = 0; *p < end; shift += 7) {
		uint8_t b = *(*p)++;
		if (shift < 64) v |= (uint64_t)(b & 0x7f) << shift;
		if (!(b & 0x80)) break;
	}
	return v;
}

// The trie of the loaded image `mh`, and its size in `size`; NULL if it has none. The LINKEDIT
// offsets are taken relative to the image's own header, which holds for an image in the shared
// cache as well.
const uint8_t *oslift_exports_of(const struct mach_header_64 *mh, size_t *size);

// Calls `fn` with every name the trie exports, re-exports included: dyld resolves those through
// this image too. A name longer than 8 KB is not followed, and neither is an offset out of the
// trie, so a damaged trie costs names rather than a crash.
void oslift_exports_each(const uint8_t *trie, size_t size,
                         void (*fn)(const char *name, void *ctx), void *ctx);

// The image dyld has loaded whose name is `path`, or whose handle is the one dlopen gives for
// `path` -- the second for a library found through DYLD_LIBRARY_PATH, whose image name is the file
// it was found at rather than the install name asked for. NULL if it is not loaded.
const struct mach_header_64 *oslift_loaded_image(const char *path, const char **name);

#endif

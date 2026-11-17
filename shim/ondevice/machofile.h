// A macOS executable made into one the jailbroken device runs: one arm64 slice, labelled iOS,
// ad-hoc signed -- what lipo -thin, vtool and ldid would do, without any of the three.
#ifndef OSLIFT_MACHOFILE_H
#define OSLIFT_MACHOFILE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "codesign.h"

// Where the arm64 slice is in a file whose first `head_len` bytes are `head`: the fat header's
// entry for it, or the whole file when it is a thin arm64 Mach-O already. arm64 and not arm64e,
// which is the slice the toolchain was measured to run as.
bool oslift_macho_arm64_slice(const uint8_t *head, size_t head_len, uint64_t file_size,
                              uint64_t *offset, uint64_t *size);

// Rewrites the thin arm64 Mach-O at `path` in place to say iOS, and signs it ad hoc under
// `identifier`. The cdhash the trustcache needs comes back in `cdhash`.
bool oslift_macho_make_ios(const char *path, const char *identifier,
                           char cdhash[OSLIFT_CS_CDHASH_HEX], char *why, size_t cap);

// The cdhash of the signature in the Mach-O at `path` (thin, or its arm64 slice), computed the way
// the kernel picks it: over the CodeDirectory with the strongest hash type.
bool oslift_macho_cdhash(const char *path, char cdhash[OSLIFT_CS_CDHASH_HEX], char *why,
                         size_t cap);

// Every page of the Mach-O at `path` against the hash its own signature records for it. Run on a
// binary as it comes out of the disk image, before anything rewrites it, this is Apple's signature
// vouching that every byte the image reader produced is the one Apple shipped.
bool oslift_macho_check_pages(const char *path, char *why, size_t cap);

#endif

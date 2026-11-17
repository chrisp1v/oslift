// Files read out of an APFS volume inside a UDIF disk image, without mounting either.
//
// The Metal toolchain ships as a disk image, and iOS has no hdiutil and no user-facing way to
// attach one. Neither is needed for a few files: a UDIF image is a table of compressed chunks
// behind a trailer, and an APFS volume is a handful of B-trees. This reads exactly as much of both
// as finding a file by path and reading its bytes takes, on a read-only, unencrypted volume, which
// a sealed cryptex like the toolchain's is.
//
// Not supported, and reported as such rather than guessed at: chunk encodings other than zlib,
// LZFSE and raw; encrypted volumes; and files compressed with decmpfs. The toolchain image was
// measured to use none of them.
#ifndef OSLIFT_APFSIMAGE_H
#define OSLIFT_APFSIMAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct apfs_image;

struct apfs_file {
	uint64_t id;
	// The data stream's id, which the extents are keyed on. Not the inode's for a clone.
	uint64_t stream;
	uint64_t size;
	uint16_t mode;
	uint32_t bsd_flags;
};

// Opens the first APFS volume of the image at `path`.
struct apfs_image *apfs_image_open(const char *path, char *why, size_t cap);
void apfs_image_close(struct apfs_image *img);

// The file or directory at `path`, relative to the volume's root, without following links.
bool apfs_image_lookup(struct apfs_image *img, const char *path, struct apfs_file *out, char *why,
                       size_t cap);

// Calls `each` for every entry of the directory `dir`, until it answers false.
bool apfs_image_list(struct apfs_image *img, const struct apfs_file *dir,
                     bool (*each)(void *ctx, const char *name, uint64_t id), void *ctx, char *why,
                     size_t cap);

// A symbolic link's target.
bool apfs_image_readlink(struct apfs_image *img, const struct apfs_file *link, char *out,
                         size_t out_cap, char *why, size_t cap);

// `len` bytes of `file` from `offset`. Holes read as zeros.
bool apfs_image_read(struct apfs_image *img, const struct apfs_file *file, uint64_t offset,
                     void *buf, size_t len, char *why, size_t cap);

#endif

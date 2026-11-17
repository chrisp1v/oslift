// See apfsimage.h. Structures and constants are Apple's, from the Apple File System Reference and
// the UDIF trailer as hdiutil writes it; only the fields this reads are named.
#include "apfsimage.h"

#include <CoreFoundation/CoreFoundation.h>
#include <compression.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

// --- UDIF ---

#define SECTOR 512u
#define KOLY_SIZE 512u
#define CHUNK_ZERO 0x00000000u
#define CHUNK_RAW 0x00000001u
#define CHUNK_IGNORE 0x00000002u
#define CHUNK_ZLIB 0x80000005u
#define CHUNK_LZFSE 0x80000007u
#define CHUNK_COMMENT 0x7ffffffeu
#define CHUNK_END 0xffffffffu

// Decoded chunks kept. A chunk is 1 MB decoded in the toolchain image, and B-tree lookups come
// back to the same few chunks over and over while a file's data is read straight through.
#define CACHE_SLOTS 8

struct chunk {
	uint32_t type;
	uint64_t sector, count;
	uint64_t offset, length;
};

struct cached {
	int64_t index;
	uint8_t *data;
	size_t cap;
	uint64_t used;
};

struct extent {
	uint64_t logical, length, physical;
};

struct apfs_image {
	int fd;
	struct chunk *chunks;
	size_t nchunks;
	struct cached cache[CACHE_SLOTS];
	uint64_t tick;
	uint8_t *packed;
	size_t packed_cap;

	uint32_t bs;
	uint64_t xid;
	uint64_t nx_omap;
	uint64_t vol_omap;
	uint64_t root_tree;
	bool root_virtual;
	uint64_t fext_tree;
	bool sealed, hashed_names;

	// The extents of the stream read last, which is read again for every piece of it.
	uint64_t extents_of;
	struct extent *extents;
	size_t nextents;
};

static void say(char *why, size_t cap, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void say(char *why, size_t cap, const char *fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(why, cap, fmt, ap);
	va_end(ap);
}

static uint16_t rd16(const uint8_t *p) {
	uint16_t v;
	memcpy(&v, p, 2);
	return v;
}
static uint32_t rd32(const uint8_t *p) {
	uint32_t v;
	memcpy(&v, p, 4);
	return v;
}
static uint64_t rd64(const uint8_t *p) {
	uint64_t v;
	memcpy(&v, p, 8);
	return v;
}
static uint32_t be32(const uint8_t *p) { return __builtin_bswap32(rd32(p)); }
static uint64_t be64(const uint8_t *p) { return __builtin_bswap64(rd64(p)); }

static bool pread_all(int fd, void *buf, size_t n, uint64_t at) {
	uint8_t *p = buf;
	while (n) {
		ssize_t r = pread(fd, p, n, (off_t)at);
		if (r < 0 && errno == EINTR) {
			continue;
		}
		if (r <= 0) {
			return false;
		}
		p += r;
		at += (uint64_t)r;
		n -= (size_t)r;
	}
	return true;
}

// The partition's chunk table, out of the blkx entry the image's property list names Apple_APFS.
// The trailer and every field of the table are big-endian.
static bool read_chunks(struct apfs_image *img, char *why, size_t cap) {
	struct stat st;
	uint8_t koly[KOLY_SIZE];
	if (fstat(img->fd, &st) || st.st_size < (off_t)KOLY_SIZE ||
	    !pread_all(img->fd, koly, KOLY_SIZE, (uint64_t)st.st_size - KOLY_SIZE) ||
	    memcmp(koly, "koly", 4)) {
		say(why, cap, "not a UDIF image: no koly trailer");
		return false;
	}
	uint64_t data_fork = be64(koly + 24);
	uint64_t xml_at = be64(koly + 216), xml_len = be64(koly + 224);
	if (!xml_len || xml_at > (uint64_t)st.st_size || xml_len > (uint64_t)st.st_size - xml_at ||
	    xml_len > (64u << 20)) {
		say(why, cap, "the image's property list is outside the file");
		return false;
	}
	uint8_t *xml = malloc((size_t)xml_len);
	if (!xml || !pread_all(img->fd, xml, (size_t)xml_len, xml_at)) {
		free(xml);
		say(why, cap, "cannot read the image's property list");
		return false;
	}
	CFDataRef data = CFDataCreateWithBytesNoCopy(NULL, xml, (CFIndex)xml_len, kCFAllocatorNull);
	CFPropertyListRef plist =
	    data ? CFPropertyListCreateWithData(NULL, data, kCFPropertyListImmutable, NULL, NULL) : NULL;
	if (data) {
		CFRelease(data);
	}
	free(xml);
	bool ok = false;
	CFDataRef mish = NULL;
	if (plist && CFGetTypeID(plist) == CFDictionaryGetTypeID()) {
		CFTypeRef fork = CFDictionaryGetValue(plist, CFSTR("resource-fork"));
		CFTypeRef blkx = fork && CFGetTypeID(fork) == CFDictionaryGetTypeID()
		                     ? CFDictionaryGetValue(fork, CFSTR("blkx"))
		                     : NULL;
		if (blkx && CFGetTypeID(blkx) == CFArrayGetTypeID()) {
			for (CFIndex i = 0; i < CFArrayGetCount(blkx) && !mish; i++) {
				CFTypeRef entry = CFArrayGetValueAtIndex(blkx, i);
				if (CFGetTypeID(entry) != CFDictionaryGetTypeID()) {
					continue;
				}
				CFTypeRef name = CFDictionaryGetValue(entry, CFSTR("Name"));
				CFTypeRef bytes = CFDictionaryGetValue(entry, CFSTR("Data"));
				if (name && CFGetTypeID(name) == CFStringGetTypeID() && bytes &&
				    CFGetTypeID(bytes) == CFDataGetTypeID() &&
				    CFStringFind(name, CFSTR("Apple_APFS"), 0).location != kCFNotFound) {
					mish = bytes;
				}
			}
		}
	}
	if (!mish) {
		say(why, cap, "the image has no Apple_APFS partition");
		goto done;
	}
	const uint8_t *m = CFDataGetBytePtr(mish);
	size_t mlen = (size_t)CFDataGetLength(mish);
	if (mlen < 204 || memcmp(m, "mish", 4)) {
		say(why, cap, "the APFS partition's chunk table is not a mish block");
		goto done;
	}
	uint64_t data_offset = be64(m + 24);
	uint32_t n = be32(m + 200);
	if (204 + (uint64_t)n * 40 > mlen) {
		say(why, cap, "the chunk table is cut short");
		goto done;
	}
	img->chunks = calloc(n ? n : 1, sizeof *img->chunks);
	if (!img->chunks) {
		say(why, cap, "out of memory");
		goto done;
	}
	for (uint32_t k = 0; k < n; k++) {
		const uint8_t *e = m + 204 + k * 40;
		uint32_t type = be32(e);
		if (type == CHUNK_COMMENT || type == CHUNK_END) {
			continue;
		}
		struct chunk *c = &img->chunks[img->nchunks];
		c->type = type;
		c->sector = be64(e + 8);
		c->count = be64(e + 16);
		c->offset = data_fork + data_offset + be64(e + 24);
		c->length = be64(e + 32);
		if (img->nchunks && c->sector < img->chunks[img->nchunks - 1].sector) {
			say(why, cap, "the chunk table is out of order");
			goto done;
		}
		img->nchunks++;
	}
	ok = true;
done:
	if (plist) {
		CFRelease(plist);
	}
	return ok;
}

// The decoded bytes of chunk `index`, from the cache or decoded into the least recently used slot.
static const uint8_t *decoded(struct apfs_image *img, size_t index, char *why, size_t cap) {
	const struct chunk *c = &img->chunks[index];
	struct cached *slot = &img->cache[0];
	for (size_t s = 0; s < CACHE_SLOTS; s++) {
		if (img->cache[s].index == (int64_t)index) {
			img->cache[s].used = ++img->tick;
			return img->cache[s].data;
		}
		if (img->cache[s].used < slot->used) {
			slot = &img->cache[s];
		}
	}
	size_t want = (size_t)(c->count * SECTOR);
	if (slot->cap < want) {
		uint8_t *p = realloc(slot->data, want);
		if (!p) {
			say(why, cap, "out of memory");
			return NULL;
		}
		slot->data = p;
		slot->cap = want;
	}
	if (img->packed_cap < c->length) {
		uint8_t *p = realloc(img->packed, (size_t)c->length);
		if (!p) {
			say(why, cap, "out of memory");
			return NULL;
		}
		img->packed = p;
		img->packed_cap = (size_t)c->length;
	}
	slot->index = -1;
	if (!pread_all(img->fd, img->packed, (size_t)c->length, c->offset)) {
		say(why, cap, "cannot read chunk %zu of the image", index);
		return NULL;
	}
	size_t got = 0;
	if (c->type == CHUNK_ZLIB) {
		uLongf out = (uLongf)want;
		if (uncompress(slot->data, &out, img->packed, (uLong)c->length) != Z_OK) {
			say(why, cap, "chunk %zu does not inflate", index);
			return NULL;
		}
		got = out;
	} else {
		got = compression_decode_buffer(slot->data, want, img->packed, (size_t)c->length, NULL,
		                                COMPRESSION_LZFSE);
	}
	if (got != want) {
		say(why, cap, "chunk %zu decodes to %zu bytes, not %zu", index, got, want);
		return NULL;
	}
	slot->index = (int64_t)index;
	slot->used = ++img->tick;
	return slot->data;
}

// Bytes of the partition, wherever they fall among the chunks.
static bool image_read(struct apfs_image *img, uint64_t at, void *buf, size_t len, char *why,
                       size_t cap) {
	uint8_t *out = buf;
	while (len) {
		uint64_t sector = at / SECTOR;
		size_t lo = 0, hi = img->nchunks;
		while (hi - lo > 1) {
			size_t mid = (lo + hi) / 2;
			if (img->chunks[mid].sector <= sector) {
				lo = mid;
			} else {
				hi = mid;
			}
		}
		if (!img->nchunks || img->chunks[lo].sector > sector ||
		    sector >= img->chunks[lo].sector + img->chunks[lo].count) {
			say(why, cap, "byte 0x%llx is outside every chunk of the image",
			    (unsigned long long)at);
			return false;
		}
		const struct chunk *c = &img->chunks[lo];
		uint64_t within = at - c->sector * SECTOR;
		size_t n = (size_t)(c->count * SECTOR - within);
		if (n > len) {
			n = len;
		}
		switch (c->type) {
		case CHUNK_ZERO:
		case CHUNK_IGNORE:
			memset(out, 0, n);
			break;
		case CHUNK_RAW:
			if (!pread_all(img->fd, out, n, c->offset + within)) {
				say(why, cap, "cannot read the image");
				return false;
			}
			break;
		case CHUNK_ZLIB:
		case CHUNK_LZFSE: {
			const uint8_t *d = decoded(img, lo, why, cap);
			if (!d) {
				return false;
			}
			memcpy(out, d + within, n);
			break;
		}
		default:
			say(why, cap, "chunk %zu is encoded as 0x%08x, which this does not read", lo, c->type);
			return false;
		}
		out += n;
		at += n;
		len -= n;
	}
	return true;
}

// --- APFS ---

#define NX_MAGIC 0x4253584eu    // "NXSB"
#define APFS_MAGIC 0x42535041u  // "APSB"
#define OBJECT_TYPE_MASK 0x0000ffffu
#define OBJECT_TYPE_NX_SUPERBLOCK 0x1u
#define OBJECT_TYPE_BTREE 0x2u
#define OBJECT_TYPE_BTREE_NODE 0x3u
#define OBJECT_TYPE_OMAP 0xbu
#define OBJ_PHYSICAL 0x40000000u
#define OBJ_STORAGETYPE_MASK 0xc0000000u

#define BTNODE_ROOT 0x1u
#define BTNODE_LEAF 0x2u
#define BTNODE_FIXED_KV_SIZE 0x4u
#define BTNODE_HASHED 0x8u
#define BTNODE_NOHEADER 0x10u
#define BTNODE_HEADER 56u
#define BTREE_INFO_SIZE 40u

#define OMAP_VAL_DELETED 0x1u
#define OBJ_ID_MASK 0x0fffffffffffffffull
#define OBJ_TYPE_SHIFT 60
#define APFS_TYPE_INODE 3u
#define APFS_TYPE_XATTR 4u
#define APFS_TYPE_FILE_EXTENT 8u
#define APFS_TYPE_DIR_REC 9u
#define ROOT_DIR_INO_NUM 2u

#define APFS_INCOMPAT_CASE_INSENSITIVE 0x1u
#define APFS_INCOMPAT_NORMALIZATION_INSENSITIVE 0x8u
#define APFS_INCOMPAT_SEALED_VOLUME 0x20u
#define APFS_FS_UNENCRYPTED 0x1u
#define INO_EXT_TYPE_DSTREAM 8u
#define XATTR_DATA_EMBEDDED 0x2u
#define UF_COMPRESSED_FLAG 0x20u
#define J_FILE_EXTENT_LEN_MASK 0x00ffffffffffffffull

// Fletcher-64 over everything after the checksum field, as every APFS object carries it. A block
// that fails it is not read as one: a mistake in the chunk decoding above would otherwise surface
// as a B-tree that leads nowhere.
static bool checksum_ok(const uint8_t *p, size_t len) {
	uint64_t s1 = 0, s2 = 0;
	for (size_t i = 8; i + 4 <= len; i += 4) {
		s1 = (s1 + rd32(p + i)) % 0xffffffffu;
		s2 = (s2 + s1) % 0xffffffffu;
	}
	uint64_t c1 = 0xffffffffu - ((s1 + s2) % 0xffffffffu);
	uint64_t c2 = 0xffffffffu - ((s1 + c1) % 0xffffffffu);
	return rd64(p) == ((c2 << 32) | c1);
}

// A sealed volume stores its file-system tree's nodes with no object header -- the 32 bytes are
// there, zeroed, and BTNODE_NOHEADER says so -- because the volume's own integrity is a hash tree
// over them instead. That hash is not checked here; what is, is everything around it: the
// download's SHA-256 against the catalog, the decryption's authentication, zlib's checksum on
// every chunk, and Apple's own page hashes on each binary taken out of the image.
static bool headerless_node(const uint8_t *b) {
	return rd64(b) == 0 && rd32(b + 24) == 0 && (rd16(b + 32) & BTNODE_NOHEADER);
}

static uint8_t *read_block(struct apfs_image *img, uint64_t paddr, bool node, char *why,
                           size_t cap) {
	uint8_t *b = malloc(img->bs);
	if (!b) {
		say(why, cap, "out of memory");
		return NULL;
	}
	if (!image_read(img, paddr * img->bs, b, img->bs, why, cap)) {
		free(b);
		return NULL;
	}
	if (!checksum_ok(b, img->bs) && !(node && headerless_node(b))) {
		say(why, cap, "block 0x%llx fails its checksum", (unsigned long long)paddr);
		free(b);
		return NULL;
	}
	return b;
}

// A B-tree, and what it takes to walk it: its root, whether its node references go through an
// object map, and -- for a tree of fixed-size entries -- the sizes its root records.
struct tree {
	uint64_t root;
	bool is_virtual;
	uint64_t omap;
	uint32_t key_size, val_size;
};

// Where a key sits relative to the records wanted: below them, among them, or above them. Keys are
// ordered, so the records wanted are one contiguous run.
typedef int (*cmp_fn)(const uint8_t *key, size_t len, const void *target);
// Answers false to stop the walk.
typedef bool (*visit_fn)(void *ctx, const uint8_t *key, size_t klen, const uint8_t *val,
                         size_t vlen);

static bool omap_lookup(struct apfs_image *img, uint64_t omap_tree, uint64_t oid, uint64_t *paddr,
                        char *why, size_t cap);

static bool walk(struct apfs_image *img, struct tree *t, uint64_t oid, int depth, cmp_fn cmp,
                 const void *target, visit_fn visit, void *ctx, bool *stopped, char *why,
                 size_t cap) {
	if (depth > 16) {
		say(why, cap, "a B-tree deeper than any this could be");
		return false;
	}
	uint64_t paddr = oid;
	if (t->is_virtual && !omap_lookup(img, t->omap, oid, &paddr, why, cap)) {
		return false;
	}
	uint8_t *node = read_block(img, paddr, true, why, cap);
	if (!node) {
		return false;
	}
	bool ok = false;
	uint32_t type = rd32(node + 24) & OBJECT_TYPE_MASK;
	uint16_t flags = rd16(node + 32);
	uint32_t nkeys = rd32(node + 36);
	uint16_t toc_off = rd16(node + 40), toc_len = rd16(node + 42);
	if (!headerless_node(node) && type != OBJECT_TYPE_BTREE && type != OBJECT_TYPE_BTREE_NODE) {
		say(why, cap, "block 0x%llx is not a B-tree node", (unsigned long long)paddr);
		goto done;
	}
	bool root = flags & BTNODE_ROOT, leaf = flags & BTNODE_LEAF, fixed = flags & BTNODE_FIXED_KV_SIZE;
	if (root) {
		t->key_size = rd32(node + img->bs - BTREE_INFO_SIZE + 8);
		t->val_size = rd32(node + img->bs - BTREE_INFO_SIZE + 12);
	}
	size_t toc = BTNODE_HEADER + toc_off, keys = BTNODE_HEADER + toc_off + toc_len;
	size_t vals_end = img->bs - (root ? BTREE_INFO_SIZE : 0);
	size_t entry = fixed ? 4 : 8;
	if (toc + (size_t)nkeys * entry > keys || keys > vals_end) {
		say(why, cap, "node 0x%llx has a table of contents past its keys",
		    (unsigned long long)paddr);
		goto done;
	}
	// One entry's key and value, bounds-checked against the node.
	const uint8_t *k[2] = {NULL, NULL}, *v[2] = {NULL, NULL};
	size_t kl[2] = {0, 0}, vl[2] = {0, 0};
	for (uint32_t i = 0; i < nkeys; i++) {
		for (int which = 0; which < 2; which++) {
			uint32_t at = i + (uint32_t)which;
			if (which == 1 && at >= nkeys) {
				k[1] = NULL;
				break;
			}
			const uint8_t *e = node + toc + (size_t)at * entry;
			size_t ko, kn, vo, vn;
			if (fixed) {
				ko = rd16(e);
				vo = rd16(e + 2);
				kn = t->key_size;
				vn = leaf ? t->val_size : 8;
			} else {
				ko = rd16(e);
				kn = rd16(e + 2);
				vo = rd16(e + 4);
				vn = rd16(e + 6);
			}
			if (keys + ko + kn > vals_end || vo > vals_end || vn > vo) {
				say(why, cap, "node 0x%llx has an entry outside it", (unsigned long long)paddr);
				goto done;
			}
			k[which] = node + keys + ko;
			kl[which] = kn;
			v[which] = node + vals_end - vo;
			vl[which] = vn;
		}
		int c = cmp(k[0], kl[0], target);
		if (leaf) {
			if (c > 0) {
				break;
			}
			if (c == 0 && !visit(ctx, k[0], kl[0], v[0], vl[0])) {
				*stopped = true;
				break;
			}
			continue;
		}
		if (c > 0) {
			break;
		}
		if (k[1] && cmp(k[1], kl[1], target) < 0) {
			continue;
		}
		if (vl[0] < 8) {
			say(why, cap, "node 0x%llx has a child reference too short to be one",
			    (unsigned long long)paddr);
			goto done;
		}
		// A hashed node -- a sealed volume's file-system tree -- stores each child as an offset
		// from the tree's root object rather than as an object id, followed by the child's hash.
		// Measured on the toolchain image: the root is 0x439, its first entry says 0x3f, and the
		// object map has 0x478 (a level-1 node whose first key is the entry's) and no 0x3f at all.
		// Relative to the root and not to the parent: a level-1 node's entry 2 reaches the
		// matching leaf as 0x439 + 2, and as 0x478 + 2 a leaf with other keys.
		uint64_t child = rd64(v[0]);
		if ((flags & BTNODE_HASHED) && t->is_virtual) {
			child += t->root;
		}
		if (!walk(img, t, child, depth + 1, cmp, target, visit, ctx, stopped, why, cap)) {
			goto done;
		}
		if (*stopped) {
			break;
		}
	}
	ok = true;
done:
	free(node);
	return ok;
}

static bool walk_tree(struct apfs_image *img, struct tree *t, cmp_fn cmp, const void *target,
                      visit_fn visit, void *ctx, char *why, size_t cap) {
	bool stopped = false;
	return walk(img, t, t->root, 0, cmp, target, visit, ctx, &stopped, why, cap);
}

// --- the object maps ---

static int omap_cmp(const uint8_t *key, size_t len, const void *target) {
	if (len < 16) {
		return -1;
	}
	uint64_t oid = rd64(key), want = *(const uint64_t *)target;
	return oid < want ? -1 : oid > want;
}

struct omap_hit {
	uint64_t xid, paddr;
	bool found;
	uint64_t newest;
};

// The newest version of the object at or before the checkpoint being read.
static bool omap_visit(void *ctx, const uint8_t *key, size_t klen, const uint8_t *val,
                       size_t vlen) {
	struct omap_hit *h = ctx;
	(void)klen;
	if (vlen < 16) {
		return true;
	}
	uint64_t xid = rd64(key + 8);
	if (xid <= h->xid && (!h->found || xid > h->newest) && !(rd32(val) & OMAP_VAL_DELETED)) {
		h->found = true;
		h->newest = xid;
		h->paddr = rd64(val + 8);
	}
	return true;
}

static bool omap_lookup(struct apfs_image *img, uint64_t omap_tree, uint64_t oid, uint64_t *paddr,
                        char *why, size_t cap) {
	struct tree t = {omap_tree, false, 0, 0, 0};
	struct omap_hit h = {img->xid, 0, false, 0};
	if (!walk_tree(img, &t, omap_cmp, &oid, omap_visit, &h, why, cap)) {
		return false;
	}
	if (!h.found) {
		say(why, cap, "object 0x%llx is in no object map", (unsigned long long)oid);
		return false;
	}
	*paddr = h.paddr;
	return true;
}

// The B-tree an object map at `paddr` keeps its entries in.
static bool omap_tree_of(struct apfs_image *img, uint64_t paddr, uint64_t *tree, char *why,
                         size_t cap) {
	uint8_t *b = read_block(img, paddr, false, why, cap);
	if (!b) {
		return false;
	}
	bool ok = (rd32(b + 24) & OBJECT_TYPE_MASK) == OBJECT_TYPE_OMAP;
	if (ok) {
		*tree = rd64(b + 48);
	} else {
		say(why, cap, "block 0x%llx is not an object map", (unsigned long long)paddr);
	}
	free(b);
	return ok;
}

// --- opening ---

// The container superblock to read from: the newest valid one in the checkpoint descriptor area,
// which block 0 only copies.
static uint8_t *newest_superblock(struct apfs_image *img, char *why, size_t cap) {
	uint8_t *zero = read_block(img, 0, false, why, cap);
	if (!zero) {
		return NULL;
	}
	uint32_t desc_blocks = rd32(zero + 104);
	uint64_t desc_base = rd64(zero + 112);
	if (desc_blocks & 0x80000000u) {
		// The descriptor area is a B-tree rather than contiguous: never seen on a disk image.
		return zero;
	}
	uint8_t *best = zero;
	for (uint32_t i = 0; i < desc_blocks; i++) {
		uint8_t *b = malloc(img->bs);
		if (!b || !image_read(img, (desc_base + i) * img->bs, b, img->bs, why, cap)) {
			free(b);
			continue;
		}
		if ((rd32(b + 24) & OBJECT_TYPE_MASK) == OBJECT_TYPE_NX_SUPERBLOCK &&
		    rd32(b + 32) == NX_MAGIC && checksum_ok(b, img->bs) &&
		    rd64(b + 16) > rd64(best + 16)) {
			if (best != zero) {
				free(best);
			}
			best = b;
		} else {
			free(b);
		}
	}
	if (best != zero) {
		free(zero);
	}
	return best;
}

struct apfs_image *apfs_image_open(const char *path, char *why, size_t cap) {
	struct apfs_image *img = calloc(1, sizeof *img);
	if (!img) {
		say(why, cap, "out of memory");
		return NULL;
	}
	for (size_t s = 0; s < CACHE_SLOTS; s++) {
		img->cache[s].index = -1;
	}
	img->fd = open(path, O_RDONLY);
	uint8_t *nx = NULL, *vol = NULL;
	if (img->fd < 0) {
		say(why, cap, "cannot open %s: %s", path, strerror(errno));
		goto fail;
	}
	if (!read_chunks(img, why, cap)) {
		goto fail;
	}
	uint8_t first[4096];
	if (!image_read(img, 0, first, sizeof first, why, cap)) {
		goto fail;
	}
	if (rd32(first + 32) != NX_MAGIC) {
		say(why, cap, "the partition is not an APFS container");
		goto fail;
	}
	img->bs = rd32(first + 36);
	if (img->bs < 4096 || img->bs > 65536 || (img->bs & (img->bs - 1))) {
		say(why, cap, "an APFS block size of %u", img->bs);
		goto fail;
	}
	nx = newest_superblock(img, why, cap);
	if (!nx) {
		goto fail;
	}
	img->xid = rd64(nx + 16);
	if (!omap_tree_of(img, rd64(nx + 160), &img->nx_omap, why, cap)) {
		goto fail;
	}
	uint64_t volume = 0;
	for (int i = 0; i < 100 && !volume; i++) {
		volume = rd64(nx + 184 + i * 8);
	}
	uint64_t vol_paddr;
	if (!volume || !omap_lookup(img, img->nx_omap, volume, &vol_paddr, why, cap)) {
		if (!volume) {
			say(why, cap, "the container has no volume");
		}
		goto fail;
	}
	vol = read_block(img, vol_paddr, false, why, cap);
	if (!vol) {
		goto fail;
	}
	if (rd32(vol + 32) != APFS_MAGIC) {
		say(why, cap, "the container's first volume has no volume superblock");
		goto fail;
	}
	uint64_t incompat = rd64(vol + 56);
	if (!(rd64(vol + 264) & APFS_FS_UNENCRYPTED)) {
		say(why, cap, "the volume is encrypted");
		goto fail;
	}
	img->sealed = incompat & APFS_INCOMPAT_SEALED_VOLUME;
	img->hashed_names =
	    incompat & (APFS_INCOMPAT_CASE_INSENSITIVE | APFS_INCOMPAT_NORMALIZATION_INSENSITIVE);
	if (!omap_tree_of(img, rd64(vol + 128), &img->vol_omap, why, cap)) {
		goto fail;
	}
	img->root_tree = rd64(vol + 136);
	img->root_virtual = (rd32(vol + 116) & OBJ_STORAGETYPE_MASK) != OBJ_PHYSICAL;
	if (img->sealed) {
		// A sealed volume keeps its file extents in a tree of their own, by physical address.
		img->fext_tree = rd64(vol + 1032);
		if ((rd32(vol + 1040) & OBJ_STORAGETYPE_MASK) != OBJ_PHYSICAL || !img->fext_tree) {
			say(why, cap, "the sealed volume's extent tree is not a physical one");
			goto fail;
		}
	}
	free(nx);
	free(vol);
	return img;
fail:
	free(nx);
	free(vol);
	apfs_image_close(img);
	return NULL;
}

void apfs_image_close(struct apfs_image *img) {
	if (!img) {
		return;
	}
	if (img->fd >= 0) {
		close(img->fd);
	}
	for (size_t s = 0; s < CACHE_SLOTS; s++) {
		free(img->cache[s].data);
	}
	free(img->chunks);
	free(img->packed);
	free(img->extents);
	free(img);
}

// --- the file system tree ---

struct fs_target {
	uint64_t oid;
	uint32_t type;
};

static int fs_cmp(const uint8_t *key, size_t len, const void *target) {
	if (len < 8) {
		return -1;
	}
	const struct fs_target *t = target;
	uint64_t h = rd64(key), oid = h & OBJ_ID_MASK;
	uint32_t type = (uint32_t)(h >> OBJ_TYPE_SHIFT);
	if (oid != t->oid) {
		return oid < t->oid ? -1 : 1;
	}
	return type < t->type ? -1 : type > t->type;
}

static struct tree fs_tree(struct apfs_image *img) {
	return (struct tree){img->root_tree, img->root_virtual, img->vol_omap, 0, 0};
}

static bool walk_fs(struct apfs_image *img, uint64_t oid, uint32_t type, visit_fn visit,
                    void *ctx, char *why, size_t cap) {
	struct tree t = fs_tree(img);
	struct fs_target target = {oid, type};
	return walk_tree(img, &t, fs_cmp, &target, visit, ctx, why, cap);
}

struct inode_hit {
	struct apfs_file *out;
	bool found;
};

static bool inode_visit(void *ctx, const uint8_t *key, size_t klen, const uint8_t *val,
                        size_t vlen) {
	struct inode_hit *h = ctx;
	(void)klen;
	if (vlen < 92) {
		return true;
	}
	h->out->id = rd64(key) & OBJ_ID_MASK;
	h->out->stream = rd64(val + 8);
	h->out->bsd_flags = rd32(val + 68);
	h->out->mode = rd16(val + 80);
	h->out->size = 0;
	// The extended fields: a count, then a 4-byte header each, then their data, each padded to 8.
	if (vlen >= 96) {
		uint16_t n = rd16(val + 92);
		size_t data = 96 + (size_t)n * 4;
		for (uint16_t i = 0; i < n && data <= vlen; i++) {
			const uint8_t *x = val + 96 + i * 4;
			uint16_t size = rd16(x + 2);
			if (x + 4 > val + vlen || data + size > vlen) {
				break;
			}
			if (x[0] == INO_EXT_TYPE_DSTREAM && size >= 8) {
				h->out->size = rd64(val + data);
			}
			data += ((size_t)size + 7) & ~(size_t)7;
		}
	}
	h->found = true;
	return false;
}

static bool inode(struct apfs_image *img, uint64_t id, struct apfs_file *out, char *why,
                  size_t cap) {
	struct inode_hit h = {out, false};
	if (!walk_fs(img, id, APFS_TYPE_INODE, inode_visit, &h, why, cap)) {
		return false;
	}
	if (!h.found) {
		say(why, cap, "inode %llu is not in the volume", (unsigned long long)id);
		return false;
	}
	return true;
}

// A directory entry's name, out of either key layout: with the name hashed in front of it on a
// volume that compares names insensitively, or with a plain length. Both count the NUL.
static bool drec_name(const struct apfs_image *img, const uint8_t *key, size_t klen,
                      const char **name, size_t *len) {
	size_t at, n;
	if (img->hashed_names) {
		if (klen < 12) {
			return false;
		}
		n = rd32(key + 8) & 0x3ffu;
		at = 12;
	} else {
		if (klen < 10) {
			return false;
		}
		n = rd16(key + 8);
		at = 10;
	}
	if (!n || at + n > klen || key[at + n - 1] != 0) {
		return false;
	}
	*name = (const char *)key + at;
	*len = n - 1;
	return true;
}

struct list_ctx {
	struct apfs_image *img;
	bool (*each)(void *, const char *, uint64_t);
	void *ctx;
};

static bool list_visit(void *ctx, const uint8_t *key, size_t klen, const uint8_t *val,
                       size_t vlen) {
	struct list_ctx *l = ctx;
	const char *name;
	size_t len;
	if (vlen < 8 || !drec_name(l->img, key, klen, &name, &len)) {
		return true;
	}
	return l->each(l->ctx, name, rd64(val));
}

bool apfs_image_list(struct apfs_image *img, const struct apfs_file *dir,
                     bool (*each)(void *ctx, const char *name, uint64_t id), void *ctx, char *why,
                     size_t cap) {
	struct list_ctx l = {img, each, ctx};
	return walk_fs(img, dir->id, APFS_TYPE_DIR_REC, list_visit, &l, why, cap);
}

struct find_ctx {
	const char *want;
	size_t want_len;
	uint64_t id;
};

static bool find_visit(void *ctx, const char *name, uint64_t id) {
	struct find_ctx *f = ctx;
	if (strlen(name) == f->want_len && !memcmp(name, f->want, f->want_len)) {
		f->id = id;
		return false;
	}
	return true;
}

bool apfs_image_lookup(struct apfs_image *img, const char *path, struct apfs_file *out, char *why,
                       size_t cap) {
	struct apfs_file dir;
	if (!inode(img, ROOT_DIR_INO_NUM, &dir, why, cap)) {
		return false;
	}
	const char *p = path;
	while (*p) {
		while (*p == '/') {
			p++;
		}
		if (!*p) {
			break;
		}
		const char *end = strchr(p, '/');
		size_t n = end ? (size_t)(end - p) : strlen(p);
		struct find_ctx f = {p, n, 0};
		if (!apfs_image_list(img, &dir, find_visit, &f, why, cap)) {
			return false;
		}
		if (!f.id) {
			say(why, cap, "%.*s is not in the volume", (int)((p - path) + n), path);
			return false;
		}
		if (!inode(img, f.id, &dir, why, cap)) {
			return false;
		}
		p += n;
	}
	*out = dir;
	return true;
}

struct xattr_ctx {
	const char *name;
	const uint8_t *found;
	size_t len;
	uint16_t flags;
	uint8_t *copy;
};

static bool xattr_visit(void *ctx, const uint8_t *key, size_t klen, const uint8_t *val,
                        size_t vlen) {
	struct xattr_ctx *x = ctx;
	if (klen < 10 || vlen < 4) {
		return true;
	}
	size_t n = rd16(key + 8);
	if (10 + n > klen || !n || key[10 + n - 1] != 0 || strcmp((const char *)key + 10, x->name)) {
		return true;
	}
	size_t len = rd16(val + 2);
	if (4 + len > vlen) {
		return true;
	}
	x->flags = rd16(val);
	x->copy = malloc(len + 1);
	if (x->copy) {
		memcpy(x->copy, val + 4, len);
		x->copy[len] = 0;
		x->len = len;
	}
	return false;
}

bool apfs_image_readlink(struct apfs_image *img, const struct apfs_file *link, char *out,
                         size_t out_cap, char *why, size_t cap) {
	struct xattr_ctx x = {"com.apple.fs.symlink", NULL, 0, 0, NULL};
	if (!walk_fs(img, link->id, APFS_TYPE_XATTR, xattr_visit, &x, why, cap)) {
		return false;
	}
	bool ok = x.copy && (x.flags & XATTR_DATA_EMBEDDED) && x.len && x.len <= out_cap;
	if (ok) {
		// The stored target counts its NUL.
		snprintf(out, out_cap, "%s", (const char *)x.copy);
	} else {
		say(why, cap, "inode %llu has no embedded link target", (unsigned long long)link->id);
	}
	free(x.copy);
	return ok;
}

// --- file data ---

struct extents_ctx {
	struct extent *v;
	size_t count, cap;
	uint64_t stream;
	bool failed;
};

static bool add_extent(struct extents_ctx *e, uint64_t logical, uint64_t length,
                       uint64_t physical) {
	if (e->count == e->cap) {
		size_t cap = e->cap ? e->cap * 2 : 16;
		struct extent *v = realloc(e->v, cap * sizeof *v);
		if (!v) {
			e->failed = true;
			return false;
		}
		e->v = v;
		e->cap = cap;
	}
	e->v[e->count++] = (struct extent){logical, length, physical};
	return true;
}

static bool file_extent_visit(void *ctx, const uint8_t *key, size_t klen, const uint8_t *val,
                              size_t vlen) {
	if (klen < 16 || vlen < 16) {
		return true;
	}
	return add_extent(ctx, rd64(key + 8), rd64(val) & J_FILE_EXTENT_LEN_MASK, rd64(val + 8));
}

static int fext_cmp(const uint8_t *key, size_t len, const void *target) {
	if (len < 16) {
		return -1;
	}
	uint64_t id = rd64(key), want = *(const uint64_t *)target;
	return id < want ? -1 : id > want;
}

static bool extents_for(struct apfs_image *img, uint64_t stream, char *why, size_t cap) {
	if (img->extents && img->extents_of == stream) {
		return true;
	}
	free(img->extents);
	img->extents = NULL;
	img->nextents = 0;
	struct extents_ctx e = {NULL, 0, 0, stream, false};
	bool ok;
	if (img->sealed) {
		struct tree t = {img->fext_tree, false, 0, 0, 0};
		ok = walk_tree(img, &t, fext_cmp, &stream, file_extent_visit, &e, why, cap);
	} else {
		ok = walk_fs(img, stream, APFS_TYPE_FILE_EXTENT, file_extent_visit, &e, why, cap);
	}
	if (ok && e.failed) {
		say(why, cap, "out of memory");
		ok = false;
	}
	if (!ok) {
		free(e.v);
		return false;
	}
	img->extents = e.v;
	img->nextents = e.count;
	img->extents_of = stream;
	return true;
}

bool apfs_image_read(struct apfs_image *img, const struct apfs_file *file, uint64_t offset,
                     void *buf, size_t len, char *why, size_t cap) {
	if (file->bsd_flags & UF_COMPRESSED_FLAG) {
		say(why, cap, "inode %llu is compressed with decmpfs, which this does not read",
		    (unsigned long long)file->id);
		return false;
	}
	if (offset > file->size || len > file->size - offset) {
		say(why, cap, "a read past the end of inode %llu", (unsigned long long)file->id);
		return false;
	}
	if (!extents_for(img, file->stream, why, cap)) {
		return false;
	}
	uint8_t *out = buf;
	while (len) {
		const struct extent *x = NULL;
		for (size_t k = 0; k < img->nextents && !x; k++) {
			const struct extent *e = &img->extents[k];
			if (e->logical <= offset && offset < e->logical + e->length) {
				x = e;
			}
		}
		if (!x) {
			say(why, cap, "inode %llu has no extent at 0x%llx", (unsigned long long)file->id,
			    (unsigned long long)offset);
			return false;
		}
		uint64_t within = offset - x->logical;
		size_t n = (size_t)(x->length - within);
		if (n > len) {
			n = len;
		}
		if (!x->physical) {
			memset(out, 0, n);
		} else if (!image_read(img, x->physical * img->bs + within, out, n, why, cap)) {
			return false;
		}
		out += n;
		offset += n;
		len -= n;
	}
	return true;
}

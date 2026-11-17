// See codesign.h. Every field here is big-endian, which is the one thing about this format that
// bites quietly: a little-endian length reads as an enormous blob and the kernel rejects the
// image without saying which field was wrong.
#include "codesign.h"

#include <CommonCrypto/CommonDigest.h>
#include <string.h>

#define CS_SUPERBLOB_MAGIC 0xfade0cc0u
#define CS_CODEDIRECTORY_MAGIC 0xfade0c02u
#define CS_SLOT_CODEDIRECTORY 0u
// 0x20400 is the first version with the executable-segment fields, which the kernel wants on
// arm64 even for a library.
#define CS_VERSION 0x20400u
#define CS_ADHOC 0x00000002u
#define CS_HASHTYPE_SHA256 2
#define CS_HASH_SIZE 32

// Trailing the header: the identifier string, then one hash per page. No special slots -- those
// are for entitlements, requirements and the info plist, none of which a generated layer has.
struct codedirectory {
	uint32_t magic, length, version, flags;
	uint32_t hash_offset, ident_offset, n_special_slots, n_code_slots;
	uint32_t code_limit;
	uint8_t hash_size, hash_type, platform, page_size;
	uint32_t spare2;
	uint32_t scatter_offset;
	uint32_t team_offset;
	uint32_t spare3;
	uint64_t code_limit64;
	uint64_t exec_seg_base, exec_seg_limit, exec_seg_flags;
};
_Static_assert(sizeof(struct codedirectory) == 88, "the CodeDirectory header is 88 bytes");

struct blob_index {
	uint32_t type, offset;
};
struct superblob {
	uint32_t magic, length, count;
};

#define DIRECTORY_AT (sizeof(struct superblob) + sizeof(struct blob_index))

static uint32_t be32(uint32_t v) { return __builtin_bswap32(v); }
static uint64_t be64(uint64_t v) { return __builtin_bswap64(v); }

static size_t pages_in(uint64_t code_limit) {
	return (size_t)((code_limit + (1u << OSLIFT_CS_PAGE_SHIFT) - 1) >> OSLIFT_CS_PAGE_SHIFT);
}

static size_t directory_size(uint64_t code_limit, const char *identifier) {
	return sizeof(struct codedirectory) + strlen(identifier) + 1
	       + pages_in(code_limit) * CS_HASH_SIZE;
}

size_t oslift_codesign_size(uint64_t code_limit, const char *identifier) {
	// 16-aligned: nothing requires it, but a signature that starts and ends on a boundary keeps
	// the __LINKEDIT filesize tidy for anything that reads the file afterwards.
	size_t n = DIRECTORY_AT + directory_size(code_limit, identifier);
	return (n + 15) & ~(size_t)15;
}

_Bool oslift_codesign_write(unsigned char *buf, uint64_t code_limit, size_t region,
                            const char *identifier, uint64_t exec_base, uint64_t exec_limit,
                            char cdhash_hex[OSLIFT_CS_CDHASH_HEX]) {
	// No CS_EXECSEG_MAIN_BINARY: this signs a library, never the process's own executable.
	return oslift_codesign_write_flags(buf, code_limit, region, identifier, exec_base, exec_limit,
	                                   0, cdhash_hex);
}

_Bool oslift_codesign_write_flags(unsigned char *buf, uint64_t code_limit, size_t region,
                                  const char *identifier, uint64_t exec_base, uint64_t exec_limit,
                                  uint64_t exec_flags, char cdhash_hex[OSLIFT_CS_CDHASH_HEX]) {
	size_t ident_len = strlen(identifier) + 1;
	size_t npages = pages_in(code_limit);
	size_t dir_len = directory_size(code_limit, identifier);
	if (region < DIRECTORY_AT + dir_len) {
		return 0;
	}
	unsigned char *sig = buf + code_limit;
	memset(sig, 0, region);

	struct superblob sb;
	sb.magic = be32(CS_SUPERBLOB_MAGIC);
	sb.length = be32((uint32_t)(DIRECTORY_AT + dir_len));
	sb.count = be32(1);
	memcpy(sig, &sb, sizeof sb);

	struct blob_index ix;
	ix.type = be32(CS_SLOT_CODEDIRECTORY);
	ix.offset = be32((uint32_t)DIRECTORY_AT);
	memcpy(sig + sizeof sb, &ix, sizeof ix);

	unsigned char *dir = sig + DIRECTORY_AT;
	struct codedirectory cd;
	memset(&cd, 0, sizeof cd);
	cd.magic = be32(CS_CODEDIRECTORY_MAGIC);
	cd.length = be32((uint32_t)dir_len);
	cd.version = be32(CS_VERSION);
	cd.flags = be32(CS_ADHOC);
	cd.ident_offset = be32((uint32_t)sizeof cd);
	cd.hash_offset = be32((uint32_t)(sizeof cd + ident_len));
	cd.n_special_slots = 0;
	cd.n_code_slots = be32((uint32_t)npages);
	// code_limit is the 32-bit field and code_limit64 is only read when it does not fit, which
	// for a generated layer it always does -- but a wrong pair here is the kind of thing that
	// works until the first big one, so both are written.
	cd.code_limit = be32(code_limit > 0xffffffffull ? 0 : (uint32_t)code_limit);
	cd.code_limit64 = be64(code_limit > 0xffffffffull ? code_limit : 0);
	cd.hash_size = CS_HASH_SIZE;
	cd.hash_type = CS_HASHTYPE_SHA256;
	cd.platform = 0;
	cd.page_size = OSLIFT_CS_PAGE_SHIFT;
	cd.exec_seg_base = be64(exec_base);
	cd.exec_seg_limit = be64(exec_limit);
	cd.exec_seg_flags = be64(exec_flags);
	memcpy(dir, &cd, sizeof cd);
	memcpy(dir + sizeof cd, identifier, ident_len);

	// One hash per page of everything before the signature. The last page is short and is hashed
	// at its real length, not padded -- the kernel hashes it the same way.
	unsigned char *slots = dir + sizeof cd + ident_len;
	for (size_t i = 0; i < npages; i++) {
		uint64_t at = (uint64_t)i << OSLIFT_CS_PAGE_SHIFT;
		uint64_t n = code_limit - at;
		if (n > (1u << OSLIFT_CS_PAGE_SHIFT)) {
			n = 1u << OSLIFT_CS_PAGE_SHIFT;
		}
		CC_SHA256(buf + at, (CC_LONG)n, slots + i * CS_HASH_SIZE);
	}

	// The cdhash is over the CodeDirectory blob itself, truncated to what a trustcache entry
	// holds.
	unsigned char full[CC_SHA256_DIGEST_LENGTH];
	CC_SHA256(dir, (CC_LONG)dir_len, full);
	static const char hex[] = "0123456789abcdef";
	for (size_t i = 0; i < (OSLIFT_CS_CDHASH_HEX - 1) / 2; i++) {
		cdhash_hex[i * 2] = hex[full[i] >> 4];
		cdhash_hex[i * 2 + 1] = hex[full[i] & 0xf];
	}
	cdhash_hex[OSLIFT_CS_CDHASH_HEX - 1] = 0;
	return 1;
}

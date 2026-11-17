// See machofile.h.
#include "machofile.h"

#include <CommonCrypto/CommonDigest.h>
#include <errno.h>
#include <fcntl.h>
#include <mach-o/fat.h>
#include <mach-o/loader.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

// The build version the toolchain was measured to run with on the phone, as
// `vtool -set-build-version ios 14.0 17.0 -replace` writes it: iOS, minimum 14.0, SDK 17.0, no tool
// entries. The minimum is already 14.0 in the macOS slice; the platform is what has to change.
#define IOS_PLATFORM PLATFORM_IOS
#define IOS_MINOS 0x000e0000u
#define IOS_SDK 0x00110000u

// __LINKEDIT's vmsize is a whole number of pages, and arm64 iOS pages are 16 KB.
#define SEGMENT_PAGE 0x4000u

static uint32_t be32(uint32_t v) { return __builtin_bswap32(v); }
static uint64_t be64(uint64_t v) { return __builtin_bswap64(v); }

bool oslift_macho_arm64_slice(const uint8_t *head, size_t head_len, uint64_t file_size,
                              uint64_t *offset, uint64_t *size) {
	if (head_len < 8) {
		return false;
	}
	uint32_t magic;
	memcpy(&magic, head, 4);
	if (magic == MH_MAGIC_64) {
		struct mach_header_64 mh;
		if (head_len < sizeof mh) {
			return false;
		}
		memcpy(&mh, head, sizeof mh);
		if (mh.cputype != CPU_TYPE_ARM64 ||
		    (mh.cpusubtype & ~CPU_SUBTYPE_MASK) != CPU_SUBTYPE_ARM64_ALL) {
			return false;
		}
		*offset = 0;
		*size = file_size;
		return true;
	}
	bool wide = be32(magic) == FAT_MAGIC_64;
	if (be32(magic) != FAT_MAGIC && !wide) {
		return false;
	}
	uint32_t n;
	memcpy(&n, head + 4, 4);
	n = be32(n);
	size_t entry = wide ? sizeof(struct fat_arch_64) : sizeof(struct fat_arch);
	for (uint32_t k = 0; k < n; k++) {
		size_t at = sizeof(struct fat_header) + k * entry;
		if (at + entry > head_len) {
			return false;
		}
		uint32_t cputype, cpusubtype;
		uint64_t off, len;
		if (wide) {
			struct fat_arch_64 a;
			memcpy(&a, head + at, sizeof a);
			cputype = be32((uint32_t)a.cputype);
			cpusubtype = be32((uint32_t)a.cpusubtype);
			off = be64(a.offset);
			len = be64(a.size);
		} else {
			struct fat_arch a;
			memcpy(&a, head + at, sizeof a);
			cputype = be32((uint32_t)a.cputype);
			cpusubtype = be32((uint32_t)a.cpusubtype);
			off = be32(a.offset);
			len = be32(a.size);
		}
		if (cputype == (uint32_t)CPU_TYPE_ARM64 &&
		    (cpusubtype & ~(uint32_t)CPU_SUBTYPE_MASK) == CPU_SUBTYPE_ARM64_ALL) {
			if (off > file_size || len > file_size - off) {
				return false;
			}
			*offset = off;
			*size = len;
			return true;
		}
	}
	return false;
}

static bool pread_all(int fd, void *buf, size_t n, off_t at) {
	uint8_t *p = buf;
	while (n) {
		ssize_t r = pread(fd, p, n, at);
		if (r < 0 && errno == EINTR) {
			continue;
		}
		if (r <= 0) {
			return false;
		}
		p += r;
		at += r;
		n -= (size_t)r;
	}
	return true;
}

static bool pwrite_all(int fd, const void *buf, size_t n, off_t at) {
	const uint8_t *p = buf;
	while (n) {
		ssize_t w = pwrite(fd, p, n, at);
		if (w < 0 && errno == EINTR) {
			continue;
		}
		if (w <= 0) {
			return false;
		}
		p += w;
		at += w;
		n -= (size_t)w;
	}
	return true;
}

// The header and load commands of the thin Mach-O open on `fd`, read whole.
static uint8_t *read_commands(int fd, struct mach_header_64 *mh, char *why, size_t cap) {
	if (!pread_all(fd, mh, sizeof *mh, 0) || mh->magic != MH_MAGIC_64 ||
	    mh->cputype != CPU_TYPE_ARM64) {
		snprintf(why, cap, "not a thin arm64 Mach-O");
		return NULL;
	}
	size_t n = sizeof *mh + mh->sizeofcmds;
	uint8_t *buf = malloc(n);
	if (!buf || !pread_all(fd, buf, n, 0)) {
		free(buf);
		snprintf(why, cap, "cannot read the load commands");
		return NULL;
	}
	return buf;
}

// Each load command in turn, checked to lie inside the command area.
static struct load_command *next_command(uint8_t *cmds, const struct mach_header_64 *mh,
                                         uint32_t *k, size_t *at) {
	if (*k >= mh->ncmds) {
		return NULL;
	}
	size_t end = sizeof *mh + mh->sizeofcmds;
	if (*at + sizeof(struct load_command) > end) {
		return NULL;
	}
	struct load_command *lc = (struct load_command *)(cmds + *at);
	if (lc->cmdsize < sizeof *lc || *at + lc->cmdsize > end) {
		return NULL;
	}
	*at += lc->cmdsize;
	(*k)++;
	return lc;
}

bool oslift_macho_make_ios(const char *path, const char *identifier,
                           char cdhash[OSLIFT_CS_CDHASH_HEX], char *why, size_t cap) {
	int fd = open(path, O_RDWR);
	if (fd < 0) {
		snprintf(why, cap, "cannot open %s: %s", path, strerror(errno));
		return false;
	}
	bool ok = false;
	uint8_t *map = MAP_FAILED;
	size_t map_len = 0;
	struct mach_header_64 mh;
	uint8_t *cmds = read_commands(fd, &mh, why, cap);
	if (!cmds) {
		goto done;
	}

	// The build version is taken out where it stands and a new one appended after the last
	// command, which is what vtool -replace does; the commands behind it move up.
	size_t at = sizeof mh, bv_at = 0, bv_size = 0;
	uint32_t k = 0;
	struct load_command *lc;
	while ((lc = next_command(cmds, &mh, &k, &at))) {
		if (lc->cmd == LC_BUILD_VERSION) {
			bv_at = at - lc->cmdsize;
			bv_size = lc->cmdsize;
		}
	}
	if (k != mh.ncmds) {
		snprintf(why, cap, "load command %u runs past the command area", k);
		goto done;
	}
	if (!bv_at) {
		snprintf(why, cap, "no LC_BUILD_VERSION to rewrite");
		goto done;
	}
	struct build_version_command bv = {LC_BUILD_VERSION, sizeof bv, IOS_PLATFORM, IOS_MINOS,
	                                   IOS_SDK, 0};
	if (bv_size < sizeof bv) {
		snprintf(why, cap, "LC_BUILD_VERSION is shorter than one with no tools");
		goto done;
	}
	size_t cmds_end = sizeof mh + mh.sizeofcmds;
	memmove(cmds + bv_at, cmds + bv_at + bv_size, cmds_end - (bv_at + bv_size));
	memcpy(cmds + cmds_end - bv_size, &bv, sizeof bv);
	memset(cmds + cmds_end - bv_size + sizeof bv, 0, bv_size - sizeof bv);
	mh.sizeofcmds -= (uint32_t)(bv_size - sizeof bv);
	memcpy(cmds, &mh, sizeof mh);

	// The signature goes where the old one was, at the end of __LINKEDIT, and covers everything
	// before it.
	struct segment_command_64 *text = NULL, *linkedit = NULL;
	struct linkedit_data_command *sig = NULL;
	at = sizeof mh;
	k = 0;
	while ((lc = next_command(cmds, &mh, &k, &at))) {
		if (lc->cmd == LC_SEGMENT_64) {
			struct segment_command_64 *seg = (struct segment_command_64 *)lc;
			if (!strncmp(seg->segname, SEG_TEXT, sizeof seg->segname)) {
				text = seg;
			} else if (!strncmp(seg->segname, SEG_LINKEDIT, sizeof seg->segname)) {
				linkedit = seg;
			}
		} else if (lc->cmd == LC_CODE_SIGNATURE) {
			sig = (struct linkedit_data_command *)lc;
		}
	}
	if (!text || !linkedit || !sig) {
		snprintf(why, cap, "no %s", !text ? "__TEXT" : !linkedit ? "__LINKEDIT" :
		                                                           "LC_CODE_SIGNATURE");
		goto done;
	}
	if (sig->dataoff < linkedit->fileoff ||
	    (uint64_t)sig->dataoff + sig->datasize != linkedit->fileoff + linkedit->filesize) {
		snprintf(why, cap, "the signature is not at the end of __LINKEDIT");
		goto done;
	}
	uint64_t code_limit = sig->dataoff;
	size_t region = oslift_codesign_size(code_limit, identifier);
	sig->datasize = (uint32_t)region;
	linkedit->filesize = code_limit + region - linkedit->fileoff;
	linkedit->vmsize = (linkedit->filesize + SEGMENT_PAGE - 1) & ~(uint64_t)(SEGMENT_PAGE - 1);
	if (!pwrite_all(fd, cmds, cmds_end, 0) || ftruncate(fd, (off_t)(code_limit + region))) {
		snprintf(why, cap, "cannot write %s: %s", path, strerror(errno));
		goto done;
	}
	map_len = (size_t)(code_limit + region);
	map = mmap(NULL, map_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (map == MAP_FAILED) {
		snprintf(why, cap, "cannot map %s: %s", path, strerror(errno));
		goto done;
	}
	uint64_t flags = mh.filetype == MH_EXECUTE ? OSLIFT_CS_EXECSEG_MAIN_BINARY : 0;
	if (!oslift_codesign_write_flags(map, code_limit, region, identifier, text->fileoff,
	                                 text->filesize, flags, cdhash)) {
		snprintf(why, cap, "the signature does not fit");
		goto done;
	}
	if (msync(map, map_len, MS_SYNC)) {
		snprintf(why, cap, "cannot write %s back: %s", path, strerror(errno));
		goto done;
	}
	ok = true;
done:
	if (map != MAP_FAILED) {
		munmap(map, map_len);
	}
	free(cmds);
	close(fd);
	return ok;
}

// The kernel's order of preference among CodeDirectory hash types, weakest first.
static int hash_rank(uint8_t type) {
	switch (type) {
	case 1:  // SHA-1
		return 1;
	case 3:  // SHA-256, truncated
		return 2;
	case 2:  // SHA-256
		return 3;
	case 4:  // SHA-384
		return 4;
	default:
		return 0;
	}
}

// One hash of `n` bytes with a CodeDirectory hash type, into `digest`, which has room for the
// longest. False for a type this does not know.
static bool digest_of(uint8_t type, const void *p, size_t n, unsigned char *digest) {
	switch (type) {
	case 1:
		CC_SHA1(p, (CC_LONG)n, digest);
		return true;
	case 2:
	case 3:
		CC_SHA256(p, (CC_LONG)n, digest);
		return true;
	case 4:
		CC_SHA384(p, (CC_LONG)n, digest);
		return true;
	default:
		return false;
	}
}

// A Mach-O's arm64 slice and the CodeDirectory the kernel would judge it by.
struct signature {
	int fd;
	uint64_t base, size;
	uint8_t *blob;
	const uint8_t *cd;
	uint32_t cd_len;
	uint8_t type;
};

static void close_signature(struct signature *s) {
	free(s->blob);
	if (s->fd >= 0) {
		close(s->fd);
	}
}

static bool open_signature(const char *path, struct signature *s, char *why, size_t cap) {
	memset(s, 0, sizeof *s);
	s->fd = open(path, O_RDONLY);
	if (s->fd < 0) {
		snprintf(why, cap, "cannot open %s: %s", path, strerror(errno));
		return false;
	}
	struct stat st;
	uint8_t head[4096];
	ssize_t got = fstat(s->fd, &st) ? -1 : pread(s->fd, head, sizeof head, 0);
	if (got <= 0 ||
	    !oslift_macho_arm64_slice(head, (size_t)got, (uint64_t)st.st_size, &s->base, &s->size)) {
		snprintf(why, cap, "%s has no arm64 slice", path);
		return false;
	}
	struct mach_header_64 mh;
	if (!pread_all(s->fd, &mh, sizeof mh, (off_t)s->base) || mh.magic != MH_MAGIC_64) {
		snprintf(why, cap, "not a 64-bit Mach-O");
		return false;
	}
	uint8_t *cmds = malloc(sizeof mh + mh.sizeofcmds);
	if (!cmds || !pread_all(s->fd, cmds, sizeof mh + mh.sizeofcmds, (off_t)s->base)) {
		free(cmds);
		snprintf(why, cap, "cannot read the load commands");
		return false;
	}
	struct linkedit_data_command sig = {0, 0, 0, 0};
	size_t at = sizeof mh;
	uint32_t k = 0;
	struct load_command *lc;
	while ((lc = next_command(cmds, &mh, &k, &at))) {
		if (lc->cmd == LC_CODE_SIGNATURE) {
			memcpy(&sig, lc, sizeof sig);
		}
	}
	free(cmds);
	if (!sig.cmd || sig.dataoff + (uint64_t)sig.datasize > s->size || sig.datasize < 12) {
		snprintf(why, cap, "%s is not signed", path);
		return false;
	}
	s->blob = malloc(sig.datasize);
	if (!s->blob || !pread_all(s->fd, s->blob, sig.datasize, (off_t)(s->base + sig.dataoff))) {
		snprintf(why, cap, "cannot read the signature");
		return false;
	}
	uint32_t magic, count;
	memcpy(&magic, s->blob, 4);
	memcpy(&count, s->blob + 8, 4);
	count = be32(count);
	if (be32(magic) != 0xfade0cc0u || 12 + (uint64_t)count * 8 > sig.datasize) {
		snprintf(why, cap, "the signature is not a superblob");
		return false;
	}
	for (uint32_t i = 0; i < count; i++) {
		uint32_t type, offset;
		memcpy(&type, s->blob + 12 + i * 8, 4);
		memcpy(&offset, s->blob + 16 + i * 8, 4);
		type = be32(type);
		offset = be32(offset);
		// Slot 0 and the alternate CodeDirectory slots, 0x1000 to 0x1004.
		if (type != 0 && (type < 0x1000 || type > 0x1004)) {
			continue;
		}
		if ((uint64_t)offset + 44 > sig.datasize) {
			continue;
		}
		uint32_t cd_magic, cd_len;
		memcpy(&cd_magic, s->blob + offset, 4);
		memcpy(&cd_len, s->blob + offset + 4, 4);
		cd_len = be32(cd_len);
		if (be32(cd_magic) != 0xfade0c02u || cd_len < 44 ||
		    (uint64_t)offset + cd_len > sig.datasize) {
			continue;
		}
		uint8_t hash_type = s->blob[offset + 37];
		if (hash_rank(hash_type) > hash_rank(s->type)) {
			s->cd = s->blob + offset;
			s->cd_len = cd_len;
			s->type = hash_type;
		}
	}
	if (!s->cd) {
		snprintf(why, cap, "the signature has no CodeDirectory");
		return false;
	}
	return true;
}

bool oslift_macho_cdhash(const char *path, char cdhash[OSLIFT_CS_CDHASH_HEX], char *why,
                         size_t cap) {
	struct signature s;
	unsigned char digest[CC_SHA384_DIGEST_LENGTH];
	bool ok = open_signature(path, &s, why, cap) && digest_of(s.type, s.cd, s.cd_len, digest);
	if (ok) {
		static const char hex[] = "0123456789abcdef";
		for (size_t i = 0; i < (OSLIFT_CS_CDHASH_HEX - 1) / 2; i++) {
			cdhash[i * 2] = hex[digest[i] >> 4];
			cdhash[i * 2 + 1] = hex[digest[i] & 0xf];
		}
		cdhash[OSLIFT_CS_CDHASH_HEX - 1] = 0;
	}
	close_signature(&s);
	return ok;
}

bool oslift_macho_check_pages(const char *path, char *why, size_t cap) {
	struct signature s;
	if (!open_signature(path, &s, why, cap)) {
		close_signature(&s);
		return false;
	}
	const uint8_t *cd = s.cd;
	uint32_t hash_offset, n_slots, limit32;
	memcpy(&hash_offset, cd + 16, 4);
	memcpy(&n_slots, cd + 28, 4);
	memcpy(&limit32, cd + 32, 4);
	hash_offset = be32(hash_offset);
	n_slots = be32(n_slots);
	uint64_t limit = be32(limit32);
	uint32_t version;
	memcpy(&version, cd + 8, 4);
	// A 64-bit code limit, which replaces the 32-bit one when that is zero, is in 0x20300 and up.
	if (!limit && be32(version) >= 0x20300 && s.cd_len >= 64) {
		uint64_t limit64;
		memcpy(&limit64, cd + 56, 8);
		limit = be64(limit64);
	}
	uint8_t hash_size = cd[36], page_shift = cd[39];
	uint64_t page = page_shift ? 1ull << page_shift : 0;
	bool ok = false;
	uint8_t *buf = NULL;
	if (!page || page > (1u << 16) || limit > s.size || hash_size > CC_SHA384_DIGEST_LENGTH ||
	    (uint64_t)hash_offset + (uint64_t)n_slots * hash_size > s.cd_len ||
	    n_slots != (limit + page - 1) / page) {
		snprintf(why, cap, "the CodeDirectory does not describe this file");
		goto done;
	}
	buf = malloc((size_t)page);
	if (!buf) {
		snprintf(why, cap, "out of memory");
		goto done;
	}
	for (uint32_t i = 0; i < n_slots; i++) {
		uint64_t at = (uint64_t)i * page;
		size_t n = (size_t)(limit - at < page ? limit - at : page);
		unsigned char digest[CC_SHA384_DIGEST_LENGTH];
		if (!pread_all(s.fd, buf, n, (off_t)(s.base + at)) || !digest_of(s.type, buf, n, digest)) {
			snprintf(why, cap, "cannot hash page %u", i);
			goto done;
		}
		if (memcmp(digest, cd + hash_offset + (size_t)i * hash_size, hash_size)) {
			snprintf(why, cap, "page %u does not match its signature", i);
			goto done;
		}
	}
	ok = true;
done:
	free(buf);
	close_signature(&s);
	return ok;
}

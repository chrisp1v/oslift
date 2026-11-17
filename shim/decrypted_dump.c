// Writes every encrypted image the app loaded out decrypted, for the static tools:
// OSLIFT_DUMP_DECRYPTED=1.
//
// An App Store app's binaries are FairPlay-encrypted on disk, and their mangled names,
// descriptors and strings are all in the encrypted range, so tools/mangled.py and every other
// reader of the files sees noise. In the running process that range is plaintext. Each file is
// copied with the range replaced by what is mapped and its cryptid cleared, into the app's own
// temporary directory -- the one place its sandbox lets it write -- and each path is logged. All
// of them rather than the executable alone: ChatGPT's executable is a 600 KB stub, and its code is
// in a framework of the same name.
#include <errno.h>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <mach-o/fat.h>
#include <mach-o/loader.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <libkern/OSByteOrder.h>

// The file offset of the slice whose header is `mh`, which for a thin file is zero.
static off_t slice_offset(int fd, const struct mach_header_64 *mh) {
	struct fat_header fat;
	if (pread(fd, &fat, sizeof(fat), 0) != sizeof(fat)) {
		return -1;
	}
	if (OSSwapBigToHostInt32(fat.magic) != FAT_MAGIC) {
		return 0;
	}
	uint32_t n = OSSwapBigToHostInt32(fat.nfat_arch);
	for (uint32_t i = 0; i < n; i++) {
		struct fat_arch arch;
		if (pread(fd, &arch, sizeof(arch), (off_t)(sizeof(fat) + i * sizeof(arch))) !=
		    sizeof(arch)) {
			return -1;
		}
		if ((cpu_type_t)OSSwapBigToHostInt32((uint32_t)arch.cputype) == mh->cputype &&
		    (OSSwapBigToHostInt32((uint32_t)arch.cpusubtype) & ~CPU_SUBTYPE_MASK) ==
		        ((uint32_t)mh->cpusubtype & ~CPU_SUBTYPE_MASK)) {
			return OSSwapBigToHostInt32(arch.offset);
		}
	}
	return -1;
}

// Copies [from, to) of one file to the same offsets of the other, a piece at a time: a binary can
// be hundreds of megabytes, and this runs inside the app.
static int copy_range(int in, int out, off_t from, off_t to) {
	static char piece[1 << 20];
	while (from < to) {
		size_t want = (size_t)(to - from) < sizeof(piece) ? (size_t)(to - from) : sizeof(piece);
		ssize_t n = pread(in, piece, want, from);
		if (n <= 0 || pwrite(out, piece, (size_t)n, from) != n) {
			return 0;
		}
		from += n;
	}
	return 1;
}

static const struct encryption_info_command_64 *encryption_of(const struct mach_header_64 *mh) {
	const struct load_command *lc = (const void *)(mh + 1);
	for (uint32_t i = 0; i < mh->ncmds; i++, lc = (const void *)((const char *)lc + lc->cmdsize)) {
		if (lc->cmd == LC_ENCRYPTION_INFO_64) {
			return (const void *)lc;
		}
	}
	return NULL;
}

// The image's path inside its .app, slashes made underscores, so a framework and the executable
// it shares a name with do not overwrite each other.
static void dump_name(const char *path, char *out, size_t size) {
	const char *tmp = getenv("TMPDIR");
	const char *app = strstr(path, ".app/");
	const char *rest = app ? app + 5 : path;
	int n = snprintf(out, size, "%s/", tmp ? tmp : "/tmp");
	for (const char *p = rest; *p && n > 0 && (size_t)n + 1 < size; p++) {
		out[n++] = *p == '/' ? '_' : *p;
	}
	if (n > 0 && (size_t)n < size) {
		snprintf(out + n, size - (size_t)n, ".decrypted");
	}
}

static void dump(const struct mach_header_64 *mh, const char *path,
                 const struct encryption_info_command_64 *crypt) {
	char out[1024];
	dump_name(path, out, sizeof(out));
	int in = open(path, O_RDONLY);
	int fd = open(out, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	struct stat st;
	off_t base = in >= 0 ? slice_offset(in, mh) : -1;
	int ok = in >= 0 && fd >= 0 && !fstat(in, &st) && base >= 0;
	if (ok) {
		// The encrypted range is given in file offsets within the slice, which __TEXT maps from
		// the header on, so the same offset from the header is its plaintext.
		off_t start = base + crypt->cryptoff, end = start + crypt->cryptsize;
		off_t cryptid_at = base + ((const char *)&crypt->cryptid - (const char *)mh);
		uint32_t clear = 0;
		ok = copy_range(in, fd, 0, start) &&
		     pwrite(fd, (const char *)mh + crypt->cryptoff, crypt->cryptsize, start) ==
		         crypt->cryptsize &&
		     pwrite(fd, &clear, sizeof(clear), cryptid_at) == sizeof(clear) &&
		     copy_range(in, fd, end, st.st_size);
	}
	if (ok) {
		fprintf(stderr, "[oslift] decrypted dump: %s\n", out);
	} else {
		fprintf(stderr, "[oslift] decrypted dump: writing %s failed: %s\n", out, strerror(errno));
	}
	if (fd >= 0) close(fd);
	if (in >= 0) close(in);
}

// Every image is mapped before any initialiser runs, so the app's frameworks are all here.
__attribute__((constructor)) static void oslift_dump_decrypted(void) {
	const char *v = getenv("OSLIFT_DUMP_DECRYPTED");
	if (!v || !*v || strcmp(v, "0") == 0) {
		return;
	}
	for (uint32_t k = 0; k < _dyld_image_count(); k++) {
		const struct mach_header_64 *mh = (const void *)_dyld_get_image_header(k);
		const struct encryption_info_command_64 *crypt = mh ? encryption_of(mh) : NULL;
		const char *path = _dyld_get_image_name(k);
		if (crypt && crypt->cryptid && path) {
			dump(mh, path, crypt);
		}
	}
}

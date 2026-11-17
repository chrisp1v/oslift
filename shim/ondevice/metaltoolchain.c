// See metaltoolchain.h.
#include "metaltoolchain.h"
#include "apfsimage.h"
#include "machofile.h"
#include "oslift_layer.h"

#include <AppleArchive/AppleArchive.h>
#include <TargetConditionals.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

// The jailbreak's control tool, which oslift_hookcore.c spawns too.
#define JBCTL "/var/jb/basebin/jbctl"

// Where the toolchain sits inside the image: the volume holds Metal.xctoolchain, whose usr/metal
// has one directory per toolchain version and `current` pointing at the one in use.
#define IMAGE_TOOLCHAIN "Metal.xctoolchain/usr/metal"

// The runtime air-lld was measured opening when it links for iOS. Its siblings with the same
// _ios suffix come along: 568 KB in all for 32023, against 14 MB for every platform.
#define RUNTIME_REQUIRED "libmetal_rt_ios.a"

// Read and written in pieces this size, so neither a 181 MB fat binary nor the 907 MB image is
// ever held whole.
#define PIECE (4u << 20)

static const struct oslift_metal_asset assets[] = {
    // Read from the Mac's /System/Library/AssetsV2/com_apple_MobileAsset_MetalToolchain catalog,
    // Xcode 27.0 (27A266a): toolchain com.apple.dt.toolchain.Metal.32023.921.5, metalfe
    // 32023.921.6. The SHA-256 is the catalog's _Measurement-SHA256, and the CDN serves the same
    // value as x-amz-meta-digest-sha256; the file downloaded on the Mac matched both. Every import
    // of both arm64 slices -- 322 and 288, from libSystem, libc++, libbz2 and libarchive -- is
    // exported by the 16.5 and the 17.0 baselines; the toolchain has run on 17.0 only.
    {"27A266a",
     "https://updates.cdn-apple.com/MobileAssets2026/mobileassets/022-22694/"
     "A83C2B89-364B-4954-A45C-B86E3193F828/com_apple_MobileAsset_MetalToolchain/"
     "E0AAC6EC-858D-41B2-91C3-3E653FC184CD.aar",
     "BZmjitxr92cS+2KO6/I6/UU7o5BSVa8AitWhz8spV8Y=",
     "12e44e8047ca8ace6af3ff76d2800e4c45b2e245f15c24feeb4757400ee9ef09", 838860800, 16, 5},
};

const struct oslift_metal_asset *oslift_metal_assets(size_t *count) {
	*count = sizeof assets / sizeof *assets;
	return assets;
}

static void say(char *why, size_t cap, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void say(char *why, size_t cap, const char *fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(why, cap, fmt, ap);
	va_end(ap);
}

bool oslift_metal_find_toolchain(char opt[PATH_MAX], char linker[PATH_MAX]) {
	static const char *const dirs[] = {OSLIFT_METAL_TOOLCHAIN "/bin", OSLIFT_METAL_HAND_INSTALLED};
	for (size_t k = 0; k < sizeof dirs / sizeof *dirs; k++) {
		snprintf(opt, PATH_MAX, "%s/air-opt", dirs[k]);
		snprintf(linker, PATH_MAX, "%s/metallib", dirs[k]);
		if (!access(opt, X_OK) && !access(linker, X_OK)) {
			return true;
		}
	}
	return false;
}

// --- trust ---

bool oslift_metal_trust(const char *path, char *why, size_t cap) {
#if TARGET_OS_IPHONE
	char real[PATH_MAX], cdhash[OSLIFT_CS_CDHASH_HEX];
	if (!realpath(path, real)) {
		say(why, cap, "cannot resolve %s: %s", path, strerror(errno));
		return false;
	}
	if (!oslift_macho_cdhash(real, cdhash, why, cap)) {
		return false;
	}
	const char *argv[] = {JBCTL, "trustcache", "add", cdhash, NULL};
	posix_spawn_file_actions_t acts;
	posix_spawn_file_actions_init(&acts);
	posix_spawn_file_actions_addopen(&acts, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
	posix_spawn_file_actions_addopen(&acts, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
	pid_t pid;
	int rc = posix_spawn(&pid, argv[0], &acts, NULL, (char *const *)argv, NULL);
	posix_spawn_file_actions_destroy(&acts);
	if (rc) {
		say(why, cap, "cannot spawn %s: %s", JBCTL, strerror(rc));
		return false;
	}
	int status = 0;
	while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
	}
	if (!WIFEXITED(status) || WEXITSTATUS(status)) {
		say(why, cap, "jbctl trustcache add %s failed", cdhash);
		return false;
	}
	return true;
#else
	(void)path;
	say(why, cap, "there is no jailbreak trustcache on this platform");
	return false;
#endif
}

// --- the asset ---

static int base64_value(char c) {
	static const char alphabet[] =
	    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	const char *at = c ? strchr(alphabet, c) : NULL;
	return at ? (int)(at - alphabet) : -1;
}

static size_t base64_decode(const char *in, uint8_t *out, size_t cap) {
	size_t n = 0;
	uint32_t acc = 0;
	int bits = 0;
	for (; *in && *in != '='; in++) {
		int v = base64_value(*in);
		if (v < 0) {
			return 0;
		}
		acc = (acc << 6) | (uint32_t)v;
		bits += 6;
		if (bits >= 8) {
			bits -= 8;
			if (n == cap) {
				return 0;
			}
			out[n++] = (uint8_t)(acc >> bits);
		}
	}
	return n;
}

// A blob of the entry the outer archive is positioned on, read as a byte stream: what the nested
// archive inside it is decoded from.
struct blob_stream {
	AAArchiveStream archive;
	uint64_t left;
};

static ssize_t blob_read(void *arg, void *buf, size_t n) {
	struct blob_stream *b = arg;
	if (n > b->left) {
		n = (size_t)b->left;
	}
	if (!n) {
		return 0;
	}
	if (AAArchiveStreamReadBlob(b->archive, AA_FIELD_DAT, buf, n) < 0) {
		return -1;
	}
	b->left -= n;
	return (ssize_t)n;
}

static int blob_close(void *arg) {
	(void)arg;
	return 0;
}

static bool field_uint(AAHeader h, AAFieldKey key, uint64_t *out) {
	int i = AAHeaderGetKeyIndex(h, key);
	return i >= 0 && AAHeaderGetFieldUInt(h, (uint32_t)i, out) == 0;
}

static bool field_blob_size(AAHeader h, AAFieldKey key, uint64_t *size) {
	int i = AAHeaderGetKeyIndex(h, key);
	uint64_t offset;
	return i >= 0 && AAHeaderGetFieldBlob(h, (uint32_t)i, size, &offset) == 0;
}

static bool field_string(AAHeader h, AAFieldKey key, char *out, size_t cap) {
	int i = AAHeaderGetKeyIndex(h, key);
	size_t len = 0;
	return i >= 0 && AAHeaderGetFieldString(h, (uint32_t)i, cap, out, &len) == 0;
}

// The disk image, out of the nested archive one entry's data holds. The asset is an archive of
// archives: its top level has only metadata entries (TYP M), and each that says YOP=E -- extract --
// carries a pbzx-compressed archive of the real files as its data. The image is the one entry
// under AssetData/Restore/ whose name ends .dmg.
static int image_from_nested(AAArchiveStream outer, uint64_t size, const char *dmg, char *why,
                             size_t cap) {
	struct blob_stream b = {outer, size};
	AAByteStream raw = AACustomByteStreamOpen();
	AAByteStream plain = NULL;
	AAArchiveStream inner = NULL;
	int found = 0;
	uint8_t *piece = NULL;
	int fd = -1;
	if (!raw) {
		say(why, cap, "cannot open a stream over the nested archive");
		return -1;
	}
	AACustomByteStreamSetData(raw, &b);
	AACustomByteStreamSetReadProc(raw, blob_read);
	AACustomByteStreamSetCloseProc(raw, blob_close);
	plain = AADecompressionInputStreamOpen(raw, 0, 0);
	inner = plain ? AADecodeArchiveInputStreamOpen(plain, NULL, NULL, 0, 0) : NULL;
	if (!inner) {
		say(why, cap, "the nested archive does not decode");
		found = -1;
		goto done;
	}
	for (;;) {
		AAHeader h = NULL;
		int r = AAArchiveStreamReadHeader(inner, &h);
		if (r < 0) {
			say(why, cap, "the nested archive is damaged");
			found = -1;
			break;
		}
		if (r == 0) {
			break;
		}
		char path[512];
		uint64_t type = 0, data = 0;
		bool image = field_uint(h, AA_FIELD_TYP, &type) && type == 'F' &&
		             field_string(h, AA_FIELD_PAT, path, sizeof path) &&
		             !strncmp(path, "AssetData/Restore/", 18) && strlen(path) > 4 &&
		             !strcmp(path + strlen(path) - 4, ".dmg") &&
		             field_blob_size(h, AA_FIELD_DAT, &data);
		AAHeaderDestroy(h);
		if (!image) {
			continue;
		}
		fd = open(dmg, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		piece = malloc(PIECE);
		if (fd < 0 || !piece) {
			say(why, cap, "cannot write %s: %s", dmg, strerror(errno));
			found = -1;
			break;
		}
		while (data) {
			size_t n = data < PIECE ? (size_t)data : PIECE;
			if (AAArchiveStreamReadBlob(inner, AA_FIELD_DAT, piece, n) < 0) {
				say(why, cap, "the image's data is damaged");
				found = -1;
				break;
			}
			size_t done = 0;
			while (done < n) {
				ssize_t w = write(fd, piece + done, n - done);
				if (w < 0 && errno == EINTR) {
					continue;
				}
				if (w <= 0) {
					say(why, cap, "cannot write %s: %s", dmg, strerror(errno));
					found = -1;
					break;
				}
				done += (size_t)w;
			}
			if (found < 0) {
				break;
			}
			data -= n;
		}
		if (found == 0) {
			found = 1;
		}
		break;
	}
done:
	free(piece);
	if (fd >= 0 && close(fd) && found > 0) {
		say(why, cap, "cannot write %s: %s", dmg, strerror(errno));
		found = -1;
	}
	if (inner) {
		AAArchiveStreamClose(inner);
	}
	if (plain) {
		AAByteStreamClose(plain);
	}
	AAByteStreamClose(raw);
	return found;
}

bool oslift_metal_extract_image(const struct oslift_metal_asset *asset, const char *aar,
                                const char *dmg, char *why, size_t cap) {
	uint8_t key[64];
	size_t key_len = base64_decode(asset->key, key, sizeof key);
	if (key_len != 32) {
		say(why, cap, "the asset's key is not 32 bytes of base64");
		return false;
	}
	AAByteStream file = AAFileStreamOpenWithPath(aar, O_RDONLY, 0);
	AEAContext context = file ? AEAContextCreateWithEncryptedStream(file) : NULL;
	AAByteStream plain = NULL;
	AAArchiveStream outer = NULL;
	int found = 0;
	if (!context) {
		say(why, cap, "%s is not an encrypted archive", aar);
		goto done;
	}
	if (AEAContextSetFieldBlob(context, AEA_CONTEXT_FIELD_SYMMETRIC_KEY,
	                           AEA_CONTEXT_FIELD_REPRESENTATION_RAW, key, key_len) < 0) {
		say(why, cap, "the archive does not take a symmetric key");
		goto done;
	}
	plain = AEADecryptionInputStreamOpen(file, context, 0, 0);
	outer = plain ? AADecodeArchiveInputStreamOpen(plain, NULL, NULL, 0, 0) : NULL;
	if (!outer) {
		say(why, cap, "the key does not open %s", aar);
		goto done;
	}
	while (!found) {
		AAHeader h = NULL;
		int r = AAArchiveStreamReadHeader(outer, &h);
		if (r <= 0) {
			if (r < 0) {
				say(why, cap, "the archive is damaged");
				found = -1;
			}
			break;
		}
		uint64_t type = 0, op = 0, size = 0;
		bool nested = field_uint(h, AA_FIELD_TYP, &type) && type == 'M' &&
		              field_uint(h, AA_FIELD_C("YOP"), &op) && op == 'E' &&
		              field_blob_size(h, AA_FIELD_DAT, &size) && size > 0;
		AAHeaderDestroy(h);
		if (nested) {
			found = image_from_nested(outer, size, dmg, why, cap);
		}
	}
	if (!found) {
		say(why, cap, "the archive holds no disk image");
	}
done:
	if (outer) {
		AAArchiveStreamClose(outer);
	}
	if (plain) {
		AAByteStreamClose(plain);
	}
	if (context) {
		AEAContextDestroy(context);
	}
	if (file) {
		AAByteStreamClose(file);
	}
	memset(key, 0, sizeof key);
	return found > 0;
}

// --- the install ---

static bool mkdir_p(const char *path) {
	char tmp[PATH_MAX];
	if ((size_t)snprintf(tmp, sizeof tmp, "%s", path) >= sizeof tmp) {
		return false;
	}
	for (char *p = tmp + 1; *p; p++) {
		if (*p != '/') {
			continue;
		}
		*p = 0;
		if (mkdir(tmp, 0755) && errno != EEXIST) {
			return false;
		}
		*p = '/';
	}
	return !mkdir(tmp, 0755) || errno == EEXIST;
}

// `len` bytes of `file` from `offset`, into a new file at `dest`.
static bool copy_out(struct apfs_image *img, const struct apfs_file *file, uint64_t offset,
                     uint64_t len, const char *dest, mode_t mode, char *why, size_t cap) {
	int fd = open(dest, O_WRONLY | O_CREAT | O_TRUNC, mode);
	uint8_t *piece = malloc(PIECE);
	bool ok = fd >= 0 && piece;
	if (!ok) {
		say(why, cap, "cannot write %s: %s", dest, strerror(errno));
	}
	while (ok && len) {
		size_t n = len < PIECE ? (size_t)len : PIECE;
		ok = apfs_image_read(img, file, offset, piece, n, why, cap);
		for (size_t done = 0; ok && done < n;) {
			ssize_t w = write(fd, piece + done, n - done);
			if (w < 0 && errno == EINTR) {
				continue;
			}
			if (w <= 0) {
				say(why, cap, "cannot write %s: %s", dest, strerror(errno));
				ok = false;
				break;
			}
			done += (size_t)w;
		}
		offset += n;
		len -= n;
	}
	free(piece);
	if (fd >= 0 && (close(fd) || fchmodat(AT_FDCWD, dest, mode, 0)) && ok) {
		say(why, cap, "cannot write %s: %s", dest, strerror(errno));
		ok = false;
	}
	return ok;
}

// One of the two programs: its arm64 slice, labelled iOS and signed.
static bool install_executable(struct apfs_image *img, const char *bin, const char *name,
                               const char *into_bin, char *why, size_t cap) {
	char src[PATH_MAX], dest[PATH_MAX];
	snprintf(src, sizeof src, "%s/%s", bin, name);
	snprintf(dest, sizeof dest, "%s/%s", into_bin, name);
	struct apfs_file f;
	if (!apfs_image_lookup(img, src, &f, why, cap)) {
		return false;
	}
	uint8_t head[4096];
	size_t head_len = f.size < sizeof head ? (size_t)f.size : sizeof head;
	uint64_t offset, size;
	if (!apfs_image_read(img, &f, 0, head, head_len, why, cap)) {
		return false;
	}
	if (!oslift_macho_arm64_slice(head, head_len, f.size, &offset, &size)) {
		say(why, cap, "%s has no arm64 slice", src);
		return false;
	}
	char cdhash[OSLIFT_CS_CDHASH_HEX];
	if (!copy_out(img, &f, offset, size, dest, 0755, why, cap)) {
		return false;
	}
	if (!oslift_macho_check_pages(dest, why, cap)) {
		char what[256];
		snprintf(what, sizeof what, "%s", why);
		snprintf(why, cap, "%s as read from the image: %s", name, what);
		return false;
	}
	if (!oslift_macho_make_ios(dest, name, cdhash, why, cap)) {
		return false;
	}
	fprintf(stderr, "  %s: %llu bytes of arm64, cdhash %s\n", name, (unsigned long long)size,
	        cdhash);
	return true;
}

struct runtime_ctx {
	struct apfs_image *img;
	const char *from, *to;
	char *why;
	size_t cap;
	unsigned copied;
	bool required, failed;
};

// The iOS members of the runtime directory: *_ios.a, *_ios.rtlib, *_ios.metallib. Not _iossim,
// which is the simulator, and not _iosmac, which is Catalyst.
static bool runtime_visit(void *arg, const char *name, uint64_t id) {
	struct runtime_ctx *r = arg;
	(void)id;
	if (!strstr(name, "_ios.")) {
		return true;
	}
	char src[PATH_MAX], dest[PATH_MAX];
	snprintf(src, sizeof src, "%s/%s", r->from, name);
	snprintf(dest, sizeof dest, "%s/%s", r->to, name);
	struct apfs_file f;
	if (!apfs_image_lookup(r->img, src, &f, r->why, r->cap) || !S_ISREG(f.mode) ||
	    !copy_out(r->img, &f, 0, f.size, dest, 0644, r->why, r->cap)) {
		if (!r->why[0]) {
			say(r->why, r->cap, "%s is not a file", src);
		}
		r->failed = true;
		return false;
	}
	r->copied++;
	r->required |= !strcmp(name, RUNTIME_REQUIRED);
	return true;
}

struct name_list {
	char names[8][64];
	size_t count;
};

static bool collect_name(void *arg, const char *name, uint64_t id) {
	struct name_list *l = arg;
	(void)id;
	if (l->count < 8 && strlen(name) < sizeof l->names[0]) {
		snprintf(l->names[l->count++], sizeof l->names[0], "%s", name);
	}
	return true;
}

bool oslift_metal_install_image(const char *dmg, const char *into, char *why, size_t cap) {
	why[0] = 0;
	struct apfs_image *img = apfs_image_open(dmg, why, cap);
	if (!img) {
		return false;
	}
	bool ok = false;
	// The version in use is what `current` points at.
	char version[64], bin[PATH_MAX], clang[PATH_MAX], into_bin[PATH_MAX];
	struct apfs_file current, dir;
	if (!apfs_image_lookup(img, IMAGE_TOOLCHAIN "/current", &current, why, cap)) {
		goto done;
	}
	if (!S_ISLNK(current.mode) ||
	    !apfs_image_readlink(img, &current, version, sizeof version, why, cap) ||
	    strchr(version, '/') || !version[0] || version[0] == '.') {
		if (!why[0] || S_ISLNK(current.mode)) {
			say(why, cap, "%s/current does not name a version", IMAGE_TOOLCHAIN);
		}
		goto done;
	}
	snprintf(bin, sizeof bin, "%s/%s/bin", IMAGE_TOOLCHAIN, version);
	snprintf(clang, sizeof clang, "%s/%s/lib/clang", IMAGE_TOOLCHAIN, version);
	snprintf(into_bin, sizeof into_bin, "%s/bin", into);
	if (mkdir(into, 0755) || !mkdir_p(into_bin)) {
		say(why, cap, "cannot create %s: %s", into, strerror(errno));
		goto done;
	}
	if (!install_executable(img, bin, "air-opt", into_bin, why, cap) ||
	    !install_executable(img, bin, "air-lld", into_bin, why, cap)) {
		goto done;
	}
	// air-lld behaves as the metallib linker only when called by that name.
	char link_path[PATH_MAX];
	snprintf(link_path, sizeof link_path, "%s/metallib", into_bin);
	if (symlink("air-lld", link_path)) {
		say(why, cap, "cannot link %s: %s", link_path, strerror(errno));
		goto done;
	}

	// lib/clang/<version>/lib/darwin, the path air-lld looks in relative to itself.
	struct name_list versions = {.count = 0};
	if (!apfs_image_lookup(img, clang, &dir, why, cap) ||
	    !apfs_image_list(img, &dir, collect_name, &versions, why, cap)) {
		goto done;
	}
	if (!versions.count) {
		say(why, cap, "%s is empty", clang);
		goto done;
	}
	bool required = false;
	unsigned copied = 0;
	for (size_t k = 0; k < versions.count; k++) {
		char from[PATH_MAX], to[PATH_MAX];
		snprintf(from, sizeof from, "%s/%s/lib/darwin", clang, versions.names[k]);
		snprintf(to, sizeof to, "%s/lib/clang/%s/lib/darwin", into, versions.names[k]);
		struct apfs_file darwin;
		if (!apfs_image_lookup(img, from, &darwin, why, cap)) {
			goto done;
		}
		if (!mkdir_p(to)) {
			say(why, cap, "cannot create %s: %s", to, strerror(errno));
			goto done;
		}
		struct runtime_ctx r = {img, from, to, why, cap, 0, false, false};
		if (!apfs_image_list(img, &darwin, runtime_visit, &r, why, cap) || r.failed) {
			goto done;
		}
		copied += r.copied;
		required |= r.required;
	}
	if (!required) {
		say(why, cap, "the image has no %s", RUNTIME_REQUIRED);
		goto done;
	}
	fprintf(stderr, "  runtime: %u file(s) for iOS\n", copied);
	ok = true;
done:
	apfs_image_close(img);
	return ok;
}

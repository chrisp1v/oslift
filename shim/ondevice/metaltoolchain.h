// Apple's Metal toolchain on the device: finding it, fetching it where it is missing, and making
// the jailbreak run it.
//
// The toolchain is a MobileAsset, com.apple.MobileAsset.MetalToolchain, downloaded anonymously from
// updates.cdn-apple.com: an encrypted AppleArchive whose decryption key is in the asset catalog.
// Inside, under a layer of nesting, is a zlib-compressed UDIF disk image holding a sealed APFS
// volume, and inside that are the two programs the downgrade needs -- air-opt and air-lld -- and
// the runtime library air-lld links against. Everything else in the 3.3 GB volume is left where it
// is: the install reads only those files out of the image, never mounts it.
//
// They are macOS binaries, fat x86_64 and arm64. The arm64 slice runs on iOS 17.0 once its
// LC_BUILD_VERSION says iOS (every symbol it imports is exported there, and by 16.5 -- measured
// against the baselines, see docs/metal-on-device.md), it is ad-hoc signed, and, being an
// executable rather than a library, its cdhash has to be in the jailbreak's trustcache before it
// will run.
#ifndef OSLIFT_METALTOOLCHAIN_H
#define OSLIFT_METALTOOLCHAIN_H

#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// One downloadable toolchain build. Shipped as data because the catalog that names them could not
// be reached: the guessed mesu.apple.com URLs answer 403, and the catalog this table was read from
// came from the Mac's own MobileAsset store (gdmf.apple.com, which needs a signed request).
struct oslift_metal_asset {
	// The asset's Build, which is the Xcode build it shipped with.
	const char *build;
	const char *url;
	// ArchiveDecryptionKey from the catalog: 32 bytes, base64.
	const char *key;
	// _Measurement-SHA256 from the catalog, which is the SHA-256 of the downloaded file.
	const char *sha256;
	uint64_t size;
	// The oldest iOS whose exports were checked against what the arm64 slices import. Older ones
	// are not fetched for: 800 MB is too much to find out by downloading.
	uint16_t min_ios_major, min_ios_minor;
};

// The table, newest first.
const struct oslift_metal_asset *oslift_metal_assets(size_t *count);

// A toolchain that is installed: the one osliftmetal fetched, else the one installed by hand.
// False if neither is there.
bool oslift_metal_find_toolchain(char opt[PATH_MAX], char linker[PATH_MAX]);

// Downloads `asset` to `path`, resuming a partial file, and checks its SHA-256. Unmetered Wi-Fi
// only unless `allow_metered`: this is 800 MB, and nothing about a shader library is worth that on
// someone's data plan without their saying so. A Personal Hotspot counts as metered.
bool oslift_metal_download(const struct oslift_metal_asset *asset, const char *path,
                           bool allow_metered, char *why, size_t cap);

// Decrypts the downloaded asset and writes the disk image inside it to `dmg`.
bool oslift_metal_extract_image(const struct oslift_metal_asset *asset, const char *aar,
                                const char *dmg, char *why, size_t cap);

// Reads the toolchain out of the disk image into `into`, which must not exist yet: bin/air-opt,
// bin/air-lld, bin/metallib -> air-lld, lib/clang/<version>/lib/darwin/<the iOS runtime>. Each
// executable is thinned to arm64, marked as iOS and signed.
bool oslift_metal_install_image(const char *dmg, const char *into, char *why, size_t cap);

// Puts the cdhash of the executable at `path` (links resolved) in the jailbreak's trustcache.
// Only on the device; on a Mac there is no trustcache and this answers false.
bool oslift_metal_trust(const char *path, char *why, size_t cap);

#endif

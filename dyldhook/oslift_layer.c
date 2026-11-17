// Where the generated layer lives.
//
// The key is the size and modification time of every input, not the gap: mklayer derives a UUID
// from the symbol set, which is a fine consistency check but costs the whole 0.6 s scan to
// compute, and the point of a cache is to not do that. Every input, because one left out of the
// key keeps every app on the layer the old input built: a new mklayer or shim would reach no app
// that had already launched once.
//
// The key is the daemon's alone. SpringBoard names the bundle's link (oslift_layer_link), which the
// daemon points at the keyed layer before it resumes the app. Were SpringBoard to compute the key
// too, an update that changed the list of inputs would leave a SpringBoard not yet restarted
// naming a directory the new daemon never built, and every lifted app would run with no layer.
//
// Compiled into SpringBoard, runningboardd and the Settings pane as well as the daemon, so it is
// only this: building the layer is oslift_build.c's, which only the daemon links.
#include "oslift_layer.h"
#include "oslift_needslift.h"

#include <dirent.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define FNV_OFFSET 0xcbf29ce484222325ull

static uint64_t fnv(uint64_t h, const void *p, size_t n) {
	const unsigned char *b = p;
	for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 0x100000001b3ull;
	return h;
}

// A file's identity as far as the cache is concerned. One that is absent hashes as absent, which
// is a state of its own: a stand-in removed is as much a change as one replaced.
static uint64_t fnv_file(uint64_t h, const char *path) {
	struct stat st;
	int64_t id[2] = { -1, -1 };
	if (!stat(path, &st)) { id[0] = st.st_size; id[1] = st.st_mtimespec.tv_sec; }
	return fnv(h, id, sizeof id);
}

// Every stand-in under `dir`: a dylib directly in it, or a framework's binary one level down. The
// shim re-exports them, so what they define is part of what the layer was told the shim answers.
// Summed rather than chained, since readdir promises no order.
static uint64_t standins_hash(const char *dir, bool frameworks) {
	DIR *d = opendir(dir);
	if (!d) return 0;
	uint64_t sum = 0;
	struct dirent *e;
	while ((e = readdir(d))) {
		if (e->d_name[0] == '.') continue;
		char path[PATH_MAX];
		size_t n = strlen(e->d_name);
		if (frameworks) {
			if (n <= 10 || strcmp(e->d_name + n - 10, ".framework")) continue;
			snprintf(path, sizeof path, "%s/%s/%.*s", dir, e->d_name, (int)(n - 10), e->d_name);
		} else {
			snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
		}
		sum += fnv_file(fnv(FNV_OFFSET, e->d_name, n), path);
	}
	closedir(d);
	return sum;
}

// Read straight out of Info.plist rather than through LaunchServices: this runs in launchd's child
// and in SpringBoard, and only one of those may ask LaunchServices anything. Parsed, in either
// format: the 23 third-party App Store installs on the device this was measured on were all XML,
// but Apple's own apps and a sideload were binary.
static bool bundle_identifier(const char *bundle, char *out, size_t cap) {
	if (!oslift_bundle_identifier(bundle, out, cap)) return false;
	// A bundle id is reverse-DNS, so anything outside that set would be a path separator here.
	for (const char *c = out; *c; c++)
		if (!((*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z') ||
		      (*c >= '0' && *c <= '9') || *c == '.' || *c == '-' || *c == '_')) return false;
	return out[0] != 0;
}

bool oslift_layer_path(const char *bundle, char *out, size_t cap) {
	char exe[PATH_MAX], id[256];
	struct stat st;
	if (!oslift_bundle_executable(bundle, exe, sizeof exe) || stat(exe, &st)) return false;
	if (!bundle_identifier(bundle, id, sizeof id)) return false;

	// OSLIFT_PREVIOUS decides what the build writes into the generated stand-in directory rather
	// than into the layer, and is here for that: the build is the only thing that writes one, so a
	// table that changed has to be a different key or no stand-in it adds is ever written.
	static const char *const inputs[] = { OSLIFT_SYSTEM_VERSION_PLIST, OSLIFT_GAP_TOOL,
	                                      OSLIFT_LAYER_TOOL, OSLIFT_STUB_TOOL, OSLIFT_SHIM_PATH,
	                                      OSLIFT_REEXPORTS, OSLIFT_RENAMES, OSLIFT_OPAQUE_SELF,
	                                      OSLIFT_OPAQUE_PROTOCOLS, OSLIFT_GENERIC_REQUIREMENTS,
	                                      OSLIFT_FROZEN_LAYOUTS, OSLIFT_FROZEN_TYPES,
	                                      OSLIFT_ENUM_TAGS, OSLIFT_PREVIOUS,
	                                      OSLIFT_PACK_OVERRIDES, OSLIFT_FAMILY_TOOL,
	                                      OSLIFT_FAMILIES, OSLIFT_EQUIVALENTS,
	                                      OSLIFT_C_VARIABLES, OSLIFT_SDK_CONFORMANCES };
	uint64_t h = fnv_file(FNV_OFFSET, exe);
	for (size_t i = 0; i < sizeof inputs / sizeof *inputs; i++) h = fnv_file(h, inputs[i]);
	uint64_t libs = standins_hash(OSLIFT_STANDIN_LIBS, false);
	uint64_t fws = standins_hash(OSLIFT_STANDIN_FRAMEWORKS, true);
	h = fnv(h, &libs, sizeof libs);
	h = fnv(h, &fws, sizeof fws);
	return (size_t)snprintf(out, cap, "%s/%s/%016llx/liblayer.dylib", OSLIFT_CACHE, id,
	                        (unsigned long long)h) < cap;
}

bool oslift_layer_link(const char *bundle, char *out, size_t cap) {
	char id[256];
	if (!bundle_identifier(bundle, id, sizeof id)) return false;
	return (size_t)snprintf(out, cap, "%s/%s/%s", OSLIFT_CACHE, id, OSLIFT_LAYER_LINK) < cap;
}

bool oslift_layer_libs(const char *bundle, char *out, size_t cap) {
	char id[256];
	if (!bundle_identifier(bundle, id, sizeof id)) return false;
	return (size_t)snprintf(out, cap, "%s/%s/%s", OSLIFT_CACHE, id, OSLIFT_LAYER_LIBS) < cap;
}

bool oslift_extension_stderr(const char *bundle, char *out, size_t cap) {
	char id[256];
	if (!bundle_identifier(bundle, id, sizeof id)) return false;
	return (size_t)snprintf(out, cap, "%s/%s.stderr", OSLIFT_GATE_DIR, id) < cap;
}

bool oslift_is_layer_dir(const char *name) {
	return strlen(name) == 16 && strspn(name, "0123456789abcdef") == 16;
}

uint64_t oslift_layer_key(const char *bundle_id) {
	return fnv(FNV_OFFSET, bundle_id, strlen(bundle_id));
}

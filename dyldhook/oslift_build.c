// Building the generated layer when it is not there yet, into the path oslift_layer.c names.
//
// The daemon's alone: it spawns the generators, takes a file lock and writes into the cache, none of
// which SpringBoard has any business carrying, so SpringBoard links oslift_layer.c and not this.
#include "oslift_build.h"
#include "oslift_needslift.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <mach-o/fat.h>
#include <mach-o/loader.h>
#include <signal.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

// Long enough to cover a cold build by the other side (measured at 3-4 s), short enough to leave
// most of the launch watchdog's 20 s extension unspent.
#define BUILD_LOCK_WAIT_MS 10000
#define BUILD_LOCK_POLL_MS 100

void (*oslift_layer_log)(const char *line);

// Each generator's own wall clock, logged per spawn, so a slow build names the stage that is slow
// rather than only its total.
static double stage_seconds(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

// Where a generator's stderr goes. A launchd daemon has no stderr at all, so without this whatever
// the generators diagnose about themselves goes to a closed descriptor. The file sits beside the
// layer it was written for, so the log for a build is found by the same key the build is.
static char child_stderr[PATH_MAX];

// Spawns the tool itself, never through a shell: iOS 17.0 has no /bin/sh.
static bool run(const char *const argv[], const char *stdin_path, const char *const envp[]) {
	posix_spawn_file_actions_t acts;
	posix_spawn_file_actions_init(&acts);
	if (stdin_path) posix_spawn_file_actions_addopen(&acts, STDIN_FILENO, stdin_path, O_RDONLY, 0);
	posix_spawn_file_actions_addopen(&acts, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
	if (child_stderr[0])
		posix_spawn_file_actions_addopen(&acts, STDERR_FILENO, child_stderr,
		                                 O_WRONLY | O_CREAT | O_APPEND, 0644);
	pid_t pid = 0;
	double t0 = stage_seconds();
	int rc = posix_spawn(&pid, argv[0], &acts, NULL, (char *const *)argv, (char *const *)envp);
	posix_spawn_file_actions_destroy(&acts);
	if (rc != 0) return false;
	int status = 0;
	while (waitpid(pid, &status, 0) < 0 && errno == EINTR) { }
	if (oslift_layer_log) {
		const char *slash = strrchr(argv[0], '/');
		char line[256];
		snprintf(line, sizeof line, "%s took %.2f s", slash ? slash + 1 : argv[0],
		         stage_seconds() - t0);
		oslift_layer_log(line);
	}
	return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static bool mkdir_p(const char *path) {
	char tmp[PATH_MAX];
	if ((size_t)snprintf(tmp, sizeof tmp, "%s", path) >= sizeof tmp) return false;
	for (char *p = tmp + 1; *p; p++) {
		if (*p != '/') continue;
		*p = 0;
		if (mkdir(tmp, 0755) && errno != EEXIST) return false;
		*p = '/';
	}
	return !mkdir(tmp, 0755) || errno == EEXIST;
}

// A file at `path`, of any size.
static bool exists(const char *path) {
	struct stat st;
	return !stat(path, &st);
}

// Where the SDK says `lib`'s contents lived on this OS, if this OS has that library: the older
// install name of an OSLIFT_PREVIOUS row whose [from, until) holds this OS. iOS 18 split
// libswiftDarwin into libswift_errno, libswift_math and six more, and an app built against a newer
// SDK imports from those names symbols every OS before 18.0 exports from libswiftDarwin.
//
// Asked of the shared cache rather than with dlopen, which would leave the library and everything
// it links resident in this daemon -- the reason osliftgap is a process of its own.
static bool previous_home(const char *lib, char *out, size_t cap) {
	FILE *f = fopen(OSLIFT_PREVIOUS, "r");
	if (!f) return false;
	const char *os = oslift_system_version();
	char row[2 * PATH_MAX + 64];
	bool found = false;
	while (!found && *os && fgets(row, sizeof row, f)) {
		if (row[0] == '#') continue;
		row[strcspn(row, "\r\n")] = 0;
		char *rest = row, *field[4];
		unsigned n = 0;
		while (n < 4 && (field[n] = strsep(&rest, "\t"))) n++;
		if (n < 4 || strcmp(field[0], lib)) continue;
		if (oslift_version_compare(os, field[2]) < 0 || oslift_version_compare(os, field[3]) >= 0)
			continue;
		if (!_dyld_shared_cache_contains_path(field[1]) && !exists(field[1])) continue;
		found = (size_t)snprintf(out, cap, "%s", field[1]) < cap;
	}
	fclose(f);
	return found;
}

// Whether the stand-in at `path` re-exports `home`. One that does not, where previous_home names a
// home, is an empty stand-in written without the table -- by an older daemon, or by hand. It still
// loads, but binds only through the hook's flat lookup, and since an existing file is otherwise
// never written again, this is what has it rewritten. Read from the first slice, which in
// mkstubdylib's output, thin or fat, is within the first 32 KB.
static bool reexports(const char *path, const char *home) {
	static unsigned char head[32768];
	FILE *f = fopen(path, "rb");
	if (!f) return false;
	size_t n = fread(head, 1, sizeof head, f);
	fclose(f);
	// A fat header is big-endian, and the first slice is where its first entry says.
	size_t at = 0;
	const struct fat_header *fh = (const struct fat_header *)head;
	const struct fat_arch *fa = (const struct fat_arch *)(fh + 1);
	if (n >= sizeof *fh + sizeof *fa && __builtin_bswap32(fh->magic) == FAT_MAGIC)
		at = __builtin_bswap32(fa->offset);
	if (at > n || n - at < sizeof(struct mach_header_64)) return false;
	const struct mach_header_64 *mh = (const struct mach_header_64 *)(head + at);
	if (mh->magic != MH_MAGIC_64 || mh->sizeofcmds > n - at - sizeof *mh) return false;
	const unsigned char *lc = head + at + sizeof *mh, *end = lc + mh->sizeofcmds;
	for (uint32_t i = 0; i < mh->ncmds && end - lc >= (ptrdiff_t)sizeof(struct load_command); i++) {
		const struct load_command *c = (const struct load_command *)lc;
		if (c->cmdsize < sizeof *c || c->cmdsize > (size_t)(end - lc)) return false;
		if (c->cmd == LC_REEXPORT_DYLIB && c->cmdsize > sizeof(struct dylib_command)) {
			const struct dylib_command *d = (const struct dylib_command *)c;
			uint32_t name = d->dylib.name.offset;
			if (name < c->cmdsize &&
			    !strncmp((const char *)lc + name, home, c->cmdsize - name) &&
			    strlen(home) < c->cmdsize - name)
				return true;
		}
		lc += c->cmdsize;
	}
	return false;
}

// Stand-ins for the libraries this OS has no file for.
//
// A library the shared cache lacks resolves through DYLD_LIBRARY_PATH, so a file of ours becomes
// that library. Which ones are missing is a property of the OS and not of the app, but it is the
// app's library list that says which of them anything asks for, so this runs with the gap and
// costs a stat per absent library once the files are there.
//
// Only the strong references have to be answered, and they have to be answered or the app does not
// start: dyld refuses an image whose strong LC_LOAD_DYLIB names a path with no file, which is a
// failure with nothing in any log to say which of a hundred-odd libraries caused it. A weak one it
// leaves unbound, which is the behaviour the app was compiled to expect.
//
// Mostly nothing is exported. The symbols belong to the layer, and the hook rewrites every
// two-level ordinal to a flat lookup so they are found there -- see oslift_hookcore.c. What is
// needed is a file, and nothing more. The exception is a library previous_home finds a home for:
// its stand-in re-exports that library, so its symbols bind to the real ones by name as the linker
// would have bound them for this OS -- weak references included, because Goodnotes imports five
// of the eight Darwin splits only weakly, and with no file those imports would go unbound although
// the library they lived in has them.
//
// One the app links by @rpath because its bundle was expected to carry it -- a Swift
// back-deployment library the App Store leaves out of the variant it serves an OS that ships it --
// is this app's alone (osliftgap.c): in the shared directory it would come ahead of the copy
// another app ships. It goes into the layer's directory, `dir`, under OSLIFT_LAYER_LIBS, by the
// file name DYLD_LIBRARY_PATH matches on and with the @rpath name as its install name, and the app
// reaches it through the bundle's link to that directory.
static void generate_standins(const char *absent, const char *dir) {
	FILE *f = fopen(absent, "r");
	if (!f) return;
	char line[PATH_MAX + 32];
	unsigned made = 0, already = 0, skipped = 0;
	while (fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		char *tab = strchr(line, '\t');
		if (!tab) continue;
		*tab = 0;
		const char *strength = line, *lib = tab + 1;
		char *rpath = strchr(lib, '\t');
		if (rpath) *rpath++ = 0;
		if (!*lib) continue;
		char home[PATH_MAX];
		bool reexport = previous_home(lib, home, sizeof home);
		if (strcmp(strength, "strong") && !reexport) continue;
		const char *base = strrchr(lib, '/');
		base = base ? base + 1 : lib;
		// A framework is the same file one directory deeper, and that directory's name is what
		// DYLD_FRAMEWORK_PATH matches on, so it has to be reproduced rather than flattened: the
		// binary inside Foo.framework/Foo is an ordinary dylib whose install name is the whole
		// path. Which is why this writes one and does not decline them.
		char out[PATH_MAX], shipped[PATH_MAX], into[PATH_MAX];
		const char *fw = strstr(lib, ".framework/");
		if (rpath) {
			snprintf(shipped, sizeof shipped, "%s", "");
			snprintf(into, sizeof into, "%s/%s", dir, OSLIFT_LAYER_LIBS);
			snprintf(out, sizeof out, "%s/%s", into, base);
		} else if (fw) {
			const char *dirstart = lib;
			for (const char *p = lib; p < fw; p++)
				if (*p == '/') dirstart = p + 1;
			int dirlen = (int)(fw - dirstart) + 11;  // "<Name>.framework/"
			snprintf(shipped, sizeof shipped, "%s/%.*s%s", OSLIFT_STANDIN_FRAMEWORKS,
			         dirlen, dirstart, base);
			snprintf(into, sizeof into, "%s/Frameworks/%.*s", OSLIFT_STANDIN_GEN, dirlen - 1, dirstart);
			snprintf(out, sizeof out, "%s/%s", into, base);
		} else {
			snprintf(shipped, sizeof shipped, "%s/%s", OSLIFT_STANDIN_LIBS, base);
			snprintf(into, sizeof into, "%s", OSLIFT_STANDIN_GEN);
			snprintf(out, sizeof out, "%s/%s", into, base);
		}
		if ((*shipped && exists(shipped)) || (exists(out) && (!reexport || reexports(out, home)))) {
			already++;
			continue;
		}
		if (!mkdir_p(into)) { skipped++; continue; }
		char hash[PATH_MAX], tmp[PATH_MAX];
		// The hash is written for the record, not to be acted on: see the note on the trustcache
		// above build_layer. Beside the library rather than named after it, since a framework's
		// binary and a dylib can share a basename.
		snprintf(hash, sizeof hash, "%s.cdhash", out);
		snprintf(tmp, sizeof tmp, "%s.partial", out);
		const char *argv[] = { OSLIFT_STUB_TOOL, tmp, "--install-name", rpath ? rpath : lib,
		                       "--cdhash", hash, NULL, NULL, NULL };
		if (reexport) {
			argv[6] = "--reexport";
			argv[7] = home;
		}
		// No symbols on stdin: /dev/null is the empty set, which is what --install-name allows.
		if (!run(argv, "/dev/null", NULL)) { unlink(tmp); continue; }
		if (rename(tmp, out)) { unlink(tmp); continue; }
		made++;
		if (oslift_layer_log) {
			char note[2 * PATH_MAX + 96];
			snprintf(note, sizeof note,
			         "generated a stand-in for %s, which this OS has no file for%s%s%s", lib,
			         rpath ? " and this app's bundle leaves out" : "",
			         reexport ? ", re-exporting " : "", reexport ? home : "");
			oslift_layer_log(note);
		}
	}
	fclose(f);
	if (oslift_layer_log && (made || skipped)) {
		char note[160];
		snprintf(note, sizeof note, "stand-ins: %u generated, %u already there, %u declined",
		         made, already, skipped);
		oslift_layer_log(note);
	}
}

// Why nothing here touches the jailbreak's trustcache.
//
// A *spawned executable* needs its cdhash there -- which is why tools/runprobe.sh trust-caches
// each probe -- and a dylib does not. Measured: a layer built with different flags, so its cdhash
// is provably absent from the trustcache (0 occurrences against 24 for the normal one), dlopens
// and resolves every stand-in from an ordinary process that was never marked debugged. Dopamine
// accepts an adhoc signature on a dylib under /var/jb, which is also why this tweak's own
// OSLift.dylib and OSLiftEnv.dylib load into SpringBoard with no trustcache entry.
//
// So the adhoc signature mklayer and mkstubdylib write is all a layer or a stand-in needs, and
// nothing has to be put back after a reboot.

// What became of the gap, in one line of the daemon's log: the report's first line is its summary,
// so this is a read of one line, not a parse.
static void log_coverage(const char *path) {
	if (!oslift_layer_log) return;
	FILE *f = fopen(path, "r");
	if (!f) return;
	char line[512], note[600];
	if (fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		snprintf(note, sizeof note, "coverage %s", line);
		oslift_layer_log(note);
	}
	fclose(f);
}

// The SDK's reviewed rename families applied to this app's gap: the aliases osliftfamily finds, in
// `table`, for mklayer to publish. Optional at every step -- a package without the family file, or
// a tool that fails, costs those aliases and nothing else, so neither fails the build. The table's
// first line is the tool's summary, which goes to the daemon's log as the coverage line does.
static bool family_aliases(const char *report, const char *table, const char *const envp[]) {
	unlink(table);
	if (!exists(OSLIFT_FAMILIES)) {
		if (oslift_layer_log) oslift_layer_log("no rename families at " OSLIFT_FAMILIES);
		return false;
	}
	const char *argv[] = { OSLIFT_FAMILY_TOOL, table, "--families", OSLIFT_FAMILIES,
	                       "--gap", report, NULL };
	if (!run(argv, NULL, envp) || !exists(table)) {
		if (oslift_layer_log)
			oslift_layer_log("osliftfamily failed, so no family aliases; build.log says why");
		unlink(table);
		return false;
	}
	FILE *f = fopen(table, "r");
	char line[512], note[600];
	if (f && oslift_layer_log && fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		snprintf(note, sizeof note, "families %s", line + (line[0] == '#' ? 2 : 0));
		oslift_layer_log(note);
	}
	if (f) fclose(f);
	return true;
}

// The build itself, with the lock already held and the directory already there.
static bool build_layer(const char *bundle, const char *dir, const char *path,
                        const char **stage) {
	char gap[PATH_MAX], libs[PATH_MAX], report[PATH_MAX], hash[PATH_MAX], sels[PATH_MAX];
	char absent[PATH_MAX], imports[PATH_MAX], tmp[PATH_MAX], coverage[PATH_MAX];
	char families[PATH_MAX];
	snprintf(gap, sizeof gap, "%s/gap.txt", dir);
	snprintf(libs, sizeof libs, "%s/libs.txt", dir);
	snprintf(report, sizeof report, "%s/gap.json", dir);
	snprintf(hash, sizeof hash, "%s/cdhash.txt", dir);
	snprintf(sels, sizeof sels, "%s/selectors.txt", dir);
	snprintf(absent, sizeof absent, "%s/absent-libs.txt", dir);
	snprintf(imports, sizeof imports, "%s/imports.txt", dir);
	snprintf(tmp, sizeof tmp, "%s/liblayer.partial", dir);
	snprintf(coverage, sizeof coverage, "%s/" OSLIFT_COVERAGE_FILE, dir);
	snprintf(families, sizeof families, "%s/" OSLIFT_FAMILY_ALIASES, dir);
	snprintf(child_stderr, sizeof child_stderr, "%s/build.log", dir);

	// Each generator is a short-lived child on purpose. osliftgap dlopens every OS framework the
	// bundle imports to answer the gap; doing that in this process would leave UIKit, SwiftUI and
	// the rest resident in a root daemon for the life of the boot.
	*stage = "gap";
	// --json is the same gap written as the report the pack builder reads, per library and split
	// by whether the import was weak. osliftfamily reads it, below, for the library each symbol
	// comes from; it is also written so that building a pack for a new app or a new OS needs this
	// file copied off rather than a second analysis run on a Mac over an extracted copy of the
	// bundle. It costs nothing to produce -- the walk has already happened by then.
	char id[256];
	// --selectors is for the shim rather than for the layer: it has to know which of the method
	// stand-ins it carries this app has any use for, and it cannot see that at launch, because
	// only some of the bundle's images are loaded by the time its constructors run and the rest
	// are exactly where the selectors it would miss live.
	// --syms is every import, for mklayer to keep the ones this OS has on this OS's own.
	const char *gapargv[] = { OSLIFT_GAP_TOOL, bundle, "--gap", gap, "--libs", libs,
	                          "--json", report, "--selectors", sels, "--absent", absent,
	                          "--syms", imports, "--quiet", NULL, NULL, NULL };
	// The same identifier oslift_layer_path validated before this could run.
	if (oslift_bundle_identifier(bundle, id, sizeof id)) {
		gapargv[14] = "--bundle-id";
		gapargv[15] = id;
	}
	// Deliberately no stand-in search paths here. osliftgap decides what this OS is missing, and a
	// stand-in on its search path would answer for a library that is genuinely absent -- which is
	// also what makes --absent trustworthy enough to generate from.
	if (!run(gapargv, NULL, NULL)) return false;

	// Before mklayer, because mklayer dlopens the app's libraries, and for an absent one that is the
	// stand-in written here. The pack depends on none of them: it re-exports only what ships.
	*stage = "standins";
	generate_standins(absent, dir);

	// mklayer dlopens the pack to ask which symbols it already answers, and the pack links against
	// libraries this OS does not have -- libswiftSynchronization among them. Their stand-ins are
	// only reachable through these two variables, the same ones envhook gives the app, so without
	// them the dlopen fails and no layer is ever written.
	const char *layerenv[] = { "DYLD_LIBRARY_PATH=" OSLIFT_STANDIN_LIBS ":" OSLIFT_STANDIN_GEN,
	                           "DYLD_FRAMEWORK_PATH=" OSLIFT_STANDIN_FRAMEWORKS ":"
	                           OSLIFT_STANDIN_GEN "/Frameworks", NULL };

	// After the stand-ins and in mklayer's environment, because osliftfamily opens each library a
	// gap symbol is imported from and searches what it re-exports: for one this OS lacks, that is
	// the stand-in, and through it the library its symbols lived in before.
	*stage = "families";
	bool have_families = family_aliases(report, families, layerenv);

	*stage = "mklayer";
	const char *layerargv[] = { OSLIFT_LAYER_TOOL, tmp, "--zero", "--derive-standins",
	                            "--protocols", "--objc-classes",
	                            "--alias", OSLIFT_REEXPORTS, "--alias", OSLIFT_RENAMES,
	                            "--opaque-self", OSLIFT_OPAQUE_SELF,
	                            "--opaque-protocols", OSLIFT_OPAQUE_PROTOCOLS,
	                            "--requirements", OSLIFT_GENERIC_REQUIREMENTS,
	                            "--frozen-layouts", OSLIFT_FROZEN_LAYOUTS,
	                            "--enum-tags", OSLIFT_ENUM_TAGS,
	                            "--frozen-types", OSLIFT_FROZEN_TYPES,
	                            "--imports", imports, "--overrides", OSLIFT_PACK_OVERRIDES,
	                            // What a gap symbol means in this OS's names, for the answers
	                            // osliftfamily's aliases are not: Tab's initialisers, badge's opaque
	                            // result, a renamed protocol's conformances. Each optional.
	                            "--families", OSLIFT_FAMILIES, "--equivalents", OSLIFT_EQUIVALENTS,
	                            "--c-variables", OSLIFT_C_VARIABLES,
	                            "--sdk-conformances", OSLIFT_SDK_CONFORMANCES,
	                            "--libs", libs,
	                            "--provided-by", OSLIFT_SHIM_PATH,
	                            "--cdhash", hash, "--report", coverage, NULL, NULL, NULL };
	if (have_families) {
		size_t n = sizeof layerargv / sizeof *layerargv;
		layerargv[n - 3] = "--family-alias";
		layerargv[n - 2] = families;
	}
	if (!run(layerargv, gap, layerenv)) return false;
	log_coverage(coverage);

	// mklayer signs what it writes, so the signature costs nothing extra: it has the whole file
	// in memory and knows every offset the CodeDirectory needs.
	//
	// The cdhash is read back only as proof the signing ran -- a layer whose signature step
	// produced no hash did not sign, and that is worth failing on. Nothing acts on its value: the
	// note above says why there is no trustcache spawn here.
	*stage = "cdhash";
	char cdhash[128];
	FILE *h = fopen(hash, "r");
	if (!h) return false;
	if (!fgets(cdhash, sizeof cdhash, h)) { fclose(h); return false; }
	fclose(h);
	cdhash[strcspn(cdhash, "\r\n")] = 0;
	if (!cdhash[0]) return false;

	// Renamed into place last, so a torn build is never a file dyld will try to load.
	*stage = "rename";
	if (rename(tmp, path)) return false;
	return true;
}

// Removes one layer directory and the files in it, unless a build holds its lock. A running app
// that still maps a removed layer keeps it: the file goes, the mapping does not.
// Empties the directory open at `fd`: its files and links, and its subdirectories `depth` deep,
// each emptied first. A link is removed, never followed.
static void empty_dir(int fd, int depth) {
	DIR *s = fdopendir(fd);
	if (!s) { close(fd); return; }
	struct dirent *f;
	while ((f = readdir(s))) {
		if (!strcmp(f->d_name, ".") || !strcmp(f->d_name, "..")) continue;
		if (f->d_type != DT_DIR) { unlinkat(dirfd(s), f->d_name, 0); continue; }
		if (depth <= 0) continue;
		int sub = openat(dirfd(s), f->d_name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
		if (sub >= 0) empty_dir(sub, depth - 1);
		unlinkat(dirfd(s), f->d_name, AT_REMOVEDIR);
	}
	closedir(s);
}

// A layer's directory and what the build put in it: the layer and its reports, and the stand-ins
// only this app needs, in OSLIFT_LAYER_LIBS. Taking the files alone left that directory behind,
// and with it every superseded layer's -- thirty of them on the phone, one per rebuild.
static bool remove_layer_dir(const char *dir) {
	char lockpath[PATH_MAX];
	snprintf(lockpath, sizeof lockpath, "%s/.build.lock", dir);
	int lock = open(lockpath, O_RDWR);
	if (lock >= 0 && flock(lock, LOCK_EX | LOCK_NB)) { close(lock); return false; }
	int fd = open(dir, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
	if (fd >= 0) empty_dir(fd, 2);
	if (lock >= 0) close(lock);
	return !rmdir(dir);
}

// The directories beside a fresh build are layers for inputs that no longer exist. The key changes
// with every app update, OS update and oslift install, and nothing else would ever remove them;
// each is about 1.5 MB, most of it the selector list. One whose lock is held is in use by another
// build and is left for the next one.
static void prune_superseded(const char *dir) {
	char parent[PATH_MAX];
	snprintf(parent, sizeof parent, "%s", dir);
	char *slash = strrchr(parent, '/');
	if (!slash) return;
	*slash = 0;
	const char *keep = slash + 1;
	DIR *d = opendir(parent);
	if (!d) return;
	unsigned removed = 0;
	struct dirent *e;
	while ((e = readdir(d))) {
		if (!oslift_is_layer_dir(e->d_name) || !strcmp(e->d_name, keep)) continue;
		char sib[PATH_MAX];
		snprintf(sib, sizeof sib, "%s/%s", parent, e->d_name);
		if (remove_layer_dir(sib)) removed++;
	}
	closedir(d);
	if (oslift_layer_log && removed) {
		char note[96];
		snprintf(note, sizeof note, "removed %u superseded layer%s", removed, removed == 1 ? "" : "s");
		oslift_layer_log(note);
	}
}

bool oslift_discard_layers(const char *bundle_id, unsigned *removed, unsigned *busy) {
	*removed = *busy = 0;
	if (!*bundle_id || strchr(bundle_id, '/') || !strcmp(bundle_id, ".") ||
	    !strcmp(bundle_id, "..")) return false;
	char parent[PATH_MAX];
	if ((size_t)snprintf(parent, sizeof parent, "%s/%s", OSLIFT_CACHE, bundle_id) >= sizeof parent)
		return false;
	DIR *d = opendir(parent);
	if (!d) return false;
	struct dirent *e;
	while ((e = readdir(d))) {
		if (!oslift_is_layer_dir(e->d_name)) continue;
		char dir[PATH_MAX];
		snprintf(dir, sizeof dir, "%s/%s", parent, e->d_name);
		if (remove_layer_dir(dir)) (*removed)++;
		else (*busy)++;
	}
	closedir(d);
	// The links go with them, or they would name a layer that is gone, and keep the directory.
	char link[PATH_MAX];
	if ((size_t)snprintf(link, sizeof link, "%s/%s", parent, OSLIFT_LAYER_LINK) < sizeof link)
		unlink(link);
	if ((size_t)snprintf(link, sizeof link, "%s/%s", parent, OSLIFT_LAYER_LIBS) < sizeof link)
		unlink(link);
	// Empty only if nothing was busy, and then the app drops out of the Settings pane's list until
	// a layer is built for it again.
	rmdir(parent);
	return true;
}

// Points `link` at `target` unless it already does: a symlink made beside it and renamed over it,
// so a launch never finds the link half made.
static bool point(const char *link, const char *target) {
	char now[PATH_MAX], tmp[PATH_MAX];
	ssize_t n = readlink(link, now, sizeof now - 1);
	if (n > 0) {
		now[n] = 0;
		if (!strcmp(now, target)) return true;
	}
	if ((size_t)snprintf(tmp, sizeof tmp, "%s.%d", link, getpid()) >= sizeof tmp) return false;
	unlink(tmp);
	if (symlink(target, tmp)) return false;
	if (rename(tmp, link)) {
		unlink(tmp);
		return false;
	}
	return true;
}

// Points the bundle's links at the layer at `path`: the one SpringBoard inserts, and the directory
// it puts on DYLD_LIBRARY_PATH at the layer's own stand-ins, or away where the layer has none. The
// links' directory is made here: an app's already holds its layer, but an extension's links share
// the app's layer and so have a directory of their own with nothing else in it.
static bool point_links(const char *bundle, const char *path) {
	char link[PATH_MAX], libs[PATH_MAX], target[PATH_MAX];
	if (!oslift_layer_link(bundle, link, sizeof link) ||
	    !oslift_layer_libs(bundle, libs, sizeof libs))
		return false;
	snprintf(target, sizeof target, "%s", link);
	char *dir_end = strrchr(target, '/');
	if (!dir_end) return false;
	*dir_end = 0;
	if (!mkdir_p(target) || !point(link, path)) return false;
	snprintf(target, sizeof target, "%s", path);
	char *slash = strrchr(target, '/');
	if (!slash) return false;
	*slash = 0;
	if ((size_t)snprintf(target + strlen(target), sizeof target - strlen(target), "/%s",
	                     OSLIFT_LAYER_LIBS) >= sizeof target - strlen(target))
		return false;
	if (exists(target)) return point(libs, target);
	unlink(libs);
	return true;
}

// Takes both links away, for a bundle with no layer to give.
static void unlink_links(const char *bundle) {
	char link[PATH_MAX];
	if (oslift_layer_link(bundle, link, sizeof link)) unlink(link);
	if (oslift_layer_libs(bundle, link, sizeof link)) unlink(link);
}

// The keyed layer for `bundle`, built if it is not there yet; its path in `path`.
static bool ensure_built(const char *bundle, const char **stage, char *path, size_t cap) {
	*stage = "path";
	if (!oslift_layer_path(bundle, path, cap)) return false;
	struct stat st;
	if (!stat(path, &st) && st.st_size > 0) return true;        // already built

	*stage = "mkdir";
	char dir[PATH_MAX];
	snprintf(dir, sizeof dir, "%s", path);
	char *slash = strrchr(dir, '/');
	if (!slash) return false;
	*slash = 0;
	if (!mkdir_p(dir)) return false;

	// The prebuild sweep and a launch can want the same bundle at the same moment, and two
	// mklayers writing one path is a torn file. The wait is bounded rather than indefinite: this
	// runs with the app suspended, so a builder that wedges has to cost one degraded launch
	// instead of hanging the app. Whoever waits re-checks the file each time round, because the
	// ordinary reason this lock is contended is that the other side is about to produce it.
	*stage = "lock";
	char lockpath[PATH_MAX];
	snprintf(lockpath, sizeof lockpath, "%s/.build.lock", dir);
	int lock = open(lockpath, O_CREAT | O_RDWR, 0644);
	if (lock < 0) return false;
	bool held = false;
	for (unsigned waited = 0; waited < BUILD_LOCK_WAIT_MS; waited += BUILD_LOCK_POLL_MS) {
		if (flock(lock, LOCK_EX | LOCK_NB) == 0) { held = true; break; }
		if (!stat(path, &st) && st.st_size > 0) { close(lock); return true; }
		usleep(BUILD_LOCK_POLL_MS * 1000);
	}
	if (!held) { close(lock); return false; }

	bool built = false;
	bool ok = (!stat(path, &st) && st.st_size > 0) ||
	          (built = build_layer(bundle, dir, path, stage));
	flock(lock, LOCK_UN);
	close(lock);
	if (built) prune_superseded(dir);
	return ok;
}

// Points the links of every extension `app` ships (PlugIns and Extensions) at the app's layer at
// `path`, or takes them away when `path` is NULL. Each extension launch points its own links as
// well, but a rebuild removes the layer they named: an extension the daemon released from the gate
// and the system kept suspended, so that its dyld has not opened the layer yet, would otherwise
// find its link dangling when it runs.
static void point_extension_links(const char *app, const char *path) {
	for (const char **sub = (const char *[]){"PlugIns", "Extensions", NULL}; *sub; sub++) {
		char dir[PATH_MAX];
		if ((size_t)snprintf(dir, sizeof dir, "%s/%s", app, *sub) >= sizeof dir) continue;
		DIR *d = opendir(dir);
		if (!d) continue;
		struct dirent *e;
		while ((e = readdir(d))) {
			size_t n = strlen(e->d_name);
			char ext[PATH_MAX];
			if (n <= 6 || strcmp(e->d_name + n - 6, ".appex") ||
			    (size_t)snprintf(ext, sizeof ext, "%s/%s", dir, e->d_name) >= sizeof ext)
				continue;
			if (!path) {
				unlink_links(ext);
			} else if (!point_links(ext, path) && oslift_layer_log) {
				char note[PATH_MAX + 64];
				snprintf(note, sizeof note, "could not point the links of %s", ext);
				oslift_layer_log(note);
			}
		}
		closedir(d);
	}
}

// The link SpringBoard inserts goes to the layer this found or built, or away when there is none:
// left pointing at an older layer, the app would load one built for inputs that have changed. The
// links of the app's extensions follow it.
bool oslift_ensure_layer(const char *bundle, const char **stage) {
	char path[PATH_MAX];
	bool ok = ensure_built(bundle, stage, path, sizeof path);
	if (ok && !point_links(bundle, path)) {
		*stage = "link";
		ok = false;
	}
	if (!ok) unlink_links(bundle);
	point_extension_links(bundle, ok ? path : NULL);
	return ok;
}

// An extension loads its containing app's Frameworks, so it is lifted on the app's layer, which
// osliftgap already built over the whole bundle, the extension's own Mach-Os included. This ensures
// that layer -- building it if the app has not been launched or prebuilt yet -- and points the
// extension's own links (keyed on the extension's bundle id, which is what envhook names for it) at
// it, so the extension's dyld inserts the same layer and reaches the same per-app stand-ins. On
// false the extension's links are taken away and it launches with the pack alone.
bool oslift_ensure_extension_layer(const char *ext_bundle, const char *app_bundle,
                                   const char **stage) {
	char path[PATH_MAX];
	bool ok = ensure_built(app_bundle, stage, path, sizeof path);
	if (ok && !point_links(ext_bundle, path)) {
		*stage = "link";
		ok = false;
	}
	if (!ok) unlink_links(ext_bundle);
	return ok;
}

// --- shader libraries ---
//
// Where the rebuild runs. Both places, because each covers what the other cannot:
//
//   * The prebuild sweep, which follows an install, queues the bundle for a background rebuild
//     with no time limit. That is the ordinary path, and it never makes a launch wait: one
//     library costs 0.26 s on the A13 (measured, GN5App's two modules), Goodnotes' four about
//     a second, but an app with a few hundred modules would take minutes, and the sweep runs on
//     this daemon's only thread, the one that resumes suspended apps.
//   * The launch window, for an app whose libraries were not rebuilt yet -- installed before the
//     toolchain arrived, or launched straight after installing. It is bounded: the launch is
//     suspended inside a 20 s watchdog extension, a cold layer build already takes 3-4 s of it,
//     and what does not fit goes back on the queue rather than make the app wait. A library that
//     does not get done is served clamped this once.
//
// A launch outranks the background: osliftmetal holds one lock for its whole run, so a background
// rebuild of another app would otherwise spend the launch's budget waiting. It is stopped and its
// bundle requeued; every library it finished is kept.

// The environment osliftmetal and the toolchain run in. This daemon's own is launchd's, which
// says nothing useful, and NSURLSession wants a home.
static const char *const metal_env[] = {"PATH=/var/jb/usr/bin:/usr/bin:/bin", "HOME=/var/root",
                                        "TMPDIR=" OSLIFT_CACHE "/tmp", NULL};

// A launch-window run that overruns its deadline by this much is killed: osliftmetal checks the
// deadline before every module, so only a module that will not finish can get here.
#define METAL_GRACE_S 2.0
// Below this there is no point starting: the first module alone costs about a tenth of a second.
#define METAL_MIN_BUDGET_S 0.5

#define METAL_QUEUE 32
static char metal_queue[METAL_QUEUE][PATH_MAX];
static size_t metal_queued;
static pid_t metal_worker;
static char metal_working[PATH_MAX];
static pid_t metal_fetcher;

#define METAL_FETCH_LOG OSLIFT_CACHE "/metal-fetch.log"

// osliftmetal's exit statuses (osliftmetal.c).
#define METAL_DONE 0
#define METAL_AGAIN 2
#define METAL_NO_TOOLCHAIN 3

static void metal_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void metal_log(const char *fmt, ...) {
	if (!oslift_layer_log) return;
	char line[PATH_MAX + 160];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(line, sizeof line, fmt, ap);
	va_end(ap);
	oslift_layer_log(line);
}

// The record beside the bundle's layer, and the directory it is in.
static bool metal_record(const char *bundle, char *dir, size_t dir_cap, char *record,
                         size_t record_cap) {
	char path[PATH_MAX];
	if (!oslift_layer_path(bundle, path, sizeof path)) return false;
	char *slash = strrchr(path, '/');
	if (!slash) return false;
	*slash = 0;
	return (size_t)snprintf(dir, dir_cap, "%s", path) < dir_cap &&
	       (size_t)snprintf(record, record_cap, "%s/%s", path, OSLIFT_METALLIBS_RECORD) < record_cap;
}

// In a process group of its own, so that stopping it stops the toolchain it is running too.
static pid_t metal_spawn(const char *const argv[], const char *log) {
	posix_spawn_file_actions_t acts;
	posix_spawn_file_actions_init(&acts);
	posix_spawn_file_actions_addopen(&acts, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
	posix_spawn_file_actions_addopen(&acts, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
	posix_spawn_file_actions_addopen(&acts, STDERR_FILENO, log, O_WRONLY | O_CREAT | O_APPEND,
	                                 0644);
	posix_spawnattr_t attr;
	posix_spawnattr_init(&attr);
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP);
	posix_spawnattr_setpgroup(&attr, 0);
	pid_t pid = 0;
	int rc = posix_spawn(&pid, argv[0], &acts, &attr, (char *const *)argv,
	                     (char *const *)metal_env);
	posix_spawnattr_destroy(&attr);
	posix_spawn_file_actions_destroy(&acts);
	return rc ? -1 : pid;
}

static void metal_stop(pid_t pid) {
	killpg(pid, SIGKILL);
	while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) { }
}

// The Metal toolchain, fetched once, in the background: 800 MB on Wi-Fi is minutes, and nothing
// waits for it. osliftmetal refuses to start a second fetch and backs off after a failed one, so
// asking again on every launch that finds no toolchain costs a spawn.
static void metal_fetch(void) {
	if (metal_fetcher > 0 || !mkdir_p(OSLIFT_CACHE)) return;
	const char *argv[] = {OSLIFT_METAL_TOOL, "fetch", NULL};
	metal_fetcher = metal_spawn(argv, METAL_FETCH_LOG);
	if (metal_fetcher > 0)
		metal_log("no Metal toolchain on this device: fetching one, see %s", METAL_FETCH_LOG);
}

static void metal_enqueue(const char *bundle, bool front) {
	if (metal_worker > 0 && !strcmp(metal_working, bundle)) return;
	for (size_t i = 0; i < metal_queued; i++)
		if (!strcmp(metal_queue[i], bundle)) return;
	// Full: the next sweep or launch of the ones left out queues them again.
	if (metal_queued == METAL_QUEUE) return;
	if (front) {
		memmove(metal_queue[1], metal_queue[0], metal_queued * sizeof metal_queue[0]);
		snprintf(metal_queue[0], sizeof metal_queue[0], "%s", bundle);
	} else {
		snprintf(metal_queue[metal_queued], sizeof metal_queue[0], "%s", bundle);
	}
	metal_queued++;
}

void oslift_queue_metallibs(const char *bundle) {
	char dir[PATH_MAX], record[PATH_MAX];
	if (!metal_record(bundle, dir, sizeof dir, record, sizeof record) || exists(record)) return;
	metal_enqueue(bundle, false);
}

static const char *metal_outcome(int status) {
	if (status < 0) return "could not be started";
	if (WIFSIGNALED(status)) return "was stopped";
	switch (WEXITSTATUS(status)) {
	case METAL_DONE: return "rebuilt every library that needed it";
	case METAL_AGAIN: return "stopped early and will be run again";
	case METAL_NO_TOOLCHAIN: return "has libraries waiting for the Metal toolchain";
	default: return "failed";
	}
}

void oslift_metal_tick(void) {
	int status = 0;
	if (metal_fetcher > 0 && waitpid(metal_fetcher, &status, WNOHANG) == metal_fetcher) {
		metal_fetcher = 0;
		metal_log("Metal toolchain fetch %s; see %s",
		          WIFEXITED(status) && WEXITSTATUS(status) == 0 ? "finished" : "did not finish",
		          METAL_FETCH_LOG);
	}
	if (metal_worker > 0 && waitpid(metal_worker, &status, WNOHANG) == metal_worker) {
		metal_worker = 0;
		metal_log("shader libraries of %s: %s", metal_working, metal_outcome(status));
		if (WIFEXITED(status) && WEXITSTATUS(status) == METAL_NO_TOOLCHAIN) metal_fetch();
	}
	while (metal_worker <= 0 && metal_queued) {
		char bundle[PATH_MAX], dir[PATH_MAX], record[PATH_MAX], log[PATH_MAX];
		snprintf(bundle, sizeof bundle, "%s", metal_queue[0]);
		metal_queued--;
		memmove(metal_queue[0], metal_queue[1], metal_queued * sizeof metal_queue[0]);
		if (!metal_record(bundle, dir, sizeof dir, record, sizeof record) || exists(record) ||
		    !mkdir_p(dir))
			continue;
		snprintf(log, sizeof log, "%s/build.log", dir);
		const char *argv[] = {OSLIFT_METAL_TOOL, "prepare", bundle, "--os",
		                      oslift_system_version(), "--record", record, NULL};
		metal_worker = metal_spawn(argv, log);
		if (metal_worker > 0) snprintf(metal_working, sizeof metal_working, "%s", bundle);
	}
}

bool oslift_ensure_metallibs(const char *bundle, double budget, const char **stage) {
	*stage = "path";
	char dir[PATH_MAX], record[PATH_MAX];
	if (!metal_record(bundle, dir, sizeof dir, record, sizeof record)) return false;
	// One stat on every launch after the first.
	if (exists(record)) return true;

	if (metal_worker > 0) {
		metal_stop(metal_worker);
		metal_worker = 0;
		metal_enqueue(metal_working, true);
	}
	if (budget < METAL_MIN_BUDGET_S) {
		*stage = "no time left in the launch window";
		metal_enqueue(bundle, true);
		return false;
	}
	*stage = "mkdir";
	if (!mkdir_p(dir)) return false;

	*stage = "osliftmetal";
	char log[PATH_MAX], deadline[32];
	snprintf(log, sizeof log, "%s/build.log", dir);
	snprintf(deadline, sizeof deadline, "%.1f", budget);
	const char *argv[] = {OSLIFT_METAL_TOOL, "prepare", bundle, "--os", oslift_system_version(),
	                      "--record", record, "--deadline", deadline, NULL};
	double t0 = stage_seconds();
	pid_t pid = metal_spawn(argv, log);
	if (pid < 0) return false;
	int status = 0;
	for (;;) {
		pid_t r = waitpid(pid, &status, WNOHANG);
		if (r == pid) break;
		if (r < 0 && errno != EINTR) return false;
		if (stage_seconds() - t0 > budget + METAL_GRACE_S) {
			metal_stop(pid);
			*stage = "osliftmetal overran the launch window and was stopped";
			metal_enqueue(bundle, true);
			return false;
		}
		usleep(20 * 1000);
	}
	if (oslift_layer_log) {
		char line[96];
		snprintf(line, sizeof line, "osliftmetal took %.2f s", stage_seconds() - t0);
		oslift_layer_log(line);
	}
	if (!WIFEXITED(status)) return false;
	switch (WEXITSTATUS(status)) {
	case METAL_DONE:
		return true;
	case METAL_AGAIN:
		*stage = "out of time; the rest is queued";
		metal_enqueue(bundle, true);
		return false;
	case METAL_NO_TOOLCHAIN:
		*stage = "no Metal toolchain yet";
		metal_fetch();
		return false;
	default:
		*stage = "osliftmetal failed; see build.log";
		return false;
	}
}

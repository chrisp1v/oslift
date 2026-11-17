// osliftmetal: rebuilds an app's shader libraries for the OS it is about to run on, and fetches the
// Metal toolchain that does the rebuilding where the device has none.
//
//   osliftmetal prepare <App.app> [--os 17.0] [--deadline <s>] [--record <file>] [--out <dir>]
//                       [--opt <air-opt> --linker <metallib>] [--tmp <dir>]
//   osliftmetal fetch [--force] [--allow-metered]
//   osliftmetal download --to <file> [--asset <build>] [--allow-metered]
//   osliftmetal install (--aar <file> | --dmg <file>) --into <dir> [--asset <build>]
//   osliftmetal trust
//
// The daemon spawns `prepare` for every app it builds a layer for, and `fetch` when prepare says a
// library needs a toolchain this device does not have. `download` and `install` are fetch's two
// halves with the paths given rather than fixed, which is how they are checked on a Mac. `trust`
// re-adds the installed toolchain's cdhashes by hand.
//
// --allow-metered lets the 800 MB download use a metered network -- cellular, Low Data Mode or a
// Personal Hotspot, which iOS marks expensive. Never the daemon's choice: it is for a person who
// has decided their data plan can take it, at the command line.
//
// prepare exits 0 when every library this OS cannot load has a rebuilt one, or failed in a way that
// would fail the same way again -- the record is written then, and the app is not looked at again
// until it, the OS or oslift changes. It exits 2 when it stopped early for a reason that may not
// hold next time (the deadline, or a tool that was killed), and 3 when a library needs rebuilding
// and there is no toolchain. Neither writes the record, so the next build tries again.
#include "metallib.h"
#include "metal_prepared.h"
#include "metaltoolchain.h"

#include <TargetConditionals.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <notify.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "oslift_needslift.h"

extern char **environ;

#define EXIT_DONE 0
#define EXIT_ERROR 1
#define EXIT_AGAIN 2
#define EXIT_NO_TOOLCHAIN 3

// Where the asset is downloaded and unpacked, and kept between attempts so a failed install does
// not cost the download again.
#define DOWNLOAD_DIR OSLIFT_CACHE "/metal-download"
// Scratch for the downgrade's intermediate modules.
#define SCRATCH_DIR OSLIFT_CACHE "/tmp"

// A rebuilt library no record names is removed only once it is this old. The daemon runs one
// prepare at a time, but a run by hand can overlap one, and between writing its libraries and
// writing its record a run's libraries are named by nothing.
#define PRUNE_AGE_S (24 * 3600)

// A failed fetch is not retried for this long. The daemon asks for one whenever a launch finds a
// library with no toolchain to rebuild it, and without this every launch on a device off Wi-Fi
// would spawn a download that cannot happen.
#define FETCH_BACKOFF_S (30 * 60)

static int usage(void) {
	fprintf(stderr,
	        "usage: osliftmetal prepare <App.app> [--os 17.0] [--deadline <s>] [--record <file>]"
	        " [--out <dir>] [--opt <air-opt> --linker <metallib>] [--tmp <dir>]\n"
	        "       osliftmetal fetch [--force] [--allow-metered]\n"
	        "       osliftmetal download --to <file> [--asset <build>] [--allow-metered]\n"
	        "       osliftmetal install (--aar <file> | --dmg <file>) --into <dir>"
	        " [--asset <build>]\n"
	        "       osliftmetal trust\n");
	return EXIT_ERROR;
}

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

// Runs a toolchain program the way metallib.c asks, and on the device gives it a second chance:
// an executable whose cdhash is not in the jailbreak's trustcache is SIGKILLed at exec, and that
// trustcache is kernel memory, emptied by every reboot. Adding the hash on demand is what keeps
// a toolchain installed before the last reboot working, and costs nothing while it already is.
static int spawn_wait(const char *const argv[], const char *stderr_path) {
	posix_spawn_file_actions_t acts;
	posix_spawn_file_actions_init(&acts);
	posix_spawn_file_actions_addopen(&acts, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
	posix_spawn_file_actions_addopen(&acts, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
	posix_spawn_file_actions_addopen(&acts, STDERR_FILENO, stderr_path,
	                                 O_WRONLY | O_CREAT | O_TRUNC, 0644);
	pid_t pid = 0;
	int rc = posix_spawn(&pid, argv[0], &acts, NULL, (char *const *)argv, environ);
	posix_spawn_file_actions_destroy(&acts);
	if (rc != 0) {
		return -1;
	}
	int status = 0;
	while (waitpid(pid, &status, 0) < 0) {
		if (errno != EINTR) {
			return -1;
		}
	}
	return status;
}

static int run_tool(const char *const argv[], const char *stderr_path) {
	int status = spawn_wait(argv, stderr_path);
#if TARGET_OS_IPHONE
	// Refused at the spawn itself or killed at exec: which of the two an untrusted executable
	// gets has not been pinned down, so both are taken as the cue.
	if (status < 0 || (WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL)) {
		char why[256];
		if (oslift_metal_trust(argv[0], why, sizeof why)) {
			fprintf(stderr, "  %s did not start; trusted it and ran it again\n", argv[0]);
			status = spawn_wait(argv, stderr_path);
		} else {
			fprintf(stderr, "  %s did not start and could not be trusted: %s\n", argv[0], why);
		}
	}
#endif
	return status;
}

static bool remove_tree(const char *path) {
	struct stat st;
	if (lstat(path, &st)) {
		return errno == ENOENT;
	}
	if (!S_ISDIR(st.st_mode)) {
		return !unlink(path);
	}
	DIR *d = opendir(path);
	if (!d) {
		return false;
	}
	struct dirent *e;
	bool ok = true;
	while ((e = readdir(d))) {
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) {
			continue;
		}
		char child[PATH_MAX];
		snprintf(child, sizeof child, "%s/%s", path, e->d_name);
		ok = remove_tree(child) && ok;
	}
	closedir(d);
	return !rmdir(path) && ok;
}

// --- prepare ---

struct paths {
	char **v;
	size_t count, cap;
};

static bool push_path(struct paths *p, const char *s) {
	if (p->count == p->cap) {
		size_t cap = p->cap ? p->cap * 2 : 32;
		char **v = realloc(p->v, cap * sizeof *v);
		if (!v) {
			return false;
		}
		p->v = v;
		p->cap = cap;
	}
	return (p->v[p->count] = strdup(s)) != NULL && ++p->count;
}

static void free_paths(struct paths *p) {
	for (size_t k = 0; k < p->count; k++) {
		free(p->v[k]);
	}
	free(p->v);
	memset(p, 0, sizeof *p);
}

static int by_string(const void *a, const void *b) {
	return strcmp(*(char *const *)a, *(char *const *)b);
}

static bool has_suffix(const char *s, const char *suffix) {
	size_t n = strlen(s), k = strlen(suffix);
	return n >= k && !strcmp(s + n - k, suffix);
}

// Every .metallib under `dir`. Links are not followed, so a bundle cannot point this at anything
// outside itself.
static void find_metallibs(const char *dir, struct paths *out) {
	DIR *d = opendir(dir);
	if (!d) {
		return;
	}
	struct dirent *e;
	while ((e = readdir(d))) {
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) {
			continue;
		}
		char path[PATH_MAX];
		if ((size_t)snprintf(path, sizeof path, "%s/%s", dir, e->d_name) >= sizeof path) {
			continue;
		}
		struct stat st;
		if (lstat(path, &st)) {
			continue;
		}
		if (S_ISDIR(st.st_mode)) {
			find_metallibs(path, out);
		} else if (S_ISREG(st.st_mode) && has_suffix(e->d_name, ".metallib")) {
			push_path(out, path);
		}
	}
	closedir(d);
}

static bool parse_version(const char *s, unsigned *major, unsigned *minor) {
	char *end;
	unsigned long a = strtoul(s, &end, 10);
	if (end == s) {
		return false;
	}
	unsigned long b = 0;
	if (*end == '.') {
		const char *m = end + 1;
		b = strtoul(m, &end, 10);
		if (end == m) {
			return false;
		}
	}
	*major = (unsigned)a;
	*minor = (unsigned)b;
	return true;
}

// The OS this runs on, as iOS reports it; on a Mac this is the Mac's, which is why the Mac check
// passes --os.
static bool running_os(unsigned *major, unsigned *minor) {
	char v[32];
	size_t n = sizeof v;
	return !sysctlbyname("kern.osproductversion", v, &n, NULL, 0) && parse_version(v, major, minor);
}

static bool write_atomically(const char *path, const void *p, size_t n) {
	char tmp[PATH_MAX];
	if ((size_t)snprintf(tmp, sizeof tmp, "%s.partial.%d", path, (int)getpid()) >= sizeof tmp) {
		return false;
	}
	int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0) {
		return false;
	}
	const uint8_t *b = p;
	size_t left = n;
	while (left) {
		ssize_t w = write(fd, b, left);
		if (w < 0 && errno == EINTR) {
			continue;
		}
		if (w <= 0) {
			close(fd);
			unlink(tmp);
			return false;
		}
		b += w;
		left -= (size_t)w;
	}
	// The app reads these as mobile, and this runs as root.
	if (fchmod(fd, 0644) || close(fd) || rename(tmp, path)) {
		unlink(tmp);
		return false;
	}
	return true;
}

static bool exists(const char *path) {
	struct stat st;
	return !stat(path, &st);
}

// Every name the records beside the layers mention. The layer directories are
// OSLIFT_CACHE/<bundle id>/<key>/, two levels down.
static void recorded_names(struct paths *out) {
	DIR *ids = opendir(OSLIFT_CACHE);
	if (!ids) {
		return;
	}
	struct dirent *id;
	while ((id = readdir(ids))) {
		if (id->d_name[0] == '.') {
			continue;
		}
		char dir[PATH_MAX];
		snprintf(dir, sizeof dir, "%s/%s", OSLIFT_CACHE, id->d_name);
		DIR *keys = opendir(dir);
		if (!keys) {
			continue;
		}
		struct dirent *key;
		while ((key = readdir(keys))) {
			if (key->d_name[0] == '.') {
				continue;
			}
			char record[PATH_MAX];
			snprintf(record, sizeof record, "%s/%s/%s", dir, key->d_name, OSLIFT_METALLIBS_RECORD);
			FILE *f = fopen(record, "r");
			if (!f) {
				continue;
			}
			char line[128];
			while (fgets(line, sizeof line, f)) {
				line[strcspn(line, "\r\n")] = 0;
				if (line[0]) {
					push_path(out, line);
				}
			}
			fclose(f);
		}
		closedir(keys);
	}
	closedir(ids);
}

// Rebuilt libraries no layer's record names any more: the app was updated and its library changed,
// or the OS moved to another row. Their layers were removed by the build that superseded them,
// which is what takes them off the list.
static void prune(void) {
	struct paths keep = {0};
	recorded_names(&keep);
	DIR *d = opendir(OSLIFT_METALLIBS);
	if (!d) {
		free_paths(&keep);
		return;
	}
	time_t now = time(NULL);
	unsigned removed = 0;
	struct dirent *e;
	while ((e = readdir(d))) {
		if (e->d_name[0] == '.') {
			continue;
		}
		bool named = false;
		for (size_t k = 0; k < keep.count && !named; k++) {
			named = !strcmp(keep.v[k], e->d_name);
		}
		char path[PATH_MAX];
		struct stat st;
		snprintf(path, sizeof path, "%s/%s", OSLIFT_METALLIBS, e->d_name);
		if (named || lstat(path, &st) || !S_ISREG(st.st_mode) ||
		    now - st.st_mtime < PRUNE_AGE_S) {
			continue;
		}
		if (!unlink(path)) {
			removed++;
		}
	}
	closedir(d);
	free_paths(&keep);
	if (removed) {
		fprintf(stderr, "metallibs: removed %u no layer names any more\n", removed);
	}
}

// One lock for everything that writes rebuilt libraries, held for the whole run. Waits for it
// until the deadline, since the ordinary reason it is held is another prepare about to finish.
static int take_lock(const char *dir, double deadline) {
	char path[PATH_MAX];
	snprintf(path, sizeof path, "%s/.lock", dir);
	int fd = open(path, O_CREAT | O_RDWR, 0644);
	if (fd < 0) {
		return -1;
	}
	while (flock(fd, LOCK_EX | LOCK_NB)) {
		if (deadline > 0 && oslift_metal_now() >= deadline) {
			close(fd);
			return -1;
		}
		usleep(100 * 1000);
	}
	return fd;
}

static int prepare(int argc, char **argv) {
	const char *bundle = NULL, *os = NULL, *record = NULL, *out_dir = NULL, *opt = NULL;
	const char *linker = NULL, *tmp = NULL;
	double budget = 0;
	for (int i = 0; i < argc; i++) {
		const char *a = argv[i];
		const char *v = i + 1 < argc ? argv[i + 1] : NULL;
		if (!strcmp(a, "--os") && v) {
			os = v, i++;
		} else if (!strcmp(a, "--deadline") && v) {
			budget = strtod(v, NULL), i++;
		} else if (!strcmp(a, "--record") && v) {
			record = v, i++;
		} else if (!strcmp(a, "--out") && v) {
			out_dir = v, i++;
		} else if (!strcmp(a, "--opt") && v) {
			opt = v, i++;
		} else if (!strcmp(a, "--linker") && v) {
			linker = v, i++;
		} else if (!strcmp(a, "--tmp") && v) {
			tmp = v, i++;
		} else if (a[0] != '-' && !bundle) {
			bundle = a;
		} else {
			return usage();
		}
	}
	if (!bundle || (!opt) != (!linker)) {
		return usage();
	}
	double started = oslift_metal_now();
	double deadline = budget > 0 ? started + budget : 0;

	unsigned major, minor;
	if (os ? !parse_version(os, &major, &minor) : !running_os(&major, &minor)) {
		fprintf(stderr, "cannot tell which OS this is for\n");
		return EXIT_ERROR;
	}
	const struct oslift_metal_limits *row = oslift_metal_limits_for(major, minor);
	bool default_out = !out_dir;
	if (!out_dir) {
		out_dir = OSLIFT_METALLIBS;
	}
	if (!tmp) {
		tmp = SCRATCH_DIR;
	}
	if (!mkdir_p(out_dir) || !mkdir_p(tmp)) {
		fprintf(stderr, "cannot create %s or %s: %s\n", out_dir, tmp, strerror(errno));
		return EXIT_ERROR;
	}
	int lock = take_lock(out_dir, deadline);
	if (lock < 0) {
		fprintf(stderr, "metallibs: %s is locked by another run\n", out_dir);
		return EXIT_AGAIN;
	}
	// With the lock held nothing else is downgrading, so any scratch directory still here is from
	// a run the daemon stopped to make way for a launch.
	DIR *scratch = opendir(tmp);
	if (scratch) {
		struct dirent *e;
		while ((e = readdir(scratch))) {
			if (!strncmp(e->d_name, "metaldown_", 10)) {
				char stale[PATH_MAX];
				snprintf(stale, sizeof stale, "%s/%s", tmp, e->d_name);
				remove_tree(stale);
			}
		}
		closedir(scratch);
	}

	struct paths libs = {0}, names = {0};
	find_metallibs(bundle, &libs);
	qsort(libs.v, libs.count, sizeof *libs.v, by_string);

	struct oslift_metal_tools tools = {opt, linker, run_tool};
	char found_opt[PATH_MAX], found_linker[PATH_MAX];
	bool looked = false, have_tools = opt != NULL;
	unsigned loadable = 0, rebuilt = 0, already = 0, failed = 0, deferred = 0, waiting = 0;
	size_t prefix = strlen(bundle) + 1;
	for (size_t k = 0; k < libs.count && row; k++) {
		const char *path = libs.v[k];
		const char *rel = strlen(path) > prefix ? path + prefix : path;
		int fd = open(path, O_RDONLY);
		struct stat st;
		if (fd < 0 || fstat(fd, &st) || st.st_size <= 0) {
			if (fd >= 0) {
				close(fd);
			}
			fprintf(stderr, "  %s: cannot be read\n", rel);
			failed++;
			continue;
		}
		size_t len = (size_t)st.st_size;
		uint8_t *buf = mmap(NULL, len, PROT_READ, MAP_PRIVATE, fd, 0);
		close(fd);
		if (buf == MAP_FAILED) {
			fprintf(stderr, "  %s: cannot be mapped\n", rel);
			failed++;
			continue;
		}
		if (!oslift_metallib_too_new(buf, len, row)) {
			fprintf(stderr, "  %s: already loadable, left alone\n", rel);
			loadable++;
			munmap(buf, len);
			continue;
		}
		char name[OSLIFT_METALLIB_NAME_MAX], dest[PATH_MAX];
		oslift_metallib_prepared_name(buf, len, row, name);
		snprintf(dest, sizeof dest, "%s/%s", out_dir, name);
		if (exists(dest)) {
			fprintf(stderr, "  %s: rebuilt before, %s\n", rel, name);
			push_path(&names, name);
			already++;
			munmap(buf, len);
			continue;
		}
		if (!looked && !have_tools) {
			looked = true;
			have_tools = oslift_metal_find_toolchain(found_opt, found_linker);
			tools.opt = found_opt;
			tools.linker = found_linker;
		}
		if (!have_tools) {
			fprintf(stderr, "  %s: needs rebuilding, and there is no Metal toolchain\n", rel);
			waiting++;
			munmap(buf, len);
			continue;
		}
		if (deadline > 0 && oslift_metal_now() >= deadline) {
			fprintf(stderr, "  %s: out of time, left for the next build\n", rel);
			deferred++;
			munmap(buf, len);
			continue;
		}
		uint8_t *out = NULL;
		size_t out_len = 0;
		char why[320];
		double t0 = oslift_metal_now();
		enum oslift_metallib_result r = oslift_metallib_downgrade(
		    buf, len, row, &tools, tmp, deadline, &out, &out_len, why, sizeof why);
		if (r == OSLIFT_METALLIB_REBUILT && !oslift_metallib_verify(buf, len, out, out_len, why,
		                                                            sizeof why)) {
			r = OSLIFT_METALLIB_FAILED;
		}
		if (r == OSLIFT_METALLIB_REBUILT && !write_atomically(dest, out, out_len)) {
			snprintf(why, sizeof why, "could not write %s: %s", dest, strerror(errno));
			r = OSLIFT_METALLIB_FAILED;
		}
		free(out);
		munmap(buf, len);
		switch (r) {
		case OSLIFT_METALLIB_REBUILT:
			fprintf(stderr, "  %s: downgraded, relinked and reflection grafted in %.2f s, %s\n",
			        rel, oslift_metal_now() - t0, name);
			push_path(&names, name);
			rebuilt++;
			break;
		case OSLIFT_METALLIB_DEFERRED:
			fprintf(stderr, "  %s: %s, left for the next build\n", rel, why);
			deferred++;
			break;
		case OSLIFT_METALLIB_FAILED:
			fprintf(stderr, "  %s: %s\n", rel, why);
			failed++;
			break;
		}
	}
	if (!row) {
		fprintf(stderr, "metallibs: iOS %u.%u is older than every row of metal_limits.h\n", major,
		        minor);
	}
	fprintf(stderr,
	        "metallibs: %u rebuilt, %u rebuilt before, %u already loadable, %u failed, %u left for"
	        " later, %u waiting for a toolchain, in %.2f s\n",
	        rebuilt, already, loadable, failed, deferred, waiting, oslift_metal_now() - started);

	int status = waiting ? EXIT_NO_TOOLCHAIN : deferred ? EXIT_AGAIN : EXIT_DONE;
	if (status == EXIT_DONE && record) {
		size_t size = 1;
		for (size_t k = 0; k < names.count; k++) {
			size += strlen(names.v[k]) + 1;
		}
		char *text = malloc(size);
		if (text) {
			text[0] = 0;
			for (size_t k = 0; k < names.count; k++) {
				strcat(strcat(text, names.v[k]), "\n");
			}
			if (!write_atomically(record, text, strlen(text))) {
				fprintf(stderr, "cannot write %s: %s\n", record, strerror(errno));
				status = EXIT_ERROR;
			}
			free(text);
		}
	}
	if (status == EXIT_DONE && default_out) {
		prune();
	}
	free_paths(&libs);
	free_paths(&names);
	close(lock);
	return status;
}

// --- fetch and install ---

// The image goes to a sibling of the final directory and is renamed into place once complete, so
// a toolchain that is there is a whole one.
static bool install_into(const char *dmg, const char *into, char *why, size_t cap) {
	char partial[PATH_MAX], old[PATH_MAX];
	snprintf(partial, sizeof partial, "%s.partial", into);
	snprintf(old, sizeof old, "%s.old", into);
	remove_tree(partial);
	if (!oslift_metal_install_image(dmg, partial, why, cap)) {
		remove_tree(partial);
		return false;
	}
	remove_tree(old);
	if (exists(into) && rename(into, old)) {
		snprintf(why, cap, "cannot move the old toolchain aside: %s", strerror(errno));
		remove_tree(partial);
		return false;
	}
	if (rename(partial, into)) {
		snprintf(why, cap, "cannot move the toolchain into place: %s", strerror(errno));
		rename(old, into);
		return false;
	}
	remove_tree(old);
	return true;
}

static const struct oslift_metal_asset *asset_named(const char *build) {
	size_t count;
	const struct oslift_metal_asset *assets = oslift_metal_assets(&count);
	for (size_t k = 0; k < count; k++) {
		if (!build || !strcmp(assets[k].build, build)) {
			return &assets[k];
		}
	}
	return NULL;
}

static int install(int argc, char **argv) {
	const char *aar = NULL, *dmg = NULL, *into = NULL, *build = NULL;
	for (int i = 0; i + 1 < argc; i += 2) {
		if (!strcmp(argv[i], "--aar")) {
			aar = argv[i + 1];
		} else if (!strcmp(argv[i], "--dmg")) {
			dmg = argv[i + 1];
		} else if (!strcmp(argv[i], "--into")) {
			into = argv[i + 1];
		} else if (!strcmp(argv[i], "--asset")) {
			build = argv[i + 1];
		} else {
			return usage();
		}
	}
	if (argc % 2 || !into || (!aar) == (!dmg)) {
		return usage();
	}
	char why[512];
	char image[PATH_MAX];
	double t0 = oslift_metal_now();
	if (aar) {
		const struct oslift_metal_asset *asset = asset_named(build);
		if (!asset) {
			fprintf(stderr, "no asset %s in the table\n", build ? build : "at all");
			return EXIT_ERROR;
		}
		snprintf(image, sizeof image, "%s.dmg", into);
		if (!oslift_metal_extract_image(asset, aar, image, why, sizeof why)) {
			fprintf(stderr, "extract: %s\n", why);
			unlink(image);
			return EXIT_ERROR;
		}
		fprintf(stderr, "extracted %s in %.1f s\n", image, oslift_metal_now() - t0);
		dmg = image;
	}
	double t1 = oslift_metal_now();
	bool ok = install_into(dmg, into, why, sizeof why);
	if (aar) {
		unlink(image);
	}
	if (!ok) {
		fprintf(stderr, "install: %s\n", why);
		return EXIT_ERROR;
	}
	fprintf(stderr, "installed into %s in %.1f s\n", into, oslift_metal_now() - t1);
	return EXIT_DONE;
}

static int download(int argc, char **argv) {
	const char *to = NULL, *build = NULL;
	bool allow_metered = false;
	for (int i = 0; i < argc; i++) {
		if (!strcmp(argv[i], "--allow-metered")) {
			allow_metered = true;
		} else if (!strcmp(argv[i], "--to") && i + 1 < argc) {
			to = argv[++i];
		} else if (!strcmp(argv[i], "--asset") && i + 1 < argc) {
			build = argv[++i];
		} else {
			return usage();
		}
	}
	if (!to) {
		return usage();
	}
	const struct oslift_metal_asset *asset = asset_named(build);
	if (!asset) {
		fprintf(stderr, "no asset %s in the table\n", build ? build : "at all");
		return EXIT_ERROR;
	}
	char why[512];
	double t0 = oslift_metal_now();
	if (!oslift_metal_download(asset, to, allow_metered, why, sizeof why)) {
		fprintf(stderr, "download: %s\n", why);
		return EXIT_ERROR;
	}
	fprintf(stderr, "downloaded %s in %.0f s, SHA-256 %s\n", to, oslift_metal_now() - t0,
	        asset->sha256);
	return EXIT_DONE;
}

static bool trust_installed(void) {
	char opt[PATH_MAX], linker[PATH_MAX], why[256];
	if (!oslift_metal_find_toolchain(opt, linker)) {
		fprintf(stderr, "no Metal toolchain is installed\n");
		return false;
	}
	bool ok = true;
	const char *both[] = {opt, linker};
	for (size_t k = 0; k < 2; k++) {
		if (oslift_metal_trust(both[k], why, sizeof why)) {
			fprintf(stderr, "trusted %s\n", both[k]);
		} else {
			fprintf(stderr, "%s: %s\n", both[k], why);
			ok = false;
		}
	}
	return ok;
}

// What the download and the unpacking need on disk at once: the asset, the image inside it (its
// _UnarchivedSize was 907 MB against 839 MB downloaded), and the 113 MB installed, with room to
// spare. Checked before starting, because running out at 90% costs the whole download.
static bool room_for(const struct oslift_metal_asset *asset, uint64_t have, char *why,
                     size_t cap) {
	struct statfs fs;
	if (statfs(OSLIFT_CACHE, &fs)) {
		snprintf(why, cap, "cannot read the free space on %s: %s", OSLIFT_CACHE, strerror(errno));
		return false;
	}
	uint64_t free_bytes = (uint64_t)fs.f_bavail * fs.f_bsize;
	uint64_t need = (asset->size - (have < asset->size ? have : asset->size)) +
	                asset->size / 4 * 5 + (512ull << 20);
	if (free_bytes < need) {
		snprintf(why, cap, "%llu MB free, %llu MB needed", (unsigned long long)(free_bytes >> 20),
		         (unsigned long long)(need >> 20));
		return false;
	}
	return true;
}

static int fetch(int argc, char **argv) {
	bool force = false, allow_metered = false;
	for (int i = 0; i < argc; i++) {
		if (!strcmp(argv[i], "--force")) {
			force = true;
		} else if (!strcmp(argv[i], "--allow-metered")) {
			allow_metered = true;
		} else {
			return usage();
		}
	}
	char opt[PATH_MAX], linker[PATH_MAX];
	if (!force && oslift_metal_find_toolchain(opt, linker)) {
		fprintf(stderr, "fetch: a toolchain is already installed at %s\n", opt);
		return EXIT_DONE;
	}
	if (!mkdir_p(DOWNLOAD_DIR)) {
		fprintf(stderr, "fetch: cannot create %s: %s\n", DOWNLOAD_DIR, strerror(errno));
		return EXIT_ERROR;
	}
	int lock = open(DOWNLOAD_DIR "/.lock", O_CREAT | O_RDWR, 0644);
	if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB)) {
		fprintf(stderr, "fetch: another fetch is running\n");
		return EXIT_AGAIN;
	}
	const char *failed_marker = DOWNLOAD_DIR "/last-failure";
	struct stat st;
	if (!force && !stat(failed_marker, &st) && time(NULL) - st.st_mtime < FETCH_BACKOFF_S) {
		fprintf(stderr, "fetch: the last attempt failed %ld s ago, waiting\n",
		        (long)(time(NULL) - st.st_mtime));
		return EXIT_AGAIN;
	}

	unsigned major = 0, minor = 0;
	running_os(&major, &minor);
	size_t count;
	const struct oslift_metal_asset *assets = oslift_metal_assets(&count), *asset = NULL;
	for (size_t k = 0; k < count && !asset; k++) {
		if (force || assets[k].min_ios_major < major ||
		    (assets[k].min_ios_major == major && assets[k].min_ios_minor <= minor)) {
			asset = &assets[k];
		}
	}
	char why[512];
	int status = EXIT_ERROR;
	if (!asset) {
		fprintf(stderr, "fetch: no toolchain in the table is known to run on iOS %u.%u\n", major,
		        minor);
		goto out;
	}
	char aar[PATH_MAX], dmg[PATH_MAX];
	snprintf(aar, sizeof aar, "%s/%s.aar", DOWNLOAD_DIR, asset->build);
	snprintf(dmg, sizeof dmg, "%s/%s.dmg", DOWNLOAD_DIR, asset->build);
	uint64_t have = !stat(aar, &st) ? (uint64_t)st.st_size : 0;
	if (!room_for(asset, have, why, sizeof why)) {
		fprintf(stderr, "fetch: not enough space: %s\n", why);
		goto out;
	}
	double t0 = oslift_metal_now();
	fprintf(stderr, "fetch: downloading the Metal toolchain %s, %llu MB\n", asset->build,
	        (unsigned long long)(asset->size >> 20));
	if (!oslift_metal_download(asset, aar, allow_metered, why, sizeof why)) {
		fprintf(stderr, "fetch: download: %s\n", why);
		goto out;
	}
	double t1 = oslift_metal_now();
	fprintf(stderr, "fetch: downloaded in %.0f s\n", t1 - t0);
	if (!oslift_metal_extract_image(asset, aar, dmg, why, sizeof why)) {
		fprintf(stderr, "fetch: extract: %s\n", why);
		unlink(dmg);
		goto out;
	}
	double t2 = oslift_metal_now();
	fprintf(stderr, "fetch: decrypted and extracted in %.0f s\n", t2 - t1);
	bool installed = install_into(dmg, OSLIFT_METAL_TOOLCHAIN, why, sizeof why);
	unlink(dmg);
	if (!installed) {
		fprintf(stderr, "fetch: install: %s\n", why);
		goto out;
	}
	fprintf(stderr, "fetch: installed into %s in %.0f s\n", OSLIFT_METAL_TOOLCHAIN,
	        oslift_metal_now() - t2);
	unlink(aar);
	unlink(failed_marker);
#if TARGET_OS_IPHONE
	trust_installed();
#endif
	// The apps that launched while there was no toolchain have no record yet; a prebuild sweep
	// is what gets them rebuilt without waiting for their next launch.
	notify_post(OSLIFT_PREBUILD_NOTIFICATION);
	status = EXIT_DONE;
out:
	if (status != EXIT_DONE) {
		int fd = open(failed_marker, O_CREAT | O_WRONLY | O_TRUNC, 0644);
		if (fd >= 0) {
			close(fd);
		}
	}
	close(lock);
	return status;
}

int main(int argc, char **argv) {
	if (argc < 2) {
		return usage();
	}
	// The toolchain writes into the scratch directory and nothing reads this process's stdout.
	signal(SIGPIPE, SIG_IGN);
	if (!strcmp(argv[1], "prepare")) {
		return prepare(argc - 2, argv + 2);
	}
	if (!strcmp(argv[1], "fetch")) {
		return fetch(argc - 2, argv + 2);
	}
	if (!strcmp(argv[1], "download")) {
		return download(argc - 2, argv + 2);
	}
	if (!strcmp(argv[1], "install")) {
		return install(argc - 2, argv + 2);
	}
	if (!strcmp(argv[1], "trust") && argc == 2) {
		return trust_installed() ? EXIT_DONE : EXIT_ERROR;
	}
	return usage();
}

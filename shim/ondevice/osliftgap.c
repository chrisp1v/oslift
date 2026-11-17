// The gap, computed on the phone from the bundle itself: walk the Mach-Os a bundle ships, read the
// chained-fixups import table out of each, keep what comes from the OS, and ask dyld which of those
// it cannot answer. What is left is what a layer has to supply.
//
// This is the C of tools/machoimports.py's import_table and tools/gapscan.py's os_imports, so the
// device needs no list handed to it.
//
//   osliftgap <Foo.app> [--syms f] [--gap f] [--libs f] [--json f] [--selectors f] [--absent f]
//             [--bundle-id id] [--quiet]
//
// --gap writes the flat symbol list the layer writer reads. --json writes the same gap as the
// report the pack builder reads, per library and split by whether the import was weak, so that
// building the pack needs no second analysis done on a Mac over an extracted copy of the bundle.
// --selectors writes every selector the bundle names, for the shim's method stand-ins, and
// --absent the OS libraries the bundle links that this OS has no file for, for the stand-ins the
// daemon writes.
//
// A library named @rpath/ is the app's own when one of the image's rpaths finds it in the bundle,
// and otherwise the OS's, at the first rpath outside the bundle: a Swift back-deployment library
// such as libswiftCompatibilitySpan.dylib, which an app built for an older iOS links through
// /usr/lib/swift, and which the App Store leaves out of the variant it serves an OS that ships it.
// Read as that OS path, it is tested on this OS and its imports enter the gap like any other's;
// --absent adds the @rpath name, since its stand-in is this app's alone (oslift_build.c).
#include <dlfcn.h>
#include <dirent.h>
#include <mach-o/fat.h>
#include <mach-o/loader.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "oslift_needslift.h"

#define LC_DYLD_CHAINED_FIXUPS_ 0x80000034u

struct chained_header {
	uint32_t fixups_version, starts_offset, imports_offset, symbols_offset;
	uint32_t imports_count, imports_format, symbols_format;
};

static double now(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

// A set of symbols, open addressed; the lists run to tens of thousands. Each carries where it was
// imported from and whether that import was weak, which is what a layer has to know: a strong
// reference to a symbol the OS lacks makes dyld refuse the whole image, and a weak one is allowed
// to bind to null.
struct sym {
	char *name;
	unsigned lib;
	unsigned char weak;
};
static struct sym *set_keys;
static unsigned set_cap, set_n;

static uint64_t hashs(const char *s) {
	uint64_t h = 0xcbf29ce484222325ull;
	for (; *s; s++) h = (h ^ (unsigned char)*s) * 0x100000001b3ull;
	return h;
}

static void set_init(unsigned cap) {
	set_cap = cap; set_n = 0;
	set_keys = calloc(cap, sizeof *set_keys);
}

static int set_add(const char *s, unsigned lib, int weak) {
	if (set_n * 2 >= set_cap) {
		struct sym *old = set_keys; unsigned oc = set_cap;
		set_init(set_cap * 2);
		for (unsigned i = 0; i < oc; i++)
			if (old[i].name) {
				set_add(old[i].name, old[i].lib, old[i].weak);
				free(old[i].name);
			}
		free(old);
	}
	unsigned i = (unsigned)(hashs(s) % set_cap);
	while (set_keys[i].name) {
		if (!strcmp(set_keys[i].name, s)) {
			// One binary importing a symbol strongly settles it for the bundle, whichever other
			// binary imports it weakly: the strong reference is the one that stops the load.
			if (!weak && set_keys[i].weak) {
				set_keys[i].weak = 0;
				set_keys[i].lib = lib;
			}
			return 0;
		}
		i = (i + 1) % set_cap;
	}
	set_keys[i].name = strdup(s);
	set_keys[i].lib = lib;
	set_keys[i].weak = (unsigned char)(weak != 0);
	set_n++;
	return 1;
}

static char **lib_keys;
// Per library: weakly linked by every binary that names it, and absent from this OS. A dylib the
// bundle links weakly and this OS does not have is not an error; a strongly linked one is, and
// needs a stand-in framework.
static unsigned char *lib_weak, *lib_absent;
// The @rpath name an image links it by, where it is the OS's only because the bundle has no copy
// (above), or NULL for a library named by its OS path.
static char **lib_rpath;
static unsigned lib_n, lib_cap;

static unsigned lib_add(const char *s, int weak) {
	for (unsigned i = 0; i < lib_n; i++)
		if (!strcmp(lib_keys[i], s)) {
			if (!weak) lib_weak[i] = 0;
			return i;
		}
	if (lib_n == lib_cap) { lib_cap = lib_cap ? lib_cap * 2 : 64;
	                        lib_keys = realloc(lib_keys, lib_cap * sizeof *lib_keys);
	                        lib_weak = realloc(lib_weak, lib_cap);
	                        lib_absent = realloc(lib_absent, lib_cap);
	                        lib_rpath = realloc(lib_rpath, lib_cap * sizeof *lib_rpath); }
	lib_keys[lib_n] = strdup(s);
	lib_weak[lib_n] = (unsigned char)(weak != 0);
	lib_absent[lib_n] = 0;
	lib_rpath[lib_n] = NULL;
	return lib_n++;
}

static int is_os_path(const char *p) {
	return !strncmp(p, "/System/", 8) || !strncmp(p, "/usr/", 5);
}

// The executable's directory and rpaths, which dyld also searches for every image the executable
// loads. Set while the executable is read, which is first.
static char exe_dir[4096];
static const char *exe_path;
static char **exe_rpaths;
static unsigned n_exe_rpaths;

// Where dyld finds the @rpath dylib `name` for an image in `image_dir` with these rpaths: through
// each of them and then the executable's, @executable_path and @loader_path standing for the
// executable's directory and the image's. A copy inside the bundle is the app's own (0). Otherwise
// the first rpath outside it that is an OS path is where the app expects the OS to have the library
// (1, written to `out`); with neither there is nothing to ask the OS about (-1).
static int resolve_rpath(const char *name, const char *image_dir, const char *const *rpaths,
                         unsigned n, char *out, size_t cap) {
	const char *leaf = name + strlen("@rpath/");
	int os = 0;
	for (unsigned pass = 0; pass < 2; pass++) {
		const char *const *list = pass ? (const char *const *)exe_rpaths : rpaths;
		unsigned count = pass ? n_exe_rpaths : n;
		for (unsigned i = 0; i < count; i++) {
			const char *r = list[i], *base = NULL;
			if (!strncmp(r, "@executable_path", 16)) base = exe_dir, r += 16;
			else if (!strncmp(r, "@loader_path", 12)) base = image_dir, r += 12;
			char candidate[4096];
			if ((size_t)snprintf(candidate, sizeof candidate, "%s%s/%s", base ? base : "", r,
			                     leaf) >= sizeof candidate)
				continue;
			if (base) {
				if (!access(candidate, F_OK)) return 0;
			} else if (!os && is_os_path(candidate)) {
				os = (size_t)snprintf(out, cap, "%s", candidate) < cap;
			}
		}
	}
	return os ? 1 : -1;
}

// Every Objective-C selector the bundle names, from the __objc_methname sections. The shim needs
// this to decide which of the method stand-ins it carries apply to this app, and it cannot work it
// out for itself at launch: only some of the bundle's images are loaded by the time its
// constructors run, and the ones that are not are exactly where the selectors it would miss live.
// Collected here because this walk already reads every Mach-O the bundle ships.
static char **sel_keys;
static unsigned sel_cap, sel_n;

static void sel_init(unsigned cap) {
	sel_cap = cap; sel_n = 0;
	sel_keys = calloc(cap, sizeof *sel_keys);
}

static void sel_add(const char *s) {
	if (!sel_keys) return;
	if (sel_n * 2 >= sel_cap) {
		char **old = sel_keys; unsigned oc = sel_cap;
		sel_init(sel_cap * 2);
		if (!sel_keys) { sel_keys = old; sel_cap = oc; return; }
		for (unsigned i = 0; i < oc; i++) if (old[i]) { sel_add(old[i]); free(old[i]); }
		free(old);
	}
	unsigned i = (unsigned)(hashs(s) % sel_cap);
	while (sel_keys[i]) {
		if (!strcmp(sel_keys[i], s)) return;
		i = (i + 1) % sel_cap;
	}
	sel_keys[i] = strdup(s);
	sel_n++;
}

static int by_str(const void *a, const void *b) {
	return strcmp(*(const char *const *)a, *(const char *const *)b);
}

// One Mach-O slice of the image at `path`: collect the dylib names in load order, then the import
// table's symbols.
static void do_slice(const char *path, const unsigned char *buf, size_t size, unsigned long base) {
	const struct mach_header_64 *mh = (const void *)(buf + base);
	if (mh->magic != MH_MAGIC_64) return;

	const char **names = NULL;
	unsigned char *names_weak = NULL;
	unsigned nnames = 0, ncap = 0;
	const char **rpaths = NULL;
	unsigned nrpaths = 0;
	const struct chained_header *ch = NULL;

	const unsigned char *p = buf + base + sizeof *mh;
	for (uint32_t i = 0; i < mh->ncmds; i++) {
		const struct load_command *lc = (const void *)p;
		if (lc->cmdsize == 0 || (size_t)(p - buf) + lc->cmdsize > size) break;
		switch (lc->cmd) {
		case LC_LOAD_DYLIB: case LC_LOAD_WEAK_DYLIB: case LC_REEXPORT_DYLIB:
		case LC_LOAD_UPWARD_DYLIB: case LC_LAZY_LOAD_DYLIB: {
			const struct dylib_command *dc = (const void *)p;
			if (nnames == ncap) { ncap = ncap ? ncap * 2 : 32;
			                      names = realloc(names, ncap * sizeof *names);
			                      names_weak = realloc(names_weak, ncap); }
			names_weak[nnames] = lc->cmd == LC_LOAD_WEAK_DYLIB;
			names[nnames++] = (const char *)p + dc->dylib.name.offset;
			break;
		}
		case LC_RPATH: {
			const struct rpath_command *rc = (const void *)p;
			const char **grown = realloc(rpaths, (nrpaths + 1) * sizeof *rpaths);
			if (grown) {
				rpaths = grown;
				rpaths[nrpaths++] = (const char *)p + rc->path.offset;
			}
			break;
		}
		case LC_DYLD_CHAINED_FIXUPS_: {
			const struct linkedit_data_command *ed = (const void *)p;
			if (ed->dataoff && (size_t)ed->dataoff + sizeof *ch <= size)
				ch = (const void *)(buf + ed->dataoff);
			break;
		}
		case LC_SEGMENT_64: {
			// __objc_methname is a run of nul-terminated selector names. Read at its file
			// offset, since this is a file on disk rather than a mapped image.
			const struct segment_command_64 *sg = (const void *)p;
			const struct section_64 *sc = (const void *)(sg + 1);
			for (uint32_t k = 0; k < sg->nsects; k++) {
				if (strncmp(sc[k].sectname, "__objc_methname", 16)) continue;
				if (sc[k].offset + sc[k].size > size) break;
				const char *blob = (const char *)buf + sc[k].offset;
				for (uint64_t at = 0; at < sc[k].size; at += strlen(blob + at) + 1)
					if (blob[at]) sel_add(blob + at);
			}
			break;
		}
		default: break;
		}
		p += lc->cmdsize;
	}
	if (path == exe_path && !exe_rpaths && nrpaths) {
		exe_rpaths = calloc(nrpaths, sizeof *exe_rpaths);
		for (unsigned i = 0; exe_rpaths && i < nrpaths; i++)
			exe_rpaths[n_exe_rpaths++] = strdup(rpaths[i]);
	}
	// An @rpath library the bundle has no copy of is the OS's (see the top of the file): named by
	// its OS path from here on, so its imports are kept and it is tested like any other.
	char image_dir[4096];
	snprintf(image_dir, sizeof image_dir, "%s", path);
	char *slash = strrchr(image_dir, '/');
	if (slash) *slash = 0;
	for (unsigned i = 0; i < nnames; i++) {
		char os[4096];
		if (strncmp(names[i], "@rpath/", 7) ||
		    resolve_rpath(names[i], image_dir, rpaths, nrpaths, os, sizeof os) != 1)
			continue;
		unsigned l = lib_add(os, names_weak[i]);
		if (!lib_rpath[l]) lib_rpath[l] = strdup(names[i]);
		names[i] = lib_keys[l];
	}
	free((void *)rpaths);
	for (unsigned i = 0; i < nnames; i++)
		if (is_os_path(names[i])) lib_add(names[i], names_weak[i]);
	if (!ch) { free((void *)names); free(names_weak); return; }

	const unsigned char *imps = (const unsigned char *)ch + ch->imports_offset;
	const char *strs = (const char *)ch + ch->symbols_offset;
	// format -> entry stride; the ordinal and name field widths differ with it.
	unsigned stride = ch->imports_format == 1 ? 4 : ch->imports_format == 2 ? 8
	                : ch->imports_format == 3 ? 16 : 0;
	if (!stride) { free((void *)names); free(names_weak); return; }

	for (uint32_t i = 0; i < ch->imports_count; i++) {
		const unsigned char *e = imps + (size_t)i * stride;
		if ((size_t)(e - buf) + stride > size) break;
		uint32_t ordinal, name_off, weak;
		// dyld_chained_import and its addend forms: the ordinal, then one bit saying the import
		// is weak, then the name's offset. The widths differ with the format and the weak bit
		// sits between them, which is why the name shifts by 9 in the narrow forms.
		if (ch->imports_format == 3) {
			uint64_t v;
			memcpy(&v, e, 8);
			ordinal = (uint32_t)(v & 0xffff);
			weak = (uint32_t)((v >> 16) & 1);
			name_off = (uint32_t)(v >> 32);
		} else {
			uint32_t v;
			memcpy(&v, e, 4);
			ordinal = v & 0xff;
			weak = (v >> 8) & 1;
			name_off = v >> 9;
		}
		if (!ordinal || ordinal > nnames) continue;          // 0 and the specials are not a dylib
		const char *lib = names[ordinal - 1];
		if (!is_os_path(lib)) continue;                       // @rpath is the app's own
		const char *sym = strs + name_off;
		if ((size_t)(((const unsigned char *)sym) - buf) >= size) continue;
		set_add(sym, lib_add(lib, names_weak[ordinal - 1]), (int)weak);
	}
	free((void *)names);
	free(names_weak);
}

static void do_file(const char *path, int quiet) {
	struct stat st;
	if (stat(path, &st) || !S_ISREG(st.st_mode) || st.st_size < 4096) return;
	FILE *f = fopen(path, "rb");
	if (!f) return;
	unsigned char *buf = malloc(st.st_size);
	if (!buf) { fclose(f); return; }
	size_t got = fread(buf, 1, st.st_size, f);
	fclose(f);
	if (got != (size_t)st.st_size) { free(buf); return; }

	uint32_t magic;
	memcpy(&magic, buf, 4);
	unsigned before = set_n;
	if (magic == FAT_CIGAM || magic == FAT_MAGIC) {
		const struct fat_header *fh = (const void *)buf;
		uint32_t n = __builtin_bswap32(fh->nfat_arch);
		for (uint32_t i = 0; i < n && i < 16; i++) {
			const struct fat_arch *fa = (const void *)(buf + sizeof *fh + i * sizeof *fa);
			do_slice(path, buf, st.st_size, __builtin_bswap32(fa->offset));
		}
	} else if (magic == MH_MAGIC_64) {
		do_slice(path, buf, st.st_size, 0);
	} else { free(buf); return; }
	if (!quiet) printf("   %-58s +%u\n", strrchr(path, '/') ? strrchr(path, '/') + 1 : path,
	                   set_n - before);
	free(buf);
}

static void json_string(FILE *f, const char *s) {
	fputc('"', f);
	for (; *s; s++) {
		unsigned char c = (unsigned char)*s;
		if (c == '"' || c == '\\') fprintf(f, "\\%c", c);
		else if (c < 0x20) fprintf(f, "\\u%04x", c);
		else fputc(c, f);
	}
	fputc('"', f);
}

// The gap as the pack builder reads it: per library, the symbols this OS cannot bind, split by
// whether the import was weak. Written here so the same walk that the layer is built from is also
// what the pack is built from, instead of a second analysis done on a Mac over an extracted copy
// of the bundle.
static int write_report(const char *path, const char *bundle, const char *bundle_id,
                        const unsigned *missing, unsigned nmissing) {
	FILE *f = fopen(path, "w");
	if (!f) return 0;
	fputs("{\n \"info\": {", f);
	if (bundle_id) {
		fputs("\"CFBundleIdentifier\": ", f);
		json_string(f, bundle_id);
		fputs(", ", f);
	}
	fputs("\"bundle\": ", f);
	json_string(f, bundle);
	fputs("},\n \"missing\": {", f);

	const char **names = malloc(nmissing * sizeof *names);
	if (!names) { fclose(f); return 0; }
	int first_lib = 1;
	for (unsigned l = 0; l < lib_n; l++) {
		unsigned counts[2] = {0, 0};
		for (unsigned w = 0; w < 2; w++)
			for (unsigned i = 0; i < nmissing; i++) {
				const struct sym *s = &set_keys[missing[i]];
				if (s->lib == l && s->weak == w) counts[w]++;
			}
		if (!counts[0] && !counts[1]) continue;
		if (!first_lib) fputc(',', f);
		first_lib = 0;
		fputs("\n  ", f);
		json_string(f, lib_keys[l]);
		fputs(": {", f);
		for (unsigned w = 0; w < 2; w++) {
			unsigned n = 0;
			for (unsigned i = 0; i < nmissing; i++) {
				const struct sym *s = &set_keys[missing[i]];
				if (s->lib == l && s->weak == w) names[n++] = s->name;
			}
			qsort(names, n, sizeof *names, by_str);
			fprintf(f, "%s\"%s\": [", w ? ", " : "", w ? "weak" : "strong");
			for (unsigned i = 0; i < n; i++) {
				if (i) fputs(", ", f);
				json_string(f, names[i]);
			}
			fputc(']', f);
		}
		fputc('}', f);
	}
	free((void *)names);

	fputs("\n },\n \"missing_dylibs\": {", f);
	int first_dylib = 1;
	for (unsigned l = 0; l < lib_n; l++) {
		if (!lib_absent[l]) continue;
		if (!first_dylib) fputc(',', f);
		first_dylib = 0;
		fputs("\n  ", f);
		json_string(f, lib_keys[l]);
		fprintf(f, ": \"%s\"", lib_weak[l] ? "weak" : "strong");
	}
	fputs("\n }\n}\n", f);
	int ok = !ferror(f);
	return fclose(f) == 0 && ok;
}

static void walk(const char *dir, int quiet) {
	DIR *d = opendir(dir);
	if (!d) return;
	struct dirent *e;
	while ((e = readdir(d))) {
		if (e->d_name[0] == '.') continue;
		char p[4096];
		snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
		struct stat st;
		if (lstat(p, &st)) continue;
		if (S_ISLNK(st.st_mode)) continue;
		if (S_ISDIR(st.st_mode)) walk(p, quiet);
		else do_file(p, quiet);
	}
	closedir(d);
}

int main(int argc, char **argv) {
	if (argc < 2) { fprintf(stderr, "usage: osliftgap <Foo.app> [--syms f] [--gap f] [--libs f] "
	                                "[--selectors f] [--absent f] [--json f] [--bundle-id id] "
	                                "[--quiet]\n");
	                return 2; }
	const char *bundle = argv[1], *symout = NULL, *gapout = NULL, *libout = NULL;
	const char *jsonout = NULL, *bundle_id = NULL, *selout = NULL, *absentout = NULL;
	int quiet = 0;
	for (int i = 2; i < argc; i++) {
		if (!strcmp(argv[i], "--absent") && i + 1 < argc) absentout = argv[++i];
		else if (!strcmp(argv[i], "--selectors") && i + 1 < argc) selout = argv[++i];
		else if (!strcmp(argv[i], "--syms") && i + 1 < argc) symout = argv[++i];
		else if (!strcmp(argv[i], "--gap") && i + 1 < argc) gapout = argv[++i];
		else if (!strcmp(argv[i], "--libs") && i + 1 < argc) libout = argv[++i];
		else if (!strcmp(argv[i], "--json") && i + 1 < argc) jsonout = argv[++i];
		else if (!strcmp(argv[i], "--bundle-id") && i + 1 < argc) bundle_id = argv[++i];
		else if (!strcmp(argv[i], "--quiet")) quiet = 1;
	}

	set_init(1 << 15);
	if (selout) sel_init(1 << 16);
	double t0 = now();

	// The bundle's own executable first, then what it ships under these three. Named by Info.plist,
	// the way the layer's path is, so the gap is never computed for a file the layer is not keyed on.
	char exe[4096];
	if (!oslift_bundle_executable(bundle, exe, sizeof exe)) {
		fprintf(stderr, "osliftgap: %s: unreadable Info.plist or unusable CFBundleExecutable\n",
		        bundle);
		return 1;
	}
	if (!quiet) printf("-- reading import tables --\n");
	snprintf(exe_dir, sizeof exe_dir, "%s", exe);
	char *exe_slash = strrchr(exe_dir, '/');
	if (exe_slash) *exe_slash = 0;
	exe_path = exe;
	do_file(exe, quiet);
	for (const char **s = (const char *[]){"Frameworks", "PlugIns", "Extensions", NULL}; *s; s++) {
		char p[4096];
		snprintf(p, sizeof p, "%s/%s", bundle, *s);
		walk(p, quiet);
	}
	double t1 = now();

	unsigned opened = 0, failed = 0;
	for (unsigned i = 0; i < lib_n; i++) {
		if (dlopen(lib_keys[i], RTLD_LAZY | RTLD_GLOBAL)) {
			opened++;
		} else {
			lib_absent[i] = 1;
			failed++;
		}
	}
	double t2 = now();

	if (libout) {
		FILE *lf = fopen(libout, "w");
		if (!lf) { perror(libout); return 1; }
		for (unsigned i = 0; i < lib_n; i++) fprintf(lf, "%s\n", lib_keys[i]);
		fclose(lf);
	}
	// The libraries this OS has no file for, which is a different question from which symbols it
	// lacks and has a different answer. A weakly referenced one dyld simply leaves unbound; a
	// strong one makes it refuse the whole image that named it, so the app does not start and no
	// log says which of its hundred-odd libraries was at fault. Each needs a file at its path,
	// and nothing else -- the symbols are the layer's to answer.
	//
	// Written with the strength because only the strong ones have to be answered, and determined
	// by a real dlopen on this OS rather than by comparing against a list, which is why this
	// program is deliberately run without the stand-in search paths.
	if (absentout) {
		FILE *af2 = fopen(absentout, "w");
		if (!af2) { perror(absentout); return 1; }
		unsigned n_absent = 0;
		for (unsigned l = 0; l < lib_n; l++) {
			if (!lib_absent[l]) continue;
			// A third column, the @rpath name, for a library only this app links by one.
			fprintf(af2, "%s\t%s%s%s\n", lib_weak[l] ? "weak" : "strong", lib_keys[l],
			        lib_rpath[l] ? "\t" : "", lib_rpath[l] ? lib_rpath[l] : "");
			n_absent++;
		}
		int bad = ferror(af2);
		if (fclose(af2) || bad) { fprintf(stderr, "could not write %s\n", absentout); return 1; }
		if (!quiet) printf("absent libraries %u\n", n_absent);
	}
	// Sorted so the file is the same every run for the same bundle, which is what makes it
	// diffable against the Mac's answer and against the previous build's.
	if (selout && sel_keys) {
		char **list = malloc((size_t)sel_n * sizeof *list);
		if (!list) { fprintf(stderr, "out of memory for %u selector(s)\n", sel_n); return 1; }
		unsigned n = 0;
		for (unsigned i = 0; i < sel_cap; i++) if (sel_keys[i]) list[n++] = sel_keys[i];
		qsort(list, n, sizeof *list, by_str);
		FILE *sfp = fopen(selout, "w");
		if (!sfp) { perror(selout); free(list); return 1; }
		for (unsigned i = 0; i < n; i++) fprintf(sfp, "%s\n", list[i]);
		int bad = ferror(sfp);
		if (fclose(sfp) || bad) { fprintf(stderr, "could not write %s\n", selout); free(list);
		                          return 1; }
		free(list);
		if (!quiet) printf("selectors %u named by this bundle\n", n);
	}
	// An output that cannot be opened fails the run, as the others above do: written silently as
	// nothing, the gap would reach mklayer empty and the layer would answer for none of it.
	FILE *sf = symout ? fopen(symout, "w") : NULL;
	FILE *gf = gapout ? fopen(gapout, "w") : NULL;
	if ((symout && !sf) || (gapout && !gf)) { perror(symout && !sf ? symout : gapout); return 1; }
	unsigned gap = 0;
	// The gap, kept per library and per strength so it can be written as the report the pack
	// builder reads. Indices into set_keys, so nothing is copied.
	unsigned *missing = malloc(set_n * sizeof *missing);
	unsigned nmissing = 0;
	for (unsigned i = 0; i < set_cap; i++) {
		const char *s = set_keys[i].name;
		if (!s) continue;
		if (sf) fprintf(sf, "%s\n", s);
		const char *n = s[0] == '_' ? s + 1 : s;
		if (!dlsym(RTLD_DEFAULT, n)) {
			gap++;
			if (gf) fprintf(gf, "%s\n", s);
			if (missing) missing[nmissing++] = i;
		}
	}
	if (sf) fclose(sf);
	if (gf) fclose(gf);
	if (jsonout && missing) {
		if (!write_report(jsonout, bundle, bundle_id, missing, nmissing)) {
			fprintf(stderr, "could not write %s\n", jsonout);
			free(missing);
			return 1;
		}
	}
	free(missing);
	double t3 = now();

	printf("\nimports   %u OS symbols from %u OS dylibs      %.3f s\n", set_n, lib_n, t1 - t0);
	printf("dlopen    %u of %u (%u absent -> stand-in fw)   %.3f s\n",
	       opened, lib_n, failed, t2 - t1);
	printf("gap       %u symbols this OS cannot bind        %.3f s\n", gap, t3 - t2);
	printf("total                                           %.3f s\n", t3 - t0);
	return 0;
}

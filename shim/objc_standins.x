// A selector the app sends that this OS does not have.
//
// The app is built against a newer SDK, and an `#available` check folds against its deployment
// target rather than the running OS, so the newest entry point is the one taken here. A method
// added after iOS 17 then reaches a class that has no such method, and the app dies on an
// unrecognized selector before anything is drawn.
//
// Two mechanisms, because these turn up one crash at a time: a table for the selectors whose
// answer has to be a particular one, and a forwarding fallback that answers anything else with
// zero and names it in the log, so a single run enumerates what is missing rather than stopping
// at the first. Every answer the fallback gives is reported, so nothing is silently invented.
//
// Logos with the internal generator, which hooks through the ObjC runtime alone: the shim is
// injected into every lifted app and must not make Substrate a load-time dependency. The table's
// methods and the per-class wrappers go in through the runtime instead of Logos, because their
// classes and selectors are read from data at run time; each says so where it is done.
%config(generator=internal)

#import <Foundation/Foundation.h>

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>
#include <objc/runtime.h>
#include <pthread.h>
#include <ptrauth.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

// The table's rows and how they are read, and where the package puts the file.
#include "method_standins.h"
#include "oslift_layer.h"
// oslift_describe_address names the image an address is in, so a swizzled implementation can be
// attributed to the library that installed it.
#include "oslift_shim.h"

#define SEEN_MAX 128

// Adding the method is what works. Forwarding is the net below it, and a fragile one: the frame is
// laid out from a signature that cannot know the real one, and a class that overrides
// methodSignatureForSelector: or doesNotRecognizeSelector: -- UIResponder overrides the second --
// never reaches a replacement installed on NSObject.
//
// Added through the runtime rather than as Logos %new, which names its class and selector when
// the file is written: these come from a table read at load, a row applies only where the running
// OS lacks the method, and the class is often in a framework that is not loaded until later -- all
// things known only at run time.
//
// These few are written out here, for classes the SDK headers do not declare and so the table
// cannot have, and go ahead of the table's rows.
static const Standin written_here[] = {
    // iOS 18. An iPhone takes no Pencil, so not preferring a hover preview is the true answer and
    // not just a zero.
    {"UIPencilInteraction", "prefersHoverToolPreview", 1, "B16@0:8", 1},
    // Writing Tools, iOS 18. Accepting the behaviour and doing nothing with it is what an OS
    // without Writing Tools does.
    {"UITextView", "setWritingToolsBehavior:", 0, "v24@0:8q16", 1},
    // ImagePlayground is iOS 18.1, so this is one of the framework stand-ins, and the honest
    // answer to whether it is available here is no. A Swift class, so not in the SDK headers the
    // table is generated from.
    {"ImagePlayground.ImagePlaygroundViewController", "available", 1, "B16@0:8", 1},
};

#define N_WRITTEN_HERE (sizeof(written_here) / sizeof(written_here[0]))

// The rows above, then every Objective-C method the SDK adds after iOS 13, from the table
// tools/selgap.py writes beside the pack. A row for a class this OS does not have, or for a method
// it already answers, installs nothing -- so the ones that do not apply cost only a lookup.
static Standin *standins;
static size_t n_standins;
// The table's text, which its rows point into, so it is kept for as long as they are.
static char *table_text;

// Which selectors this app names, read out of the bundle's own __objc_methname sections.
//
// The table above is the whole SDK's worth of methods added since iOS 13, so that it says nothing
// about any particular app or device and is built once per SDK rather than per pair. The two
// filters that makes necessary are both answerable here and nowhere else: whether the running OS
// already has the method, which install_standins can simply ask, and whether this app has any use
// for the selector, which is what this answers.
//
// It matters that the second filter exists at all. Adding a method the app probes with
// -respondsToSelector: makes an availability check say yes and sends the app down a path this OS
// cannot take -- the same shape of mistake as aliasing a weak class onto NSObject, which is in
// docs/ondevice-records.md. A selector the app never names cannot be probed by it, because
// @selector(foo) is what puts "foo" in __objc_methname, so restricting to the named set keeps the
// exposure exactly where it already was.
//
// Only images inside the app bundle are read, the same set osliftgap reads for the list the layer
// build writes. A system framework's selectors are not the app's, and widening to them would undo
// the filter.
static const char **named_selectors;
static size_t named_capacity;

static uint64_t selector_hash(const char *s) {
	uint64_t h = 0xcbf29ce484222325ull;
	for (; *s; s++) {
		h = (h ^ (unsigned char)*s) * 0x100000001b3ull;
	}
	return h;
}

static void named_insert(const char *s) {
	size_t i = (size_t)(selector_hash(s) % named_capacity);
	while (named_selectors[i]) {
		if (!strcmp(named_selectors[i], s)) {
			return;
		}
		i = (i + 1) % named_capacity;
	}
	named_selectors[i] = s;
}

// The app's own images: everything loaded from the directory the main executable sits in. The
// strings are left where they are, in the mapped section, which outlives this.
static unsigned bundle_images, bundle_sections;

static void for_each_bundle_methname(void (*visit)(const char *, size_t)) {
	// Not image 0: under a jailbreak that is the injected systemhook.dylib, not the main
	// executable, and no bundle image is under its directory.
	char path[PATH_MAX];
	uint32_t cap = sizeof path;
	if (_NSGetExecutablePath(path, &cap) != 0) {
		return;
	}
	const char *exe = path;
	const char *slash = strrchr(exe, '/');
	size_t dir = slash ? (size_t)(slash - exe) + 1 : 0;
	if (!dir) {
		return;
	}
	bundle_images = bundle_sections = 0;
	for (uint32_t i = 0; i < _dyld_image_count(); i++) {
		const char *name = _dyld_get_image_name(i);
		if (!name || strncmp(name, exe, dir) != 0) {
			continue;
		}
		bundle_images++;
		const struct mach_header_64 *mh =
		    (const struct mach_header_64 *)_dyld_get_image_header(i);
		if (!mh) {
			continue;
		}
		// The section's recorded address plus this image's slide, rather than getsectiondata,
		// which asks the loader to work out the slide itself and answered with nothing here.
		const struct section_64 *sect =
		    getsectbynamefromheader_64(mh, "__TEXT", "__objc_methname");
		if (!sect || !sect->size) {
			continue;
		}
		bundle_sections++;
		visit((const char *)(sect->addr + (uintptr_t)_dyld_get_image_vmaddr_slide(i)),
		      (size_t)sect->size);
	}
}

static size_t named_counted;
static void count_names(const char *blob, size_t size) {
	for (size_t at = 0; at < size; at += strlen(blob + at) + 1) {
		if (blob[at]) {
			named_counted++;
		}
	}
}
static void insert_names(const char *blob, size_t size) {
	for (size_t at = 0; at < size; at += strlen(blob + at) + 1) {
		if (blob[at]) {
			named_insert(blob + at);
		}
	}
}

// False means the app has no use for this selector, so the row is skipped. A set that could not
// be built reports and skips everything rather than installing everything: the only way the build
// fails is a failed allocation at launch, and widening the table on the way to running out of
// memory is the wrong direction to fail in.
static bool selector_is_named(const char *selector) {
	if (!named_capacity) {
		return false;
	}
	size_t i = (size_t)(selector_hash(selector) % named_capacity);
	while (named_selectors[i]) {
		if (!strcmp(named_selectors[i], selector)) {
			return true;
		}
		i = (i + 1) % named_capacity;
	}
	return false;
}

// The selector list the layer build wrote beside the layer, which is the whole bundle's worth
// rather than the part of it that happens to be loaded now. Found by locating the layer among the
// loaded images instead of recomputing the cache path, which is keyed on a hash this side does not
// own.
//
// By the symbol rather than by the path. The layer is named to dyld as
// /var/jb/var/cache/oslift/..., but /var/jb is a symlink into /private/preboot/<boot hash>/
// dopamine-<rand>/procursus, and that is the path the loaded image reports, so the prefix the
// daemon wrote matches nothing.
#define LAYER_BASENAME "/liblayer.dylib"

static char *named_buffer;

static bool layer_directory(char *out, size_t cap) {
	// The bind table is the layer's own export, so this is the layer whatever it is called and
	// wherever it was loaded from.
	const void *marker = dlsym(RTLD_DEFAULT, "oslift_layer_binds");
	Dl_info info;
	if (marker && dladdr(marker, &info) && info.dli_fname) {
		const char *slash = strrchr(info.dli_fname, '/');
		if (slash) {
			return (size_t)snprintf(out, cap, "%.*s", (int)(slash - info.dli_fname),
			                        info.dli_fname) < cap;
		}
	}
	// A layer with no binds exports no table, so fall back to the file name, which is this
	// project's own and not a prefix anything else shares.
	for (uint32_t i = 0; i < _dyld_image_count(); i++) {
		const char *name = _dyld_get_image_name(i);
		size_t n = name ? strlen(name) : 0;
		if (n < sizeof LAYER_BASENAME ||
		    strcmp(name + n - (sizeof LAYER_BASENAME - 1), LAYER_BASENAME) != 0) {
			continue;
		}
		return (size_t)snprintf(out, cap, "%.*s",
		                        (int)(n - (sizeof LAYER_BASENAME - 1)), name) < cap;
	}
	return false;
}

static bool read_selector_list(void) {
	char dir[PATH_MAX], path[PATH_MAX];
	if (!layer_directory(dir, sizeof dir)) {
		return false;
	}
	if ((size_t)snprintf(path, sizeof path, "%s/selectors.txt", dir) >= sizeof path) {
		return false;
	}
	FILE *f = fopen(path, "rb");
	if (!f) {
		return false;
	}
	if (fseek(f, 0, SEEK_END) != 0) {
		fclose(f);
		return false;
	}
	long size = ftell(f);
	if (size <= 0 || fseek(f, 0, SEEK_SET) != 0) {
		fclose(f);
		return false;
	}
	named_buffer = malloc((size_t)size + 1);
	if (!named_buffer) {
		fclose(f);
		return false;
	}
	size_t got = fread(named_buffer, 1, (size_t)size, f);
	fclose(f);
	if (got != (size_t)size) {
		free(named_buffer);
		named_buffer = NULL;
		return false;
	}
	// One selector per line becomes one nul-terminated string per line, so the same walk reads
	// this and a mapped __objc_methname.
	for (size_t at = 0; at < got; at++) {
		if (named_buffer[at] == '\n' || named_buffer[at] == '\r') {
			named_buffer[at] = 0;
		}
	}
	named_buffer[got] = 0;
	named_counted = 0;
	count_names(named_buffer, got);
	if (!named_counted) {
		free(named_buffer);
		named_buffer = NULL;
		return false;
	}
	named_capacity = named_counted * 2 + 64;
	named_selectors = calloc(named_capacity, sizeof *named_selectors);
	if (!named_selectors) {
		named_capacity = 0;
		free(named_buffer);
		named_buffer = NULL;
		return false;
	}
	insert_names(named_buffer, got);
	return true;
}

// Whether the named set is the whole bundle's or only the part of it that is loaded. The list the
// layer build wrote names every image in the bundle, so a rejection against it is final; the
// fallback reads the images loaded so far, so a rejection there can be overturned by a later one.
static bool filter_final;
// bundle_sections as of the last fallback build, so the set is rebuilt only when a bundle image
// that could carry new names has arrived. UINT_MAX is "never built", which no count can be.
static unsigned named_sections_built = UINT_MAX;

// Built at most once from the list, and otherwise only when a new bundle image could have added a
// name. This runs on every image the process loads, and rebuilding each time meant re-reading a
// 53009-line file, or re-walking every loaded image, 865 times in one layer build.
static void refresh_named_selectors(void) {
	if (filter_final) {
		return;
	}
	// Read exactly once, on the first call, which is from the constructor. It must not be retried
	// from the image-added callback: finding the layer means dlsym, and dlsym from inside dyld's
	// own add-image callback deadlocks on the lock dyld already holds (docs/ondevice-records.md).
	// The layer is an inserted library, so it is mapped well before this runs and there is
	// nothing a later attempt would find.
	static bool list_attempted;
	if (!list_attempted) {
		list_attempted = true;
		if (read_selector_list()) {
			filter_final = true;
			return;
		}
	}
	// Without that list, what is loaded now is all there is to go on. It covers the main
	// executable, which names nearly everything, but a selector named only by a framework the app
	// has not reached yet is missed -- so this is the fallback and not the plan.
	named_counted = 0;
	for_each_bundle_methname(count_names);
	if (bundle_sections == named_sections_built) {
		return;
	}
	named_sections_built = bundle_sections;
	free((void *)named_selectors);
	named_selectors = NULL;
	named_capacity = 0;
	if (!named_counted) {
		// Said with the counts, because "none" has three different causes -- image 0 is not the
		// main executable, nothing matched its directory, or the section is not where this looked
		// -- and they need telling apart from a log.
		fprintf(stderr, "[oslift] no selector names found: %u image(s) under the executable's "
		                "directory, %u with an __objc_methname\n",
		        bundle_images, bundle_sections);
		fflush(stderr);
		return;
	}
	named_capacity = named_counted * 2 + 64;
	named_selectors = calloc(named_capacity, sizeof *named_selectors);
	if (!named_selectors) {
		named_capacity = 0;
		return;
	}
	for_each_bundle_methname(insert_names);
}

// Zero in x0, which is how a BOOL, an integer and a pointer all come back.
static long long answer_zero(id self, SEL cmd) {
	(void)self;
	(void)cmd;
	return 0;
}

// Zero in d0, which is where a double comes back, and a float in its low half. answer_zero leaves
// d0 as the caller's last floating-point work left it, so the 53 of the SDK's rows that return one
// of these -- -[UIScreen currentEDRHeadroom] among them -- would answer with whatever number
// happened to be there.
static double answer_zero_float(id self, SEL cmd) {
	(void)self;
	(void)cmd;
	return 0;
}

// The answer of zero for a method of these types, by the type it returns. A struct or a union is
// returned in registers or through a buffer depending on its layout, which one function cannot
// match for every row, so none is added for it: the forwarding net answers it instead, through an
// invocation whose return buffer is the right size and starts zeroed.
static IMP zero_answer(const char *types) {
	// Type qualifiers -- const, in, out, oneway and the rest -- come before the type itself.
	while (*types && strchr("rnNoORV", *types)) {
		types++;
	}
	switch (*types) {
	case 'd':
	case 'f':
		return (IMP)answer_zero_float;
	case '{':
	case '(':
		return NULL;
	default:
		return (IMP)answer_zero;
	}
}

// Whether two type encodings describe the same types. The digits are the frame offsets the
// compiler writes into a method's encoding ("v24@0:8q16") and the table leaves out ("v@:q"), so
// they are skipped on both sides; every type character has to agree. An array's element count is
// digits too, and the table never encodes an array, so an older method that takes one does not
// match whatever its count.
static bool same_types(const char *a, const char *b) {
	for (;;) {
		while (*a >= '0' && *a <= '9') {
			a++;
		}
		while (*b >= '0' && *b <= '9') {
			b++;
		}
		if (*a != *b) {
			return false;
		}
		if (!*a) {
			return true;
		}
		a++;
		b++;
	}
}

// The older method's implementation under the newer selector, where the row names one and this OS
// has it with the row's types. The IMP is the one the named class resolves now, so a subclass that
// overrides the older method keeps its override under the older name only; the newer selector
// reaches the class's own. False leaves the row to the answer of zero.
static bool install_previous(const Standin *s, Class target, SEL sel) {
	Method older = class_getInstanceMethod(target, sel_registerName(s->from));
	const char *have = older ? method_getTypeEncoding(older) : NULL;
	if (!have) {
		return false;
	}
	if (!same_types(have, s->types)) {
		fprintf(stderr, "[oslift] %c[%s %s] is not given this OS's %s: that is %s where the SDK "
		                "says %s\n",
		        s->on_the_class ? '+' : '-', s->class_name, s->selector, s->from, have, s->types);
		fflush(stderr);
		return false;
	}
	if (!class_addMethod(target, sel, method_getImplementation(older), have)) {
		return false;
	}
	fprintf(stderr, "[oslift] added %c[%s %s] as this OS's %s, which it replaces\n",
	        s->on_the_class ? '+' : '-', s->class_name, s->selector, s->from);
	fflush(stderr);
	return true;
}

// Defined below, with the forwarding net it belongs to: a class that answers
// methodSignatureForSelector: itself never reaches a replacement installed on NSObject, so the
// net has to be installed on it as well. Wanted here because this is where a row's class is
// resolved, and that lookup is the expensive part of both jobs.
static void wrap_signature_overrides(Class from, Class stop);

// What is left to do for each row. The whole table is retried as images arrive, because a class a
// row names may belong to a framework the app has not loaded yet -- so a row is not finished until
// its class exists and has been answered. A row that is finished is never looked at again, which
// is the difference between one pass and 865 of them.
static unsigned char *row_done;
static unsigned rows_left;
static unsigned total_added, total_unnamed;

// Each row's filter answer, resolved in one pass the moment the final list is in hand so that the
// index and the file it points into can be released. A row whose class has not appeared yet still
// needs its answer later, so without this the list would have to be held for the life of the
// process: 1781 bytes here against about 1.8 MB there.
static unsigned char *row_keep;
static bool keep_resolved;

// The whole file in one buffer, from one read. Null with `why` saying what went wrong when there
// is none to be had.
static char *read_table(const char *path, size_t *size, const char **why) {
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0) {
		*why = strerror(errno);
		return NULL;
	}
	struct stat st;
	char *text = NULL;
	if (fstat(fd, &st) != 0) {
		*why = strerror(errno);
	} else if (st.st_size <= 0) {
		*why = "it is empty";
	} else if (!(text = malloc((size_t)st.st_size + 1))) {
		*why = "no memory to read it into";
	} else if (read(fd, text, (size_t)st.st_size) != st.st_size) {
		*why = "it could not be read whole";
		free(text);
		text = NULL;
	}
	close(fd);
	*size = text ? (size_t)st.st_size : 0;
	return text;
}

// Once, from the constructor, before the first pass: the rows written out above and the table's
// after them, in one array the passes walk. The table is split in place, so a process pays one
// read and three allocations for it however many rows it has, and nothing per row. Measured on
// the phone, 17.0: the 1778 rows read and split in 0.21 to 0.27 ms, and a probe's dlopen of the
// pack 224 to 229 ms against 226 to 229 with the same rows compiled in.
//
// Without a table the rows written out above are all there is, and the log says so: a table that
// is missing or unreadable is a launch with fewer stand-ins, never one that fails.
//
// OSLIFT_OBJC_STANDINS in the environment names another file, so a table can be tried in a probe,
// or in an app through cycle.sh --env, without installing a package.
static void load_standins(void) {
	uint64_t start = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
	const char *path = getenv("OSLIFT_OBJC_STANDINS") ?: OSLIFT_OBJC_STANDINS;
	const char *why = NULL;
	size_t size = 0;
	table_text = read_table(path, &size, &why);
	size_t cap = N_WRITTEN_HERE + (table_text ? oslift_standin_lines(table_text, size) : 0);
	standins = calloc(cap, sizeof(*standins));
	// Both per-row flags in one allocation, done then keep.
	row_done = calloc(cap, 2);
	if (!standins || !row_done) {
		free(standins);
		free(row_done);
		free(table_text);
		standins = NULL;
		row_done = NULL;
		table_text = NULL;
		fprintf(stderr, "[oslift] no memory for %zu method stand-in rows, so none are installed\n",
		        cap);
		fflush(stderr);
		return;
	}
	row_keep = row_done + cap;
	memcpy(standins, written_here, sizeof(written_here));
	size_t parsed = 0, malformed = 0;
	if (table_text) {
		parsed = oslift_standin_parse(table_text, size, standins + N_WRITTEN_HERE, &malformed);
	}
	n_standins = N_WRITTEN_HERE + parsed;
	rows_left = (unsigned)n_standins;
	if (!table_text) {
		fprintf(stderr, "[oslift] no method stand-in table at %s (%s), so only the %zu written "
		                "into the shim are installed\n",
		        path, why, N_WRITTEN_HERE);
	} else {
		fprintf(stderr, "[oslift] method stand-in table: %zu row(s) read from %s in %.3f ms, %zu "
		                "line(s) skipped as not rows\n",
		        parsed, path, (double)(clock_gettime_nsec_np(CLOCK_UPTIME_RAW) - start) / 1e6,
		        malformed);
	}
	fflush(stderr);
}

static void install_standins(void) {
	if (!rows_left) {
		return;
	}
	refresh_named_selectors();
	if (filter_final && !keep_resolved) {
		keep_resolved = true;
		for (size_t i = 0; i < n_standins; i++) {
			row_keep[i] = standins[i].always || selector_is_named(standins[i].selector);
		}
		free((void *)named_selectors);
		free(named_buffer);
		named_selectors = NULL;
		named_buffer = NULL;
		named_capacity = 0;
	}
	Class nsobject = [NSObject class];
	Class stop = nsobject, meta_stop = object_getClass(nsobject);
	unsigned added = 0, unnamed = 0;
	for (size_t i = 0; i < n_standins; i++) {
		if (row_done[i]) {
			continue;
		}
		const Standin *s = &standins[i];
		// Resolved before the filter is consulted, because the row is not finished while its
		// class is still missing whatever the filter says, and this is the one lookup both the
		// install and the forwarding net below need.
		Class cls = objc_getClass(s->class_name);
		if (!cls) {
			continue;
		}
		// A class the layer re-exported onto NSObject answers to NSObject's name, and adding the
		// row there would give the selector to every object in the process.
		if (cls == nsobject) {
			row_done[i] = 1;
			rows_left--;
			continue;
		}
		// The classes the table names, each walked up to NSObject -- whose own method the
		// Forwarding group hooks, so the walk stops short of it -- and their metaclasses the same
		// way, for a class method. Done for every row whose class exists, filter or not: the net
		// is per class, and a class that overrides methodSignatureForSelector: has to be wrapped
		// whether or not this particular row installs anything on it.
		wrap_signature_overrides(cls, stop);
		wrap_signature_overrides(object_getClass(cls), meta_stop);
		// The rows written out by hand above are for classes the SDK headers do not declare -- a
		// Swift class among them -- so they carry `always` and are not subject to the filter.
		if (!(keep_resolved ? row_keep[i] : (s->always || selector_is_named(s->selector)))) {
			// Final only against the list the layer build wrote. Against the loaded images the
			// answer can still change, so the row stays open and costs one class lookup a pass.
			if (filter_final) {
				row_done[i] = 1;
				rows_left--;
				unnamed++;
			}
			continue;
		}
		row_done[i] = 1;
		rows_left--;
		Class target = s->on_the_class ? object_getClass(cls) : cls;
		SEL sel = sel_registerName(s->selector);
		if (class_getInstanceMethod(target, sel)) {
			continue;
		}
		if (s->from && install_previous(s, target, sel)) {
			added++;
			continue;
		}
		IMP answer = zero_answer(s->types);
		if (answer && class_addMethod(target, sel, answer, s->types)) {
			added++;
			fprintf(stderr, "[oslift] added %c[%s %s], which this OS does not have\n",
			        s->on_the_class ? '+' : '-', s->class_name, s->selector);
			fflush(stderr);
		}
	}
	if (!added && !unnamed) {
		return;
	}
	total_added += added;
	total_unnamed += unnamed;
	// Reported only when a pass changed something, because the retry runs once per image the
	// process loads -- 865 passes in one layer build. Where the names came from is filter_final's
	// to say: named_buffer is freed as soon as the rows' answers are resolved.
	fprintf(stderr, "[oslift] method stand-ins: %u added, %u skipped as not named by this app, "
	                "out of %zu the SDK adds; %zu selector(s) %s, %u row(s) still waiting for a "
	                "class\n",
	        total_added, total_unnamed, n_standins, named_counted,
	        filter_final ? "from the list the layer build wrote"
	                     : "from the images loaded so far (the list was not found)",
	        rows_left);
	fflush(stderr);
}

static void report_once(id receiver, SEL selector, const char *how) {
	static const void *seen[SEEN_MAX][2];
	static int used;
	static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
	Class cls = object_getClass(receiver);
	pthread_mutex_lock(&lock);
	for (int i = 0; i < used; i++) {
		if (seen[i][0] == (const void *)cls && seen[i][1] == (const void *)selector) {
			pthread_mutex_unlock(&lock);
			return;
		}
	}
	// Full, an unseen pair cannot be told from a seen one, and reporting it anyway is a line on
	// every send. Said once, then quiet.
	if (used == SEEN_MAX) {
		static int overflow_said;
		int say = !overflow_said;
		overflow_said = 1;
		pthread_mutex_unlock(&lock);
		if (say) {
			fprintf(stderr, "[oslift] %d missing methods reported; further ones are not\n",
			        SEEN_MAX);
			fflush(stderr);
		}
		return;
	}
	seen[used][0] = (const void *)cls;
	seen[used][1] = (const void *)selector;
	used++;
	pthread_mutex_unlock(&lock);
	// class_isMetaClass says whether the send was to the class or to an instance of it, which is
	// what tells a missing class method from a missing instance one.
	fprintf(stderr, "[oslift] %c[%s %s] is not on this OS; %s\n",
	        class_isMetaClass(cls) ? '+' : '-', class_getName(cls), sel_getName(selector),
	        how);
	fflush(stderr);
}

// An integer return, so nothing tries to retain an object that was never made, and room for more
// arguments than a real selector is likely to pass: the forwarding frame is laid out from this
// signature, and one narrower than the call that arrived traps in CoreFoundation's
// ___forwarding___ once the invocation returns. A selector taking no arguments forwarded cleanly
// while a one-argument setter trapped, which is what pointed at the width. The arguments
// themselves are never read.
#define GENERIC_SIGNATURE "q@:qqqqqqqq"

static NSMethodSignature *generic_signature(void) {
	return [NSMethodSignature signatureWithObjCTypes:GENERIC_SIGNATURE];
}

// Off with OSLIFT_NO_SELECTOR_FALLBACK, which takes out the whole net: the hooks below and the
// per-class wrappers alike.
static bool forwarding_on;

// A class with its own methodSignatureForSelector: never reaches the replacement installed on
// NSObject, so the net stops below it. UITextView is such a class -- its override is in UIKitCore,
// returns nil for a selector it does not have, and -[GoodNotesTextView
// setAllowedWritingToolsResultOptions:] reached doesNotRecognizeSelector: through it and raised.
//
// Each such override is wrapped rather than replaced: the class's own implementation is asked
// first, so a class that really forwards keeps forwarding, and the generic signature is the answer
// only where it declined. Only the chains of the classes the table names are walked, because those
// are the classes a newer-OS selector is sent to; that is a few dozen lookups rather than the
// method list of every class in the process.
//
// Not Logos, which hooks classes named when the file is written: these are found at runtime, from
// a generated table, and differ by OS and by app. So each is wrapped through the runtime, one
// wrapper per class holding that class's own original. A shared wrapper would have to pick the
// original from the receiver, which does not change on a call to super: an override asking
// [super methodSignatureForSelector:] of a wrapped superclass would get its own original again,
// and recurse until the stack ran out.
#define MAX_WRAPPED 128

typedef NSMethodSignature *(*SignatureIMP)(id, SEL, SEL);

static IMP wrappers[MAX_WRAPPED];
static int wrapped_count;

// This image's __TEXT, where the hooks below are. Taken once by the constructor rather than asked
// of dladdr, which searches every loaded image for the address: is_net is asked for every class a
// walk finds owning the method and twice for every image the process loads.
static uintptr_t net_text_start, net_text_end;

// The segment's size is read off this image's own load commands: __TEXT starts at the header, and
// the loader's segment lookups are the kind that answered with nothing in
// for_each_bundle_methname.
static void find_net_text(void) {
	Dl_info info;
	if (!dladdr((const void *)&find_net_text, &info)) {
		return;
	}
	const struct mach_header_64 *mh = info.dli_fbase;
	const uint8_t *at = (const uint8_t *)(mh + 1);
	for (uint32_t i = 0; i < mh->ncmds; i++) {
		const struct segment_command_64 *seg = (const struct segment_command_64 *)at;
		if (seg->cmd == LC_SEGMENT_64 &&
		    strncmp(seg->segname, SEG_TEXT, sizeof seg->segname) == 0) {
			net_text_start = (uintptr_t)mh;
			net_text_end = (uintptr_t)mh + seg->vmsize;
			return;
		}
		at += seg->cmdsize;
	}
}

// Whether an installed implementation is the net's: one of the hooks below, which are this image's
// functions, or a wrapper, which is a block trampoline in libobjc and so has to be remembered.
// Recognised by address rather than by name because Logos names the hooks, not this file.
static bool is_net(IMP imp) {
	if (!imp) {
		return false;
	}
	// An IMP is signed on arm64e; the range is of plain addresses.
	uintptr_t at = (uintptr_t)ptrauth_strip((void *)imp, ptrauth_key_function_pointer);
	if (at >= net_text_start && at < net_text_end) {
		return true;
	}
	for (int i = 0; i < wrapped_count; i++) {
		if (wrappers[i] == imp) {
			return true;
		}
	}
	return false;
}

static IMP signature_wrapper(SignatureIMP orig) {
	return imp_implementationWithBlock(^NSMethodSignature *(id self, SEL selector) {
		NSMethodSignature *signature = orig(self, @selector(methodSignatureForSelector:), selector);
		return signature ?: generic_signature();
	});
}

// Whether the method is the class's own rather than one it inherits, which is the only case worth
// wrapping: wrapping an inherited one would install it on a class that never dispatched to it.
static int owns_method(Class cls, SEL sel) {
	unsigned count = 0;
	Method *list = class_copyMethodList(cls, &count);
	int found = 0;
	for (unsigned i = 0; i < count && !found; i++) {
		found = method_getName(list[i]) == sel;
	}
	free(list);
	return found;
}

// The classes whose chain has already been walked. owns_method copies a whole method list to
// answer, so walking one chain costs a malloc and a copy per class in it -- and this is retried on
// every image the process loads. Without this set, the retry was 865 passes over 1781 rows and
// 15.4 s of a 24.8 s layer build, measured; with it each class is walked once ever. A class cannot
// start owning methodSignatureForSelector: after the fact, so one walk is the whole answer.
#define MAX_WALKED 4096
static Class walked[MAX_WALKED];
static unsigned walked_count;

static bool walked_before(Class c) {
	size_t i = ((uintptr_t)c >> 4) % MAX_WALKED;
	while (walked[i]) {
		if (walked[i] == c) {
			return true;
		}
		i = (i + 1) % MAX_WALKED;
	}
	// Full is reported by claiming every class is walked: wrapping nothing further is the inert
	// failure, and the alternative is walking every chain on every image again.
	if (walked_count >= MAX_WALKED - 1) {
		return true;
	}
	walked[i] = c;
	walked_count++;
	return false;
}

// Takes a class or a metaclass: on a metaclass the method found is the class method, and the walk
// stops at NSObject's metaclass, whose own one the Forwarding group hooks.
static void wrap_signature_overrides(Class from, Class stop) {
	if (!forwarding_on) {
		return;
	}
	SEL sel = @selector(methodSignatureForSelector:);
	for (Class c = from; c && c != stop; c = class_getSuperclass(c)) {
		if (walked_before(c)) {
			// The chain above it was walked with it, so there is nothing left up there either.
			return;
		}
		if (!owns_method(c, sel)) {
			continue;
		}
		Method m = class_getInstanceMethod(c, sel);
		IMP current = m ? method_getImplementation(m) : NULL;
		// The net's own -- on Swift's root, which a Swift class's chain ends at -- already answers.
		if (!current || is_net(current) || wrapped_count >= MAX_WRAPPED) {
			continue;
		}
		IMP wrapper = signature_wrapper((SignatureIMP)current);
		wrappers[wrapped_count++] = wrapper;
		method_setImplementation(m, wrapper);
		fprintf(stderr, "[oslift] %c[%s methodSignatureForSelector:] is the class's own, so the "
		                "forwarding net is installed there too\n",
		        class_isMetaClass(c) ? '+' : '-', class_getName(c));
		fflush(stderr);
	}
}

// A send forwarding did not take is reported and then raised as it would have been. Returning from
// doesNotRecognizeSelector: is not an option: ___forwarding___ traps on the instruction after the
// call, so this cannot be the place a missing selector is answered -- the signature above is, and
// reaching this means that did not work. What is worth knowing then is why: either the signature
// above is no longer the implementation installed -- something swizzled NSObject after this did --
// or it ran and returned nil anyway. Asking it again is safe: it is a lookup, and this frame is
// already lost.
static void say_why_forwarding_failed(id self, SEL selector) {
	static int said;
	if (said) {
		return;
	}
	said = 1;
	Class cls = object_getClass(self);
	Method m = class_getInstanceMethod(cls, @selector(methodSignatureForSelector:));
	IMP installed = m ? method_getImplementation(m) : NULL;
	NSMethodSignature *answer = [self methodSignatureForSelector:selector];
	char where[192];
	oslift_describe_address((uint64_t)(uintptr_t)installed, where, sizeof(where));
	// Which class in the chain it came from, since the one that owns it is the one to install on.
	const char *owner = "?";
	for (Class c = cls; c; c = class_getSuperclass(c)) {
		Method own = class_getInstanceMethod(c, @selector(methodSignatureForSelector:));
		if (own && method_getImplementation(own) == installed) {
			owner = class_getName(c);
		}
	}
	fprintf(stderr, "[oslift] methodSignatureForSelector: on %s is %s (%s), highest owner %s, and "
	                "answers %s; the generic signature is %s\n",
	        class_getName(cls), is_net(installed) ? "ours" : "NOT ours", where, owner,
	        answer ? "a signature" : "nil", generic_signature() ? "valid" : "nil");
	fflush(stderr);
}

// Swift's root class, under the name its source gives it. Bound to the real class at %init, since
// its runtime name is mangled.
@class SwiftObject;

// The net. A send to a class is covered by NSObject's metaclass, not by NSObject: the metaclass
// chain does end at NSObject, but it passes NSObject's own class methods of these names first --
// CoreFoundation defines both sides. So both sides are hooked; with the instance side alone, the
// self-test's class send raised on the phone.
%group Forwarding

%hook NSObject

- (NSMethodSignature *)methodSignatureForSelector:(SEL)selector {
	return %orig ?: generic_signature();
}

+ (NSMethodSignature *)methodSignatureForSelector:(SEL)selector {
	return %orig ?: generic_signature();
}

// The invocation's return value starts zeroed and is left that way, which is the answer.
- (void)forwardInvocation:(NSInvocation *)invocation {
	report_once(self, invocation.selector, "answered with zero");
}

+ (void)forwardInvocation:(NSInvocation *)invocation {
	report_once(self, invocation.selector, "answered with zero");
}

- (void)doesNotRecognizeSelector:(SEL)selector {
	report_once(self, selector, "forwarding did not take it, so it is raised");
	say_why_forwarding_failed(self, selector);
	%orig;
}

+ (void)doesNotRecognizeSelector:(SEL)selector {
	report_once(self, selector, "forwarding did not take it, so it is raised");
	say_why_forwarding_failed(self, selector);
	%orig;
}

%end

// A Swift class deriving from nothing passes through neither of NSObject's sides, so its root is
// given the two methods it lacks -- that is the root a framework stand-in's classes hang off. A
// class send ends there too: the root metaclass's superclass is the root. Measured on 17.0, it owns
// neither of these on either side, and owns -doesNotRecognizeSelector:, which is Swift's own
// fatalError and is left alone.
%hook SwiftObject

%new(@@::)
- (NSMethodSignature *)methodSignatureForSelector:(SEL)selector {
	return generic_signature();
}

%new(v@:@)
- (void)forwardInvocation:(NSInvocation *)invocation {
	report_once(self, invocation.selector, "answered with zero");
}

%end

%end

// Declared so the self-test below can send it typed; nothing implements it, which is the point.
@interface NSObject (OSLiftSelfTest)
- (long)osliftSelectorNothingImplements:(long)value;
+ (long)osliftSelectorNothingImplements:(long)value;
@end

// One send of the selector nothing implements, to an instance ('-') or to the class ('+').
static void selftest_send(id receiver, char side, Class cls) {
	long answer = 0;
	const char *outcome = "answered";
	@try {
		answer = [receiver osliftSelectorNothingImplements:1];
	} @catch (NSException *e) {
		outcome = "raised";
	}
	fprintf(stderr, "[oslift] forwarding self-test on %c[%s]: %s (%ld)\n", side,
	        class_getName(cls), outcome, answer);
}

// Sends a selector nothing implements and says whether the net answered it, which is the only way
// to know the net works before something needs it: forwarding is reached so rarely in a normal run
// that "it never fired" says nothing either way. Opt-in, because it allocates a UIKit instance.
static void selftest_forwarding(void) {
	static int done;
	const char *want = getenv("OSLIFT_SELFTEST_FORWARDING");
	if (done || !want) {
		return;
	}
	Class cls = objc_getClass(*want && strcmp(want, "1") ? want : "UITextView");
	if (!cls) {
		return;
	}
	done = 1;
	// Allocated and never initialised, since the send is all it is for -- and so never released
	// either, which would run dealloc on an object no init has set up. Kept for the process.
	static id probe;
	probe = [cls alloc];
	selftest_send(probe, '-', cls);
	// A class method is looked up on the metaclass chain, which reaches NSObject's own class
	// methods before it reaches NSObject, so the instance side answering says nothing about it.
	selftest_send(cls, '+', cls);
	fflush(stderr);
}

// Whether the net is still the net. A library that swizzles NSObject's forwarding after this did
// leaves no trace otherwise: the install reported success, and the first selector that needed it
// raises instead, a long way from here and naming nothing.
static void check_forwarding_still_ours(void) {
	static int complained[2];
	if (!forwarding_on) {
		return;
	}
	Class sides[2] = { [NSObject class], object_getClass([NSObject class]) };
	for (int i = 0; i < 2; i++) {
		if (complained[i]) {
			continue;
		}
		Method m = class_getInstanceMethod(sides[i], @selector(methodSignatureForSelector:));
		IMP installed = m ? method_getImplementation(m) : NULL;
		if (installed && !is_net(installed)) {
			complained[i] = 1;
			char where[192];
			oslift_describe_address((uint64_t)(uintptr_t)installed, where, sizeof(where));
			fprintf(stderr, "[oslift] %c[NSObject methodSignatureForSelector:] is no longer this "
			                "shim's but %s: something replaced it, so a selector this OS lacks "
			                "raises rather than answering with zero\n",
			        i ? '+' : '-', where);
			fflush(stderr);
		}
	}
}

// Retried as images arrive: this runs before the app's own libraries are up, so a class a stand-in
// names may not be there yet. The net itself is not retried: NSObject's methods are
// CoreFoundation's and Swift's root is libswiftCore's, and this image links both, so both are
// there before it runs.
static void on_image(const struct mach_header *header, intptr_t slide) {
	(void)header;
	(void)slide;
	install_standins();
	check_forwarding_still_ours();
	selftest_forwarding();
}

%ctor {
	forwarding_on = !getenv("OSLIFT_NO_SELECTOR_FALLBACK");
	find_net_text();
	if (forwarding_on) {
		%init(Forwarding, SwiftObject = objc_getClass("_TtCs12_SwiftObject"));
		fprintf(stderr, "[oslift] selector fallback installed on NSObject, both sides, and on "
		                "Swift's root\n");
		fflush(stderr);
	}
	load_standins();
	install_standins();
	_dyld_register_func_for_add_image(on_image);
}

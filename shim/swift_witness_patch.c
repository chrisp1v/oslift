// Load-time patches to this OS's libswiftCore, so that it tolerates the Failure associated type
// iOS 18 added to AsyncSequence and AsyncIteratorProtocol and 17.0's protocol descriptors lack --
// and one that makes it stricter: a mangled name its demangler cannot read to the end fails,
// instead of answering with whatever type it had read when it stopped. It also puts the shim in
// the runtime's own override slot for swift_getTypeByMangledName, so every lookup passes
// mangled_rewrite.c before the demangler sees it.
//
// Where each patch goes and what it writes is decided in swift_witness_scan.h, which is pure so
// that tools/tryrelax.c can run the same scans over every supported OS's libswiftCore on a Mac.
// This file is the part only the device can do: find the running image, make its pages writable,
// write what the scans answered, and say so.
#include <dlfcn.h>
#include <libkern/OSCacheControl.h>
#include <mach/mach.h>
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include "swift_witness_scan.h"

// Shared cache pages carry no write permission even in max_protection, so mprotect fails with
// EACCES and VM_PROT_COPY is what gets a private copy of the page to patch.
static int patch_words(uint32_t *at, const uint32_t *words, size_t count, const char **why) {
	long page_size = sysconf(_SC_PAGESIZE);
	uintptr_t page = (uintptr_t)at & ~(uintptr_t)(page_size - 1);
	uintptr_t last = ((uintptr_t)(at + count) + page_size - 1) & ~(uintptr_t)(page_size - 1);
	size_t span = last - page;

	if (mprotect((void *)page, span, PROT_READ | PROT_WRITE) != 0) {
		kern_return_t kr = vm_protect(mach_task_self(), (vm_address_t)page, (vm_size_t)span,
		                              false, VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY);
		if (kr != KERN_SUCCESS) {
			static char buf[64];
			snprintf(buf, sizeof(buf), "mprotect and vm_protect(COPY) both failed (kr=%d)", kr);
			*why = buf;
			return 0;
		}
	}
	for (size_t i = 0; i < count; i++) {
		at[i] = words[i];
	}
	if (mprotect((void *)page, span, PROT_READ | PROT_EXEC) != 0) {
		vm_protect(mach_task_self(), (vm_address_t)page, (vm_size_t)span, false,
		           VM_PROT_READ | VM_PROT_EXECUTE);
	}
	sys_icache_invalidate(at, count * sizeof(*at));
	return 1;
}

static int patch_rewrite(uint32_t *text, const struct oslift_rewrite *r, const char **why) {
	return patch_words(&text[r->at], r->words, r->count, why);
}

// instantiateWitnessTable's bound check; see oslift_scan_witness_check.
static void relax_witness_check(uint32_t *text, size_t words) {
	struct oslift_scan scan;
	oslift_scan_witness_check(text, words, &scan);
	// The function holds one such check. Two matches mean at least one is in code this was never
	// reasoned about, and redirecting a branch there is worse than leaving the check alone; 15.0,
	// 16.5 and 17.0 have one each.
	if (scan.candidates > 1) {
		fprintf(stderr, "[oslift] witness check not patched: %d candidates matched where "
		                "instantiateWitnessTable has one\n", scan.candidates);
		return;
	}
	int patched = 0;
	const char *why = scan.why;
	for (int k = 0; k < scan.count; k++) {
		const struct oslift_rewrite *r = &scan.rewrite[k];
		if (patch_rewrite(text, r, &why)) {
			patched++;
			fprintf(stderr, "[oslift] relaxed witness requirement check at %p -> %p\n",
			        (void *)&text[r->site], (void *)&text[r->target]);
		} else {
			fprintf(stderr, "[oslift] found the witness check at %p but could not patch it: %s\n",
			        (void *)&text[r->site], why);
		}
	}
	if (!patched) {
		fprintf(stderr, "[oslift] witness check not patched: %d candidate(s) matched, %s\n",
		        scan.candidates, why);
	}
}

// The type lookup sites in _checkGenericRequirements; see oslift_scan_lookup_errors.
static void relax_lookup_errors(uint32_t *text, size_t words) {
	struct oslift_scan scan;
	oslift_scan_lookup_errors(text, words, &scan);
	if (!scan.anchors) {
		fprintf(stderr, "[oslift] requirement loop not found; type lookup errors left alone\n");
		return;
	}

	fprintf(stderr, "[oslift] requirement loop kind check at %p\n", (void *)&text[scan.anchor]);
	int patched = 0;
	for (int k = 0; k < scan.count; k++) {
		const struct oslift_rewrite *r = &scan.rewrite[k];
		const char *why = NULL;
		if (patch_rewrite(text, r, &why)) {
			patched++;
			fprintf(stderr, "[oslift] type lookup error routed to the unresolved path at "
			                "%p -> %p\n",
			        (void *)&text[r->site], (void *)&text[r->target]);
		} else {
			fprintf(stderr, "[oslift] cannot patch the tag test at %p: %s\n",
			        (void *)&text[r->site], why ? why : "?");
		}
	}
	if (patched < 2) {
		fprintf(stderr, "[oslift] only %d type lookup error site(s) patched; requirements "
		                "naming a missing associated type will still fail\n",
		        patched);
	}
}

// Demangler::demangleType's operator loop, as oslift_scan_partial_demangle found it before
// anything was written.
static void fix_partial_demangle(uint32_t *text, const struct oslift_scan *scan) {
	// One on 15.0, 16.5 and 17.0. As with the witness check, a second match is code nobody read.
	if (scan->candidates > 1) {
		fprintf(stderr, "[oslift] demangler not patched: %d candidates matched where "
		                "demangleType has one; a name it reads partway still answers with the "
		                "last type read\n", scan->candidates);
		return;
	}
	int patched = 0;
	const char *why = scan->why;
	for (int k = 0; k < scan->count; k++) {
		const struct oslift_rewrite *r = &scan->rewrite[k];
		if (patch_rewrite(text, r, &why)) {
			patched++;
			fprintf(stderr, "[oslift] a name the demangler stops reading partway now fails at "
			                "%p -> %p, rather than answering with the last type it read\n",
			        (void *)&text[r->site], (void *)&text[r->target]);
		} else {
			fprintf(stderr, "[oslift] found the demangler's operator loop at %p but could not "
			                "patch it: %s\n", (void *)&text[r->site], why);
		}
	}
	if (!patched) {
		fprintf(stderr, "[oslift] demangler not patched: %d candidate(s) matched, %s; a name it "
		                "reads partway still answers with the last type read\n",
		        scan->candidates, why);
	}
}

// libswiftCore's, which the shim links; declared here because this file includes nothing of the
// shim, so that tools/relaxprobe.c can build it alone.
extern __attribute__((swiftcall)) const void *swift_getTypeByMangledNameInContext(
    const char *name, size_t length, const void *context, const void *const *generic_args);

// A data word of the runtime's, written with its page made writable first should it not be.
static int write_pointer(void **slot, void *value, const char **why) {
	long page_size = sysconf(_SC_PAGESIZE);
	uintptr_t page = (uintptr_t)slot & ~(uintptr_t)(page_size - 1);
	if (mprotect((void *)page, (size_t)page_size, PROT_READ | PROT_WRITE) != 0) {
		kern_return_t kr = vm_protect(mach_task_self(), (vm_address_t)page, (vm_size_t)page_size,
		                              false, VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY);
		if (kr != KERN_SUCCESS) {
			static char buf[64];
			snprintf(buf, sizeof(buf), "mprotect and vm_protect(COPY) both failed (kr=%d)", kr);
			*why = buf;
			return 0;
		}
	}
	*slot = value;
	return 1;
}

// Makes the shim swift_getTypeByMangledName's override, so that a name holding a reference the
// resolver turns down can be answered with a neutral argument wherever it is looked up; see
// oslift_scan_lookup_override, and oslift_type_lookup_override in mangled_rewrite.c.
static void install_lookup_override(uint32_t *text, size_t words, size_t demangle_site) {
	struct oslift_scan scan;
	oslift_scan_lookup_override(text, words, (uint64_t)(uintptr_t)text, demangle_site, &scan);
	if (scan.count != 1) {
		fprintf(stderr, "[oslift] lookup override not installed: %d wrapper(s) of the shape, %d "
		                "of them the name lookup's (%s); a type this OS cannot form is not "
		                "answered with a neutral argument\n",
		        scan.candidates, scan.count, scan.count ? "one was expected" : scan.why);
		return;
	}
	// Looked up rather than linked, because tools/relaxprobe.c builds this file without the rest
	// of the shim, and there the slot is found and left alone.
	void *override = dlsym(RTLD_SELF, "oslift_type_lookup_override");
	void **slot = (void **)(uintptr_t)scan.slot;
	if (!override) {
		fprintf(stderr, "[oslift] lookup override slot at %p, and nothing in this image to put "
		                "in it\n", (void *)slot);
		return;
	}
	// The wrapper fills its slot from the runtime's override section the first time anything is
	// looked up, and would overwrite a slot written before that with null; a lookup of Int makes
	// sure it has.
	(void)swift_getTypeByMangledNameInContext("Si", 2, NULL, NULL);
	if (*slot) {
		fprintf(stderr, "[oslift] lookup override slot at %p already holds %p; left alone\n",
		        (void *)slot, *slot);
		return;
	}
	const char *why = NULL;
	if (!write_pointer(slot, override, &why)) {
		fprintf(stderr, "[oslift] found the lookup override slot at %p but could not write it: "
		                "%s\n", (void *)slot, why);
		return;
	}
	fprintf(stderr, "[oslift] every type lookup passes the shim first: override slot at %p, "
	                "swift_getTypeByMangledName's implementation at %p\n",
	        (void *)slot, (void *)&text[scan.rewrite[0].target]);
}

// The requirement loop's kind check, rewritten to skip plain same-type requirements; see
// oslift_scan_sametype.
static void relax_sametype_requirements(uint32_t *text, size_t words) {
	struct oslift_scan scan;
	oslift_scan_sametype(text, words, &scan);
	// 15.0 and 16.5: the code is there and is a shape this relaxation must not be written into.
	// Said as what it is, since OSLIFT_PATCH=sametype was asked for by name.
	if (scan.inapplicable) {
		fprintf(stderr, "[oslift] same-type relaxation does not apply to this runtime: %s; "
		                "witness and lookup are unaffected\n", scan.why);
		return;
	}
	int patched = 0;
	const char *why = scan.why;
	for (int k = 0; k < scan.count; k++) {
		const struct oslift_rewrite *r = &scan.rewrite[k];
		if (patch_rewrite(text, r, &why)) {
			patched++;
			fprintf(stderr, "[oslift] same-type requirement checks relaxed at %p -> %p\n",
			        (void *)&text[r->site], (void *)&text[r->target]);
		} else {
			fprintf(stderr, "[oslift] found the requirement check at %p but could not patch "
			                "it: %s\n", (void *)&text[r->site], why);
		}
	}
	if (!patched) {
		fprintf(stderr, "[oslift] requirement check not patched: %d candidate(s) matched, %s\n",
		        scan.candidates, why);
	}
}

#define SWIFT_CORE_PATH_SUFFIX "/libswiftCore.dylib"

// By image name, not by a symbol in it: the shim interposes some of the runtime's own entry points,
// and dlsym and dladdr report an interposed symbol as living in the image that replaced it, so
// anchoring on one silently points the scan at the shim and every patch then fails to match.
static const struct mach_header_64 *runtime_image(const char **name_out) {
	size_t suffix = strlen(SWIFT_CORE_PATH_SUFFIX);
	uint32_t count = _dyld_image_count();
	for (uint32_t i = 0; i < count; i++) {
		const char *name = _dyld_get_image_name(i);
		size_t len = name ? strlen(name) : 0;
		if (len >= suffix && strcmp(name + len - suffix, SWIFT_CORE_PATH_SUFFIX) == 0) {
			*name_out = name;
			return (const struct mach_header_64 *)_dyld_get_image_header(i);
		}
	}
	// In a lifted launch on 16.5 the pack's initializer has found the image list without
	// libswiftCore in it (Goodnotes 7.1.36, with the layer inserted ahead of the pack), though the
	// pack links it and a probe process with the same pack inserted finds it. So the runtime is
	// also found through Int's metadata, a data symbol only libswiftCore defines and the shim does
	// not interpose -- dladdr on an interposed function would name the shim instead.
	void *runtime = dlopen("/usr/lib/swift/libswiftCore.dylib", RTLD_NOLOAD | RTLD_LAZY);
	const void *int_metadata = runtime ? dlsym(runtime, "$sSiN") : NULL;
	Dl_info info;
	int found = int_metadata && dladdr(int_metadata, &info) && info.dli_fbase && info.dli_fname &&
	            strlen(info.dli_fname) >= suffix &&
	            strcmp(info.dli_fname + strlen(info.dli_fname) - suffix, SWIFT_CORE_PATH_SUFFIX) == 0;
	fprintf(stderr, "[oslift] libswiftCore is not among the %u image(s) dyld lists yet (the last %s); "
	                "through Int's metadata: %s\n", count,
	        count ? _dyld_get_image_name(count - 1) : "none",
	        found ? info.dli_fname : "not found either");
	if (found) {
		*name_out = info.dli_fname;
		return (const struct mach_header_64 *)info.dli_fbase;
	}
	return NULL;
}

__attribute__((constructor)) static void oslift_relax_swift_runtime(void) {
	const char *image_name = NULL;
	const struct mach_header_64 *mh = runtime_image(&image_name);
	if (!mh) {
		fprintf(stderr, "[oslift] libswiftCore not found; Swift runtime left alone\n");
		return;
	}
	unsigned long size = 0;
	uint8_t *text = getsectiondata(mh, "__TEXT", "__text", &size);
	if (!text || size < 16) {
		// A dylib in the shared cache does not necessarily answer getsectiondata.
		size = 0;
		text = getsegmentdata(mh, "__TEXT", &size);
	}
	fprintf(stderr, "[oslift] runtime image %s base %p, scanning %p..%p (%lu bytes)\n",
	        image_name, (void *)mh, (void *)text,
	        (void *)(text ? text + size : NULL), size);
	if (!text || size < 16) {
		fprintf(stderr, "[oslift] no scannable text in the runtime; left alone\n");
		return;
	}

	// The demangler's site, found before anything is written: the override is told apart by it.
	size_t words = size / 4;
	struct oslift_scan demangle;
	oslift_scan_partial_demangle((uint32_t *)text, words, &demangle);
	size_t demangle_site =
	    demangle.candidates == 1 && demangle.count == 1 ? demangle.rewrite[0].site : words;

	// OSLIFT_PATCH is a comma-separated list of relaxations, so one can be narrowed down on the
	// device rather than by a rebuild per guess. The default is witness, lookup, demangle and
	// override; "sametype" selects the older, broader relaxation, which also stops a conditional
	// conformance constrained by a same-type requirement from being checked at all.
	const char *which = getenv("OSLIFT_PATCH");
	if (!which || strstr(which, "witness")) {
		relax_witness_check((uint32_t *)text, size / 4);
	}
	if (!which || strstr(which, "lookup")) {
		relax_lookup_errors((uint32_t *)text, size / 4);
	}
	if (!which || strstr(which, "demangle")) {
		fix_partial_demangle((uint32_t *)text, &demangle);
	}
	if (!which || strstr(which, "override")) {
		install_lookup_override((uint32_t *)text, words, demangle_site);
	}
	if (which && strstr(which, "sametype")) {
		relax_sametype_requirements((uint32_t *)text, size / 4);
	}
	if (which) {
		fprintf(stderr, "[oslift] runtime relaxations limited to: %s\n", which);
	}
}

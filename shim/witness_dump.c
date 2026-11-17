// Prints the witness table a missing associated type was asked about, slot by slot, each address
// with the image it belongs to: the distinction that matters is "in some __TEXT" (plausibly a
// function) versus "in the metadata allocator" (certainly not). Enabled by OSLIFT_ASSOC_DEBUG.
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Requirement slots printed after the descriptor word, more than the one asked about, so a table
// read at a shifted base shows its neighbours.
#define DUMP_SLOTS 10

#include "oslift_shim.h"

static void describe(char *out, size_t n, const void *p) {
	if (!p) {
		snprintf(out, n, "NULL");
		return;
	}
	Dl_info info;
	if (dladdr(p, &info) && info.dli_fname) {
		const char *base = strrchr(info.dli_fname, '/');
		base = base ? base + 1 : info.dli_fname;
		if (info.dli_sname) {
			snprintf(out, n, "%s`%s+%#lx", base, info.dli_sname,
			         (unsigned long)((uintptr_t)p - (uintptr_t)info.dli_saddr));
		} else {
			snprintf(out, n, "%s+%#lx", base,
			         (unsigned long)((uintptr_t)p - (uintptr_t)info.dli_fbase));
		}
		return;
	}
	snprintf(out, n, "<not in any image>");
}

void oslift_dump_witness_table(const char *what, void *wtable, const void *conforming_type,
                               const void *req_base, const void *requirement) {
	if (!getenv("OSLIFT_ASSOC_DEBUG")) {
		return;
	}
	char buf[256];

	const char *name = "?";
	if (conforming_type) {
		TypeNamePair pair = swift_getTypeName(conforming_type, 1);
		if (pair.data) {
			name = pair.data;
		}
	}
	fprintf(stderr, "[oslift] %s: type %p \"%s\"", what, conforming_type, name);
	if (conforming_type) {
		fprintf(stderr, " kind=%#lx", (unsigned long)*(const uintptr_t *)conforming_type);
	}
	describe(buf, sizeof(buf), conforming_type);
	fprintf(stderr, " [%s]\n", buf);

	describe(buf, sizeof(buf), req_base);
	fprintf(stderr, "[oslift]   req_base %p [%s]\n", req_base, buf);
	describe(buf, sizeof(buf), requirement);
	fprintf(stderr, "[oslift]   requirement %p [%s]", requirement, buf);
	if (requirement && req_base) {
		fprintf(stderr, " slot %+ld",
		        (long)(((intptr_t)requirement - (intptr_t)req_base) / (intptr_t)sizeof(void *)));
	}
	fprintf(stderr, "\n");

	describe(buf, sizeof(buf), wtable);
	fprintf(stderr, "[oslift]   wtable %p [%s]\n", wtable, buf);
	if (!wtable) {
		return;
	}
	// Slot -1 is the conformance descriptor; the requirements start at 0.
	void *const *slots = (void *const *)wtable;
	for (int i = -1; i < DUMP_SLOTS; i++) {
		void *v = slots[i + 1];
		describe(buf, sizeof(buf), v);
		fprintf(stderr, "[oslift]     [%2d] %p %s\n", i, v, buf);
	}
}

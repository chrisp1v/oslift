// Runs the Swift runtime relaxations' scans against a libswiftCore from any shared cache, on a Mac.
//
//   clang -O1 -I shim -o build/tryrelax tools/tryrelax.c
//   ipsw dyld extract <cache> /usr/lib/swift/libswiftCore.dylib -o <dir>
//   build/tryrelax <dir>/libswiftCore.dylib [...]
//
// tools/relaxcheck.py does all three for every supported OS and holds the answers; this is the
// part that has to be C. It never runs on the device and is built with the host's clang.
//
// shim/swift_witness_patch.c patches three things in the running OS's libswiftCore so it tolerates
// the Failure associated type iOS 18 added to AsyncSequence. Each patch finds its site by
// instruction shape and by distance from a neighbouring one, never by address, which is what is
// supposed to make them hold on an OS version other than the one they were written against -- and
// nothing showed that it did without launching an app on a device running that version. The scans
// live in shim/swift_witness_scan.h, pure, and this includes that header and nothing else of the
// shim: what is checked here is the code that ships, not a copy of it.
//
// Every relaxation is run, the opt-in sametype one included, in the order the shim's constructor
// runs them, each over the text as the ones before it left it. Addresses are the image's own
// unslid ones, so they read straight into `ipsw dyld disass --vaddr` on the same cache. The device
// prints the same sites slid; on 17.0 the two differ by exactly the slide.
#include <fcntl.h>
#include <mach-o/loader.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "swift_witness_scan.h"

struct image {
	const uint8_t *text;
	unsigned long size;
	uint64_t vmaddr;
	char uuid[37];
};

// __text and the UUID out of a file on disk. getsectiondata() wants a loaded image and adds the
// slide, so the load commands are walked here instead.
static int read_image(const uint8_t *map, size_t size, struct image *out) {
	const struct mach_header_64 *mh = (const struct mach_header_64 *)map;
	if (size < sizeof *mh || mh->magic != MH_MAGIC_64) {
		return 0;
	}
	out->text = NULL;
	strcpy(out->uuid, "?");
	const uint8_t *cmd = map + sizeof *mh;
	for (uint32_t i = 0; i < mh->ncmds; i++) {
		const struct load_command *lc = (const struct load_command *)cmd;
		if (lc->cmdsize == 0 || (size_t)(cmd - map) + lc->cmdsize > size) {
			break;
		}
		if (lc->cmd == LC_UUID) {
			const uint8_t *u = ((const struct uuid_command *)lc)->uuid;
			snprintf(out->uuid, sizeof out->uuid,
			         "%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X",
			         u[0], u[1], u[2], u[3], u[4], u[5], u[6], u[7], u[8], u[9], u[10], u[11],
			         u[12], u[13], u[14], u[15]);
		}
		if (lc->cmd == LC_SEGMENT_64) {
			const struct segment_command_64 *sg = (const struct segment_command_64 *)lc;
			const struct section_64 *sc = (const struct section_64 *)(sg + 1);
			for (uint32_t k = 0; k < sg->nsects; k++) {
				if (strncmp(sc[k].segname, "__TEXT", 16) ||
				    strncmp(sc[k].sectname, "__text", 16)) {
					continue;
				}
				if (sc[k].offset + sc[k].size > size) {
					return 0;
				}
				out->text = map + sc[k].offset;
				out->size = (unsigned long)sc[k].size;
				out->vmaddr = sc[k].addr;
			}
		}
		cmd += lc->cmdsize;
	}
	return out->text != NULL;
}

static unsigned long long addr(const struct image *img, size_t word) {
	return (unsigned long long)(img->vmaddr + word * sizeof(uint32_t));
}

// One line for the scan, then one per rewrite. relaxcheck.py reads these, and they are meant to
// be read by a person too.
static void report(const char *name, const struct image *img, const struct oslift_scan *scan) {
	printf("%s candidates %d rewrites %d", name, scan->candidates, scan->count);
	if (scan->anchors) {
		printf(" anchors %d anchor %#llx", scan->anchors, addr(img, scan->anchor));
	}
	if (scan->inapplicable) {
		printf(" inapplicable");
	}
	printf(" why %s\n", scan->count ? "-" : scan->why);
	for (int k = 0; k < scan->count; k++) {
		const struct oslift_rewrite *r = &scan->rewrite[k];
		printf("%s site %#llx target %#llx writes %#llx", name, addr(img, r->site),
		       addr(img, r->target), addr(img, r->at));
		for (unsigned w = 0; w < r->count; w++) {
			printf(" %08x", r->words[w]);
		}
		// A scan that answers with a data address has nothing to write into the text.
		if (scan->slot) {
			printf(" slot %#llx", (unsigned long long)scan->slot);
		}
		printf("\n");
	}
}

// What the shim's patch_words does, minus the page protection a file in memory does not have.
static void apply(uint32_t *text, const struct oslift_scan *scan) {
	for (int k = 0; k < scan->count; k++) {
		const struct oslift_rewrite *r = &scan->rewrite[k];
		memcpy(&text[r->at], r->words, r->count * sizeof(uint32_t));
	}
}

static int one(const char *path) {
	int fd = open(path, O_RDONLY);
	if (fd < 0) {
		perror(path);
		return 1;
	}
	struct stat st;
	if (fstat(fd, &st) != 0) {
		perror(path);
		close(fd);
		return 1;
	}
	uint8_t *map = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
	close(fd);
	if (map == MAP_FAILED) {
		perror("mmap");
		return 1;
	}
	struct image img;
	if (!read_image(map, (size_t)st.st_size, &img) || img.size < 16) {
		fprintf(stderr, "%s: no __TEXT,__text\n", path);
		munmap(map, (size_t)st.st_size);
		return 1;
	}
	// A copy the rewrites can land in, so each scan sees the text as the shim's constructor would
	// have left it by then.
	size_t words = img.size / 4;
	uint32_t *text = malloc(words * sizeof(uint32_t));
	if (!text) {
		munmap(map, (size_t)st.st_size);
		return 1;
	}
	memcpy(text, img.text, words * sizeof(uint32_t));
	munmap(map, (size_t)st.st_size);

	printf("image %s\nuuid %s\ntext %#llx %lu\n", path, img.uuid,
	       (unsigned long long)img.vmaddr, img.size);
	struct oslift_scan scan;
	oslift_scan_witness_check(text, words, &scan);
	report("witness", &img, &scan);
	// The shim leaves an ambiguous witness check alone, and so does this.
	if (scan.candidates <= 1) {
		apply(text, &scan);
	}
	oslift_scan_lookup_errors(text, words, &scan);
	report("lookup", &img, &scan);
	apply(text, &scan);
	oslift_scan_partial_demangle(text, words, &scan);
	report("demangle", &img, &scan);
	// Nor an ambiguous demangler site.
	size_t demangle_site = words;
	if (scan.candidates <= 1) {
		apply(text, &scan);
		if (scan.count == 1) {
			demangle_site = scan.rewrite[0].site;
		}
	}
	// The slot is reported at the image's own unslid address, as the sites are.
	oslift_scan_lookup_override(text, words, img.vmaddr, demangle_site, &scan);
	report("override", &img, &scan);
	oslift_scan_sametype(text, words, &scan);
	report("sametype", &img, &scan);
	free(text);
	printf("\n");
	return 0;
}

int main(int argc, char **argv) {
	if (argc < 2) {
		fprintf(stderr, "usage: tryrelax <libswiftCore.dylib> [...]\n");
		return 2;
	}
	int bad = 0;
	for (int i = 1; i < argc; i++) {
		bad |= one(argv[i]);
	}
	return bad;
}

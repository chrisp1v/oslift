// See exporttrie.h.
#include "exporttrie.h"

#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <string.h>

const uint8_t *oslift_exports_of(const struct mach_header_64 *mh, size_t *size) {
	const struct segment_command_64 *text = NULL, *linkedit = NULL;
	uint32_t off = 0, sz = 0;
	const struct load_command *lc = (const void *)(mh + 1);
	for (uint32_t i = 0; i < mh->ncmds; i++, lc = (const void *)((const char *)lc + lc->cmdsize)) {
		if (lc->cmd == LC_SEGMENT_64) {
			const struct segment_command_64 *seg = (const void *)lc;
			if (!strcmp(seg->segname, SEG_TEXT)) text = seg;
			else if (!strcmp(seg->segname, SEG_LINKEDIT)) linkedit = seg;
		} else if (lc->cmd == LC_DYLD_EXPORTS_TRIE) {
			const struct linkedit_data_command *d = (const void *)lc;
			off = d->dataoff;
			sz = d->datasize;
		} else if (lc->cmd == LC_DYLD_INFO_ONLY || lc->cmd == LC_DYLD_INFO) {
			const struct dyld_info_command *d = (const void *)lc;
			off = d->export_off;
			sz = d->export_size;
		}
	}
	if (!text || !linkedit || !sz || off < linkedit->fileoff) return NULL;
	*size = sz;
	return (const uint8_t *)mh + (linkedit->vmaddr - text->vmaddr) + (off - linkedit->fileoff);
}

static void walk(const uint8_t *trie, const uint8_t *end, const uint8_t *node, char *name,
                 size_t len, size_t cap, void (*fn)(const char *, void *), void *ctx,
                 unsigned depth) {
	const uint8_t *p = node;
	uint64_t terminal = oslift_read_uleb(&p, end);
	if (terminal > (uint64_t)(end - p) || depth > 4096) return;
	if (terminal) fn(name, ctx);
	p += terminal;
	if (p >= end) return;
	for (unsigned kids = *p++; kids && p < end; kids--) {
		size_t elen = strnlen((const char *)p, (size_t)(end - p));
		const char *edge = (const char *)p;
		p += elen + 1;
		uint64_t off = oslift_read_uleb(&p, end);
		if (off >= (uint64_t)(end - trie) || len + elen >= cap) continue;
		memcpy(name + len, edge, elen);
		name[len + elen] = 0;
		walk(trie, end, trie + off, name, len + elen, cap, fn, ctx, depth + 1);
		name[len] = 0;
	}
}

void oslift_exports_each(const uint8_t *trie, size_t size,
                         void (*fn)(const char *name, void *ctx), void *ctx) {
	char name[8192] = "";
	walk(trie, trie + size, trie, name, 0, sizeof name, fn, ctx, 0);
}

const struct mach_header_64 *oslift_loaded_image(const char *path, const char **name) {
	uint32_t n = _dyld_image_count();
	for (uint32_t k = 0; k < n; k++) {
		const char *at = _dyld_get_image_name(k);
		if (at && !strcmp(at, path)) {
			if (name) *name = at;
			return (const struct mach_header_64 *)_dyld_get_image_header(k);
		}
	}
	void *want = dlopen(path, RTLD_NOLOAD | RTLD_LAZY);
	if (!want) return NULL;
	const struct mach_header_64 *found = NULL;
	for (uint32_t k = 0; k < n && !found; k++) {
		const char *at = _dyld_get_image_name(k);
		void *same = at ? dlopen(at, RTLD_NOLOAD | RTLD_LAZY) : NULL;
		if (!same) continue;
		if (same == want) {
			found = (const struct mach_header_64 *)_dyld_get_image_header(k);
			if (name) *name = at;
		}
		dlclose(same);
	}
	dlclose(want);
	return found;
}

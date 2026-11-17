// See metallib.h. The structure follows tools/metaldowngrade.py function for function, so that a
// difference between the two outputs points at one function here; the explanations are carried
// over with it.
//
// A .metallib records a deployment target and a language version per function, and the AIR module
// behind them carries its own version in its LLVM triple. Rewriting those labels is not enough --
// iOS 17 answers "image not loaded" -- because v27 AIR is a different bitcode, not a differently
// labelled one. air-opt has an --air-downgrade pass for exactly that, aimed by the undocumented
// --downgrade-to-air-version, which for 17.0 is 2.6.
//
// The downgraded modules will not go back into the original container. However self-consistent it
// was made -- offsets, per-module sizes and sha256 hashes, labels and contiguous packing all agreed
// -- the compiler still answered "Compiler encountered an internal error". Linking them into a
// fresh container works: on the device every pipeline builds.
//
// What the linker cannot regenerate is reflection, which comes from the compiler frontend and is
// what the app reads argument names out of. Nothing in a downgrade changes a signature, so the
// original's reflection still describes these functions, and it is grafted back on in two pieces:
//
//   * the per-function RFLT record, whose 8-byte payload is an offset relative to the blob, so it
//     survives the blob moving as long as the blob is copied whole;
//   * an RLST tag in the container's own tag list -- which follows the FUNCTION_LIST records,
//     between them and PUBLIC_METADATA -- declaring the blob with an absolute offset and size.
//
// The RLST is what makes the blob a section at all. Appending the bytes without it leaves a file
// every tool reads as having no REFLECTION_LIST, and a library compiled for 17.0 by the host
// carries one, so this is not a newer-OS-only field that could be left off.
#include "metallib.h"
#include "metal_prepared.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define BITCODE_WRAPPER_MAGIC 0x0B17C0DEu
#define FILE_SIZE_AT 0x10

enum { SEC_FUNCTION, SEC_PUBLIC, SEC_PRIVATE, SEC_MODULE, SEC_COUNT };
// Each section's offset and size, as header offsets.
static const size_t TABLE[SEC_COUNT][2] = {{0x18, 0x20}, {0x28, 0x30}, {0x38, 0x40}, {0x48, 0x50}};
#define HEADER_END 0x58

double oslift_metal_now(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

static void say(char *why, size_t cap, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void say(char *why, size_t cap, const char *fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(why, cap, fmt, ap);
	va_end(ap);
}

static uint16_t rd16(const uint8_t *p) {
	uint16_t v;
	memcpy(&v, p, 2);
	return v;
}
static uint32_t rd32(const uint8_t *p) {
	uint32_t v;
	memcpy(&v, p, 4);
	return v;
}
static uint64_t rd64(const uint8_t *p) {
	uint64_t v;
	memcpy(&v, p, 8);
	return v;
}
static void wr64(uint8_t *p, uint64_t v) { memcpy(p, &v, 8); }

// --- the container ---

struct section {
	uint64_t off, size;
};

static bool sections(const uint8_t *buf, size_t len, struct section out[SEC_COUNT]) {
	if (len < HEADER_END) {
		return false;
	}
	for (int s = 0; s < SEC_COUNT; s++) {
		out[s].off = rd64(buf + TABLE[s][0]);
		out[s].size = rd64(buf + TABLE[s][1]);
	}
	return true;
}

struct tag {
	char name[4];
	size_t at, n;
};

struct tags {
	struct tag *v;
	size_t count, cap;
};

static bool push_tag(struct tags *t, const uint8_t *name, size_t at, size_t n) {
	if (t->count == t->cap) {
		size_t cap = t->cap ? t->cap * 2 : 16;
		struct tag *v = realloc(t->v, cap * sizeof *v);
		if (!v) {
			return false;
		}
		t->v = v;
		t->cap = cap;
	}
	memcpy(t->v[t->count].name, name, 4);
	t->v[t->count].at = at;
	t->v[t->count].n = n;
	t->count++;
	return true;
}

static bool is_tag(const struct tag *t, const char *name) { return !memcmp(t->name, name, 4); }

// (tag, offset, payload length) for each tag, and where the list ended. ENDT has no length.
static bool read_tags(const uint8_t *buf, size_t len, size_t at, size_t end, struct tags *out,
                      size_t *stop) {
	size_t i = at;
	while (i < end) {
		if (i + 4 > len) {
			return false;
		}
		if (!memcmp(buf + i, "ENDT", 4)) {
			*stop = i + 4;
			return push_tag(out, buf + i, i, 0);
		}
		if (i + 6 > len) {
			return false;
		}
		size_t n = rd16(buf + i + 4);
		if (i + 6 + n > len || !push_tag(out, buf + i, i, n)) {
			return false;
		}
		i += 6 + n;
	}
	*stop = i;
	return true;
}

struct record {
	size_t body;
	struct tags tags;
};

struct records {
	struct record *v;
	uint32_t count;
	size_t end;
};

static void free_records(struct records *r) {
	for (uint32_t k = 0; r->v && k < r->count; k++) {
		free(r->v[k].tags.v);
	}
	free(r->v);
	memset(r, 0, sizeof *r);
}

// (body offset, tags) per function, and where the records end. A record's length field counts
// from itself, so the record is [pos, pos + length) and its tags start at pos + 4.
static bool read_records(const uint8_t *buf, size_t len, uint64_t at, struct records *out) {
	memset(out, 0, sizeof *out);
	if (at + 4 > len) {
		return false;
	}
	uint32_t count = rd32(buf + at);
	// A record is at least its length field, so a count the rest of the file cannot hold is not
	// a function list.
	if ((uint64_t)count * 4 > len - at - 4) {
		return false;
	}
	out->v = calloc(count ? count : 1, sizeof *out->v);
	if (!out->v) {
		return false;
	}
	out->count = count;
	size_t pos = (size_t)at + 4;
	for (uint32_t k = 0; k < count; k++) {
		if (pos + 4 > len) {
			return false;
		}
		size_t length = rd32(buf + pos);
		size_t stop;
		if (length < 4 || pos + length > len ||
		    !read_tags(buf, len, pos + 4, pos + length, &out->v[k].tags, &stop)) {
			return false;
		}
		out->v[k].body = pos + 4;
		pos += length;
	}
	out->end = pos;
	return true;
}

// The NAME a function record carries, up to its NUL, or NULL with *n 0 when it has none.
static const uint8_t *name_of(const uint8_t *buf, const struct tags *items, size_t *n) {
	for (size_t k = 0; k < items->count; k++) {
		const struct tag *t = &items->v[k];
		if (is_tag(t, "NAME")) {
			const uint8_t *p = buf + t->at + 6;
			const uint8_t *nul = memchr(p, 0, t->n);
			*n = nul ? (size_t)(nul - p) : t->n;
			return p;
		}
	}
	*n = 0;
	return NULL;
}

static bool same_name(const uint8_t *a, size_t an, const uint8_t *b, size_t bn) {
	if (!a || !b) {
		return a == b;
	}
	return an == bn && !memcmp(a, b, an);
}

// Every payload offset of `tag` with a `length`-byte payload, anywhere in the buffer.
static size_t *tag_offsets(const uint8_t *buf, size_t len, const char *tag, size_t length,
                           size_t *count) {
	size_t *out = NULL, cap = 0;
	*count = 0;
	for (size_t i = 0; i + 6 <= len;) {
		const uint8_t *hit = memmem(buf + i, len - i, tag, 4);
		if (!hit) {
			break;
		}
		i = (size_t)(hit - buf);
		if (i + 6 + length <= len && rd16(buf + i + 4) == length) {
			if (*count == cap) {
				cap = cap ? cap * 2 : 64;
				size_t *grown = realloc(out, cap * sizeof *out);
				if (!grown) {
					free(out);
					*count = 0;
					return NULL;
				}
				out = grown;
			}
			out[(*count)++] = i + 6;
		}
		i += 4;
	}
	return out;
}

// The blob the container's RLST points at, falling back to whatever trails MODULE_LIST.
static bool reflection_of(const uint8_t *buf, size_t len, const uint8_t **out, size_t *out_len) {
	struct section sec[SEC_COUNT];
	struct records recs = {0};
	if (!sections(buf, len, sec) || !read_records(buf, len, sec[SEC_FUNCTION].off, &recs)) {
		free_records(&recs);
		return false;
	}
	struct tags container = {0};
	size_t stop;
	bool ok = read_tags(buf, len, recs.end, sec[SEC_PUBLIC].off, &container, &stop);
	free_records(&recs);
	if (!ok) {
		free(container.v);
		return false;
	}
	for (size_t k = 0; k < container.count; k++) {
		const struct tag *t = &container.v[k];
		if (is_tag(t, "RLST") && t->n == 16) {
			uint64_t off = rd64(buf + t->at + 6), size = rd64(buf + t->at + 14);
			free(container.v);
			if (off > len || size > len - off) {
				return false;
			}
			*out = buf + off;
			*out_len = (size_t)size;
			return true;
		}
	}
	free(container.v);
	uint64_t end = sec[SEC_MODULE].off + sec[SEC_MODULE].size;
	*out = buf + (end < len ? end : len);
	*out_len = end < len ? len - (size_t)end : 0;
	return true;
}

static int ascending(const void *a, const void *b) {
	size_t x = *(const size_t *)a, y = *(const size_t *)b;
	return x < y ? -1 : x > y;
}

// Where each function's module sits, from the OFFT record's third field. Scanning MODULE_LIST for
// the bitcode wrapper magic agrees, but only before the modules are replaced: downgraded bitcode
// contains those four bytes by chance, and a scan of the result finds twice as many as there are
// functions.
static size_t *module_offsets(const uint8_t *buf, size_t len, size_t *count) {
	size_t *at = tag_offsets(buf, len, "OFFT", 24, count);
	if (!at || !*count) {
		free(at);
		return NULL;
	}
	size_t *starts = malloc(*count * sizeof *starts);
	size_t *sorted = malloc(*count * sizeof *sorted);
	if (!starts || !sorted) {
		free(at);
		free(starts);
		free(sorted);
		return NULL;
	}
	for (size_t k = 0; k < *count; k++) {
		starts[k] = sorted[k] = (size_t)rd64(buf + at[k] + 16);
	}
	free(at);
	qsort(sorted, *count, sizeof *sorted, ascending);
	bool in_order = !memcmp(starts, sorted, *count * sizeof *starts);
	free(sorted);
	if (!in_order) {
		free(starts);
		return NULL;
	}
	return starts;
}

static bool write_file(const char *path, const uint8_t *p, size_t n) {
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0) {
		return false;
	}
	while (n) {
		ssize_t w = write(fd, p, n);
		if (w < 0 && errno == EINTR) {
			continue;
		}
		if (w <= 0) {
			close(fd);
			return false;
		}
		p += w;
		n -= (size_t)w;
	}
	return close(fd) == 0;
}

static uint8_t *read_whole(const char *path, size_t *len) {
	int fd = open(path, O_RDONLY);
	if (fd < 0) {
		return NULL;
	}
	struct stat st;
	uint8_t *buf = NULL;
	if (!fstat(fd, &st) && st.st_size > 0 && (buf = malloc((size_t)st.st_size))) {
		size_t got = 0;
		while (got < (size_t)st.st_size) {
			ssize_t r = read(fd, buf + got, (size_t)st.st_size - got);
			if (r < 0 && errno == EINTR) {
				continue;
			}
			if (r <= 0) {
				break;
			}
			got += (size_t)r;
		}
		if (got != (size_t)st.st_size) {
			free(buf);
			buf = NULL;
		} else {
			*len = got;
		}
	}
	close(fd);
	return buf;
}

// Each function's AIR module, unwrapped out of its bitcode wrapper, as a file per module.
static size_t extract_modules(const uint8_t *buf, size_t len, const char *tmp, char *why,
                              size_t cap) {
	struct section sec[SEC_COUNT];
	if (!sections(buf, len, sec)) {
		say(why, cap, "too short to be a metallib");
		return 0;
	}
	uint64_t at = sec[SEC_MODULE].off, size = sec[SEC_MODULE].size;
	if (at > len || size > len - at) {
		say(why, cap, "the module list runs past the end of the file");
		return 0;
	}
	size_t count = 0;
	size_t *starts = module_offsets(buf, len, &count);
	if (!starts) {
		say(why, cap, "could not read the module offsets out of the function list");
		return 0;
	}
	for (size_t n = 0; n < count; n++) {
		size_t base = (size_t)at + starts[n];
		if (base + 20 > len || rd32(buf + base) != BITCODE_WRAPPER_MAGIC) {
			say(why, cap, "module %zu has no bitcode wrapper", n);
			free(starts);
			return 0;
		}
		size_t offset = rd32(buf + base + 8), bc_size = rd32(buf + base + 12);
		char path[PATH_MAX];
		snprintf(path, sizeof path, "%s/m%03zu.bc", tmp, n);
		if (base + offset > len || bc_size > len - base - offset) {
			say(why, cap, "module %zu runs past the end of the file", n);
			free(starts);
			return 0;
		}
		if (!write_file(path, buf + base + offset, bc_size)) {
			say(why, cap, "could not write %s: %s", path, strerror(errno));
			free(starts);
			return 0;
		}
	}
	free(starts);
	return count;
}

// --- growing a byte buffer ---

struct bytes {
	uint8_t *p;
	size_t len, cap;
};

static bool put(struct bytes *b, const void *src, size_t n) {
	if (b->len + n > b->cap) {
		size_t cap = b->cap ? b->cap : 4096;
		while (cap < b->len + n) {
			cap *= 2;
		}
		uint8_t *p = realloc(b->p, cap);
		if (!p) {
			return false;
		}
		b->p = p;
		b->cap = cap;
	}
	if (src) {
		memcpy(b->p + b->len, src, n);
	} else {
		memset(b->p + b->len, 0, n);
	}
	b->len += n;
	return true;
}

static bool put32(struct bytes *b, uint32_t v) { return put(b, &v, 4); }

// The original's RFLT record for each function, by name. Later records with the same name replace
// earlier ones, as they do in the dict metaldowngrade.py collects them into.
struct rflt {
	const uint8_t *name;
	size_t name_len;
	const uint8_t *record;
	size_t record_len;
};

static const struct rflt *find_rflt(const struct rflt *v, size_t count, const uint8_t *name,
                                    size_t name_len) {
	for (size_t k = count; k-- > 0;) {
		if (same_name(v[k].name, v[k].name_len, name, name_len)) {
			return &v[k];
		}
	}
	return NULL;
}

// The original's reflection, declared, onto a relinked container that has none.
static uint8_t *graft(const uint8_t *orig, size_t orig_len, const uint8_t *new, size_t new_len,
                      size_t *out_len, char *why, size_t cap) {
	const uint8_t *reflection = NULL;
	size_t reflection_len = 0;
	if (!reflection_of(orig, orig_len, &reflection, &reflection_len)) {
		say(why, cap, "could not read the original's container");
		return NULL;
	}
	if (!reflection_len) {
		say(why, cap, "the original has no reflection to graft");
		return NULL;
	}

	struct section osec[SEC_COUNT], sec[SEC_COUNT];
	struct records orecs = {0}, recs = {0};
	if (!sections(orig, orig_len, osec) ||
	    !read_records(orig, orig_len, osec[SEC_FUNCTION].off, &orecs)) {
		free_records(&orecs);
		say(why, cap, "could not read the original's function list");
		return NULL;
	}
	struct rflt *rflt = calloc(orecs.count ? orecs.count * 4 : 1, sizeof *rflt);
	size_t nrflt = 0;
	uint8_t *result = NULL;
	struct tags container = {0};
	struct bytes rebuilt = {0}, kept = {0}, out = {0};
	if (!rflt) {
		say(why, cap, "out of memory");
		goto done;
	}
	for (uint32_t k = 0; k < orecs.count; k++) {
		size_t name_len;
		const uint8_t *name = name_of(orig, &orecs.v[k].tags, &name_len);
		for (size_t t = 0; t < orecs.v[k].tags.count; t++) {
			const struct tag *tag = &orecs.v[k].tags.v[t];
			if (!is_tag(tag, "RFLT")) {
				continue;
			}
			if (nrflt == orecs.count * 4) {
				say(why, cap, "more RFLT records than this reads");
				goto done;
			}
			rflt[nrflt++] = (struct rflt){name, name_len, orig + tag->at, 6 + tag->n};
		}
	}
	if (!nrflt) {
		say(why, cap, "the original has no RFLT records");
		goto done;
	}

	if (!sections(new, new_len, sec) || !read_records(new, new_len, sec[SEC_FUNCTION].off, &recs)) {
		say(why, cap, "could not read the relinked library's function list");
		goto done;
	}
	uint64_t f_at = sec[SEC_FUNCTION].off, f_size = sec[SEC_FUNCTION].size;
	size_t rec_end = recs.end, container_end;
	if (!read_tags(new, new_len, rec_end, sec[SEC_PUBLIC].off, &container, &container_end)) {
		say(why, cap, "could not read the relinked library's container tags");
		goto done;
	}

	size_t missing = 0;
	char missing_names[160] = "";
	if (!put32(&rebuilt, recs.count)) {
		goto oom;
	}
	for (uint32_t k = 0; k < recs.count; k++) {
		const struct record *r = &recs.v[k];
		size_t endt = 0;
		bool found = false;
		for (size_t t = 0; t < r->tags.count && !found; t++) {
			if (is_tag(&r->tags.v[t], "ENDT")) {
				endt = r->tags.v[t].at;
				found = true;
			}
		}
		if (!found) {
			say(why, cap, "function record %u has no ENDT", k);
			goto done;
		}
		size_t name_len;
		const uint8_t *name = name_of(new, &r->tags, &name_len);
		const struct rflt *match = find_rflt(rflt, nrflt, name, name_len);
		size_t record_len = (endt - r->body) + (match ? match->record_len : 0) + 4;
		if (!match) {
			if (missing < 3) {
				size_t used = strlen(missing_names);
				snprintf(missing_names + used, sizeof missing_names - used, "%s%.*s",
				         missing ? ", " : "", name ? (int)name_len : 1,
				         name ? (const char *)name : "?");
			}
			missing++;
		}
		if (!put32(&rebuilt, (uint32_t)(record_len + 4)) || !put(&rebuilt, new + r->body, endt - r->body) ||
		    (match && !put(&rebuilt, match->record, match->record_len)) ||
		    !put(&rebuilt, "ENDT", 4)) {
			goto oom;
		}
	}
	if (missing) {
		say(why, cap, "no reflection for %zu function(s): %s", missing, missing_names);
		goto done;
	}

	// The container's tag list, carrying over whatever it held and replacing its RLST with ours.
	for (size_t t = 0; t < container.count; t++) {
		const struct tag *tag = &container.v[t];
		if (is_tag(tag, "ENDT") || is_tag(tag, "RLST")) {
			continue;
		}
		if (!put(&kept, new + tag->at, 6 + tag->n)) {
			goto oom;
		}
	}
	size_t rlst_at = kept.len + 6;
	uint16_t sixteen = 16;
	if (!put(&kept, "RLST", 4) || !put(&kept, &sixteen, 2) || !put(&kept, NULL, 16) ||
	    !put(&kept, "ENDT", 4)) {
		goto oom;
	}

	int64_t shift = (int64_t)(rebuilt.len + kept.len) -
	                (int64_t)((4 + f_size) + (container_end - rec_end));
	if (f_at > new_len || f_at < HEADER_END || container_end > new_len) {
		say(why, cap, "the relinked library's function list is outside the file");
		goto done;
	}
	if (!put(&out, new, (size_t)f_at) || !put(&out, rebuilt.p, rebuilt.len) ||
	    !put(&out, kept.p, kept.len) ||
	    !put(&out, new + container_end, new_len - container_end)) {
		goto oom;
	}

	wr64(out.p + TABLE[SEC_FUNCTION][1], rebuilt.len - 4);
	for (int s = SEC_PUBLIC; s <= SEC_MODULE; s++) {
		wr64(out.p + TABLE[s][0], (uint64_t)((int64_t)sec[s].off + shift));
	}
	uint64_t end = (uint64_t)((int64_t)sec[SEC_MODULE].off + shift) + sec[SEC_MODULE].size;
	if (end != out.len) {
		say(why, cap, "the module list ends at 0x%llx but the file at 0x%zx",
		    (unsigned long long)end, out.len);
		goto done;
	}
	size_t rlst_payload = (size_t)f_at + rebuilt.len + rlst_at;
	wr64(out.p + rlst_payload, out.len);
	wr64(out.p + rlst_payload + 8, reflection_len);
	if (!put(&out, reflection, reflection_len)) {
		goto oom;
	}
	wr64(out.p + FILE_SIZE_AT, out.len);
	result = out.p;
	*out_len = out.len;
	out.p = NULL;
	goto done;

oom:
	say(why, cap, "out of memory");
done:
	free(rflt);
	free_records(&orecs);
	free_records(&recs);
	free(container.v);
	free(rebuilt.p);
	free(kept.p);
	free(out.p);
	return result;
}

// --- the toolchain ---

// What a tool printed on stderr, whitespace-trimmed and cut to `limit` characters, the way
// metaldowngrade.py quoted it.
static void tool_said(const char *path, size_t limit, char *out, size_t cap) {
	out[0] = 0;
	size_t len = 0;
	uint8_t *text = read_whole(path, &len);
	if (!text) {
		return;
	}
	size_t a = 0, b = len;
	while (a < b && (text[a] == ' ' || text[a] == '\n' || text[a] == '\t' || text[a] == '\r')) {
		a++;
	}
	while (b > a && (text[b - 1] == ' ' || text[b - 1] == '\n' || text[b - 1] == '\t' ||
	                 text[b - 1] == '\r')) {
		b--;
	}
	size_t n = b - a < limit ? b - a : limit;
	snprintf(out, cap, "%.*s", (int)n, (const char *)text + a);
	free(text);
}

static off_t size_of(const char *path) {
	struct stat st;
	return stat(path, &st) ? -1 : st.st_size;
}

// The scratch directory and everything the downgrade wrote into it. Flat, and only files this
// wrote, so no recursion is needed.
static void remove_scratch(const char *tmp, size_t modules) {
	char path[PATH_MAX];
	for (size_t n = 0; n < modules; n++) {
		snprintf(path, sizeof path, "%s/m%03zu.bc", tmp, n);
		unlink(path);
		snprintf(path, sizeof path, "%s/m%03zu.down.bc", tmp, n);
		unlink(path);
	}
	snprintf(path, sizeof path, "%s/relinked.metallib", tmp);
	unlink(path);
	snprintf(path, sizeof path, "%s/stderr.txt", tmp);
	unlink(path);
	rmdir(tmp);
}

enum oslift_metallib_result oslift_metallib_downgrade(const uint8_t *orig, size_t len,
                                                      const struct oslift_metal_limits *row,
                                                      const struct oslift_metal_tools *tools,
                                                      const char *tmp_parent, double deadline,
                                                      uint8_t **out, size_t *out_len, char *why,
                                                      size_t why_cap) {
	char tmp[PATH_MAX];
	if ((size_t)snprintf(tmp, sizeof tmp, "%s/metaldown_XXXXXX", tmp_parent) >= sizeof tmp ||
	    !mkdtemp(tmp)) {
		say(why, why_cap, "could not make a scratch directory in %s: %s", tmp_parent,
		    strerror(errno));
		return OSLIFT_METALLIB_FAILED;
	}
	enum oslift_metallib_result result = OSLIFT_METALLIB_FAILED;
	uint8_t *relinked = NULL;
	char **lowered = NULL;
	size_t modules = extract_modules(orig, len, tmp, why, why_cap);
	if (!modules) {
		goto done;
	}
	lowered = calloc(modules, sizeof *lowered);
	if (!lowered) {
		say(why, why_cap, "out of memory");
		goto done;
	}
	char target[16], stderr_path[PATH_MAX], said[200];
	snprintf(target, sizeof target, "%u.%u", row->target_major, row->target_minor);
	char flag[64];
	snprintf(flag, sizeof flag, "--downgrade-to-air-version=%s", target);
	snprintf(stderr_path, sizeof stderr_path, "%s/stderr.txt", tmp);
	for (size_t n = 0; n < modules; n++) {
		if (deadline > 0 && oslift_metal_now() >= deadline) {
			say(why, why_cap, "out of time after %zu of %zu module(s)", n, modules);
			result = OSLIFT_METALLIB_DEFERRED;
			goto done;
		}
		char src[PATH_MAX], dst[PATH_MAX];
		snprintf(src, sizeof src, "%s/m%03zu.bc", tmp, n);
		snprintf(dst, sizeof dst, "%s/m%03zu.down.bc", tmp, n);
		const char *argv[] = {tools->opt, "--air-downgrade", flag, src, "-o", dst, NULL};
		int status = tools->run(argv, stderr_path);
		// Not starting, or being killed, says something about the device at that moment rather
		// than about the library, so it is tried again later rather than recorded as a failure.
		if (status < 0 || WIFSIGNALED(status)) {
			if (status < 0) {
				say(why, why_cap, "module %zu: %s could not be started", n, tools->opt);
			} else {
				say(why, why_cap, "module %zu: %s was killed by signal %d", n, tools->opt,
				    WTERMSIG(status));
			}
			result = OSLIFT_METALLIB_DEFERRED;
			goto done;
		}
		if (!WIFEXITED(status) || WEXITSTATUS(status) != 0 || size_of(dst) <= 0) {
			tool_said(stderr_path, 120, said, sizeof said);
			say(why, why_cap, "module %zu would not downgrade: %s", n, said);
			goto done;
		}
		lowered[n] = strdup(dst);
		if (!lowered[n]) {
			say(why, why_cap, "out of memory");
			goto done;
		}
	}

	char relinked_path[PATH_MAX];
	snprintf(relinked_path, sizeof relinked_path, "%s/relinked.metallib", tmp);
	const char **argv = calloc(modules + 4, sizeof *argv);
	if (!argv) {
		say(why, why_cap, "out of memory");
		goto done;
	}
	size_t a = 0;
	argv[a++] = tools->linker;
	for (size_t n = 0; n < modules; n++) {
		argv[a++] = lowered[n];
	}
	argv[a++] = "-o";
	argv[a++] = relinked_path;
	argv[a] = NULL;
	int status = tools->run(argv, stderr_path);
	free(argv);
	if (status < 0 || WIFSIGNALED(status)) {
		if (status < 0) {
			say(why, why_cap, "%s could not be started", tools->linker);
		} else {
			say(why, why_cap, "%s was killed by signal %d", tools->linker, WTERMSIG(status));
		}
		result = OSLIFT_METALLIB_DEFERRED;
		goto done;
	}
	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		tool_said(stderr_path, 160, said, sizeof said);
		say(why, why_cap, "the downgraded modules would not link: %s", said);
		goto done;
	}
	size_t relinked_len = 0;
	relinked = read_whole(relinked_path, &relinked_len);
	if (!relinked) {
		say(why, why_cap, "the linker wrote no library");
		goto done;
	}

	size_t grafted_len = 0;
	uint8_t *grafted = graft(orig, len, relinked, relinked_len, &grafted_len, why, why_cap);
	if (!grafted) {
		goto done;
	}
	if (oslift_metallib_too_new(grafted, grafted_len, row)) {
		say(why, why_cap, "the rebuilt library still records a version this OS will not take");
		free(grafted);
		goto done;
	}
	*out = grafted;
	*out_len = grafted_len;
	result = OSLIFT_METALLIB_REBUILT;

done:
	free(relinked);
	if (lowered) {
		for (size_t n = 0; n < modules; n++) {
			free(lowered[n]);
		}
		free(lowered);
	}
	remove_scratch(tmp, modules);
	return result;
}

// --- the check ---

struct name {
	const uint8_t *p;
	size_t n;
};

struct names {
	struct name *v;
	size_t count;
};

static int by_name(const void *a, const void *b) {
	const struct name *x = a, *y = b;
	int c = memcmp(x->p, y->p, x->n < y->n ? x->n : y->n);
	return c ? c : (x->n > y->n) - (x->n < y->n);
}

static bool function_names(const uint8_t *buf, size_t len, struct names *out) {
	struct section sec[SEC_COUNT];
	struct records recs = {0};
	memset(out, 0, sizeof *out);
	if (!sections(buf, len, sec) || !read_records(buf, len, sec[SEC_FUNCTION].off, &recs)) {
		free_records(&recs);
		return false;
	}
	out->v = calloc(recs.count ? recs.count : 1, sizeof *out->v);
	if (!out->v) {
		free_records(&recs);
		return false;
	}
	for (uint32_t k = 0; k < recs.count; k++) {
		size_t n;
		const uint8_t *name = name_of(buf, &recs.v[k].tags, &n);
		out->v[out->count].p = name ? name : (const uint8_t *)"";
		out->v[out->count].n = name ? n : 0;
		out->count++;
	}
	free_records(&recs);
	qsort(out->v, out->count, sizeof *out->v, by_name);
	return true;
}

static bool container_tags(const uint8_t *buf, size_t len, struct tags *out) {
	struct section sec[SEC_COUNT];
	struct records recs = {0};
	memset(out, 0, sizeof *out);
	if (!sections(buf, len, sec) || !read_records(buf, len, sec[SEC_FUNCTION].off, &recs)) {
		free_records(&recs);
		return false;
	}
	size_t stop;
	bool ok = read_tags(buf, len, recs.end, sec[SEC_PUBLIC].off, out, &stop);
	free_records(&recs);
	return ok;
}

bool oslift_metallib_verify(const uint8_t *orig, size_t orig_len, const uint8_t *rebuilt,
                            size_t rebuilt_len, char *why, size_t why_cap) {
	struct names before = {0}, after = {0};
	bool ok = false;
	if (!function_names(orig, orig_len, &before) || !function_names(rebuilt, rebuilt_len, &after)) {
		say(why, why_cap, "could not read the function names back");
		free(before.v);
		free(after.v);
		return false;
	}
	if (before.count != after.count) {
		say(why, why_cap, "%zu -> %zu function(s)", before.count, after.count);
		goto names_done;
	}
	for (size_t k = 0; k < before.count; k++) {
		if (!same_name(before.v[k].p, before.v[k].n, after.v[k].p, after.v[k].n)) {
			say(why, why_cap, "function %.*s is not in the rebuilt library", (int)before.v[k].n,
			    (const char *)before.v[k].p);
			goto names_done;
		}
	}
	ok = true;
names_done:
	free(before.v);
	free(after.v);
	if (!ok) {
		return false;
	}

	// Reflection is what the app reads to find an argument by name, and a library missing it fails
	// only later, when something is drawn. metal-objdump's section list is metaldowngrade.py's
	// check: the four sections the header points at, and one more per container tag that declares
	// one.
	struct section before_sec[SEC_COUNT], after_sec[SEC_COUNT];
	sections(orig, orig_len, before_sec);
	sections(rebuilt, rebuilt_len, after_sec);
	static const char *const section_names[SEC_COUNT] = {"FUNCTION_LIST", "PUBLIC_METADATA",
	                                                     "PRIVATE_METADATA", "MODULE_LIST"};
	for (int s = 0; s < SEC_COUNT; s++) {
		if (before_sec[s].size && !after_sec[s].size) {
			say(why, why_cap, "lost %s", section_names[s]);
			return false;
		}
	}
	struct tags had = {0}, has = {0};
	if (!container_tags(orig, orig_len, &had) || !container_tags(rebuilt, rebuilt_len, &has)) {
		say(why, why_cap, "could not read the container tags back");
		free(had.v);
		free(has.v);
		return false;
	}
	ok = true;
	for (size_t k = 0; k < had.count && ok; k++) {
		// The library's UUID is not a section, and the relinked container has none: every library
		// metaldowngrade.py rebuilt, the ones the device rendered with, went without it.
		if (!memcmp(had.v[k].name, "UUID", 4)) {
			continue;
		}
		bool there = false;
		for (size_t j = 0; j < has.count && !there; j++) {
			there = !memcmp(had.v[k].name, has.v[j].name, 4);
		}
		if (!there) {
			say(why, why_cap, "lost the container's %.4s", had.v[k].name);
			ok = false;
		}
	}
	free(had.v);
	free(has.v);
	return ok;
}

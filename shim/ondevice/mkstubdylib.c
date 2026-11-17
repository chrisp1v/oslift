// Writes a dylib that exports one stub per name on stdin, with no compiler and no linker.
//
// Each stub is the three instructions mkshim's emit_stubs_asm emits -- adrp/add to its own name,
// then a branch -- except the branch lands on a `ret` here instead of oslift_missing, so calling
// an exported stub hands back a pointer to its own name. That makes one call prove the export
// trie resolved, the adrp/add page arithmetic is right, and the string landed where the code says.
//
//   mkstubdylib <out.dylib> [--install-name path] [--reexport path] [--cdhash f] < symbols.txt
#include "codesign.h"

#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Part of the hash, so changing it changes every generated stand-in's cdhash. Any stable string
// does: nothing looks a stand-in up by it.
#define CODESIGN_IDENTIFIER "oslift-standin"

#define PAGE 0x4000u
#define MAXSYM 65536

static char *names[MAXSYM];
static unsigned nsym;

static unsigned char *buf;
static size_t len, cap;

static void put(const void *p, size_t n) {
	if (len + n > cap) {
		cap = (len + n) * 2 + PAGE;
		buf = realloc(buf, cap);
	}
	if (p) memcpy(buf + len, p, n); else memset(buf + len, 0, n);
	len += n;
}

static void pad(size_t to) { if (to > len) put(NULL, to - len); }

static void uleb(unsigned char **p, uint64_t v) {
	do {
		unsigned char b = v & 0x7f;
		v >>= 7;
		if (v) b |= 0x80;
		*(*p)++ = b;
	} while (v);
}

static size_t ulebn(uint64_t v) {
	unsigned char t[16], *p = t;
	uleb(&p, v);
	return (size_t)(p - t);
}

// A real prefix trie. A node's child count is one byte, so a flat root stops at 255 exports, and a
// gap is routinely larger than that -- Goodnotes' is 508. Swift mangled names share long prefixes,
// so branching also shrinks the section rather than merely permitting it.
struct trie {
	int terminal;            // whether this node is itself an export
	uint64_t addr;
	char **edges;
	struct trie **kids;
	unsigned nkids;
	size_t offset, size;
};

// Not `struct entry`: POSIX <search.h> declares one of those, and the iOS SDK reaches it through
// a header this includes, which would turn every use below into a different type's.
struct export_entry { char *name; uint64_t addr; };

static int cmp_entry(const void *a, const void *b) {
	return strcmp(((const struct export_entry *)a)->name,
	              ((const struct export_entry *)b)->name);
}

// syms is sorted, so symbols sharing a prefix are adjacent and a group is a run.
static struct trie *trie_build(char **syms, const uint64_t *addrs, unsigned n, unsigned depth) {
	struct trie *nd = calloc(1, sizeof *nd);
	nd->terminal = 0;
	unsigned i = 0;
	if (n && strlen(syms[0]) == depth) { nd->terminal = 1; nd->addr = addrs[0]; i = 1; }
	while (i < n) {
		char c = syms[i][depth];
		unsigned j = i;
		while (j < n && syms[j][depth] == c) j++;
		// Take the edge as far as every symbol in the run still agrees: that is the compression.
		unsigned L = 1;
		for (;;) {
			char ch = syms[i][depth + L];
			if (!ch) break;
			unsigned k = i + 1;
			while (k < j && syms[k][depth + L] == ch) k++;
			if (k < j) break;
			L++;
		}
		char *edge = malloc(L + 1);
		memcpy(edge, syms[i] + depth, L);
		edge[L] = 0;
		struct trie *kid = trie_build(syms + i, addrs + i, j - i, depth + L);
		nd->edges = realloc(nd->edges, (nd->nkids + 1) * sizeof *nd->edges);
		nd->kids = realloc(nd->kids, (nd->nkids + 1) * sizeof *nd->kids);
		nd->edges[nd->nkids] = edge;
		nd->kids[nd->nkids] = kid;
		nd->nkids++;
		i = j;
	}
	return nd;
}

static void trie_flatten(struct trie *nd, struct trie ***v, unsigned *n, unsigned *cap) {
	if (*n == *cap) { *cap = *cap ? *cap * 2 : 256; *v = realloc(*v, *cap * sizeof **v); }
	(*v)[(*n)++] = nd;
	for (unsigned i = 0; i < nd->nkids; i++) trie_flatten(nd->kids[i], v, n, cap);
}

static size_t trie_size(const struct trie *nd) {
	size_t payload = nd->terminal ? ulebn(0) + ulebn(nd->addr) : 0;
	size_t s = ulebn(payload) + payload + 1;
	for (unsigned i = 0; i < nd->nkids; i++)
		s += strlen(nd->edges[i]) + 1 + ulebn(nd->kids[i]->offset);
	return s;
}

static unsigned char *export_trie(const uint64_t *addr, size_t *out_len) {
	// A library that exports nothing still needs a well-formed trie: one root node that is not a
	// terminal and has no children, which is a zero terminal size and a zero child count. This is
	// the stand-in case -- a library whose whole job is to exist, because a strong LC_LOAD_DYLIB
	// naming a file that is not there makes dyld refuse the image that asked for it.
	if (!nsym) {
		*out_len = 2;
		return calloc(1, 2);
	}
	struct export_entry *e = malloc(nsym * sizeof *e);
	for (unsigned i = 0; i < nsym; i++) { e[i].name = names[i]; e[i].addr = addr[i]; }
	qsort(e, nsym, sizeof *e, cmp_entry);

	char **sorted = malloc(nsym * sizeof *sorted);
	uint64_t *sorted_addr = malloc(nsym * sizeof *sorted_addr);
	unsigned m = 0;
	for (unsigned i = 0; i < nsym; i++) {
		// A repeated name would put two terminals on one path; the first stub wins.
		if (m && !strcmp(sorted[m - 1], e[i].name)) continue;
		sorted[m] = e[i].name;
		sorted_addr[m] = e[i].addr;
		m++;
	}

	struct trie *root = trie_build(sorted, sorted_addr, m, 0);
	struct trie **all = NULL;
	unsigned n = 0, cap = 0;
	trie_flatten(root, &all, &n, &cap);

	// Child offsets live inside their parent and are ULEB, so writing one can change a size and
	// move everything after it. Iterate until no offset moves.
	size_t total = 0;
	for (int round = 0; round < 24; round++) {
		size_t at = 0;
		int same = 1;
		for (unsigned i = 0; i < n; i++) {
			if (all[i]->offset != at) { all[i]->offset = at; same = 0; }
			all[i]->size = trie_size(all[i]);
			at += all[i]->size;
		}
		total = at;
		if (same) break;
	}

	unsigned char *t = calloc(1, total + 16);
	for (unsigned i = 0; i < n; i++) {
		unsigned char *p = t + all[i]->offset;
		struct trie *nd = all[i];
		size_t payload = nd->terminal ? ulebn(0) + ulebn(nd->addr) : 0;
		uleb(&p, payload);
		if (nd->terminal) {
			uleb(&p, 0);             // EXPORT_SYMBOL_FLAGS_KIND_REGULAR
			uleb(&p, nd->addr);      // offset from the mach header
		}
		*p++ = (unsigned char)nd->nkids;
		for (unsigned k = 0; k < nd->nkids; k++) {
			strcpy((char *)p, nd->edges[k]);
			p += strlen(nd->edges[k]) + 1;
			uleb(&p, nd->kids[k]->offset);
		}
	}
	*out_len = total;
	return t;
}

static uint32_t adrp(unsigned rd, int64_t pc, int64_t target) {
	int64_t imm = ((target & ~0xfffLL) - (pc & ~0xfffLL)) >> 12;
	return 0x90000000u | (uint32_t)((imm & 3) << 29) | (uint32_t)((imm >> 2 & 0x7ffff) << 5) | rd;
}
static uint32_t add_imm(unsigned rd, unsigned rn, unsigned imm12) {
	return 0x91000000u | (imm12 << 10) | (rn << 5) | rd;
}
static uint32_t b_to(int64_t pc, int64_t target) {
	return 0x14000000u | (uint32_t)(((target - pc) >> 2) & 0x3ffffff);
}

int main(int argc, char **argv) {
	if (argc < 2) {
		fprintf(stderr, "usage: mkstubdylib <out.dylib> [--install-name path] [--reexport path] "
		                "[--cdhash f] < symbols\n");
		return 2;
	}
	const char *out = argv[1], *cdhashout = NULL;
	// A library whose exports become this one's, as LC_REEXPORT_DYLIB: for a stand-in at a path
	// the SDK says used to be another library's, which is that library (dyldhook/oslift_build.c's
	// previous_home). A two-level import naming this file then binds in it by name, with no help
	// from the hook, as it would have where the app was built for the older OS.
	const char *reexport = NULL;
	// What the library calls itself, which for a stand-in is the whole point: dyld falls through
	// to DYLD_LIBRARY_PATH for a library the shared cache has no file for, and finds this one by
	// the path the importer named.
	const char *id = "/var/jb/usr/lib/oslift/libstubs.dylib";
	int allow_empty = 0;
	for (int i = 2; i < argc; i++) {
		if (!strcmp(argv[i], "--install-name") && i + 1 < argc) { id = argv[++i]; allow_empty = 1; }
		else if (!strcmp(argv[i], "--cdhash") && i + 1 < argc) cdhashout = argv[++i];
		else if (!strcmp(argv[i], "--reexport") && i + 1 < argc) reexport = argv[++i];
		else { fprintf(stderr, "unknown argument: %s\n", argv[i]); return 2; }
	}
	char line[4096];
	while (fgets(line, sizeof line, stdin)) {
		char *e = line + strlen(line);
		while (e > line && (e[-1] == '\n' || e[-1] == '\r' || e[-1] == ' ')) *--e = 0;
		if (!*line) continue;
		if (nsym == MAXSYM) { fprintf(stderr, "too many symbols\n"); return 1; }
		names[nsym++] = strdup(line);
	}
	// Exporting nothing is a mistake when this is asked for a set of stubs to call, and the whole
	// request when it is asked for a stand-in: there the symbols are the layer's to answer, and
	// the hook in dyld rewrites every two-level ordinal to a flat lookup so they are found there
	// rather than here.
	if (!nsym && !allow_empty) { fprintf(stderr, "no symbols on stdin\n"); return 1; }

	// Layout. __TEXT holds the header, the stubs, one `ret`, and the names.
	const char *dep = "/usr/lib/libSystem.B.dylib";
	size_t ncmd_sz = sizeof(struct segment_command_64) + 2 * sizeof(struct section_64)
	               + sizeof(struct segment_command_64)
	               + sizeof(struct dylib_command) + ((strlen(id) + 1 + 7) & ~7u)
	               + (reexport ? sizeof(struct dylib_command) + ((strlen(reexport) + 1 + 7) & ~7u)
	                           : 0)
	               + sizeof(struct dylib_command) + ((strlen(dep) + 1 + 7) & ~7u)
	               + sizeof(struct build_version_command)
	               + sizeof(struct uuid_command)
	               + sizeof(struct linkedit_data_command)   // LC_DYLD_EXPORTS_TRIE
	               + sizeof(struct symtab_command)
	               + sizeof(struct dysymtab_command)
	               + sizeof(struct linkedit_data_command);  // LC_CODE_SIGNATURE
	size_t hdr = sizeof(struct mach_header_64) + ncmd_sz;

	uint64_t text_off = (hdr + 3) & ~3ull;
	uint64_t stub_at = text_off;
	uint64_t ret_at = stub_at + 12ull * nsym;
	uint64_t cstr_at = ret_at + 4;
	uint64_t *naddr = calloc(nsym, sizeof(uint64_t));
	uint64_t at = cstr_at;
	for (unsigned i = 0; i < nsym; i++) { naddr[i] = at; at += strlen(names[i]) + 1; }
	uint64_t text_end = at;
	uint64_t text_vmsize = (text_end + PAGE - 1) & ~(uint64_t)(PAGE - 1);

	uint64_t *saddr = calloc(nsym, sizeof(uint64_t));
	for (unsigned i = 0; i < nsym; i++) saddr[i] = stub_at + 12ull * i;

	size_t trie_len;
	unsigned char *trie = export_trie(saddr, &trie_len);

	// __LINKEDIT: the trie, then the symbol table, then the strings.
	uint64_t le_off = text_vmsize;
	uint64_t trie_off = le_off;
	uint64_t sym_off = (trie_off + trie_len + 7) & ~7ull;
	uint64_t str_off = sym_off + (uint64_t)nsym * sizeof(struct nlist_64);
	size_t str_len = 1;
	for (unsigned i = 0; i < nsym; i++) str_len += strlen(names[i]) + 1;
	// Last in __LINKEDIT, so its own offset is the code limit and everything hashed precedes it.
	// Written here rather than by a spawned ldid for the same reason mklayer does it: this already
	// holds the whole file and knows every offset the CodeDirectory needs.
	uint64_t sig_off = (str_off + ((str_len + 7) & ~7ull) + 15) & ~15ull;
	size_t sig_size = oslift_codesign_size(sig_off, CODESIGN_IDENTIFIER);
	uint64_t le_end = sig_off + sig_size;
	uint64_t le_vmsize = (le_end - le_off + PAGE - 1) & ~(uint64_t)(PAGE - 1);

	struct mach_header_64 mh = {0};
	mh.magic = MH_MAGIC_64;
	mh.cputype = CPU_TYPE_ARM64;
	mh.cpusubtype = CPU_SUBTYPE_ARM64_ALL;
	mh.filetype = MH_DYLIB;
	// __TEXT, __LINKEDIT, ID_DYLIB, REEXPORT_DYLIB when asked for, LOAD_DYLIB, BUILD_VERSION, UUID,
	// EXPORTS_TRIE, SYMTAB, DYSYMTAB, CODE_SIGNATURE: one per put below, or a reader stops short of
	// the last.
	mh.ncmds = reexport ? 11 : 10;
	mh.sizeofcmds = (uint32_t)ncmd_sz;
	// The flag promises dyld there is no re-export to search, so it goes when there is one.
	mh.flags = MH_DYLDLINK | MH_TWOLEVEL | (reexport ? 0 : MH_NO_REEXPORTED_DYLIBS);
	put(&mh, sizeof mh);

	struct segment_command_64 t = {0};
	t.cmd = LC_SEGMENT_64;
	t.cmdsize = sizeof t + 2 * sizeof(struct section_64);
	strcpy(t.segname, "__TEXT");
	t.vmaddr = 0; t.vmsize = text_vmsize; t.fileoff = 0; t.filesize = text_vmsize;
	t.maxprot = t.initprot = VM_PROT_READ | VM_PROT_EXECUTE;
	t.nsects = 2;
	put(&t, sizeof t);

	struct section_64 s = {0};
	strcpy(s.sectname, "__text"); strcpy(s.segname, "__TEXT");
	s.addr = stub_at; s.size = (ret_at + 4) - stub_at; s.offset = (uint32_t)stub_at;
	s.align = 2; s.flags = S_ATTR_PURE_INSTRUCTIONS | S_ATTR_SOME_INSTRUCTIONS;
	put(&s, sizeof s);

	memset(&s, 0, sizeof s);
	strcpy(s.sectname, "__cstring"); strcpy(s.segname, "__TEXT");
	s.addr = cstr_at; s.size = text_end - cstr_at; s.offset = (uint32_t)cstr_at;
	s.align = 0; s.flags = S_CSTRING_LITERALS;
	put(&s, sizeof s);

	struct segment_command_64 l = {0};
	l.cmd = LC_SEGMENT_64;
	l.cmdsize = sizeof l;
	strcpy(l.segname, "__LINKEDIT");
	l.vmaddr = text_vmsize; l.vmsize = le_vmsize;
	l.fileoff = le_off; l.filesize = le_end - le_off;
	l.maxprot = l.initprot = VM_PROT_READ;
	put(&l, sizeof l);

	struct dylib_command dc = {0};
	size_t idpad = (strlen(id) + 1 + 7) & ~7u;
	dc.cmd = LC_ID_DYLIB; dc.cmdsize = (uint32_t)(sizeof dc + idpad);
	dc.dylib.name.offset = sizeof dc;
	dc.dylib.timestamp = 1; dc.dylib.current_version = 0x10000;
	dc.dylib.compatibility_version = 0x10000;
	put(&dc, sizeof dc);
	{ size_t was = len; put(id, strlen(id) + 1); pad(was + idpad); }

	// Ahead of libSystem, which is where the linker puts a -reexport_library.
	if (reexport) {
		struct dylib_command re = {0};
		size_t repad = (strlen(reexport) + 1 + 7) & ~7u;
		re.cmd = LC_REEXPORT_DYLIB; re.cmdsize = (uint32_t)(sizeof re + repad);
		re.dylib.name.offset = sizeof re;
		re.dylib.timestamp = 1; re.dylib.current_version = 0x10000;
		re.dylib.compatibility_version = 0x10000;
		put(&re, sizeof re);
		{ size_t was = len; put(reexport, strlen(reexport) + 1); pad(was + repad); }
	}

	struct dylib_command ld = {0};
	size_t dppad = (strlen(dep) + 1 + 7) & ~7u;
	ld.cmd = LC_LOAD_DYLIB; ld.cmdsize = (uint32_t)(sizeof ld + dppad);
	ld.dylib.name.offset = sizeof ld;
	ld.dylib.timestamp = 1; ld.dylib.current_version = 0x5473b00;
	ld.dylib.compatibility_version = 0x10000;
	put(&ld, sizeof ld);
	{ size_t was = len; put(dep, strlen(dep) + 1); pad(was + dppad); }

	struct build_version_command bv = {0};
	bv.cmd = LC_BUILD_VERSION; bv.cmdsize = sizeof bv;
	bv.platform = PLATFORM_IOS; bv.minos = 14 << 16; bv.sdk = 17 << 16; bv.ntools = 0;
	put(&bv, sizeof bv);

	struct uuid_command uc = {0};
	uc.cmd = LC_UUID; uc.cmdsize = sizeof uc;
	// Derived from the symbol set so the same input gives the same library, which is what lets a
	// generated layer be cached per app build rather than rebuilt at every launch. The re-export is
	// part of the input, or every re-exporting stand-in would share the empty set's UUID.
	{
		uint64_t h = 0xcbf29ce484222325ull;
		for (unsigned i = 0; i < nsym; i++)
			for (const char *c = names[i]; *c; c++) h = (h ^ (unsigned char)*c) * 0x100000001b3ull;
		for (const char *c = reexport ? reexport : ""; *c; c++)
			h = (h ^ (unsigned char)*c) * 0x100000001b3ull;
		for (int i = 0; i < 16; i++) uc.uuid[i] = (unsigned char)(h >> ((i % 8) * 8)) ^ (i << 4);
	}
	put(&uc, sizeof uc);

	struct linkedit_data_command ed = {0};
	ed.cmd = LC_DYLD_EXPORTS_TRIE; ed.cmdsize = sizeof ed;
	ed.dataoff = (uint32_t)trie_off; ed.datasize = (uint32_t)trie_len;
	put(&ed, sizeof ed);

	struct symtab_command st = {0};
	st.cmd = LC_SYMTAB; st.cmdsize = sizeof st;
	st.symoff = (uint32_t)sym_off; st.nsyms = nsym;
	st.stroff = (uint32_t)str_off; st.strsize = (uint32_t)((str_len + 7) & ~7ull);
	put(&st, sizeof st);

	struct dysymtab_command dst = {0};
	dst.cmd = LC_DYSYMTAB; dst.cmdsize = sizeof dst;
	dst.iextdefsym = 0; dst.nextdefsym = nsym;
	put(&dst, sizeof dst);

	struct linkedit_data_command cs = {0};
	cs.cmd = LC_CODE_SIGNATURE; cs.cmdsize = sizeof cs;
	cs.dataoff = (uint32_t)sig_off; cs.datasize = (uint32_t)sig_size;
	put(&cs, sizeof cs);

	if (len != hdr) { fprintf(stderr, "header size mismatch: %zu vs %zu\n", len, hdr); return 1; }

	// The stubs, the shared `ret`, the names.
	pad(stub_at);
	for (unsigned i = 0; i < nsym; i++) {
		int64_t pc = (int64_t)saddr[i];
		uint32_t ins[3] = { adrp(0, pc, (int64_t)naddr[i]),
		                    add_imm(0, 0, (unsigned)(naddr[i] & 0xfff)),
		                    b_to(pc + 8, (int64_t)ret_at) };
		put(ins, sizeof ins);
	}
	uint32_t r = 0xd65f03c0u;  // ret -- x0 still holds the name
	put(&r, 4);
	for (unsigned i = 0; i < nsym; i++) put(names[i], strlen(names[i]) + 1);
	pad(text_vmsize);

	put(trie, trie_len);
	pad(sym_off);
	uint32_t strx = 1;
	for (unsigned i = 0; i < nsym; i++) {
		struct nlist_64 n = {0};
		n.n_un.n_strx = strx;
		n.n_type = N_SECT | N_EXT;
		n.n_sect = 1;
		n.n_value = saddr[i];
		put(&n, sizeof n);
		strx += strlen(names[i]) + 1;
	}
	put("", 1);
	for (unsigned i = 0; i < nsym; i++) put(names[i], strlen(names[i]) + 1);
	pad(le_end);

	// One slice, arm64. Every process that opens one of these runs arm64: the app, and mklayer,
	// which dlopens the app's libraries and the pack and is built arm64 for it. A process loads
	// only its own slice, so an arm64e mklayer would fail that dlopen with "mach-o file, but is an
	// incompatible architecture".
	char hashhex[OSLIFT_CS_CDHASH_HEX];
	if (!oslift_codesign_write(buf, sig_off, sig_size, CODESIGN_IDENTIFIER, 0, text_vmsize,
	                           hashhex)) {
		fprintf(stderr, "the signature does not fit the %zu bytes reserved for it\n", sig_size);
		return 1;
	}

	FILE *f = fopen(out, "wb");
	if (!f) { perror("open"); return 1; }
	int wrote = fwrite(buf, 1, len, f) == len;
	if (fclose(f) || !wrote) { fprintf(stderr, "could not write %s\n", out); return 1; }

	// Straight to a file: whoever records it should not have to parse a report for it.
	if (cdhashout) {
		FILE *c = fopen(cdhashout, "w");
		if (!c) { perror(cdhashout); return 1; }
		fprintf(c, "%s\n", hashhex);
		fclose(c);
	}
	fprintf(stderr, "%s: %u symbols, %zu bytes (trie %zu), as %s%s%s, cdhash %s\n", out, nsym, len,
	        trie_len, id, reexport ? ", re-exporting " : "", reexport ? reexport : "", hashhex);
	return 0;
}

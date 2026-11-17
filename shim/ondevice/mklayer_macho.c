// The Mach-O around the layer's records: the header and load commands, the export trie, the symbol
// table and the signature. Nothing here knows what a record is; mklayer_layout.c hands over where
// the sections are and what to export.
#include "mklayer.h"
#include "codesign.h"

#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#include <stdlib.h>
#include <string.h>

// The signature's identifier. Any stable string does -- what the kernel checks is the cdhash
// against the trustcache -- but it is part of the hash, so changing it changes the hash.
#define CODESIGN_IDENTIFIER "liblayer"

static const char *const install_name = "/var/jb/usr/lib/oslift/liblayer.dylib";
static const char *const libsystem = "/usr/lib/libSystem.B.dylib";

unsigned char *buf;
size_t len;
static size_t cap;

void put(const void *p, size_t n) {
	if (len + n > cap) { cap = (len + n) * 2 + PAGE; buf = realloc(buf, cap); }
	if (p) memcpy(buf + len, p, n); else memset(buf + len, 0, n);
	len += n;
}
void pad(size_t to) { if (to > len) put(NULL, to - len); }

// ---- the libraries the layer names ----

const char *alias_libs[64];
unsigned n_alias_libs;

unsigned lib_ordinal(const char *path) {
	for (unsigned i = 0; i < n_alias_libs; i++)
		if (!strcmp(alias_libs[i], path)) return i + 2;
	if (n_alias_libs == 64) return 0;
	alias_libs[n_alias_libs++] = strdup(path);
	return n_alias_libs + 1;
}

// ---- the export trie ----

static void uleb(unsigned char **p, uint64_t v) {
	do { unsigned char b = v & 0x7f; v >>= 7; if (v) b |= 0x80; *(*p)++ = b; } while (v);
}
static size_t ulebn(uint64_t v) {
	unsigned char t[16], *p = t; uleb(&p, v); return (size_t)(p - t);
}

struct trie {
	int terminal; uint64_t addr;
	unsigned ordinal; const char *imported;
	char **edges; struct trie **kids; unsigned nkids;
	size_t offset, size;
};

static size_t payload_of(const struct trie *nd) {
	if (!nd->terminal) return 0;
	if (nd->ordinal)
		return ulebn(EXPORT_SYMBOL_FLAGS_REEXPORT) + ulebn(nd->ordinal) + strlen(nd->imported) + 1;
	return ulebn(0) + ulebn(nd->addr);
}

static int cmp_entry(const void *a, const void *b) {
	return strcmp(((const struct trie_entry *)a)->name, ((const struct trie_entry *)b)->name);
}

static struct trie *trie_build(struct trie_entry *e, unsigned n, unsigned depth) {
	struct trie *nd = calloc(1, sizeof *nd);
	unsigned i = 0;
	if (n && strlen(e[0].name) == depth) {
		nd->terminal = 1; nd->addr = e[0].addr;
		nd->ordinal = e[0].ordinal; nd->imported = e[0].imported ? e[0].imported : "";
		i = 1;
	}
	char **s = malloc(n * sizeof *s);
	for (unsigned k = 0; k < n; k++) s[k] = e[k].name;
	while (i < n) {
		char c = s[i][depth];
		unsigned j = i;
		while (j < n && s[j][depth] == c) j++;
		unsigned L = 1;
		for (;;) {
			char ch = s[i][depth + L];
			if (!ch) break;
			unsigned k = i + 1;
			while (k < j && s[k][depth + L] == ch) k++;
			if (k < j) break;
			L++;
		}
		char *edge = malloc(L + 1);
		memcpy(edge, s[i] + depth, L);
		edge[L] = 0;
		struct trie *kid = trie_build(e + i, j - i, depth + L);
		nd->edges = realloc(nd->edges, (nd->nkids + 1) * sizeof *nd->edges);
		nd->kids = realloc(nd->kids, (nd->nkids + 1) * sizeof *nd->kids);
		nd->edges[nd->nkids] = edge;
		nd->kids[nd->nkids] = kid;
		nd->nkids++;
		i = j;
	}
	return nd;
}

static void trie_flatten(struct trie *nd, struct trie ***v, unsigned *n, unsigned *cap_) {
	if (*n == *cap_) { *cap_ = *cap_ ? *cap_ * 2 : 256; *v = realloc(*v, *cap_ * sizeof **v); }
	(*v)[(*n)++] = nd;
	for (unsigned i = 0; i < nd->nkids; i++) trie_flatten(nd->kids[i], v, n, cap_);
}

static size_t trie_size(const struct trie *nd) {
	size_t payload = payload_of(nd);
	size_t s = ulebn(payload) + payload + 1;
	for (unsigned i = 0; i < nd->nkids; i++)
		s += strlen(nd->edges[i]) + 1 + ulebn(nd->kids[i]->offset);
	return s;
}

unsigned char *export_trie(struct trie_entry *e, unsigned n, size_t *out_len) {
	qsort(e, n, sizeof *e, cmp_entry);
	unsigned m = 0;
	for (unsigned i = 0; i < n; i++) {
		if (m && !strcmp(e[m - 1].name, e[i].name)) continue;
		e[m++] = e[i];
	}
	struct trie *root = trie_build(e, m, 0);
	struct trie **all = NULL;
	unsigned cnt = 0, c2 = 0;
	trie_flatten(root, &all, &cnt, &c2);
	size_t total = 0;
	for (int round = 0; round < 24; round++) {
		size_t at = 0; int same = 1;
		for (unsigned i = 0; i < cnt; i++) {
			if (all[i]->offset != at) { all[i]->offset = at; same = 0; }
			all[i]->size = trie_size(all[i]);
			at += all[i]->size;
		}
		total = at;
		if (same) break;
	}
	unsigned char *t = calloc(1, total + 16);
	for (unsigned i = 0; i < cnt; i++) {
		struct trie *nd = all[i];
		unsigned char *p = t + nd->offset;
		uleb(&p, payload_of(nd));
		if (nd->terminal && nd->ordinal) {
			uleb(&p, EXPORT_SYMBOL_FLAGS_REEXPORT);
			uleb(&p, nd->ordinal);
			strcpy((char *)p, nd->imported);
			p += strlen(nd->imported) + 1;
		} else if (nd->terminal) {
			uleb(&p, 0);
			uleb(&p, nd->addr);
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

// ---- the header ----

// A load command's path, with its nul, padded to a word.
static size_t pathpad(const char *path) {
	return (strlen(path) + 1 + 7) & ~7u;
}

static size_t alias_lib_cmd_size(void) {
	size_t n = 0;
	for (unsigned i = 0; i < n_alias_libs; i++)
		n += sizeof(struct dylib_command) + pathpad(alias_libs[i]);
	return n;
}

static size_t load_commands_size(void) {
	return sizeof(struct segment_command_64) + 4 * sizeof(struct section_64)
	     + sizeof(struct segment_command_64) + sizeof(struct section_64)
	     + sizeof(struct segment_command_64)
	     + sizeof(struct dylib_command) + pathpad(install_name)
	     + sizeof(struct dylib_command) + pathpad(libsystem)
	     + alias_lib_cmd_size()
	     + sizeof(struct build_version_command)
	     + sizeof(struct uuid_command)
	     + sizeof(struct linkedit_data_command)
	     + sizeof(struct symtab_command)
	     + sizeof(struct dysymtab_command)
	     + sizeof(struct linkedit_data_command);   // LC_CODE_SIGNATURE
}

size_t macho_header_size(void) {
	return sizeof(struct mach_header_64) + load_commands_size();
}

// The string table holds a nul, then every name in symbol-table order: what is reserved here is
// what macho_symtab writes, from the same list.
void macho_linkedit(struct image *im, size_t trie_len, const struct symtab_entry *st, unsigned n) {
	im->le_off = im->data_at + im->data_vm;
	im->trie_off = im->le_off;
	im->trie_len = trie_len;
	im->sym_off = (im->trie_off + trie_len + 7) & ~7ull;
	im->nsyms = n;
	im->str_off = im->sym_off + (uint64_t)n * sizeof(struct nlist_64);
	im->str_len = 1;
	for (unsigned i = 0; i < n; i++) im->str_len += strlen(st[i].name) + 1;
	// The signature goes last in __LINKEDIT and covers everything before it, so its own offset is
	// the code limit. Its size follows from that offset alone, which is why there is no
	// circularity here: the hashes are over bytes that all precede it.
	im->sig_off = (im->str_off + ((im->str_len + 7) & ~7ull) + 15) & ~15ull;
	im->sig_size = oslift_codesign_size(im->sig_off, CODESIGN_IDENTIFIER);
	im->le_end = im->sig_off + im->sig_size;
	im->le_vm = ((im->le_end - im->le_off) + PAGE - 1) & ~(uint64_t)(PAGE - 1);
}

static void section(const char *seg, const char *sect, uint64_t at, uint64_t end, uint32_t align,
                    uint32_t flags) {
	struct section_64 s = {0};
	strcpy(s.sectname, sect); strcpy(s.segname, seg);
	s.addr = at; s.size = end - at; s.offset = (uint32_t)at;
	s.align = align; s.flags = flags;
	put(&s, sizeof s);
}

// A dylib command and its path, nul-terminated and padded to a word.
static void dylib(uint32_t cmd, const char *path, uint32_t current_version) {
	struct dylib_command dc = {0};
	dc.cmd = cmd; dc.cmdsize = (uint32_t)(sizeof dc + pathpad(path));
	dc.dylib.name.offset = sizeof dc; dc.dylib.timestamp = 1;
	dc.dylib.current_version = current_version; dc.dylib.compatibility_version = 0x10000;
	put(&dc, sizeof dc);
	size_t was = len;
	put(path, strlen(path) + 1);
	pad(was + pathpad(path));
}

void macho_header(const struct image *im) {
	size_t ncmd_sz = load_commands_size();
	struct mach_header_64 mh = {0};
	mh.magic = MH_MAGIC_64; mh.cputype = CPU_TYPE_ARM64;
	mh.cpusubtype = CPU_SUBTYPE_ARM64_ALL; mh.filetype = MH_DYLIB;
	// __TEXT, __DATA, __LINKEDIT, ID_DYLIB, LOAD_DYLIB, BUILD_VERSION, UUID, EXPORTS_TRIE,
	// SYMTAB, DYSYMTAB, CODE_SIGNATURE -- plus one LOAD_DYLIB per library an alias points into.
	mh.ncmds = 11 + n_alias_libs; mh.sizeofcmds = (uint32_t)ncmd_sz;
	mh.flags = MH_DYLDLINK | MH_TWOLEVEL | MH_NO_REEXPORTED_DYLIBS;
	put(&mh, sizeof mh);

	struct segment_command_64 t = {0};
	t.cmd = LC_SEGMENT_64; t.cmdsize = sizeof t + 4 * sizeof(struct section_64);
	strcpy(t.segname, "__TEXT");
	t.vmaddr = 0; t.vmsize = im->text_vm; t.fileoff = 0; t.filesize = im->text_vm;
	t.maxprot = t.initprot = VM_PROT_READ | VM_PROT_EXECUTE; t.nsects = 4;
	put(&t, sizeof t);
	// Up to where __const starts, so the generics' instantiation functions are inside the
	// section rather than in the gap between two of them.
	section("__TEXT", "__text", im->sect_at[IN_TEXT], im->sect_at[IN_CONST], 2,
	        S_ATTR_PURE_INSTRUCTIONS | S_ATTR_SOME_INSTRUCTIONS);
	section("__TEXT", "__const", im->sect_at[IN_CONST], im->sect_at[IN_CSTRING], 2, 0);
	section("__TEXT", "__cstring", im->sect_at[IN_CSTRING], im->sect_at[IN_PROTO], 0,
	        S_CSTRING_LITERALS);
	// Where the runtime reads an image's conformance records from; empty when there are none.
	section("__TEXT", "__swift5_proto", im->sect_at[IN_PROTO], im->sect_at[N_SECTS], 2, 0);

	struct segment_command_64 d = {0};
	d.cmd = LC_SEGMENT_64; d.cmdsize = sizeof d + sizeof(struct section_64);
	strcpy(d.segname, "__DATA");
	d.vmaddr = im->data_at; d.vmsize = im->data_vm; d.fileoff = im->data_at;
	d.filesize = im->data_end - im->data_at;
	d.maxprot = d.initprot = VM_PROT_READ | VM_PROT_WRITE; d.nsects = 1;
	put(&d, sizeof d);
	section("__DATA", "__data", im->data_at, im->data_end, 3, 0);

	struct segment_command_64 l = {0};
	l.cmd = LC_SEGMENT_64; l.cmdsize = sizeof l;
	strcpy(l.segname, "__LINKEDIT");
	l.vmaddr = im->le_off; l.vmsize = im->le_vm; l.fileoff = im->le_off;
	l.filesize = im->le_end - im->le_off;
	l.maxprot = l.initprot = VM_PROT_READ;
	put(&l, sizeof l);

	dylib(LC_ID_DYLIB, install_name, 0x10000);
	dylib(LC_LOAD_DYLIB, libsystem, 0x5473b00);
	for (unsigned i = 0; i < n_alias_libs; i++) dylib(LC_LOAD_DYLIB, alias_libs[i], 0x10000);

	struct build_version_command bv = {0};
	bv.cmd = LC_BUILD_VERSION; bv.cmdsize = sizeof bv;
	bv.platform = PLATFORM_IOS; bv.minos = 14 << 16; bv.sdk = 17 << 16;
	put(&bv, sizeof bv);

	struct uuid_command uc = {0};
	uc.cmd = LC_UUID; uc.cmdsize = sizeof uc;
	memcpy(uc.uuid, im->uuid, sizeof uc.uuid);
	put(&uc, sizeof uc);

	struct linkedit_data_command ed = {0};
	ed.cmd = LC_DYLD_EXPORTS_TRIE; ed.cmdsize = sizeof ed;
	ed.dataoff = (uint32_t)im->trie_off; ed.datasize = (uint32_t)im->trie_len;
	put(&ed, sizeof ed);
	struct symtab_command st = {0};
	st.cmd = LC_SYMTAB; st.cmdsize = sizeof st;
	st.symoff = (uint32_t)im->sym_off; st.nsyms = im->nsyms;
	st.stroff = (uint32_t)im->str_off; st.strsize = (uint32_t)((im->str_len + 7) & ~7ull);
	put(&st, sizeof st);
	struct dysymtab_command dst = {0};
	dst.cmd = LC_DYSYMTAB; dst.cmdsize = sizeof dst;
	// Every symbol here is an external definition, but the ranges still have to tile: dyld checks
	// that iundefsym is exactly iextdefsym + nextdefsym and refuses the image otherwise.
	dst.ilocalsym = 0; dst.nlocalsym = 0;
	dst.iextdefsym = 0; dst.nextdefsym = im->nsyms;
	dst.iundefsym = im->nsyms; dst.nundefsym = 0;
	put(&dst, sizeof dst);
	// Last, and pointing at the end of __LINKEDIT: the signature is written in once the rest of
	// the file exists, since it hashes it.
	struct linkedit_data_command cs = {0};
	cs.cmd = LC_CODE_SIGNATURE; cs.cmdsize = sizeof cs;
	cs.dataoff = (uint32_t)im->sig_off; cs.datasize = (uint32_t)im->sig_size;
	put(&cs, sizeof cs);
}

// The section ordinal an nlist entry names, in the order the load commands above list them: four in
// __TEXT, then __data. dyld binds from the export trie, but dladdr names an address from these
// entries and passes over one whose section does not hold it. A stand-in descriptor in __data
// named __swift5_proto's ordinal, so dladdr found the layer with no symbol name -- and the Swift
// runtime, describing a type it could not form, appended that null name to its message and faulted
// in strlen instead of reporting why (the Claude and ChatGPT widget extensions, on
// SwiftUI._ControlWidgetAdaptor).
static const uint8_t nlist_sect[N_SECTS] = {
	[IN_TEXT] = 1, [IN_CONST] = 2, [IN_CSTRING] = 3, [IN_PROTO] = 4, [IN_DATA] = 5,
};

void macho_symtab(const struct image *im, const struct symtab_entry *st, unsigned n) {
	pad(im->sym_off);
	uint32_t strx = 1;
	for (unsigned i = 0; i < n; i++) {
		struct nlist_64 nl = {0};
		nl.n_un.n_strx = strx;
		nl.n_type = N_SECT | N_EXT;
		nl.n_sect = nlist_sect[st[i].sect];
		nl.n_value = st[i].value;
		put(&nl, sizeof nl);
		strx += strlen(st[i].name) + 1;
	}
	put("", 1);
	for (unsigned i = 0; i < n; i++) put(st[i].name, strlen(st[i].name) + 1);
	pad(im->le_end);
}

// Signed here rather than by a spawned ldid: every offset the CodeDirectory needs is already
// known and the whole file is in this buffer, so the hash needs no other process.
int macho_sign(const struct image *im, char cdhash[OSLIFT_CS_CDHASH_HEX]) {
	if (!oslift_codesign_write(buf, im->sig_off, im->sig_size, CODESIGN_IDENTIFIER, 0, im->text_vm,
	                           cdhash)) {
		fprintf(stderr, "the signature does not fit the %zu bytes reserved for it\n", im->sig_size);
		return 0;
	}
	return 1;
}

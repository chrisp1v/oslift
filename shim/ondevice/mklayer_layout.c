// The map of the layer: every unit's pieces in the order they appear in the file, and the two
// passes over it -- one that gives each record its address, one that writes it there.
//
// A piece is one unit's records in one section. Its place() reserves each record, which notes the
// address and length here; its emit() starts each record with emit_at(), which checks that the
// record before it came out exactly as long as it was placed and that this one is the next one
// placed. The same for binds: what a piece's emit() adds may not exceed what its place() reserved.
// So a size worked out one way in place() and another in emit() stops the build at the first record
// where they part, naming the piece, rather than shifting every byte after it.
#include "mklayer.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

// The layer, in file order. A unit appears once for each section it writes into, and the order
// within a section is fixed, so a gap always gives the same layer, address for address.
static const struct piece *const MAP[] = {
	// __TEXT,__text
	&stub_code,
	&stub_orphans,
	&standin_accessors,
	&opaque_code,
	&fwd_code,
	&stub_tails,
	&equiv_code,             // before generic_code, whose place() points each Ma at its accessor
	&generic_code,
	&construct_code,
	&conform_code,
	&drop_code,
	&regform_code,
	&throw_code,
	// __TEXT,__const
	&stub_tu_records,
	// __TEXT,__cstring
	&stub_names,
	&opaque_names,
	&cvar_chars,
	// __TEXT,__swift5_proto
	&conform_list,
	// __DATA,__data
	&stub_zero_words,
	&enumtag_words,
	&fwd_units,
	&stub_slots,
	&stub_built_plans,
	&standin_module,
	&standin_plain,
	&standin_classes,
	&standin_generics,
	&proto_records,
	&opaque_records,
	&conform_records,
	&construct_plans,
	&equiv_records,
	&drop_slots,
	&regform_slots,
	&cvar_records,
	&throw_slots,
	&bind_table,             // last: its size is every piece's binds, reserved before it
};
enum { N_MAP = sizeof MAP / sizeof *MAP };

// The boundary each section starts on. __TEXT,__const and __cstring follow whatever came before
// them, which is code and records of whole instructions and words.
static const uint64_t sect_align[N_SECTS] = {
	[IN_TEXT] = 4, [IN_CONST] = 1, [IN_CSTRING] = 1, [IN_PROTO] = 4, [IN_DATA] = PAGE,
};

static void die(const char *fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	fputs("mklayer: ", stderr);
	vfprintf(stderr, fmt, ap);
	fputc('\n', stderr);
	va_end(ap);
	exit(1);
}

// ---- records ----

struct record { uint64_t addr, size; };
static struct record *records;
static unsigned n_records, records_cap;
static unsigned first_record[N_MAP + 1];   // each piece's first record; [N_MAP] is the end
static unsigned current;                   // the piece being placed or emitted
static unsigned cursor;                    // the next record to emit

uint64_t reserve(uint64_t *at, uint64_t align, uint64_t size) {
	*at = (*at + align - 1) & ~(align - 1);
	if (n_records == records_cap) {
		records_cap = records_cap ? records_cap * 2 : 1024;
		records = realloc(records, records_cap * sizeof *records);
	}
	records[n_records].addr = *at;
	records[n_records].size = size;
	n_records++;
	uint64_t r = *at;
	*at += size;
	return r;
}

// The record before the cursor came out as long as it was placed.
static void check_written(void) {
	const struct record *r = &records[cursor - 1];
	if (len != r->addr + r->size)
		die("%s: the record at 0x%llx was placed %llu bytes long and emitted %lld",
		    MAP[current]->what, (unsigned long long)r->addr, (unsigned long long)r->size,
		    (long long)len - (long long)r->addr);
}

void emit_at(uint64_t addr) {
	if (cursor > first_record[current]) check_written();
	if (cursor == first_record[current + 1])
		die("%s: a record emitted at 0x%llx, past the %u it placed", MAP[current]->what,
		    (unsigned long long)addr, first_record[current + 1] - first_record[current]);
	if (records[cursor].addr != addr)
		die("%s: a record emitted at 0x%llx where the next one placed is at 0x%llx",
		    MAP[current]->what, (unsigned long long)addr, (unsigned long long)records[cursor].addr);
	if (len > addr)
		die("%s: the record at 0x%llx starts inside what is already written, up to 0x%zx",
		    MAP[current]->what, (unsigned long long)addr, len);
	pad(addr);
	cursor++;
}

// ---- binds ----
//
// The table is a count, the offset of its strings, the binds and the strings, at the end of
// __DATA, findable by name. What fills it is shim/layer_binds.c.

static struct bind *binds;
unsigned n_binds;
static unsigned bind_cap;
static char *bind_strs;
static size_t bind_strs_len, bind_strs_cap;

// What each piece reserved and what its emit() added, and the room the table counts for the
// shared witness name besides.
static unsigned binds_reserved[N_MAP], binds_added[N_MAP];
static size_t strs_reserved[N_MAP], strs_added[N_MAP];
static unsigned all_binds_reserved;
static size_t all_strs_reserved;
static uint64_t bind_at, bind_table_len;

void bind_reserve(unsigned n, size_t strs) {
	binds_reserved[current] += n;
	strs_reserved[current] += strs;
	all_binds_reserved += n;
	all_strs_reserved += strs;
}

static uint32_t pool(const char *s) {
	size_t need = strlen(s) + 1;
	if (bind_strs_len + need > bind_strs_cap) {
		bind_strs_cap = (bind_strs_len + need) * 2 + 256;
		bind_strs = realloc(bind_strs, bind_strs_cap);
	}
	uint32_t at = (uint32_t)bind_strs_len;
	memcpy(bind_strs + bind_strs_len, s, need);
	bind_strs_len += need;
	return at;
}

uint32_t bind_str(const char *s) {
	strs_added[current] += strlen(s) + 1;
	return pool(s);
}

uint32_t bind_vwt_name(void) {
	return pool(VWT_NAME);
}

void add_bind(uint64_t slot, uint32_t kind, uint32_t arg) {
	binds_added[current]++;
	if (n_binds == bind_cap) {
		bind_cap = bind_cap ? bind_cap * 2 : 64;
		binds = realloc(binds, bind_cap * sizeof *binds);
	}
	binds[n_binds].slot = (uint32_t)slot;
	binds[n_binds].kind = kind;
	binds[n_binds].arg = arg;
	n_binds++;
}

// Every piece has reserved its binds and their names by now, so the size is known before anything
// is written. A layer that binds nothing has no table.
static uint64_t place_bind_table(uint64_t at) {
	if (!all_binds_reserved) return at;
	bind_table_len = 8 + (uint64_t)all_binds_reserved * sizeof(struct bind) + sizeof VWT_NAME
	               + all_strs_reserved;
	bind_at = reserve(&at, 8, bind_table_len);
	return at;
}

// Whatever a piece reserved and did not use -- a protocol that refines nothing, a name shorter than
// the room left for it -- is zeros after the strings.
static void emit_bind_table(void) {
	if (!bind_table_len) return;
	uint64_t used = 8 + (uint64_t)n_binds * sizeof(struct bind) + bind_strs_len;
	if (used > bind_table_len)
		die("the bind table needs %llu bytes and %llu were reserved", (unsigned long long)used,
		    (unsigned long long)bind_table_len);
	emit_at(bind_at);
	uint32_t hdr[2] = { n_binds, (uint32_t)(8 + n_binds * sizeof(struct bind)) };
	put(hdr, sizeof hdr);
	put(binds, n_binds * sizeof *binds);
	put(bind_strs, bind_strs_len);
	put(NULL, bind_table_len - used);
}

const struct piece bind_table = { "bind table", IN_DATA, place_bind_table, emit_bind_table };

// ---- the passes ----

static uint64_t page_up(uint64_t v) {
	return (v + PAGE - 1) & ~(uint64_t)(PAGE - 1);
}

int layout_write(struct written *w) {
	struct image im = {0};
	size_t hdr = macho_header_size();

	// Placing: every piece in order, each section on its boundary, __DATA on a page of its own.
	uint64_t at = hdr, start[N_MAP];
	enum sect sect = IN_NONE;
	for (unsigned i = 0; i < N_MAP; i++) {
		const struct piece *p = MAP[i];
		if (p->sect != sect) {
			if (p->sect < sect) die("the map lists %s after a later section", p->what);
			if (p->sect == IN_DATA) {
				im.sect_at[N_SECTS] = at;
				im.text_vm = page_up(at);
			}
			at = (at + sect_align[p->sect] - 1) & ~(sect_align[p->sect] - 1);
			im.sect_at[p->sect] = at;
			sect = p->sect;
		}
		current = i;
		first_record[i] = n_records;
		start[i] = at;
		at = p->place(at);
	}
	first_record[N_MAP] = n_records;
	for (enum sect s = IN_TEXT; s < N_SECTS; s++)
		if (!im.sect_at[s]) die("the map has no piece in section %d", s);
	im.data_at = im.sect_at[IN_DATA];
	im.data_end = at;
	im.data_vm = page_up(im.data_end - im.data_at);
	if (!im.data_vm) im.data_vm = PAGE;

	// What is exported and what gets an nlist entry, both from the kinds. The table has to be
	// findable by name, since whatever fills it only has the handle dlopen returned; it is the
	// first nlist entry and the last export.
	struct trie_entry *exp = calloc(nsyms + 1, sizeof *exp);
	struct symtab_entry *st = calloc(nsyms + 1, sizeof *st);
	unsigned ei = 0, ns = 0;
	if (bind_table_len) {
		st[ns].name = "_oslift_layer_binds";
		st[ns].sect = IN_DATA;
		st[ns].value = bind_at;
		ns++;
	}
	for (unsigned i = 0; i < nsyms; i++) {
		const struct sym *s = &syms[i];
		enum export_as e = s->hidden ? EXPORT_NONE : s->kind->export;
		if (e == EXPORT_ADDR) {
			if (!s->addr) die("%s: a %s symbol that no piece placed", s->name, s->kind->name);
			exp[ei].name = s->name;
			exp[ei].addr = s->addr;
			ei++;
			st[ns].name = s->name;
			st[ns].sect = s->kind->sect;
			st[ns].value = s->addr;
			ns++;
		} else if (e == EXPORT_REEXPORT) {
			exp[ei].name = s->name;
			exp[ei].ordinal = s->ordinal;
			exp[ei].imported = s->target;
			ei++;
		}
	}
	if (bind_table_len) {
		exp[ei].name = "_oslift_layer_binds";
		exp[ei].addr = bind_at;
		ei++;
	}
	size_t trie_len;
	unsigned char *trie = export_trie(exp, ei, &trie_len);
	macho_linkedit(&im, trie_len, st, ns);

	// The UUID is derived from the symbol set, so the same gap gives the same library.
	uint64_t h = 0xcbf29ce484222325ull;
	for (unsigned i = 0; i < nsyms; i++)
		for (const char *c = syms[i].name; *c; c++) h = (h ^ (unsigned char)*c) * 0x100000001b3ull;
	for (int i = 0; i < 16; i++) im.uuid[i] = (unsigned char)(h >> ((i % 8) * 8)) ^ (i << 4);

	macho_header(&im);
	if (len != hdr) { fprintf(stderr, "header %zu != %zu\n", len, hdr); return 1; }

	// Emitting: the same pieces in the same order, each held to what it placed.
	for (unsigned i = 0; i < N_MAP; i++) {
		pad(start[i]);
		current = i;
		cursor = first_record[i];
		size_t was = len;
		MAP[i]->emit();
		if (cursor != first_record[i + 1])
			die("%s: %u record(s) placed and not emitted", MAP[i]->what,
			    first_record[i + 1] - cursor);
		if (cursor > first_record[i]) check_written();
		else if (len != was) die("%s: %zu bytes emitted and none placed", MAP[i]->what, len - was);
		if (binds_added[i] > binds_reserved[i] || strs_added[i] > strs_reserved[i])
			die("%s: %u bind(s) and %zu string bytes added, %u and %zu reserved", MAP[i]->what,
			    binds_added[i], strs_added[i], binds_reserved[i], strs_reserved[i]);
	}
	pad(im.le_off);

	put(trie, trie_len);
	macho_symtab(&im, st, ns);
	if (!macho_sign(&im, w->cdhash)) return 1;
	w->exported = ei;
	w->trie_len = trie_len;
	return 0;
}

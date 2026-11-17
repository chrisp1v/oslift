// A frozen stand-in's stored properties, as the layer carries them. shim/ondevice/mklayer_standin.c
// writes one from a row of frozen-layouts.txt (tools/mkshim.py, from tools/frozenlayout.py's
// worklist key); shim/frozen_witnesses.c reads it when the stand-in's metadata is completed and
// lays the type out the way swift_initStructMetadata would. docs/ondevice-frozen.md is what the
// layer has to write around it.
//
// The table is position-independent: a name is relative to its own record, so the bytes
// frozen_encode_row produces can be copied into the layer as they are. It is read-only to the
// shim.
#ifndef OSLIFT_FROZEN_LAYOUT_H
#define OSLIFT_FROZEN_LAYOUT_H

#include <stddef.h>
#include <stdint.h>

#define FROZEN_TABLE_VERSION 1u
// A size, alignment or extra inhabitant count the SDK does not fix: computed at runtime only.
#define FROZEN_ANY 0xffffffffu

// What one stored property is. The order of the records is the order of the properties, and a
// FROZEN_STRUCT record is followed by the records of its own properties (`arg` of them, each of
// which may be a FROZEN_STRUCT in turn): pre-order.
enum {
	FROZEN_PARAM = 1,    // a generic argument: arg is its index among the metadata's arguments
	FROZEN_POD = 2,      // plain data with no extra inhabitants: size and align, in bytes
	FROZEN_NATIVE = 3,   // a reference with native refcounting ($sBoN's witnesses)
	FROZEN_UNKNOWN = 4,  // a reference that may be an Objective-C object ($sBON's)
	FROZEN_TYPE = 5,     // by mangled name, looked up in the stand-in's own generic context:
	                     // arg is the name's length; size, align and xi are what the SDK fixes
	                     // them at, or FROZEN_ANY, and are checked against what the lookup finds
	FROZEN_STRUCT = 6,   // another frozen type laid out in place: arg is how many properties of
	                     // its own follow; align is its @_alignment, or 0
	FROZEN_ENUM = 7,     // the whole type is an enum without payloads of arg cases, arg >= 2: the
	                     // table's only record, and its stand-in an enum's metadata
};

struct frozen_field {
	uint32_t kind;
	uint32_t arg;
	uint32_t size;
	uint32_t align;
	uint32_t xi;
	int32_t name;        // FROZEN_TYPE: the NUL-terminated name, relative to this word
};

struct frozen_table {
	uint32_t version;
	uint32_t fields;     // the type's own properties: how many top-level records there are
	uint32_t records;    // every record that follows, nested ones included
	uint32_t alignment;  // the type's @_alignment, or 0
	// The SDK's layout of the whole type, where every property is fixed, else FROZEN_ANY: what
	// the device's own sum is checked against before the app can see it.
	uint32_t size, stride, align, xi;
	struct frozen_field field[];
};

#ifdef FROZEN_LAYOUT_ENCODER
// A row of frozen-layouts.txt as a table, for the layer writer (and a probe):
//
//   <descriptor>\t<size:stride:align:xi or ->\t<@_alignment or ->\t<field tokens>
//
// with the tokens g:<index>, d:<size>:<align>, o, u, t:<name>[:<size>:<align>:<xi>] and
// s:<properties>[:<@_alignment>] followed by that many tokens, or e:<cases> alone for an enum
// without payloads. Writes the descriptor's symbol
// into `descriptor` and the table into `out`, names at the end, 8-byte aligned in total. Returns
// the table's length, or 0 for a row that is malformed or does not fit.
#include <stdlib.h>
#include <string.h>

static size_t frozen_count_tokens(const char *s) {
	size_t n = 0;
	for (;;) {
		while (*s == ' ') s++;
		if (!*s || *s == '\n' || *s == '\r') return n;
		n++;
		while (*s && *s != ' ' && *s != '\n' && *s != '\r') s++;
	}
}

static int frozen_number(const char **s, uint32_t *out) {
	char *end;
	unsigned long v = strtoul(*s, &end, 10);
	if (end == *s || v > 0xffffffffu) return 0;
	*out = (uint32_t)v;
	*s = end;
	return 1;
}

// Moves *at past one record and everything nested in it; 0 if the records run out first.
static int frozen_skip(const struct frozen_field *f, uint32_t records, uint32_t *at, int depth) {
	if (*at >= records || depth > 16) return 0;
	const struct frozen_field *r = &f[(*at)++];
	if (r->kind == FROZEN_STRUCT)
		for (uint32_t k = 0; k < r->arg; k++)
			if (!frozen_skip(f, records, at, depth + 1)) return 0;
	return 1;
}

static size_t frozen_encode_row(const char *row, unsigned char *out, size_t cap,
                                char *descriptor, size_t dcap) {
	const char *tab1 = strchr(row, '\t');
	const char *tab2 = tab1 ? strchr(tab1 + 1, '\t') : NULL;
	const char *tab3 = tab2 ? strchr(tab2 + 1, '\t') : NULL;
	if (!tab3 || (size_t)(tab1 - row) + 1 > dcap) return 0;
	memcpy(descriptor, row, (size_t)(tab1 - row));
	descriptor[tab1 - row] = 0;

	size_t records = frozen_count_tokens(tab3 + 1);
	size_t head = sizeof(struct frozen_table) + records * sizeof(struct frozen_field);
	if (!records || head > cap) return 0;
	memset(out, 0, head);
	struct frozen_table *t = (struct frozen_table *)(void *)out;
	t->version = FROZEN_TABLE_VERSION;
	t->records = (uint32_t)records;

	const char *s = tab1 + 1;
	if (*s == '-') {
		t->size = t->stride = t->align = t->xi = FROZEN_ANY;
	} else if (!frozen_number(&s, &t->size) || *s++ != ':' ||
	           !frozen_number(&s, &t->stride) || *s++ != ':' ||
	           !frozen_number(&s, &t->align) || *s++ != ':' || !frozen_number(&s, &t->xi)) {
		return 0;
	}
	s = tab2 + 1;
	if (*s != '-' && !frozen_number(&s, &t->alignment)) return 0;

	size_t len = head;
	s = tab3 + 1;
	for (size_t i = 0; i < records; i++) {
		while (*s == ' ') s++;
		struct frozen_field *f = &t->field[i];
		char kind = *s++;
		if (kind == 'g') {
			f->kind = FROZEN_PARAM;
			if (*s++ != ':' || !frozen_number(&s, &f->arg)) return 0;
		} else if (kind == 'd') {
			f->kind = FROZEN_POD;
			if (*s++ != ':' || !frozen_number(&s, &f->size) || *s++ != ':' ||
			    !frozen_number(&s, &f->align)) return 0;
		} else if (kind == 'o' || kind == 'u') {
			f->kind = kind == 'o' ? FROZEN_NATIVE : FROZEN_UNKNOWN;
		} else if (kind == 't') {
			f->kind = FROZEN_TYPE;
			if (*s++ != ':') return 0;
			const char *name = s;
			while (*s && *s != ':' && *s != ' ' && *s != '\n' && *s != '\r') s++;
			size_t n = (size_t)(s - name);
			if (!n || len + n + 1 > cap) return 0;
			f->arg = (uint32_t)n;
			f->size = f->align = f->xi = FROZEN_ANY;
			if (*s == ':' && (s++, !frozen_number(&s, &f->size) || *s++ != ':' ||
			                  !frozen_number(&s, &f->align) || *s++ != ':' ||
			                  !frozen_number(&s, &f->xi))) return 0;
			memcpy(out + len, name, n);
			out[len + n] = 0;
			f->name = (int32_t)((intptr_t)(out + len) - (intptr_t)&f->name);
			len += n + 1;
		} else if (kind == 's') {
			f->kind = FROZEN_STRUCT;
			if (*s++ != ':' || !frozen_number(&s, &f->arg)) return 0;
			if (*s == ':' && (s++, !frozen_number(&s, &f->align))) return 0;
		} else if (kind == 'e') {
			f->kind = FROZEN_ENUM;
			if (records != 1 || *s++ != ':' || !frozen_number(&s, &f->arg) || f->arg < 2)
				return 0;
		} else {
			return 0;
		}
		if (*s && *s != ' ' && *s != '\n' && *s != '\r') return 0;
	}
	// The top level is whatever is left once each property has taken its nested records, and
	// they have to come out even.
	for (uint32_t at = 0; at < t->records; t->fields++)
		if (!frozen_skip(t->field, t->records, &at, 0)) return 0;
	size_t padded = (len + 7) & ~(size_t)7;
	if (padded > cap) return 0;
	memset(out + len, 0, padded - len);
	return padded;
}
#endif

#endif

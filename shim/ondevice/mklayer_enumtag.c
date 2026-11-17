// The case symbols of the resilient enums this layer stands in for. An app makes a case of a
// resilient enum by loading the case's tag from its symbol (`...WC`, a 32-bit word) and calling the
// type's destructiveInjectEnumTag, and switches over a value by comparing getEnumTag's answer with
// those words. A stand-in enum has the value witnesses of an enum of one case and no storage
// (shim/forwards/standin_enum.swift), whose getEnumTag answers 0 for every value. With every case
// symbol a zero word as well, every case was every other, and a switch took the first branch that
// named one: Claude's over NWPath.LinkQuality, whose cases are unknown, minimal, moderate and good.
//
// tools/mkshim.py writes enum-tags.txt (--enum-tags): each resilient enum without payloads the SDK
// adds, with each case's tag, its place among the declared cases. Each case symbol of an enum this
// layer writes the stand-in of gets its tag here, so a value of the stand-in -- tag 0, whatever
// made it -- is the enum's first declared case and no other. An enum this OS has is left alone: a
// case the SDK added to it has no tag this OS's enum could answer.
//
//   enum-tag   the case's tag, from the table
#include "mklayer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct enum_row { char *prefix, *cases; };
static struct enum_row *rows;
static unsigned n_rows;

int enumtag_read_table(const char *path) {
	FILE *f = fopen(path, "r");
	if (!f) return 0;
	char *line = NULL;
	size_t cap = 0;
	unsigned room = 0;
	while (getline(&line, &cap, f) > 0) {
		if (line[0] == '#' || line[0] == '\n') continue;
		char *tab = strchr(line, '\t');
		if (!tab) continue;
		*tab = 0;
		tab[1 + strcspn(tab + 1, "\r\n")] = 0;
		if (n_rows == room) {
			room = room ? room * 2 : 512;
			struct enum_row *grown = realloc(rows, room * sizeof *rows);
			if (!grown) break;
			rows = grown;
		}
		rows[n_rows].prefix = strdup(line);
		rows[n_rows].cases = strdup(tab + 1);
		if (!rows[n_rows].prefix || !rows[n_rows].cases) break;
		n_rows++;
	}
	free(line);
	fclose(f);
	return 1;
}

// ---- the plan ----

// After the stand-ins and the equivalences, which decide whether an enum is one this layer writes.
void enumtag_plan(void) {
	char name[4096];
	for (unsigned r = 0; r < n_rows; r++) {
		snprintf(name, sizeof name, "%sMn", rows[r].prefix);
		int t = find_sym(name);
		if (t < 0 || syms[t].kind != K_STANDIN || syms[t].nominal != 'O' || syms[t].frozen)
			continue;
		for (char *c = rows[r].cases; *c; ) {
			char *end = c + strcspn(c, " ");
			char *colon = memchr(c, ':', (size_t)(end - c));
			if (colon) {
				snprintf(name, sizeof name, "%s%.*sWC", rows[r].prefix, (int)(colon - c), c);
				int i = find_sym(name);
				if (i >= 0 && syms[i].kind == K_DATA) {
					syms[i].kind = K_ENUM_TAG;
					syms[i].entry = (unsigned)strtoul(colon + 1, NULL, 10);
				}
			}
			c = *end ? end + 1 : end;
		}
	}
}

// ---- __DATA: the tags ----

static uint64_t place_tags(uint64_t at) {
	for (unsigned i = 0; i < nsyms; i++)
		if (syms[i].kind == K_ENUM_TAG) syms[i].addr = reserve(&at, 8, 8);
	return at;
}

static void emit_tags(void) {
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_ENUM_TAG) continue;
		emit_at(syms[i].addr);
		uint32_t word[2] = { syms[i].entry, 0 };
		put(word, sizeof word);
	}
}

const struct piece enumtag_words = { "enum case tags", IN_DATA, place_tags, emit_tags };

// ---- the kind ----

static const char *enumtag_outcome(const struct sym *s, const char **hazard) {
	(void)s;
	*hazard = NULL;
	return "enum-tag";
}

static void enumtag_report(FILE *f, const struct sym *s) {
	fprintf(f, ", \"tag\": %u", s->entry);
}

const struct kind kind_enum_tag = { "enum case tag", EXPORT_ADDR, IN_DATA, NULL, 0,
                                    enumtag_outcome, enumtag_report };

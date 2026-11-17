// The method stand-in table: every Objective-C method the SDK adds after iOS 13, which
// tools/selgap.py writes once per SDK and objc_standins.x installs where the running OS lacks one.
//
// A file beside the pack (OSLIFT_OBJC_STANDINS) rather than rows compiled into it, so that the
// pack's code is the same whichever SDK the table was read from and a new SDK is a new file, not
// a new build of the pack. Text, one method to a line, because it is read once per process and
// splitting it in place costs next to nothing beside the lookups each row then needs -- a quarter
// of a millisecond on the phone for the whole table, measured in objc_standins.x -- and a binary
// layout would save that splitting and nothing else, and could not be read in a diff between two
// SDKs' tables.
//
//   class <TAB> selector <TAB> side <TAB> types [<TAB> replaces]
//
// side is `+` for a class method and `-` for an instance method. types is the method's encoding
// without the frame offsets a compiler writes ("v@:q"). replaces, where present, is the older
// selector the SDK says this one replaces (API_DEPRECATED_WITH_REPLACEMENT), whose own
// implementation is installed under this selector where its encoding is this row's. A line
// starting with `#` is a comment.
//
// Header-only, so the parser the shim runs can be compiled on the Mac as it is and run over what
// selgap.py wrote.
#ifndef OSLIFT_METHOD_STANDINS_H
#define OSLIFT_METHOD_STANDINS_H

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

typedef struct {
	const char *class_name;
	const char *selector;
	bool on_the_class;
	const char *types;
	// Installed without asking whether the app names the selector. Only the rows objc_standins.x
	// writes out by hand, for classes the SDK headers do not declare; the file never sets it.
	bool always;
	// The older selector the SDK says this one replaces, whose own implementation is installed
	// under this selector where its encoding is this row's. Null for every row that answers with
	// zero.
	const char *from;
} Standin;

// How many rows `text` can hold at most: its lines, the last of which may have no newline.
static inline size_t oslift_standin_lines(const char *text, size_t size) {
	size_t lines = 1;
	const char *end = text + size;
	for (const char *at = text; (at = memchr(at, '\n', (size_t)(end - at))) != NULL; at++) {
		lines++;
	}
	return lines;
}

// A side is one character, and only one of two.
static inline bool oslift_standin_side(const char *side) {
	return (side[0] == '+' || side[0] == '-') && !side[1];
}

// Splits `text` in place into `rows`, which has room for oslift_standin_lines(text, size), counted
// before the split: each tab and newline becomes a terminator and each row's fields point into
// `text`, which has to outlive them and hold size + 1 bytes. A line that is not a row as described
// above is counted in `malformed` and skipped, so a damaged file costs its damaged lines and
// nothing more.
static inline size_t oslift_standin_parse(char *text, size_t size, Standin *rows,
                                          size_t *malformed) {
	size_t count = 0;
	*malformed = 0;
	text[size] = 0;
	char *end = text + size;
	for (char *line = text; line < end;) {
		char *eol = memchr(line, '\n', (size_t)(end - line));
		if (!eol) {
			eol = end;
		}
		*eol = 0;
		char *next = eol + 1;
		if (!*line || *line == '#') {
			line = next;
			continue;
		}
		// Up to five fields, and a sixth only to know there was one.
		char *field[6];
		size_t fields = 0;
		for (char *at = line; at && fields < 6;) {
			field[fields++] = at;
			char *tab = strchr(at, '\t');
			if (tab) {
				*tab++ = 0;
			}
			at = tab;
		}
		if (fields < 4 || fields > 5 || !*field[0] || !*field[1] ||
		    !oslift_standin_side(field[2]) || !*field[3] || (fields == 5 && !*field[4])) {
			(*malformed)++;
			line = next;
			continue;
		}
		// A row of the same class as the one before it takes that row's name rather than its own
		// copy: every pass looks up each waiting row's class again, and on the phone 300 passes
		// over the table took 42.4 ms from one copy of the name per row and 37.0 ms from one per
		// class -- 38.0 ms with the rows compiled into the pack, their names merged by the linker.
		// selgap.py writes the rows sorted, so a class's rows are together.
		const char *class_name = field[0];
		if (count && !strcmp(class_name, rows[count - 1].class_name)) {
			class_name = rows[count - 1].class_name;
		}
		rows[count++] = (Standin){
			.class_name = class_name,
			.selector = field[1],
			.on_the_class = field[2][0] == '+',
			.types = field[3],
			.from = fields == 5 ? field[4] : NULL,
		};
		line = next;
	}
	return count;
}

#endif

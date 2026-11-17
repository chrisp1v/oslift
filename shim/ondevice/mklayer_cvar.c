// The C and Objective-C global variables the SDK adds. Nothing in a C name says whether it is a
// function or a variable, so stub_classify makes every one a code stub, and an app that reads the
// variable reads the stub's first instructions as its value: the Claude app loads
// NSUserActivityTypeLockedCameraCapture through its __got and bridges what it holds to a String,
// and what it held was 0x9114a400b0000020 -- an adrp and an add -- which it sent -length and
// crashed on. Leaving the symbol undefined is no better: the import is weak, and the load through a
// null __got slot faults the same way.
//
// tools/mkshim.py writes which names are variables, and what each holds, from the SDK's symbol
// graphs (c-variables.txt, --c-variables). A string constant -- NSString, CFString, or a typedef of
// one such as NSNotificationName or HKQuantityTypeIdentifier -- becomes a constant CFString of its
// own name, the value Apple's string constants have by convention, so it bridges, compares and
// keys a dictionary as a string; nil would bridge to "" in Swift but throws as an Objective-C
// dictionary key. Anything else is zeros, of the size the table says.
//
// The CFString is the record clang writes for a literal: the class every constant string has,
// flags, its bytes and its length. The class, and the two pointers into this image, are binds.
//
//   default:own-name   a string constant holding its own name
//   default:zero       any other variable, zero; "variable" says how many bytes
#include "mklayer.h"

#include <stdlib.h>
#include <string.h>

// What a constant CFString's flags word is for 8-bit characters, as clang emits it.
#define CFSTRING_ASCII 0x7c8u
#define CFSTRING_CLASS "__CFConstantStringClassReference"

struct cvar_row { char *name; uint32_t bytes; };    // bytes 0: a string
static struct cvar_row *rows;
static unsigned n_rows;

struct cvar {
	unsigned sym;
	uint32_t bytes;
	uint64_t string_at;     // the CFString, after the variable's word
	uint64_t chars_at;      // its characters, in __cstring
};
static struct cvar *vars;
static unsigned n_vars;

int cvar_read_table(const char *path) {
	FILE *f = fopen(path, "r");
	if (!f) return 0;
	char line[1024];
	unsigned cap = 0;
	while (fgets(line, sizeof line, f)) {
		if (line[0] == '#' || line[0] == '\n') continue;
		char *tab = strchr(line, '\t');
		if (!tab) continue;
		*tab = 0;
		char *what = tab + 1;
		what[strcspn(what, "\r\n")] = 0;
		if (n_rows == cap) {
			cap = cap ? cap * 2 : 1024;
			struct cvar_row *grown = realloc(rows, cap * sizeof *rows);
			if (!grown) break;
			rows = grown;
		}
		rows[n_rows].name = strdup(line);
		rows[n_rows].bytes = strcmp(what, "string") ? (uint32_t)strtoul(what, NULL, 10) : 0;
		n_rows++;
	}
	fclose(f);
	return 1;
}

// ---- the plan ----

// After the alias tables, which keep a variable this OS has under another library on that one.
void cvar_plan(void) {
	for (unsigned r = 0; r < n_rows; r++) {
		int i = find_sym(rows[r].name);
		if (i < 0 || syms[i].kind != K_CODE) continue;
		struct cvar *grown = realloc(vars, (n_vars + 1) * sizeof *vars);
		if (!grown) return;                               // the rest stay stubs, and say so
		vars = grown;
		// A zero-byte variable is no variable a C header can declare; it is one word.
		vars[n_vars] = (struct cvar){ (unsigned)i, rows[r].bytes ? (rows[r].bytes + 7) & ~7u : 0,
		                              0, 0 };
		syms[i].kind = K_CVAR;
		syms[i].entry = n_vars++;
	}
}

// ---- the kind ----

static const char *cvar_outcome(const struct sym *s, const char **hazard) {
	*hazard = NULL;
	return vars[s->entry].bytes ? "default:zero" : "default:own-name";
}

static void cvar_report(FILE *f, const struct sym *s) {
	if (vars[s->entry].bytes) fprintf(f, ", \"variable\": %u", vars[s->entry].bytes);
}

const struct kind kind_cvar = { "C variable", EXPORT_ADDR, IN_DATA, NULL, 0, cvar_outcome,
                                cvar_report };

// ---- __TEXT,__cstring: the strings' characters ----

static uint64_t place_chars(uint64_t at) {
	for (unsigned k = 0; k < n_vars; k++)
		if (!vars[k].bytes)
			vars[k].chars_at = reserve(&at, 1, strlen(syms[vars[k].sym].name));
	return at;
}

// The name without the underscore C adds, and its nul.
static void emit_chars(void) {
	for (unsigned k = 0; k < n_vars; k++) {
		if (vars[k].bytes) continue;
		emit_at(vars[k].chars_at);
		const char *name = syms[vars[k].sym].name + 1;
		put(name, strlen(name) + 1);
	}
}

const struct piece cvar_chars = { "C string constants' characters", IN_CSTRING, place_chars,
                                  emit_chars };

// ---- __DATA: the variables, and the strings they point at ----

static uint64_t place_vars(uint64_t at) {
	for (unsigned k = 0; k < n_vars; k++) {
		struct sym *s = &syms[vars[k].sym];
		if (vars[k].bytes) {
			s->addr = reserve(&at, 8, vars[k].bytes);
			continue;
		}
		s->addr = reserve(&at, 8, 8);
		vars[k].string_at = reserve(&at, 8, 32);
		bind_reserve(3, strlen(CFSTRING_CLASS) + 1);
	}
	return at;
}

static void emit_vars(void) {
	static const uint64_t zero[8];
	for (unsigned k = 0; k < n_vars; k++) {
		const struct cvar *v = &vars[k];
		const struct sym *s = &syms[v->sym];
		emit_at(s->addr);
		if (v->bytes) {
			for (uint32_t n = 0; n < v->bytes; n += sizeof zero)
				put(zero, v->bytes - n < sizeof zero ? v->bytes - n : sizeof zero);
			continue;
		}
		put(zero, 8);
		add_bind(s->addr, BIND_IMAGE_RELATIVE, (uint32_t)v->string_at);
		emit_at(v->string_at);
		uint64_t string[4] = { 0, CFSTRING_ASCII, 0, strlen(s->name) - 1 };
		put(string, sizeof string);
		add_bind(v->string_at, BIND_DLSYM, bind_str(CFSTRING_CLASS));
		add_bind(v->string_at + 16, BIND_IMAGE_RELATIVE, (uint32_t)v->chars_at);
	}
}

const struct piece cvar_records = { "C variables", IN_DATA, place_vars, emit_vars };

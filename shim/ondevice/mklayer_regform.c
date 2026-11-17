// The register forms of retain and release the iOS 16 runtimes added: swift_retain_x19 retains the
// object in x19, so a caller built for 16 or later leaves its argument where it is instead of moving
// it into x0 first. 15.0's libswiftCore and libobjc have none of them, and an app built for 18
// imports dozens, every one strongly -- Goodnotes 46 of the Swift forms and 41 of the Objective-C
// ones -- so answered with a stub, its first retain returns without retaining.
//
// Each is its base function with the argument taken from the register its name gives, and nothing
// else: read off 16.5's and 17.0's caches, every one moves the register into x0 and runs the base's
// own body, whose slow paths are ordinary C functions entered with nothing saved (the record is in
// docs/ondevice-records.md, "The runtime the app calls is a release newer than 15.0's"). So for
// each one the app imports and this OS lacks, the layer writes `mov x0, xN` and a branch to the
// base, which every supported OS has, through a slot bound to it by name. Where the OS has the form
// it is not in the gap, and the app gets the OS's own.
//
//   register-form   "target" the base function, "register" the one its argument arrives in
#include "mklayer.h"
#include "mklayer_arm64.h"

#include <stdlib.h>
#include <string.h>

// The base functions that have register forms. Each has a form for x1-x15 and x19-x28; the
// Objective-C pair has one for x0 as well, which is the base function under another name.
static const struct { const char *name; int has_x0; } BASES[] = {
	{ "swift_retain", 0 },
	{ "swift_release", 0 },
	{ "swift_bridgeObjectRetain", 0 },
	{ "swift_bridgeObjectRelease", 0 },
	{ "objc_retain", 1 },
	{ "objc_release", 1 },
};
enum { N_BASES = sizeof BASES / sizeof *BASES };

struct regform {
	unsigned sym;
	unsigned base;              // an index into BASES
	unsigned reg;
};
static struct regform *forms;
static unsigned n_forms;
// One slot per base function some form reaches, or 0, placed in the order the forms first reach
// them.
static uint64_t base_slot[N_BASES];
static unsigned slot_order[N_BASES], n_slots;

// Whether `name` is a register form, and if so of which base and register.
static int parse(const char *name, unsigned *base, unsigned *reg) {
	if (name[0] != '_') return 0;
	for (unsigned b = 0; b < N_BASES; b++) {
		size_t n = strlen(BASES[b].name);
		if (strncmp(name + 1, BASES[b].name, n) || strncmp(name + 1 + n, "_x", 2)) continue;
		const char *digits = name + 1 + n + 2;
		if (digits[0] < '0' || digits[0] > '9' || (digits[0] == '0' && digits[1])) return 0;
		char *end;
		unsigned long r = strtoul(digits, &end, 10);
		if (*end || (r == 0 && !BASES[b].has_x0) || (r > 15 && r < 19) || r > 28) return 0;
		*base = b;
		*reg = (unsigned)r;
		return 1;
	}
	return 0;
}

// ---- the plan ----

void regform_plan(void) {
	for (unsigned i = 0; i < nsyms; i++) {
		unsigned base, reg;
		if (syms[i].kind != K_CODE || !parse(syms[i].name, &base, &reg)) continue;
		struct regform *grown = realloc(forms, (n_forms + 1) * sizeof *forms);
		if (!grown) return;                               // the rest stay stubs, and say so
		forms = grown;
		forms[n_forms] = (struct regform){ i, base, reg };
		syms[i].kind = K_REGFORM;
		syms[i].entry = n_forms++;
	}
}

// ---- the kind ----

static const char *regform_outcome(const struct sym *s, const char **hazard) {
	(void)s;
	*hazard = NULL;
	return "register-form";
}

static void regform_report(FILE *f, const struct sym *s) {
	const struct regform *rf = &forms[s->entry];
	fputs(", \"target\": ", f);
	put_json_string(f, BASES[rf->base].name);
	fprintf(f, ", \"register\": %u", rf->reg);
}

// Its name is its stub's, which it falls back on while its slot is empty.
const struct kind kind_regform = { "register form", EXPORT_ADDR, IN_TEXT, always_names_itself, 0,
                                   regform_outcome, regform_report };

// ---- __TEXT: the forms ----

// The stub, then the form: three words and five.
#define STUB_WORDS 3
#define FORM_WORDS 5

static uint64_t place_code(uint64_t at) {
	for (unsigned k = 0; k < n_forms; k++) {
		struct sym *s = &syms[forms[k].sym];
		s->tramp_addr = reserve(&at, 4, 4 * (STUB_WORDS + FORM_WORDS));
		s->addr = s->tramp_addr + 4 * STUB_WORDS;
	}
	return at;
}

// The base out of its slot, falling back on the stub while that is empty; the argument into x0; on
// to the base, which returns to the caller. x16 is the only other register written, and the base's
// convention lets a caller keep nothing in it.
static void emit_code(void) {
	for (unsigned k = 0; k < n_forms; k++) {
		const struct sym *s = &syms[forms[k].sym];
		uint64_t slot = base_slot[forms[k].base];
		emit_at(s->tramp_addr);
		int64_t stub = (int64_t)s->tramp_addr, pc = (int64_t)s->addr;
		uint32_t ins[STUB_WORDS + FORM_WORDS] = {
		    adrp(0, stub, (int64_t)s->name_at),
		    add_imm(0, 0, (unsigned)(s->name_at & 0xfff)),
		    b_to(stub + 8, (int64_t)stub_ret_tail),
		    adrp(16, pc, (int64_t)slot),
		    ldr_x(16, 16, (unsigned)(slot & 0xfff)),
		    0xb4000000u | (((uint32_t)((stub - (pc + 8)) >> 2) & 0x7ffff) << 5) | 16u,  // cbz x16
		    mov_x(0, forms[k].reg),
		    br_x(16) };
		put(ins, sizeof ins);
	}
}

const struct piece regform_code = { "register forms", IN_TEXT, place_code, emit_code };

// ---- __DATA: the base functions' slots ----

static uint64_t place_slots(uint64_t at) {
	for (unsigned k = 0; k < n_forms; k++) {
		unsigned b = forms[k].base;
		if (base_slot[b]) continue;
		base_slot[b] = reserve(&at, 8, 8);
		slot_order[n_slots++] = b;
		bind_reserve(1, strlen(BASES[b].name) + 1);
	}
	return at;
}

static void emit_slots(void) {
	for (unsigned i = 0; i < n_slots; i++) {
		unsigned b = slot_order[i];
		emit_at(base_slot[b]);
		uint64_t zero = 0;
		put(&zero, 8);
		add_bind(base_slot[b], BIND_DLSYM, bind_str(BASES[b].name));
	}
}

const struct piece regform_slots = { "register forms' base functions", IN_DATA, place_slots,
                                     emit_slots };

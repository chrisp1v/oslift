// Missing functions that throw. A stub for one hands back "no error" -- swiftc's caller zeroes x21
// before the call and tests it after, and a stub leaves it zero -- so the caller goes on to read a
// result nobody wrote: a String's two words out of whatever x0 and x1 held, a struct out of a
// buffer through x8 left as it was. And an async one, whose result the stubs cannot give either,
// aborts. A function the SDK declares `throws` has an answer that is a value of its declared type
// whatever its result: an error. So the layer throws one, and the app's own catch runs.
//
// Measured with swiftc -emit-ir and -S against the 27.0 SDK at a 17.0 target (the record is in
// docs/ondevice-records.md):
//
//   sync    the caller sets x21 to zero, calls, and branches on x21; a non-zero x21 is the error,
//           owned, which the catch reads with swift_getErrorValue and releases with
//           swift_errorRelease. Nothing else is read: not x0, not the buffer in x8.
//   async   the callee resumes its caller through the second word of the context in x22, leaving
//           x22 as it came; the resume function reads the error out of x20, zero for none, before
//           anything else. The Tu record is the same as any stub's: its entry and 256.
//   typed   throws(E) hands back E's value itself -- a one-word E in x0, x21 only a flag -- so what
//           is thrown has to be laid out as E: refused. 17.0's demangler cannot read the mangling
//           at all.
//   rethrows  a call whose closure does not throw tests nothing after it: the mangling does not
//           say rethrows, so a function with a throwing function among its parameters is left
//           alone.
//
// The error is a CancellationError, which every supported OS can make from the same five names
// (tools/oscheck.py): its metadata accessor and conformance to Error in libswift_Concurrency, and
// swift_getWitnessTable and swift_allocError in libswiftCore -- the table is not exported on any of
// them, so it is asked for as swiftc's own lazy accessor asks -- and its initialiser, which writes
// nothing, since the type has no storage. Of the errors every OS has, it is the one that says
// least: the operation did not happen.
//
// A class's initialiser that throws frees the partly made self it was handed in x20 -- a
// subclass's init calling super.init -- and this one leaves it: a leak of the one object rather
// than a caller going on with it. An allocating initialiser is handed none.
//
// Each throwing stub is the plain three instructions -- its name into x0 and a branch -- to one of
// two shared tails, which report the name through oslift_missing as the plain tail does and then
// build and throw the error. While any of the five slots is empty -- no pack to fill them, or an OS
// without the names -- the tail falls back on the plain tail, or for an async entry the aborting
// one, so the stub is what it was before this unit.
//
//   default:error   a stub that reports itself and throws a CancellationError; an async one
//                   resumes its caller with it
//
// An orphaned Tu record -- an async dispatch thunk the app calls only through its record, as the
// Claude app's AlarmKit and WidgetKit thunks -- whose function throws has its abort stub branch to
// the async tail too (mklayer_stubs.c's emit_orphans), and says so in the report.
#include "mklayer.h"
#include "mklayer_arm64.h"

#include <stdlib.h>
#include <string.h>

uint64_t throw_async_tail;
static uint64_t sync_tail, slots_at;

// What the tails call through, in the order of their slots.
static const char *const SLOTS[] = {
	"$sScEMa",                  // CancellationError's metadata accessor
	"$sScEs5ErrorsMc",          // its conformance to Error
	"swift_getWitnessTable",
	"swift_allocError",
	"$sS2cEycfC",               // CancellationError.init()
};
enum { N_SLOTS = sizeof SLOTS / sizeof *SLOTS };

// ---- reading the declaration ----

// The function's own arrow in a demangled text: the first " -> " outside brackets, the '>' of an
// arrow not being one. NULL for a text with none.
static const char *own_arrow(const char *d) {
	int depth = 0;
	for (const char *p = d; *p; p++) {
		if (*p == '(' || *p == '[' || *p == '<') depth++;
		else if (*p == ')' || *p == ']' || (*p == '>' && (p == d || p[-1] != '-'))) depth--;
		else if (!depth && !strncmp(p, " -> ", 4)) return p;
	}
	return NULL;
}

// Where the bracket that closes at `close` opens, or NULL.
static const char *opening(const char *d, const char *close) {
	int depth = 0;
	for (const char *p = close; p >= d; p--) {
		if (*p == ')' || *p == ']' || (*p == '>' && (p == d || p[-1] != '-'))) depth++;
		else if ((*p == '(' || *p == '[' || *p == '<') && --depth == 0) return p;
	}
	return NULL;
}

enum throws { NOT_THROWING, THROWS, ASYNC_THROWS, REFUSED };

// Whether a demangled function -- or "async function pointer to" one -- throws, and if it throws
// whether an error can be thrown from here; *why says why not.
static enum throws throws_of(const char *d, const char **why) {
	const char *arrow = own_arrow(d);
	if (!arrow) return NOT_THROWING;
	size_t n = (size_t)(arrow - d);
	static const char sync[] = ") throws", async[] = ") async throws";
	int is_async = n >= sizeof async - 1 && !strncmp(arrow - (sizeof async - 1), async,
	                                                 sizeof async - 1);
	int is_sync = !is_async && n >= sizeof sync - 1 && !strncmp(arrow - (sizeof sync - 1), sync,
	                                                            sizeof sync - 1);
	if (!is_async && !is_sync) {
		// throws(E): the error's own bracket closes before the arrow, "throws" before it opens.
		const char *open = n && arrow[-1] == ')' ? opening(d, arrow - 1) : NULL;
		if (open && open - d >= 6 && !strncmp(open - 6, "throws", 6)) {
			*why = "typed throws, whose error is laid out as its type";
			return REFUSED;
		}
		return NOT_THROWING;
	}
	const char *close = arrow - (is_async ? sizeof async : sizeof sync) + 1;
	const char *open = opening(d, close);
	// "M.T.p.getter : (A) async throws -> B" is a getter returning a function that throws.
	if (!open || (open - d >= 3 && !strncmp(open - 3, " : ", 3))) return NOT_THROWING;
	for (const char *p = open; p < close; p++)
		if (!strncmp(p, "throws", 6)) {
			*why = "a throwing function among its parameters, so it may rethrow, and a caller "
			       "whose closure does not throw tests no error";
			return REFUSED;
		}
	return is_async ? ASYNC_THROWS : THROWS;
}

// ---- the plan ----

// After the typed defaults and the opaque results: a stub whose function throws, sync or async,
// throws instead, a typed one too. An error is the answer the function declares for not being able
// to do what it is asked, which on this OS it cannot, and the app's catch is written for it; a made-up
// value says it succeeded -- SpeechAnalyzer.analyzeSequence(from:) nil, an async throwing class
// initialiser a fresh empty instance -- and the app goes on with it.
void throw_plan(void) {
	for (unsigned i = 0; i < nsyms; i++) {
		struct sym *s = &syms[i];
		int orphan = s->kind == K_TU && s->orphan;
		if (!orphan && (s->kind != K_CODE || s->ret == RET_NONE || s->ret == RET_METADATA))
			continue;
		char *d = demangle_sym(s->name);
		const char *why = NULL;
		enum throws t = d ? throws_of(d, &why) : NOT_THROWING;
		free(d);
		if (t == ASYNC_THROWS && !orphan && !s->async_entry)
			why = "async, with no async function pointer in the gap to say its context's size";
		else if (t == THROWS && (orphan || s->async_entry))
			why = "an async function pointer to a function that is not async";
		if (t == NOT_THROWING) continue;
		if (t == REFUSED || why) {
			stats.n_throw_refused++;
			fprintf(stderr, "   no error thrown from %s\n      %s\n", s->name, why);
			continue;
		}
		if (orphan) {
			s->throws = 1;
			stats.n_throw_orphans++;
			continue;
		}
		if (typed_ret(s->ret)) {
			stats.n_typed--;
			stats.n_async_typed -= (unsigned)s->async_entry;
			stats.n_built -= s->ret == RET_BUILT;
			stats.n_throw_over_typed++;
		}
		s->kind = K_THROW;
		stats.n_throw++;
		stats.n_throw_async += s->async_entry;
	}
	// A record paired with a throwing entry leads to it, and the report says so.
	for (unsigned i = 0; i < nsyms; i++)
		if (syms[i].kind == K_TU && !syms[i].orphan && syms[syms[i].entry].kind == K_THROW)
			syms[i].throws = 1;
}

// ---- the kind ----

static const char *throw_outcome(const struct sym *s, const char **hazard) {
	(void)s;
	*hazard = NULL;
	return "default:error";
}

const struct kind kind_throw = { "throwing stub", EXPORT_ADDR, IN_TEXT, always_names_itself, 0,
                                 throw_outcome, NULL };

// ---- __TEXT: the stubs and the two tails ----

#define STUB_WORDS 3
#define TAIL_WORDS 46
// Where a tail's fallback starts: x19 and the name back, and on to the tail the stub would have had.
#define TAIL_FALLBACK 43

static int any_throws(int async) {
	for (unsigned i = 0; i < nsyms; i++)
		if ((syms[i].kind == K_THROW && syms[i].async_entry == async) ||
		    (async && syms[i].kind == K_TU && syms[i].orphan && syms[i].throws))
			return 1;
	return 0;
}

static uint64_t place_code(uint64_t at) {
	sync_tail = throw_async_tail = 0;
	for (unsigned i = 0; i < nsyms; i++)
		if (syms[i].kind == K_THROW) syms[i].addr = reserve(&at, 4, 4 * STUB_WORDS);
	if (any_throws(0)) sync_tail = reserve(&at, 4, 4 * TAIL_WORDS);
	if (any_throws(1)) throw_async_tail = reserve(&at, 4, 4 * TAIL_WORDS);
	return at;
}

// The tail a stub branched to with its name in x0. In a frame of its own, x19 kept in it: the five
// slots, any of them empty and the stub is the one it would have been; then oslift_missing with
// the name, as the plain tail reports, and the error -- the metadata, the table for it, the box,
// the value initialised in place -- in x21 for a sync caller, or x20 and the caller resumed for an
// async one. x0 is zero either way, which is all a caller that does not test the error reads.
static void tail(uint64_t pc, int async, uint32_t *out) {
	const uint32_t x0_zero = 0xd2800000u, x2_zero = 0xd2800002u, x3_zero = 0xd2800003u;
	uint64_t reporter = stub_reporter_slots;
	unsigned F = TAIL_FALLBACK;
	uint32_t ins[] = {
	    0xa9bd7bfdu,                                  // stp x29, x30, [sp, #-48]!
	    0x910003fdu,                                  // mov x29, sp
	    stp_x(19, 0, 31, 16),                         // x19 and the name
	    adrp(19, (int64_t)pc + 12, (int64_t)slots_at),
	    add_imm(19, 19, (unsigned)(slots_at & 0xfff)),
	    ldp_x(9, 10, 19, 0),                          // the accessor, the conformance
	    ldp_x(11, 12, 19, 16),                        // swift_getWitnessTable, swift_allocError
	    ldr_x(13, 19, 32),                            // the initialiser
	    cbz_x(9, 8, (int)F),
	    cbz_x(10, 9, (int)F),
	    cbz_x(11, 10, (int)F),
	    cbz_x(12, 11, (int)F),
	    cbz_x(13, 12, (int)F),
	    adrp(16, (int64_t)pc + 52, (int64_t)reporter),
	    ldr_x(16, 16, (unsigned)(reporter & 0xfff)),
	    cbz_x(16, 15, 17),
	    blr_x(16),                                    // oslift_missing(name)
	    x0_zero,                                      // a complete metadata request
	    ldr_x(16, 19, 0),
	    blr_x(16),                                    // CancellationError's metadata
	    str_x(0, 31, 32),
	    mov_x(1, 0),
	    ldr_x(0, 19, 8),
	    x2_zero,
	    ldr_x(16, 19, 16),
	    blr_x(16),                                    // swift_getWitnessTable(Mc, metadata, nil)
	    mov_x(1, 0),
	    ldr_x(0, 31, 32),
	    x2_zero,                                      // no value to copy in
	    x3_zero,
	    ldr_x(16, 19, 24),
	    blr_x(16),                                    // swift_allocError: the box, its value
	    str_x(0, 31, 40),
	    mov_x(8, 1),
	    ldr_x(16, 19, 32),
	    blr_x(16),                                    // CancellationError() into the value
	    ldr_x(0, 31, 40),
	    mov_x(async ? 20 : 21, 0),                    // the error, owned: the catch releases it
	    x0_zero,
	    ldr_x(19, 31, 16),
	    0xa8c37bfdu,                                  // ldp x29, x30, [sp], #48
	    async ? ldr_x(16, 22, 8) : 0xd65f03c0u,       // the caller's resume function, or ret
	    async ? br_x(16) : 0xd503201fu,               // nop, never reached
	    ldp_x(19, 0, 31, 16),                         // the fallback: x19, and the name in x0
	    0xa8c37bfdu,                                  // ldp x29, x30, [sp], #48
	    b_to((int64_t)pc + 4 * (TAIL_FALLBACK + 2),
	         (int64_t)(async ? stub_abort_tail : stub_ret_tail)) };
	_Static_assert(sizeof ins == 4 * TAIL_WORDS && TAIL_FALLBACK + 3 == TAIL_WORDS,
	               "the tail's layout");
	memcpy(out, ins, sizeof ins);
}

static void emit_code(void) {
	for (unsigned i = 0; i < nsyms; i++) {
		const struct sym *s = &syms[i];
		if (s->kind != K_THROW) continue;
		emit_at(s->addr);
		int64_t pc = (int64_t)s->addr;
		uint32_t ins[STUB_WORDS] = {
		    adrp(0, pc, (int64_t)s->name_at),
		    add_imm(0, 0, (unsigned)(s->name_at & 0xfff)),
		    b_to(pc + 8, (int64_t)(s->async_entry ? throw_async_tail : sync_tail)) };
		put(ins, sizeof ins);
	}
	uint32_t ins[TAIL_WORDS];
	if (sync_tail) {
		emit_at(sync_tail);
		tail(sync_tail, 0, ins);
		put(ins, sizeof ins);
	}
	if (throw_async_tail) {
		emit_at(throw_async_tail);
		tail(throw_async_tail, 1, ins);
		put(ins, sizeof ins);
	}
}

const struct piece throw_code = { "throwing stubs", IN_TEXT, place_code, emit_code };

// ---- __DATA: what the tails call through ----

static uint64_t place_slots(uint64_t at) {
	slots_at = 0;
	if (!any_throws(0) && !any_throws(1)) return at;
	slots_at = reserve(&at, 8, 8 * N_SLOTS);
	size_t strs = 0;
	for (unsigned k = 0; k < N_SLOTS; k++) strs += strlen(SLOTS[k]) + 1;
	bind_reserve(N_SLOTS, strs);
	return at;
}

static void emit_slots(void) {
	if (!slots_at) return;
	emit_at(slots_at);
	uint64_t zero[N_SLOTS] = {0};
	put(zero, sizeof zero);
	for (unsigned k = 0; k < N_SLOTS; k++)
		add_bind(slots_at + 8 * k, BIND_DLSYM, bind_str(SLOTS[k]));
}

const struct piece throw_slots = { "throwing stubs' error slots", IN_DATA, place_slots,
                                   emit_slots };

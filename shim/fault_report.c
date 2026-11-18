// Reports a fatal fault from inside the process, because ReportCrash stops writing .ips files for
// an app that crashes often enough. Enabled by OSLIFT_FAULT_REPORT.
//
// Addresses go out first, formatted by hand and written with one write(2) so that the report
// survives a fault taken while a lock is held; naming the images needs dladdr and comes after.
#include <dlfcn.h>
#include <mach-o/loader.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <sys/ucontext.h>
#include <unistd.h>

#include "oslift_shim.h"

#define MAX_FRAMES 32
#define REPORT_BUFFER 8192

// Words of stack to print, from sp up. Each frame spilled the callee-saved registers it was
// handed, so the arguments of the frames above are in this window; nothing can go back for them
// after the fault.
#define STACK_WORDS 512
#define WORDS_PER_LINE 4
// How far from sp a word is still taken to be a pointer into the stack itself rather than a value
// worth naming.
#define STACK_NEIGHBOURHOOD (1 << 20)

// The widest a stacked return address can be once its pointer signature is stripped; how much
// narrower it actually is, is not assumed -- see strip_signature.
#define VA_MASK 0x000000FFFFFFFFFFULL
#define VA_NARROWEST 32

// A frame pointer outside this distance from the previous one is not a frame.
#define MAX_FRAME_SPAN (1 << 20)

typedef struct {
	char *at;
	char *end;
} Out;

static void put(Out *o, const char *s) {
	while (*s && o->at < o->end) {
		*o->at++ = *s++;
	}
}

static void put_hex(Out *o, uint64_t v) {
	char digits[17];
	int n = 0;
	put(o, "0x");
	if (!v) {
		put(o, "0");
		return;
	}
	while (v && n < 16) {
		digits[n++] = "0123456789abcdef"[v & 0xF];
		v >>= 4;
	}
	while (n-- > 0 && o->at < o->end) {
		*o->at++ = digits[n];
	}
}

static void put_dec(Out *o, uint64_t v) {
	char digits[21];
	int n = 0;
	if (!v) {
		put(o, "0");
		return;
	}
	while (v && n < 20) {
		digits[n++] = (char)('0' + (v % 10));
		v /= 10;
	}
	while (n-- > 0 && o->at < o->end) {
		*o->at++ = digits[n];
	}
}

static void flush(Out *o, char *base) {
	ssize_t len = o->at - base;
	if (len > 0) {
		(void)write(STDERR_FILENO, base, (size_t)len);
	}
	o->at = base;
}

// The address inside a signed return address. How many bits the signature leaves is a property of
// the address space this OS configured, and masking one bit too few leaves half the backtrace
// pointing at nothing, so the width is not assumed: bits are cleared one at a time and the first
// address that is actually mapped is the one.
static uint64_t strip_signature(uint64_t v) {
	for (int bits = 40; bits >= VA_NARROWEST; bits--) {
		uint64_t candidate = v & ((1ULL << bits) - 1);
		if (oslift_address_is_readable(candidate)) {
			return candidate;
		}
	}
	return v & VA_MASK;
}

// arm64 keeps [fp] = caller's fp and [fp+8] = return address, so the chain is the backtrace, and it
// reaches the faulting frame an unwinder started inside a signal handler would miss.
static int walk_frames(uint64_t pc, uint64_t lr, uint64_t fp, uint64_t *out, int max) {
	int n = 0;
	if (pc) {
		out[n++] = pc;
	}
	if (lr && n < max) {
		out[n++] = strip_signature(lr);
	}
	uint64_t cur = fp;
	while (cur && n < max) {
		if (cur & 7) {
			break;
		}
		uint64_t next = ((const uint64_t *)cur)[0];
		uint64_t ret = ((const uint64_t *)cur)[1];
		if (ret) {
			out[n++] = strip_signature(ret);
		}
		if (next <= cur || next - cur > MAX_FRAME_SPAN) {
			break;
		}
		cur = next;
	}
	return n;
}

// A branch to zero is an import that bound to nothing, and the only clue to which one is the
// return address. The path back is the same in every binary the linker produces:
//
//   bl   stub            at lr-4, a direct branch whose displacement gives the stub
//   b    island          the stub, one branch, when the island is out of range of the call
//   adrp x16, page       the island
//   ldr  x16, [x16, off]
//   br   x16
//
// so the got slot is page+off, which a fixup listing names the bound symbol for.
#define BL_MASK 0xFC000000U
#define BL 0x94000000U
#define B_MASK 0xFC000000U
#define B 0x14000000U
#define ADRP_MASK 0x9F000000U
#define ADRP 0x90000000U
#define LDR_UIMM_MASK 0xFFC00000U
#define LDR_UIMM 0xF9400000U

static const int oslift_handled[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGTRAP, SIGABRT};

// Every signal this installed a handler for, not just the one being raised: a handler left
// installed for the others would catch the death of a process that has said all it has to say.
static void restore_defaults(void) {
	struct sigaction act;
	memset(&act, 0, sizeof(act));
	act.sa_handler = SIG_DFL;
	for (size_t i = 0; i < sizeof(oslift_handled) / sizeof(oslift_handled[0]); i++) {
		sigaction(oslift_handled[i], &act, NULL);
	}
}

static uint64_t text_vmaddr(const struct mach_header_64 *mh) {
	const uint8_t *cmd = (const uint8_t *)mh + sizeof(*mh);
	for (uint32_t i = 0; i < mh->ncmds; i++) {
		const struct load_command *lc = (const struct load_command *)cmd;
		if (lc->cmd == LC_SEGMENT_64) {
			const struct segment_command_64 *sc = (const struct segment_command_64 *)lc;
			if (strcmp(sc->segname, "__TEXT") == 0) {
				return sc->vmaddr;
			}
		}
		cmd += lc->cmdsize;
	}
	return 0;
}

static int64_t branch_target(uint64_t pc, uint32_t w) {
	int32_t imm = (int32_t)(w & 0x03FFFFFF);
	if (imm & (1 << 25)) {
		imm -= 1 << 26;
	}
	return (int64_t)pc + imm * 4;
}

static void report_null_call(Out *o, char *buf, uint64_t lr) {
	if (!lr) {
		return;
	}
	const uint32_t *call = (const uint32_t *)(uintptr_t)(lr - 4);
	if ((*call & BL_MASK) != BL) {
		return;
	}
	uint64_t at = (uint64_t)branch_target(lr - 4, *call);
	// A stub may branch once more to reach its island; follow at most one hop.
	const uint32_t *code = (const uint32_t *)(uintptr_t)at;
	if ((*code & B_MASK) == B) {
		at = (uint64_t)branch_target(at, *code);
		code = (const uint32_t *)(uintptr_t)at;
	}
	if ((code[0] & ADRP_MASK) != ADRP || (code[1] & LDR_UIMM_MASK) != LDR_UIMM) {
		return;
	}
	int32_t imm = (int32_t)((((code[0] >> 5) & 0x7FFFF) << 2) | ((code[0] >> 29) & 3));
	if (imm & (1 << 20)) {
		imm -= 1 << 21;
	}
	uint64_t page = (at & ~0xFFFULL) + (int64_t)imm * 0x1000;
	uint64_t slot = page + ((code[1] >> 10) & 0xFFF) * 8;
	put(o, "[oslift]   called through the slot at ");
	put_hex(o, slot);
	Dl_info di;
	if (dladdr((const void *)(uintptr_t)slot, &di) && di.dli_fname) {
		const char *slash = strrchr(di.dli_fname, '/');
		put(o, " in ");
		put(o, slash ? slash + 1 : di.dli_fname);
		// A fixup listing is in link-time addresses, so the runtime one is translated back
		// through the image's own __TEXT and the grep matches the listing as printed.
		put(o, "\n[oslift]   name it with: dyld_info -arch arm64 -fixups <binary> | grep ");
		put_hex(o, text_vmaddr((const struct mach_header_64 *)di.dli_fbase) + slot -
		               (uint64_t)(uintptr_t)di.dli_fbase);
	}
	put(o, "\n");
	flush(o, buf);
}

// A report that has not finished in this long ends the process with the signal it was reporting.
// Naming an address can take a lock the faulting thread already holds (swift_getTypeName under
// OSLIFT_FAULT_TYPENAMES did, in a fault inside the Swift runtime), and then the crash became a
// frozen app with nothing in the log past the registers.
#define REPORT_SECONDS 2

static volatile sig_atomic_t reported_signal;

static void report_deadline(int alarm_signal) {
	(void)alarm_signal;
	static const char said[] = "[oslift]   (report stopped: it did not finish in time)\n";
	write(STDERR_FILENO, said, sizeof(said) - 1);
	restore_defaults();
	sigset_t pending;
	sigemptyset(&pending);
	sigaddset(&pending, reported_signal);
	pthread_sigmask(SIG_UNBLOCK, &pending, NULL);
	raise(reported_signal);
	_exit(128 + reported_signal);
}

static void oslift_fault(int sig, siginfo_t *info, void *context) {
	// A second fatal signal while the first is being reported goes straight through: describing a
	// register asks what is at an address that was only a register a moment ago, a runtime handed
	// a word that is not what it looked like traps, and reporting that trap re-enters here and
	// spins until the watchdog kills the process with no report written at all.
	static volatile sig_atomic_t reporting;
	if (reporting) {
		restore_defaults();
		raise(sig);
		return;
	}
	reporting = 1;
	reported_signal = sig;
	struct sigaction deadline;
	memset(&deadline, 0, sizeof(deadline));
	deadline.sa_handler = report_deadline;
	sigaction(SIGALRM, &deadline, NULL);
	alarm(REPORT_SECONDS);

	char buf[REPORT_BUFFER];
	Out o = {buf, buf + sizeof(buf)};
	uint64_t frames[MAX_FRAMES];
	int count = 0;
	uint64_t faulted_at = 0, returns_to = 0, stack_pointer = 0;
	uint64_t registers[29] = {0};
	int describe_registers = 0;

	put(&o, "\n[oslift] fatal signal ");
	put_dec(&o, (uint64_t)sig);
	put(&o, " code ");
	put_dec(&o, (uint64_t)(info ? info->si_code : 0));
	put(&o, " at ");
	put_hex(&o, (uint64_t)(uintptr_t)(info ? info->si_addr : NULL));
	put(&o, "\n");

	const ucontext_t *uc = (const ucontext_t *)context;
	if (uc && uc->uc_mcontext) {
		// On a pointer-authenticating slice these registers are stored signed and are only
		// readable through the accessors, which work on both slices.
		const _STRUCT_ARM_THREAD_STATE64 *ss = &uc->uc_mcontext->__ss;
		uint64_t pc = (uint64_t)arm_thread_state64_get_pc(*ss);
		uint64_t lr = (uint64_t)arm_thread_state64_get_lr(*ss);
		uint64_t sp = (uint64_t)arm_thread_state64_get_sp(*ss);
		uint64_t fp = (uint64_t)arm_thread_state64_get_fp(*ss);
		faulted_at = pc;
		returns_to = lr & VA_MASK;
		stack_pointer = sp;
		for (int i = 0; i < 29; i++) {
			registers[i] = ss->__x[i];
		}
		describe_registers = 1;
		put(&o, "[oslift]   pc ");
		put_hex(&o, pc);
		put(&o, " lr ");
		put_hex(&o, lr & VA_MASK);
		put(&o, " sp ");
		put_hex(&o, sp);
		put(&o, " fp ");
		put_hex(&o, fp);
		put(&o, "\n");
		for (int i = 0; i < 29; i++) {
			if (i % 6 == 0) {
				put(&o, "[oslift]  ");
			}
			put(&o, " x");
			put_dec(&o, (uint64_t)i);
			put(&o, "=");
			put_hex(&o, ss->__x[i]);
			if (i % 6 == 5 || i == 28) {
				put(&o, "\n");
			}
		}
		count = walk_frames(pc, lr, fp, frames, MAX_FRAMES);
	}

	put(&o, "[oslift]   frames:");
	for (int i = 0; i < count; i++) {
		put(&o, " ");
		put_hex(&o, frames[i]);
	}
	put(&o, "\n");
	// The instructions leading to the fault, as words: for a trap (brk) in code with no symbols they
	// are what says which check failed -- a switch with no case for the value, a force unwrap, an
	// overflow. Read with the shim's probing reader, so an unreadable pc reports nothing.
	if (faulted_at) {
		// OSLIFT_FAULT_CODE_WORDS widens the window, for a trap whose branch is further back.
		static long words = -1;
		if (words < 0) {
			const char *w = getenv("OSLIFT_FAULT_CODE_WORDS");
			words = w ? strtol(w, NULL, 10) : 12;
			if (words < 2 || words > 512) {
				words = 12;
			}
		}
		uint64_t start = (faulted_at & VA_MASK) - (uint64_t)words * 4;
		put(&o, "[oslift]   code before pc:");
		for (uint64_t at = start; at <= (faulted_at & VA_MASK) + 4; at += 8) {
			uint64_t pair;
			if (!oslift_read_word(at, &pair)) {
				break;
			}
			put(&o, at == (faulted_at & VA_MASK) || at + 4 == (faulted_at & VA_MASK) ? " |" : " ");
			put_hex(&o, pair & 0xffffffffu);
			put(&o, " ");
			put_hex(&o, pair >> 32);
		}
		put(&o, "\n");
	}
	// Everything above is lock-free, so it is out before anything that could block.
	flush(&o, buf);

	if (!faulted_at) {
		report_null_call(&o, buf, returns_to);
	}

	// What the registers are, rather than what they hold: for a null dispatched through with
	// address diversity, the register the signature was blended with is reported as the slot.
	if (describe_registers) {
		for (int i = 0; i < 29; i++) {
			if (!registers[i] || registers[i] < 0x1000) {
				continue;
			}
			char what[512];
			oslift_describe_address_in_fault(registers[i], what, sizeof(what));
			if (!what[0] || strcmp(what, "not readable") == 0) {
				continue;
			}
			put(&o, "[oslift]   x");
			put_dec(&o, (uint64_t)i);
			put(&o, " is ");
			put(&o, what);
			put(&o, "\n");
			flush(&o, buf);
		}
	}

	// OSLIFT_FAULT_DUMP_REG=n: the memory around xn, a word at a time, each one that points somewhere
	// described -- for a value that was bad before it was used, the neighbours say what holds it.
	// OSLIFT_FAULT_DUMP_WORDS (default 64) words, half of them before the register's address.
	if (describe_registers && getenv("OSLIFT_FAULT_DUMP_REG")) {
		long reg = strtol(getenv("OSLIFT_FAULT_DUMP_REG"), NULL, 10);
		const char *w = getenv("OSLIFT_FAULT_DUMP_WORDS");
		long words = w ? strtol(w, NULL, 10) : 64;
		if (words < 2 || words > 1024) {
			words = 64;
		}
		if (reg >= 0 && reg < 29) {
			uint64_t start = (registers[reg] & ~7ULL) - (uint64_t)(words / 2) * 8;
			for (long i = 0; i < words; i++) {
				uint64_t at = start + (uint64_t)i * 8, word = 0;
				if (!oslift_read_word(at, &word)) {
					continue;
				}
				put(&o, "[oslift]   dump x");
				put_dec(&o, (uint64_t)reg);
				put(&o, (long)(at - (registers[reg] & ~7ULL)) < 0 ? " -" : " +");
				int64_t delta = (int64_t)(at - (registers[reg] & ~7ULL));
				put_hex(&o, (uint64_t)(delta < 0 ? -delta : delta));
				put(&o, " ");
				put_hex(&o, word);
				char what[512] = "";
				if (word > 0x100000000ULL && (word & VA_MASK) < 0x300000000ULL) {
					oslift_describe_address_in_fault(word & 0x7FFFFFFFFFULL, what, sizeof(what));
				}
				if (what[0] && strcmp(what, "not readable") != 0) {
					put(&o, "  ");
					put(&o, what);
				}
				put(&o, "\n");
				flush(&o, buf);
			}
		}
	}

	// Which image each frame is in, described as the registers are: an image and an offset, with no
	// runtime asked for a name. tools/symbolicate.py names the offsets afterwards.
	for (int i = 0; i < count; i++) {
		char what[512];
		oslift_describe_address_in_fault(frames[i], what, sizeof(what));
		put(&o, "[oslift]   ");
		put_dec(&o, (uint64_t)i);
		put(&o, " ");
		put_hex(&o, frames[i]);
		put(&o, "  ");
		put(&o, what[0] ? what : "in no image");
		put(&o, "\n");
		flush(&o, buf);
	}

	if (stack_pointer) {
		put(&o, "[oslift]   stack at ");
		put_hex(&o, stack_pointer);
		put(&o, ":\n");
		for (int i = 0; i < STACK_WORDS; i++) {
			uint64_t word = 0;
			if (i % WORDS_PER_LINE == 0) {
				put(&o, "[oslift]     +");
				put_hex(&o, (uint64_t)(i * 8));
				put(&o, " ");
			}
			if (!oslift_read_word(stack_pointer + (uint64_t)i * 8, &word)) {
				put(&o, " unreadable");
				break;
			}
			put(&o, " ");
			put_hex(&o, word);
			if (i % WORDS_PER_LINE == WORDS_PER_LINE - 1) {
				put(&o, "\n");
				flush(&o, buf);
			}
		}
		put(&o, "\n");
		flush(&o, buf);

		// And what the words that are not stack addresses are, which saves counting spilled
		// registers against a disassembly.
		for (int i = 0; i < STACK_WORDS; i++) {
			uint64_t word = 0;
			if (!oslift_read_word(stack_pointer + (uint64_t)i * 8, &word) || !word) {
				continue;
			}
			// A stack address says only that one frame points into another, which the dump above
			// already shows.
			uint64_t from_sp = word > stack_pointer ? word - stack_pointer : stack_pointer - word;
			if (from_sp < STACK_NEIGHBOURHOOD) {
				continue;
			}
			char what[512];
			oslift_describe_address_in_fault(word & VA_MASK, what, sizeof(what));
			if (!what[0] || strcmp(what, "not readable") == 0) {
				continue;
			}
			put(&o, "[oslift]     +");
			put_hex(&o, (uint64_t)(i * 8));
			put(&o, " ");
			put_hex(&o, word);
			put(&o, "  ");
			put(&o, what);
			put(&o, "\n");
			flush(&o, buf);
		}
	}

	restore_defaults();
	raise(sig);
}

__attribute__((constructor)) static void oslift_install_fault_handler(void) {
	if (!getenv("OSLIFT_FAULT_REPORT")) {
		return;
	}
	struct sigaction act;
	memset(&act, 0, sizeof(act));
	act.sa_sigaction = oslift_fault;
	act.sa_flags = SA_SIGINFO | SA_ONSTACK;
	sigemptyset(&act.sa_mask);
	for (size_t i = 0; i < sizeof(oslift_handled) / sizeof(oslift_handled[0]); i++) {
		sigaction(oslift_handled[i], &act, NULL);
	}
}

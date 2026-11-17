// What a protocol witness is actually handed, when Swift calls one through a table built here.
//
//   tryconvention
//
// tryruntimeconf proves a conformance descriptor can be assembled on the device against the OS's
// own protocol, and that the runtime fills the requirements it was not given from the protocol's
// defaults. What it does not prove is that a witness written by hand can be *called*. A protocol
// witness is @convention(witness_method), which passes Self's metadata and the witness table
// alongside the declared arguments, and Swift has no way to spell that convention -- so whether a
// plain function can be installed directly, or needs a register-shuffling trampoline of the kind
// thunkgen.py records for the async forwards, decides whether the whole route is usable.
//
// This answers it by measurement. A conformance for Swift.Int to Swift.Equatable is built here --
// Equatable because it has exactly one requirement and no default, so the table is entirely ours
// -- its witness is a C function taking more arguments than the requirement declares, and a Swift
// generic function compiled alongside calls == through that table. What arrives in each register
// is then printed, and checked against the values Swift was given.
#include <dlfcn.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ucontext.h>
#include <unistd.h>

#define TYPE_KIND_SHIFT 3
#define TYPE_KIND_INDIRECT 1u
#define HAS_RESILIENT_WITNESSES (1u << 16)
#define HAS_GENERIC_WITNESS_TABLE (1u << 17)
#define FIRST_REQUIREMENT 1

typedef struct {
	int32_t protocol;
	int32_t type_ref;
	int32_t witness_table;
	uint32_t flags;
} Conformance;

// Compiled from eqshim.swift: a generic `a == b`, so the call reaches the witness through the
// table rather than through a specialisation. A thin generic function takes its arguments, then
// each generic parameter's metadata, then a witness table per conformance requirement.
extern _Bool oslift_generic_eq(const void *a, const void *b, const void *t_metadata,
                               const void *t_equatable);

static int put_rel(int32_t *field, const void *target, int indirect) {
	intptr_t delta = (intptr_t)target - (intptr_t)field;
	if (delta < INT32_MIN + 8 || delta > INT32_MAX - 8) {
		return 0;
	}
	*field = (int32_t)delta | (indirect ? 1 : 0);
	return 1;
}

// Declared with six arguments although `==` has three, so whatever the caller leaves in x0..x5 is
// readable. Nothing here relies on the extra ones being meaningful; they are being measured.
static const void *seen[6];
static int seen_count;
static _Bool witness_eq(const void *a, const void *b, const void *c, const void *d, const void *e,
                        const void *f) {
	seen[0] = a;
	seen[1] = b;
	seen[2] = c;
	seen[3] = d;
	seen[4] = e;
	seen[5] = f;
	seen_count++;
	// Deliberately the opposite of what the values say, so a true answer cannot come from
	// anywhere else: 7 == 7 is true, and this returns false.
	return 0;
}

static _Alignas(8) uint8_t block[1024];

static void on_fault(int sig, siginfo_t *info, void *uap) {
	const ucontext_t *uc = uap;
	char buf[192];
	int n = snprintf(buf, sizeof buf, "\nFAULT signal %d reading %p at pc %#llx\n", sig,
	                 info->si_addr, (unsigned long long)uc->uc_mcontext->__ss.__pc);
	write(STDOUT_FILENO, buf, n > 0 ? (size_t)n : 0);
	_exit(3);
}

int main(void) {
	setvbuf(stdout, NULL, _IONBF, 0);
	struct sigaction sa = {0};
	sa.sa_sigaction = on_fault;
	sa.sa_flags = SA_SIGINFO;
	sigaction(SIGSEGV, &sa, NULL);
	sigaction(SIGBUS, &sa, NULL);

	const int32_t *proto = dlsym(RTLD_DEFAULT, "$sSQMp");
	const void *type_desc = dlsym(RTLD_DEFAULT, "$sSiMn");
	void *int_meta = dlsym(RTLD_DEFAULT, "$sSiMa");
	const void *(*get)(const void *, const void *, const void *const *) =
	    (const void *(*)(const void *, const void *,
	                     const void *const *))dlsym(RTLD_DEFAULT, "swift_getWitnessTable");
	if (!proto || !type_desc || !int_meta || !get) {
		printf("missing: protocol %p type %p metadata %p getWitnessTable %p\n",
		       (const void *)proto, type_desc, int_meta, (void *)get);
		return 1;
	}

	int nreq = proto[4];
	const int32_t *reqs = proto + 6 + proto[3] * 3;
	printf("Swift.Equatable: %d requirement(s)\n", nreq);
	if (nreq != 1) {
		printf("expected exactly one requirement to witness\n");
		return 1;
	}

	Conformance *c = (Conformance *)block;
	size_t at = sizeof(Conformance);
	uint32_t *nwitness = (uint32_t *)(block + at);
	at += sizeof(uint32_t);
	int32_t *witness = (int32_t *)(block + at);
	at += 8;
	uint8_t *gwt = block + at;
	at += 16;
	at = (at + 7) & ~(size_t)7;
	const void **protocol_slot = (const void **)(block + at);
	const void **type_slot = protocol_slot + 1;
	const void **req_slot = type_slot + 1;
	at += 3 * sizeof(void *);
	at = (at + 7) & ~(size_t)7;
	uint8_t *private_data = block + at;
	at += 16 * sizeof(void *);
	if (at > sizeof block) {
		printf("block too small\n");
		return 1;
	}

	*protocol_slot = proto;
	*type_slot = type_desc;
	*req_slot = reqs;
	// The protocol field's low bit marks indirection; the type reference's does not -- there the
	// flags' type kind is what makes the runtime dereference the slot.
	int ok = put_rel(&c->protocol, protocol_slot, 1);
	ok = ok && put_rel(&c->type_ref, type_slot, 0);
	c->witness_table = 0;
	c->flags = (TYPE_KIND_INDIRECT << TYPE_KIND_SHIFT) | HAS_RESILIENT_WITNESSES |
	           HAS_GENERIC_WITNESS_TABLE;
	*nwitness = 1;
	ok = ok && put_rel(&witness[0], req_slot, 1);
	ok = ok && put_rel(&witness[1], (const void *)witness_eq, 0);
	uint16_t size_words = 0, priv = 1;
	memcpy(gwt, &size_words, 2);
	memcpy(gwt + 2, &priv, 2);
	int32_t *gwt_rel = (int32_t *)(gwt + 4);
	gwt_rel[0] = 0;
	ok = ok && put_rel(&gwt_rel[1], private_data, 0);
	if (!ok) {
		printf("a field could not reach its target\n");
		return 1;
	}

	struct response { const void *metadata; long state; };
	struct response r = ((struct response (*)(long))int_meta)(0);
	const void *const *table = get(c, r.metadata, NULL);
	if (!table) {
		printf("NULL table\n");
		return 1;
	}
	printf("Int metadata %p, our table %p, witness slot %p (witness_eq is %p)\n", r.metadata,
	       (const void *)table, table[FIRST_REQUIREMENT], (void *)witness_eq);
	if (table[FIRST_REQUIREMENT] != (const void *)witness_eq) {
		printf("the table does not hold our witness\n");
		return 1;
	}

	// Swift calls ==; the witness records what it was handed. Both values are 7, so a correct
	// comparison would say true and the witness says false -- only the witness can produce false.
	long a = 7, b = 7;
	_Bool answer = oslift_generic_eq(&a, &b, r.metadata, table);
	printf("Swift's a == b answered %s after %d call(s) into the witness\n",
	       answer ? "true" : "false", seen_count);
	if (seen_count != 1) {
		printf("the witness was not the thing Swift called\n");
		return 1;
	}
	if (answer) {
		printf("Swift did not use the witness's answer\n");
		return 1;
	}

	const char *what[6];
	for (int i = 0; i < 6; i++) {
		what[i] = "unrecognised";
		if (seen[i] == &a) {
			what[i] = "&a, the left operand";
		} else if (seen[i] == &b) {
			what[i] = "&b, the right operand";
		} else if (seen[i] == r.metadata) {
			what[i] = "Swift.Int's metadata";
		} else if (seen[i] == (const void *)table) {
			what[i] = "our witness table";
		} else if (seen[i] == proto) {
			what[i] = "the protocol descriptor";
		} else if (!seen[i]) {
			what[i] = "zero";
		}
		printf("  argument %d = %-16p %s\n", i, seen[i], what[i]);
	}

	// What the route needs is that the declared arguments arrive in the declared registers, so a
	// function written by hand can read them without a trampoline. Anything the convention adds
	// after them is harmless to a witness that does not want it.
	int positional = seen[0] == &a && seen[1] == &b;
	printf("\n%s\n", positional
	                     ? "the declared arguments arrive first, so a plain function can witness"
	                     : "the declared arguments are NOT first; a witness needs a trampoline");
	return positional ? 0 : 1;
}

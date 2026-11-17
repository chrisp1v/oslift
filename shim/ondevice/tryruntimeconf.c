// Can a conformance descriptor be built at runtime, and does the runtime fill the witnesses it
// was not given from the protocol's own defaults?
//
//   tryruntimeconf
//
// This is the question the Charts conformances turn on. iOS 17.0's Charts.ChartContent has 5
// requirements; the SDK's has 8, the extra three being iOS 26 additions. A witness table laid out
// by the SDK's list misaligns against the OS's, so no compiled conformance can work -- measured,
// and the linker says the same thing a different way.
//
// Resilient witnesses are matched by requirement *address*, not by position, and tryconfdesc
// measured that the compiler leaves GenericWitnessTable's size word zero -- the runtime sizes the
// table from the protocol it finds on the device. So a descriptor assembled here, from the
// device's own protocol descriptor, is laid out by the device rather than by an SDK. What that
// leaves unproven is the fallback: if a requirement gets no witness, does the runtime use the
// default implementation recorded next to it, or leave a hole?
//
// So this builds a conformance for SwiftUI.View -- chosen because iOS 17.0 has it and three of its
// six requirements carry defaults -- deliberately supplying witnesses for only the three that have
// none, and checks the table against the defaults read out of the protocol. Nothing here is
// specific to Charts; if it passes, the mechanism is proven on this OS without a compiler.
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
#define FIRST_REQUIREMENT 1 /* slot 0 of a witness table is the conformance descriptor */
#define PRIVATE_WORDS 16    /* the runtime's generic cache area, as for generic metadata */

typedef struct {
	int32_t protocol;
	int32_t type_ref;
	int32_t witness_table;
	uint32_t flags;
} Conformance;

// A relative pointer is an offset from the field that holds it; an indirectable one spends its low
// bit saying the offset leads to a pointer rather than to the thing itself. Everything this builds
// points at the shared cache, three gigabytes from this image, so every such field has to be
// indirect through a slot in the block below -- the same reach limit opaquegen records.
static const void *rel(const int32_t *field, int indirectable) {
	if (!*field) {
		return NULL;
	}
	int32_t bit = indirectable ? (*field & 1) : 0;
	const void *at = (const uint8_t *)field + (*field - bit);
	return bit ? *(const void *const *)at : at;
}

static int put_rel(int32_t *field, const void *target, int indirect) {
	intptr_t delta = (intptr_t)target - (intptr_t)field;
	if (delta < INT32_MIN + 8 || delta > INT32_MAX - 8) {
		return 0;
	}
	*field = (int32_t)delta | (indirect ? 1 : 0);
	return 1;
}

// Stand-in witnesses. The table is not called through here -- this measures how it is built -- but
// they are distinct so each can be told apart in the result, and real addresses in this image so
// nothing in the table is a value the runtime could mistake for absent.
static void *witness_assoc_conformance(void) { return NULL; }
static void *witness_assoc_type(void) { return NULL; }
static void *witness_body(void) { return NULL; }

// An associated type witness is not a function: the slot holds the resolved metadata pointer when
// its low bit is clear, or a symbolic reference when set. The resolved form is what we want, and
// it cannot be written as a resilient witness -- that field is a *direct* relative pointer and the
// metadata is three gigabytes away in the shared cache. The generic witness table's instantiation
// function is the ABI's own answer: it runs after the table is built and can write any slot with
// an absolute value. These are the addresses it installs, and they are deliberately recognisable.
#define INSTALLED_0 ((void *)0x5AFE0000A55E7000ull)
#define INSTALLED_1 ((void *)0x5AFE0001A55E7000ull)
static int instantiator_ran;
static int instantiate_slots[2] = {-1, -1};
static void instantiate(void **table, const void *type, const void *const *args) {
	(void)type;
	(void)args;
	instantiator_ran++;
	if (instantiate_slots[0] >= 0) {
		table[instantiate_slots[0] + FIRST_REQUIREMENT] = INSTALLED_0;
	}
	if (instantiate_slots[1] >= 0) {
		table[instantiate_slots[1] + FIRST_REQUIREMENT] = INSTALLED_1;
	}
}

// In this image's own data, not the heap: every field in a descriptor is a 32-bit offset, and the
// heap sits far enough from the image's text that a witness could not be reached from it.
static _Alignas(8) uint8_t block[2048];

// A bad descriptor faults inside the runtime, and a command-line binary gets no crash report, so
// the fault is caught here instead: which address was read, and from where, is what says which
// field is wrong.
static void on_fault(int sig, siginfo_t *info, void *uap) {
	const ucontext_t *uc = uap;
	char buf[256];
	int n = snprintf(buf, sizeof buf,
	                 "\nFAULT signal %d reading %p at pc %#llx (lr %#llx)\n"
	                 "  x0 %#llx x1 %#llx x2 %#llx\n",
	                 sig, info->si_addr, (unsigned long long)uc->uc_mcontext->__ss.__pc,
	                 (unsigned long long)uc->uc_mcontext->__ss.__lr,
	                 (unsigned long long)uc->uc_mcontext->__ss.__x[0],
	                 (unsigned long long)uc->uc_mcontext->__ss.__x[1],
	                 (unsigned long long)uc->uc_mcontext->__ss.__x[2]);
	write(STDOUT_FILENO, buf, n > 0 ? (size_t)n : 0);
	Dl_info di;
	if (dladdr((void *)(uintptr_t)uc->uc_mcontext->__ss.__pc, &di)) {
		n = snprintf(buf, sizeof buf, "  pc is in %s +%#lx\n", di.dli_fname,
		             (unsigned long)((uintptr_t)uc->uc_mcontext->__ss.__pc -
		                             (uintptr_t)di.dli_fbase));
		write(STDOUT_FILENO, buf, n > 0 ? (size_t)n : 0);
	}
	_exit(3);
}

int main(int argc, char **argv) {
	setvbuf(stdout, NULL, _IONBF, 0);
	struct sigaction sa = {0};
	sa.sa_sigaction = on_fault;
	sa.sa_flags = SA_SIGINFO;
	sigaction(SIGSEGV, &sa, NULL);
	sigaction(SIGBUS, &sa, NULL);
	sigaction(SIGTRAP, &sa, NULL);
	sigaction(SIGILL, &sa, NULL);
	// --all witnesses every requirement, including the ones the OS has a default for. It is the
	// control: if --all works and the default mode does not, the layout here is right and the
	// runtime does not complete a partial list.
	int all = argc > 1 && !strcmp(argv[1], "--all");
	// --generic conforms a generic instantiation, Array<Int>, while declaring no conditional
	// requirements. All three Charts conformances are conditional and two are parameter packs,
	// which would be the hardest part of the descriptor to synthesise -- but the app reads the
	// descriptor out of its __got and calls swift_getWitnessTable itself rather than asking the
	// runtime whether the type conforms, so the conditional list may never be consulted. This
	// says whether it has to be built at all.
	int generic = argc > 1 && !strcmp(argv[1], "--generic");
	// --instantiate leaves two requirements that have no default unwitnessed and fills them from
	// the instantiation function instead, with absolute pointers no relative field could reach.
	// That is how an associated type and an associated conformance witness get their resolved
	// values without emitting a symbolic reference.
	int instantiated = argc > 1 && !strcmp(argv[1], "--instantiate");
	dlopen("/System/Library/Frameworks/SwiftUI.framework/SwiftUI", RTLD_NOW | RTLD_GLOBAL);
	dlopen("/usr/lib/swift/libswiftCore.dylib", RTLD_NOW | RTLD_GLOBAL);

	const int32_t *proto = dlsym(RTLD_DEFAULT, "$s7SwiftUI4ViewMp");
	const void *type_desc = dlsym(RTLD_DEFAULT, generic ? "$sSaMn" : "$sSiMn");
	void *(*int_meta)(long) = dlsym(RTLD_DEFAULT, "$sSiMa");
	void *array_meta = dlsym(RTLD_DEFAULT, "$sSaMa");
	if (generic && !array_meta) {
		printf("no Array metadata accessor\n");
		return 1;
	}
	const void *(*get)(const void *, const void *, const void *const *) =
	    (const void *(*)(const void *, const void *,
	                     const void *const *))dlsym(RTLD_DEFAULT, "swift_getWitnessTable");
	if (!proto || !type_desc || !int_meta || !get) {
		printf("missing: protocol %p type %p metadata %p swift_getWitnessTable %p\n",
		       (const void *)proto, type_desc, (void *)int_meta, (void *)get);
		return 1;
	}

	int nreq = proto[4];
	const int32_t *reqs = proto + 6 + proto[3] * 3;
	printf("SwiftUI.View on this OS: %d requirements at %p\n", nreq, (const void *)reqs);
	if (nreq < 1 || nreq > 64) {
		printf("implausible requirement count, refusing to build on it\n");
		return 1;
	}

	// Which requirements have to be witnessed, and which the OS can answer itself. This is read
	// from the device, so the split is whatever this OS says it is.
	int needs[64], nneeds = 0;
	const void *defaults[64];
	int filled = 0;
	for (int i = 0; i < nreq; i++) {
		int32_t d = reqs[i * 2 + 1];
		defaults[i] = d ? (const uint8_t *)&reqs[i * 2 + 1] + d : NULL;
		if (instantiated && !defaults[i] && filled < 2) {
			instantiate_slots[filled++] = i;
		} else if (all || !defaults[i]) {
			needs[nneeds++] = i;
		}
	}
	printf("  %d have a default; witnessing %d of %d:", nreq - (all ? nreq : nneeds), nneeds,
	       nreq);
	for (int i = 0; i < nneeds; i++) {
		printf(" %d", needs[i]);
	}
	printf("\n");
	void *(*cycle[3])(void) = {witness_assoc_conformance, witness_assoc_type, witness_body};
	void *(*supplied[64])(void);
	for (int i = 0; i < nneeds; i++) {
		supplied[i] = cycle[i % 3];
	}

	// Layout: the descriptor, the resilient witness list, the generic witness table, then the
	// pointer slots every indirect field needs and the runtime's private area. One block, so
	// every offset between the parts stays inside a 32-bit field.
	Conformance *c = (Conformance *)block;
	size_t at = sizeof(Conformance);
	uint32_t *nwitness = (uint32_t *)(block + at);
	at += sizeof(uint32_t);
	int32_t *witness = (int32_t *)(block + at);
	at += (size_t)nneeds * 8;
	uint8_t *gwt = block + at;
	at += 16;
	at = (at + 7) & ~(size_t)7;
	const void **protocol_slot = (const void **)(block + at);
	const void **type_slot = protocol_slot + 1;
	const void **req_slot = type_slot + 1;
	at += (size_t)(2 + nneeds) * sizeof(void *);
	at = (at + 7) & ~(size_t)7;
	uint8_t *private_data = block + at;
	at += PRIVATE_WORDS * sizeof(void *);
	if (at > sizeof block) {
		printf("block too small: %zu bytes needed\n", at);
		return 1;
	}

	*protocol_slot = proto;
	*type_slot = type_desc;
	// The protocol field is a RelativeIndirectablePointer, so its low bit is what says the offset
	// leads to a pointer. The type reference is not: an indirect one is a plain offset to a
	// pointer slot and the flags' type kind is what makes the runtime dereference it. Setting the
	// low bit there shifts the load one byte and the runtime reads a pointer made of two halves.
	int ok = put_rel(&c->protocol, protocol_slot, 1);
	ok = ok && put_rel(&c->type_ref, type_slot, 0);
	c->witness_table = 0; // A resilient conformance has no pattern; the list below is the table.
	c->flags = (TYPE_KIND_INDIRECT << TYPE_KIND_SHIFT) | HAS_RESILIENT_WITNESSES |
	           HAS_GENERIC_WITNESS_TABLE;

	*nwitness = (uint32_t)nneeds;
	for (int i = 0; i < nneeds && ok; i++) {
		req_slot[i] = &reqs[needs[i] * 2];
		ok = put_rel(&witness[i * 2], &req_slot[i], 1);
		ok = ok && put_rel(&witness[i * 2 + 1], (const void *)supplied[i], 0);
	}

	// Size word left zero and instantiation required, which is what tryconfdesc measured the
	// compiler emitting: the runtime takes the table's size from the protocol on this device.
	uint16_t size_words = 0, priv = (0 << 1) | 1;
	memcpy(gwt, &size_words, 2);
	memcpy(gwt + 2, &priv, 2);
	int32_t *gwt_rel = (int32_t *)(gwt + 4);
	gwt_rel[0] = 0; // no instantiation function unless one is being tested
	if (instantiated) {
		ok = ok && put_rel(&gwt_rel[0], (const void *)instantiate, 0);
	}
	ok = ok && put_rel(&gwt_rel[1], private_data, 0);
	if (!ok) {
		printf("a field could not reach its target from the block\n");
		return 1;
	}

	// Read the descriptor back through its own relative pointers before handing it over, so an
	// encoding mistake is told apart from the runtime rejecting a well-formed descriptor.
	// Read back the way the runtime does, not the way it was written: the first version of this
	// masked the type reference's low bit off and so agreed with a descriptor the runtime
	// rejected.
	const void *const *type_at = rel(&c->type_ref, 0);
	printf("readback: protocol %p%s type %p%s\n", rel(&c->protocol, 1),
	       rel(&c->protocol, 1) == proto ? "" : " MISMATCH", type_at ? *type_at : NULL,
	       type_at && *type_at == type_desc ? "" : " MISMATCH");
	for (int i = 0; i < nneeds; i++) {
		const void *req = rel(&witness[i * 2], 1);
		const void *fn = rel(&witness[i * 2 + 1], 0);
		printf("  witness[%d] requirement %p%s -> %p%s\n", i, req,
		       req == &reqs[needs[i] * 2] ? "" : " MISMATCH", fn,
		       fn == (const void *)supplied[i] ? "" : " MISMATCH");
	}

	struct response { const void *metadata; long state; };
	struct response r = ((struct response (*)(long))int_meta)(0);
	if (generic) {
		// Array's accessor takes the request and the element metadata; the conformance declares
		// no conditional requirements for the element.
		r = ((struct response (*)(long, const void *))array_meta)(0, r.metadata);
	}
	printf("built descriptor at %p, conforming %s metadata %p\n", (void *)c,
	       generic ? "Swift.Array<Int>" : "Swift.Int", r.metadata);

	const void *const *table = get(c, r.metadata, NULL);
	if (!table) {
		printf("NULL table -- the descriptor was rejected\n");
		return 1;
	}
	printf("witness table %p\n", table);

	int wrong = 0, from_default = 0, from_us = 0, from_instantiator = 0;
	for (int i = 0; i < nreq; i++) {
		const void *got = table[i + FIRST_REQUIREMENT];
		enum { FROM_DEFAULT, FROM_INSTANTIATOR, FROM_US } source = FROM_DEFAULT;
		const void *want = defaults[i];
		if (i == instantiate_slots[0] || i == instantiate_slots[1]) {
			source = FROM_INSTANTIATOR;
			want = i == instantiate_slots[0] ? INSTALLED_0 : INSTALLED_1;
		}
		for (int j = 0; j < nneeds; j++) {
			if (needs[j] == i) {
				source = FROM_US;
				want = (const void *)supplied[j];
			}
		}
		static const char *const said[] = {"the OS's default, filled in for us",
		                                   "the instantiation function's absolute pointer",
		                                   "ours, as given"};
		if (!got) {
			printf("  requirement %d -> %p  EMPTY -- nothing filled this slot\n", i, got);
			wrong++;
		} else if (got != want) {
			printf("  requirement %d -> %p  UNEXPECTED -- none of the three sources\n", i, got);
			wrong++;
		} else {
			printf("  requirement %d -> %p  %s\n", i, got, said[source]);
			from_us += source == FROM_US;
			from_instantiator += source == FROM_INSTANTIATOR;
			from_default += source == FROM_DEFAULT;
		}
	}

	printf("\n%d witnesses ours, %d from the OS's defaults, %d from the instantiation function "
	       "(which ran %d time(s)), %d wrong\n",
	       from_us, from_default, from_instantiator, instantiator_ran, wrong);
	if (instantiated && (from_instantiator != filled || !instantiator_ran)) {
		printf("the instantiation function did not fill the slots left for it\n");
		return 1;
	}
	if (wrong || from_us != nneeds) {
		printf("the runtime does NOT complete a partial resilient witness list on this OS\n");
		return 1;
	}
	printf("a conformance can be built here against the OS's own requirement list\n");
	return 0;
}

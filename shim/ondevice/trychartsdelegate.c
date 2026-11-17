// A conformance whose witnesses are the OS's own, borrowed from Charts.BuilderEmpty.
//
//   trychartsdelegate
//
// The three Charts conformances cannot be compiled -- ChartContent has 5 requirements on iOS 17.0
// and 8 in the iOS 27 SDK -- and the types they are for (LinePlot, BuilderTuple,
// FunctionLinePlotContent) do not exist on this OS at all. tryruntimeconf proved a descriptor can
// be built here against the OS's own protocol; this decides what to put in it.
//
// Writing witnesses by hand would mean implementing chart layout. Charts already has the answer:
// BuilderEmpty is its own "no content" type, it is zero-sized (measured: size 0, stride 1), and
// the OS ships complete witness tables for it for both ChartContent and AxisMark. Because it is
// zero-sized its witnesses read nothing from the value they are handed, and because both tables
// are laid out by the same protocol on the same device, slot i of ours means what slot i of its
// does. So the instantiation function can copy them across, and the conformance renders nothing
// rather than resolving to a null table and branching to a small address.
//
// What this checks is that every slot of the built table holds the OS's witness for that
// requirement, and that none is left empty.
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

static int put_rel(int32_t *field, const void *target, int indirect) {
	intptr_t delta = (intptr_t)target - (intptr_t)field;
	if (delta < INT32_MIN + 8 || delta > INT32_MAX - 8) {
		return 0;
	}
	*field = (int32_t)delta | (indirect ? 1 : 0);
	return 1;
}

// What the instantiation function copies from, and how many slots. Set before the table is asked
// for; the runtime calls the function once per conforming type.
static const void *const *borrow_from;
static int borrow_words;
static int instantiator_ran;
static void instantiate(void **table, const void *type, const void *const *args) {
	(void)type;
	(void)args;
	instantiator_ran++;
	for (int i = 0; i < borrow_words; i++) {
		table[i + FIRST_REQUIREMENT] = (void *)borrow_from[i + FIRST_REQUIREMENT];
	}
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
	dlopen("/System/Library/Frameworks/Charts.framework/Charts", RTLD_NOW | RTLD_GLOBAL);
	dlopen("/usr/lib/swift/libswiftCore.dylib", RTLD_NOW | RTLD_GLOBAL);

	const int32_t *proto = dlsym(RTLD_DEFAULT, "$s6Charts12ChartContentMp");
	const void *const *empty_table = dlsym(RTLD_DEFAULT, "$s6Charts12BuilderEmptyVAA12ChartContentAAWP");
	// Any generic type's descriptor stands in for LinePlot's here: what is being checked is how
	// the table is filled, not which type it is for. The shipping path uses the layer's own
	// LinePlot stand-in, which does not exist outside a lifted app.
	const void *type_desc = dlsym(RTLD_DEFAULT, "$sSaMn");
	void *int_meta = dlsym(RTLD_DEFAULT, "$sSiMa");
	void *array_meta = dlsym(RTLD_DEFAULT, "$sSaMa");
	const void *(*get)(const void *, const void *, const void *const *) =
	    (const void *(*)(const void *, const void *,
	                     const void *const *))dlsym(RTLD_DEFAULT, "swift_getWitnessTable");
	if (!proto || !empty_table || !type_desc || !int_meta || !array_meta || !get) {
		printf("missing: protocol %p BuilderEmpty's table %p type %p Int %p Array %p get %p\n",
		       (const void *)proto, (const void *)empty_table, type_desc, int_meta, array_meta,
		       (void *)get);
		return 1;
	}

	int nreq = proto[4];
	const int32_t *reqs = proto + 6 + proto[3] * 3;
	printf("Charts.ChartContent on this OS: %d requirements\n", nreq);
	printf("BuilderEmpty's table %p, its conformance descriptor %p\n", (const void *)empty_table,
	       empty_table[0]);
	for (int i = 0; i < nreq; i++) {
		int32_t d = reqs[i * 2 + 1];
		printf("  requirement %d: OS witness %p%s\n", i, empty_table[i + FIRST_REQUIREMENT],
		       d ? " (the protocol also has a default)" : "");
	}
	borrow_from = empty_table;
	borrow_words = nreq;

	Conformance *c = (Conformance *)block;
	size_t at = sizeof(Conformance);
	// A resilient witness count of zero: every slot comes from the instantiation function, so
	// there is nothing to supply here and nothing for the runtime to fill from a default.
	uint32_t *nwitness = (uint32_t *)(block + at);
	at += sizeof(uint32_t);
	uint8_t *gwt = block + at;
	at += 16;
	at = (at + 7) & ~(size_t)7;
	const void **protocol_slot = (const void **)(block + at);
	const void **type_slot = protocol_slot + 1;
	at += 2 * sizeof(void *);
	at = (at + 7) & ~(size_t)7;
	uint8_t *private_data = block + at;
	at += 16 * sizeof(void *);
	if (at > sizeof block) {
		printf("block too small\n");
		return 1;
	}

	*protocol_slot = proto;
	*type_slot = type_desc;
	int ok = put_rel(&c->protocol, protocol_slot, 1);
	ok = ok && put_rel(&c->type_ref, type_slot, 0);
	c->witness_table = 0;
	c->flags = (TYPE_KIND_INDIRECT << TYPE_KIND_SHIFT) | HAS_RESILIENT_WITNESSES |
	           HAS_GENERIC_WITNESS_TABLE;
	*nwitness = 0;
	uint16_t size_words = 0, priv = 1;
	memcpy(gwt, &size_words, 2);
	memcpy(gwt + 2, &priv, 2);
	int32_t *gwt_rel = (int32_t *)(gwt + 4);
	ok = ok && put_rel(&gwt_rel[0], (const void *)instantiate, 0);
	ok = ok && put_rel(&gwt_rel[1], private_data, 0);
	if (!ok) {
		printf("a field could not reach its target\n");
		return 1;
	}

	struct response { const void *metadata; long state; };
	struct response r = ((struct response (*)(long))int_meta)(0);
	r = ((struct response (*)(long, const void *))array_meta)(0, r.metadata);
	const void *const *table = get(c, r.metadata, NULL);
	if (!table) {
		printf("NULL table -- the descriptor was rejected\n");
		return 1;
	}
	printf("\nbuilt table %p (instantiation function ran %d time(s))\n", (const void *)table,
	       instantiator_ran);

	int wrong = 0, empty = 0;
	for (int i = 0; i < nreq; i++) {
		const void *got = table[i + FIRST_REQUIREMENT];
		const void *want = empty_table[i + FIRST_REQUIREMENT];
		if (!got) {
			printf("  requirement %d -> EMPTY\n", i);
			empty++;
		} else if (got != want) {
			printf("  requirement %d -> %p, not the OS's %p\n", i, got, want);
			wrong++;
		} else {
			printf("  requirement %d -> %p  the OS's own witness\n", i, got);
		}
	}
	// Slot 0 must name our conformance and not the one borrowed from, or the runtime would answer
	// questions about this type with BuilderEmpty's.
	int slot0 = table[0] == (const void *)c;
	printf("\nslot 0 is %p, %s\n", table[0],
	       slot0 ? "our descriptor, as it must be" : "NOT our descriptor");
	printf("%d of %d slots are the OS's own witness, %d empty, %d wrong\n", nreq - empty - wrong,
	       nreq, empty, wrong);
	if (empty || wrong || !slot0 || instantiator_ran != 1) {
		printf("the borrowed table did not come through intact\n");
		return 1;
	}
	printf("a conformance that renders nothing, out of the OS's own code\n");
	return 0;
}

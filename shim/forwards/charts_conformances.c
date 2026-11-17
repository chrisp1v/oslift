// FunctionLinePlotContent's ChartContent witness table, built here because the app imports the
// table itself and swiftc emits none for a conformance to a resilient protocol.
//
// OSLIFT_PROVIDES: _$s6Charts23FunctionLinePlotContentVAA05ChartE0AAWP
//
// The app's other Charts conformances -- LinePlot : ChartContent and BuilderTuple : ChartContent
// and : AxisMark -- are compiled, in line_plot.swift and builder_tuple.swift, with bodies that
// draw, although iOS 17.0's Charts.ChartContent has 5 requirements and the iOS 27 SDK's has 8: a
// resilient conformance does not lay its witnesses out by the SDK's list. Each one names its
// requirement descriptor, the runtime places it by finding that descriptor in the protocol on the
// device, and a requirement descriptor this OS lacks binds to null, which 17.0's instantiation
// skips. What the older SDK the pack links against lacks, such as _collectChartContent, is
// declared OSLIFT_UNDEFINED there; it is a missing symbol, not a different ABI.
//
// A zero record is not inert. The app loads this one out of its own __got and branches through its
// slots, so the table has to be real. It is laid out by the protocol descriptor found here, on the
// device, from witnesses this OS ships:
//
//   - Nothing in a resilient conformance records how many requirements the protocol has, so the
//     count is read from the protocol descriptor on the device. That is what makes this file
//     OS-independent instead of per-OS: generic C with no SDK and no swiftc. See
//     docs/charts-conformances.md and shim/ondevice/tryruntimeconf.c for the experiments.
//   - What goes in the slots is the OS's own code. Charts.BuilderEmpty is this OS's "no content"
//     type, it is zero-sized (measured: size 0, stride 1), and iOS 17.0 ships a complete
//     ChartContent witness table for it. Being zero-sized, its witnesses read nothing from the
//     value they are handed, and both tables are laid out by the same protocol on the same device,
//     so slot i of ours means what slot i of its does.
//
// Drawing nothing is right for this one. FunctionLinePlotContent is only ever LinePlot's type
// argument, the function lives in the LinePlot, and LinePlot's conformance does not read this
// table: the app passes it as the instantiation argument for a conditional requirement that
// LinePlot's compiled descriptor does not declare.
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define TYPE_KIND_SHIFT 3
#define TYPE_KIND_INDIRECT 1u
// Slot 0 of a witness table is the conformance descriptor; the witnesses follow.
#define FIRST_REQUIREMENT 1
// The runtime's instantiation cache, the same 16 words a generic metadata pattern reserves.
#define PRIVATE_WORDS 16
// A requirement count past this says the protocol descriptor was misread, so nothing is built.
#define MAX_REQUIREMENTS 64

typedef struct {
	int32_t protocol;
	int32_t type_ref;
	int32_t witness_table;
	uint32_t flags;
} Conformance;

// The descriptor, a zero resilient witness count, the generic witness table, then the pointer
// slots the indirect fields need and the runtime's private area, so every offset between the parts
// stays inside a 32-bit field.
struct block {
	Conformance conformance;
	uint32_t resilient_witnesses;
	uint8_t generic_witness_table[16];
	uint32_t pad;
	const void *protocol_slot;
	const void *type_slot;
	void *private_data[PRIVATE_WORDS];
};

// The app indexes this table and branches through a slot rather than asking the runtime to build
// one, so there is nothing to instantiate: the table is filled once here. Its own slot 0 has to be a
// conformance descriptor all the same, because that is where swift_getAssociatedTypeWitness reads
// the requirement base from.
//
// The table comes first in the struct so that the exported symbol's address is the table's, which
// is what the app's __got entry is bound to. In writable data because it is filled at run time, and
// left zeroed if anything below is missing. Explicitly initialised: a file-scope variable with no
// initialiser is a tentative definition and the linker makes it a *common* symbol, which it is free
// to coalesce with any other of that name.
struct table_block {
	void *table[1 + MAX_REQUIREMENTS];
	struct block descriptor;
};

_Alignas(8) struct table_block oslift_functionlineplot_chartcontent __asm__(
    "_$s6Charts23FunctionLinePlotContentVAA05ChartE0AAWP")
    __attribute__((visibility("default"))) = {{0}, {{0, 0, 0, 0}, 0, {0}, 0, 0, 0, {0}}};

// A relative pointer is an offset from the field that holds it. `indirect` sets the low bit, which
// a RelativeIndirectablePointer reads as "the offset leads to a pointer". A type reference is not
// one of those: an indirect one is a plain offset to a pointer slot and the flags' type kind is
// what makes the runtime dereference it, so setting the low bit there shifts the load a byte.
static int put_rel(int32_t *field, const void *target, int indirect) {
	intptr_t delta = (intptr_t)target - (intptr_t)field;
	if (delta < INT32_MIN + 8 || delta > INT32_MAX - 8) {
		return 0;
	}
	*field = (int32_t)delta | (indirect ? 1 : 0);
	return 1;
}

// Same borrowing as an instantiation function would do, but written out now, and with a
// descriptor in slot 0 that names our type rather than BuilderEmpty's -- otherwise an associated
// type lookup through this table would answer about BuilderEmpty.
static int build_table(void) {
	const char *what = "Charts.FunctionLinePlotContent : ChartContent";
	struct table_block *t = &oslift_functionlineplot_chartcontent;
	const int32_t *proto = dlsym(RTLD_DEFAULT, "$s6Charts12ChartContentMp");
	const void *type_desc = dlsym(RTLD_DEFAULT, "$s6Charts23FunctionLinePlotContentVMn");
	const void *const *borrowed = dlsym(RTLD_DEFAULT,
	                                    "$s6Charts12BuilderEmptyVAA12ChartContentAAWP");
	if (!proto || !type_desc || !borrowed) {
		fprintf(stderr, "[oslift] %s not built: protocol %s type %s witnesses %s\n", what,
		        proto ? "yes" : "MISSING", type_desc ? "yes" : "MISSING",
		        borrowed ? "yes" : "MISSING");
		return 0;
	}
	// A protocol descriptor's requirement count is its fifth word.
	int nreq = proto[4];
	if (nreq < 1 || nreq > MAX_REQUIREMENTS) {
		fprintf(stderr, "[oslift] %s not built: %d requirements is not a believable count\n",
		        what, nreq);
		return 0;
	}

	struct block *b = &t->descriptor;
	b->protocol_slot = proto;
	b->type_slot = type_desc;
	int ok = put_rel(&b->conformance.protocol, &b->protocol_slot, 1);
	ok = ok && put_rel(&b->conformance.type_ref, &b->type_slot, 0);
	// The pattern is the finished table, and no generic witness table means the runtime hands it
	// back unchanged if anything does ask for it by descriptor.
	ok = ok && put_rel(&b->conformance.witness_table, t->table, 0);
	b->conformance.flags = TYPE_KIND_INDIRECT << TYPE_KIND_SHIFT;
	if (!ok) {
		memset(t, 0, sizeof *t);
		fprintf(stderr, "[oslift] %s not built: a field could not reach its target\n", what);
		return 0;
	}

	t->table[0] = &b->conformance;
	for (int i = 0; i < nreq; i++) {
		t->table[i + FIRST_REQUIREMENT] = (void *)borrowed[i + FIRST_REQUIREMENT];
	}
	fprintf(stderr, "[oslift] built %s over %d requirements, witnessed by Charts.BuilderEmpty\n",
	        what, nreq);
	return 1;
}

// FunctionLinePlotContent's type descriptor is the pack's own now (line_plot.swift publishes it),
// so it resolves whatever order the layer and the pack load in.
__attribute__((constructor)) static void oslift_build_charts_conformances(void) {
	// Charts is linked by the app, so it is normally already up by the time an inserted library's
	// constructors run. If it is not, pulling it forward here is cheaper than retrying from an
	// image-added callback, where dlsym would re-enter dyld with its own lock held.
	if (!dlsym(RTLD_DEFAULT, "$s6Charts12BuilderEmptyVAA12ChartContentAAWP")) {
		dlopen("/System/Library/Frameworks/Charts.framework/Charts", RTLD_LAZY | RTLD_GLOBAL);
	}
	int built = build_table();
	fprintf(stderr, "[oslift] Charts conformances: %d of 1 built\n", built);
	fflush(stderr);
}

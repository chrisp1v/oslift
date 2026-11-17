// The Charts conformances as the app sees them, over the real pack and the generated layer.
//
//   trychartslive <layer.dylib> <pack.dylib>
//
// trychartsdelegate proved the mechanism against a borrowed type descriptor; this checks the
// conformances the pack actually publishes. Two shapes to check, because the app imports two:
//
//   - a witness table (FunctionLinePlotContent, charts_conformances.c), which the app indexes and
//     branches through, so its slots have to be filled already. Checked against Charts.BuilderEmpty's
//     own table for the same protocol, which is where its witnesses are borrowed from;
//   - a conformance descriptor (LinePlot, compiled in line_plot.swift), which the app hands to
//     swift_getWitnessTable, so the table has to come out of that call with every slot this OS's
//     protocol has filled from the pack.
//
// The layer is loaded first because that is the order a lifted app loads them in.
#include <dlfcn.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ucontext.h>
#include <unistd.h>

#define FIRST_REQUIREMENT 1

static void on_fault(int sig, siginfo_t *info, void *uap) {
	const ucontext_t *uc = uap;
	char buf[192];
	int n = snprintf(buf, sizeof buf, "\nFAULT signal %d reading %p at pc %#llx\n", sig,
	                 info->si_addr, (unsigned long long)uc->uc_mcontext->__ss.__pc);
	write(STDOUT_FILENO, buf, n > 0 ? (size_t)n : 0);
	_exit(3);
}

static const void *rel(const int32_t *field, int indirectable) {
	if (!*field) {
		return NULL;
	}
	int32_t bit = indirectable ? (*field & 1) : 0;
	const void *at = (const uint8_t *)field + (*field - bit);
	return bit ? *(const void *const *)at : at;
}

// Every slot a conformance answers for has to be the OS's own witness for that requirement, and
// none may be empty -- an empty one is what the app would branch through.
static int compare(const char *what, const void *const *got, const void *const *want, int nreq) {
	int bad = 0;
	for (int i = 0; i < nreq; i++) {
		const void *a = got[i + FIRST_REQUIREMENT], *b = want[i + FIRST_REQUIREMENT];
		if (!a) {
			printf("    requirement %d EMPTY\n", i);
			bad++;
		} else if (a != b) {
			printf("    requirement %d %p, not the OS's %p\n", i, a, b);
			bad++;
		}
	}
	printf("  %s: %d of %d slots are the OS's own witness\n", what, nreq - bad, nreq);
	return bad;
}

int main(int argc, char **argv) {
	setvbuf(stdout, NULL, _IONBF, 0);
	struct sigaction sa = {0};
	sa.sa_sigaction = on_fault;
	sa.sa_flags = SA_SIGINFO;
	sigaction(SIGSEGV, &sa, NULL);
	sigaction(SIGBUS, &sa, NULL);
	if (argc < 3) {
		fprintf(stderr, "usage: trychartslive <layer.dylib> <pack.dylib>\n");
		return 2;
	}
	if (!dlopen(argv[1], RTLD_NOW | RTLD_GLOBAL)) {
		printf("layer did not load: %s\n", dlerror());
		return 1;
	}
	if (!dlopen(argv[2], RTLD_NOW | RTLD_GLOBAL)) {
		printf("pack did not load: %s\n", dlerror());
		return 1;
	}
	dlopen("/System/Library/Frameworks/Charts.framework/Charts", RTLD_NOW | RTLD_GLOBAL);

	const int32_t *proto = dlsym(RTLD_DEFAULT, "$s6Charts12ChartContentMp");
	const void *const *empty = dlsym(RTLD_DEFAULT,
	                                 "$s6Charts12BuilderEmptyVAA12ChartContentAAWP");
	if (!proto || !empty) {
		printf("Charts is not giving up ChartContent: protocol %p BuilderEmpty's table %p\n",
		       (const void *)proto, (const void *)empty);
		return 1;
	}
	int nreq = proto[4];
	printf("Charts.ChartContent has %d requirements on this OS\n\n", nreq);
	int bad = 0;

	// The witness table the app reads directly.
	const void *const *wp = dlsym(RTLD_DEFAULT,
	                              "$s6Charts23FunctionLinePlotContentVAA05ChartE0AAWP");
	if (!wp) {
		printf("FunctionLinePlotContent's witness table is absent\n");
		return 1;
	}
	printf("FunctionLinePlotContent : ChartContent, read straight out of the table\n");
	const int32_t *desc = wp[0];
	const void *named = desc ? rel(&desc[0], 1) : NULL;
	printf("  slot 0 %p, its protocol %p %s\n", (const void *)desc, named,
	       named == (const void *)proto ? "-- ChartContent, as it must be"
	                                    : "-- NOT ChartContent");
	bad += named != (const void *)proto;
	bad += compare("FunctionLinePlotContent", wp, empty, nreq);

	// The descriptor the app instantiates from. LinePlot takes one generic argument, so its
	// metadata accessor is asked for one -- Swift.Int, since which argument it is does not change
	// how the table is built.
	const void *conf = dlsym(RTLD_DEFAULT, "$s6Charts8LinePlotVyxGAA12ChartContentA2aERzlMc");
	// A generic stand-in in the layer exports its descriptor and no metadata accessor -- the
	// runtime instantiates the metadata from the descriptor, which is why the layer emits none --
	// so the metadata is asked for the way the runtime would.
	const void *lineplot_desc = dlsym(RTLD_DEFAULT, "$s6Charts8LinePlotVMn");
	void *int_meta = dlsym(RTLD_DEFAULT, "$sSiMa");
	struct response { const void *metadata; long state; };
	struct response (*get_generic)(size_t, const void *const *, const void *) =
	    (struct response (*)(size_t, const void *const *,
	                         const void *))dlsym(RTLD_DEFAULT, "swift_getGenericMetadata");
	const void *(*get)(const void *, const void *, const void *const *) =
	    (const void *(*)(const void *, const void *,
	                     const void *const *))dlsym(RTLD_DEFAULT, "swift_getWitnessTable");
	printf("\nLinePlot : ChartContent, instantiated through swift_getWitnessTable\n");
	if (!conf || !lineplot_desc || !int_meta || !get || !get_generic) {
		printf("  missing: descriptor %p LinePlot's Mn %p Int's Ma %p get %p getGeneric %p\n",
		       conf, lineplot_desc, int_meta, (void *)get, (void *)get_generic);
		return 1;
	}
	struct response r = ((struct response (*)(long))int_meta)(0);
	const void *args[1] = {r.metadata};
	r = get_generic(0, args, lineplot_desc);
	printf("  LinePlot<Int> metadata %p state %ld\n", r.metadata, r.state);
	if (!r.metadata) {
		printf("  no metadata, so the conformance cannot be asked for\n");
		return 1;
	}
	const void *const *table = get(conf, r.metadata, NULL);
	printf("  witness table %p\n", (const void *)table);
	if (!table) {
		printf("  NULL -- the first protocol call through this would branch to a small address\n");
		return 1;
	}
	bad += table[0] != conf;
	printf("  slot 0 %p %s\n", table[0],
	       table[0] == conf ? "-- our descriptor, as it must be" : "-- NOT our descriptor");
	// Compiled in line_plot.swift, so the witnesses are the pack's own -- its body samples
	// the function -- rather than BuilderEmpty's. What has to hold is that every requirement this
	// OS's protocol has got one, and that they come from the pack: the three iOS 26 requirements
	// the descriptor also lists are not in this OS's protocol and must not have displaced any.
	Dl_info packinfo;
	const void *pack_base = dladdr(conf, &packinfo) ? packinfo.dli_fbase : NULL;
	int filled = 0, from_pack = 0;
	for (int i = 0; i < nreq; i++) {
		const void *w = table[i + FIRST_REQUIREMENT];
		Dl_info wi;
		if (!w) {
			printf("    requirement %d EMPTY\n", i);
			continue;
		}
		filled++;
		// An associated type's slot holds a tagged pointer to its mangled name until it is first
		// asked for; untagged, it is in the same image either way.
		const void *at = (const void *)((uintptr_t)w & ~(uintptr_t)1);
		if (pack_base && dladdr(at, &wi) && wi.dli_fbase == pack_base) {
			from_pack++;
		}
	}
	printf("  LinePlot<Int>: %d of %d slots filled, %d of them the pack's\n", filled, nreq,
	       from_pack);
	bad += filled != nreq;
	bad += from_pack != nreq;

	printf("\n%s\n", bad ? "the published conformances are not intact"
	                     : "FunctionLinePlotContent answers with the OS's witnesses, LinePlot with "
	                       "the pack's");
	return bad ? 1 : 0;
}

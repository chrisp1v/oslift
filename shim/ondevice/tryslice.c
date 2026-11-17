// Do DiscontiguousSlice's conformances instantiate, and is the slice really empty?
//
//   tryslice <layer.dylib> <pack.dylib>
//
// Swift.RangeSet and Swift.DiscontiguousSlice do not exist on iOS 17.0, and neither does the
// Collection subscript that makes a slice, so the app cannot build a non-empty one whatever is
// written for it. What it can be given is a *valid* Collection instead of a null witness table,
// and over storage that cannot be filled the only valid one is the empty collection.
//
// Unlike the Charts conformances these are compiled rather than built at run time: Collection has
// 24 requirements on iOS 17.0 and swiftc emits 24 resilient witnesses against the iOS 27 SDK, so
// the lists agree. What has to be checked is therefore not the layout but the publishing -- that
// the alias names a descriptor which instantiates against metadata built from the stand-in, with
// no slot left empty -- and that the result claims to be empty rather than claiming a count it
// cannot produce.
//
// The type carries `Base: Collection`, so instantiating its metadata needs both the argument and
// that argument's Collection witness table. Swift.Array<Int> supplies both.
#include <dlfcn.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ucontext.h>
#include <unistd.h>

#define FIRST_REQUIREMENT 1

struct response { const void *metadata; long state; };

static void on_fault(int sig, siginfo_t *info, void *uap) {
	const ucontext_t *uc = uap;
	char buf[192];
	int n = snprintf(buf, sizeof buf, "\nFAULT signal %d reading %p at pc %#llx\n", sig,
	                 info->si_addr, (unsigned long long)uc->uc_mcontext->__ss.__pc);
	write(STDOUT_FILENO, buf, n > 0 ? (size_t)n : 0);
	_exit(3);
}

// A nominal metadata pointer carries the value witness table one word behind it.
struct vwt {
	void *fn[8];
	uint64_t size;
	uint64_t stride;
	uint32_t flags;
	uint32_t extra_inhabitants;
};

static int check_table(const char *what, const int32_t *proto, const void *conf,
                       const void *metadata,
                       const void *(*get)(const void *, const void *, const void *const *)) {
	int nreq = proto[4];
	printf("%s\n  protocol has %d requirements on this OS\n", what, nreq);
	const void *const *table = get(conf, metadata, NULL);
	printf("  witness table %p\n", (const void *)table);
	if (!table) {
		printf("  NULL -- the first protocol call through this would branch to a small address\n");
		return 1;
	}
	int empty = 0;
	for (int i = 0; i < nreq; i++) {
		if (!table[i + FIRST_REQUIREMENT]) {
			printf("  requirement %d is EMPTY\n", i);
			empty++;
		}
	}
	printf("  slot 0 %p %s; %d of %d witnesses present\n", table[0],
	       table[0] == conf ? "-- our descriptor" : "-- NOT our descriptor", nreq - empty, nreq);
	return empty || table[0] != conf;
}

int main(int argc, char **argv) {
	setvbuf(stdout, NULL, _IONBF, 0);
	struct sigaction sa = {0};
	sa.sa_sigaction = on_fault;
	sa.sa_flags = SA_SIGINFO;
	sigaction(SIGSEGV, &sa, NULL);
	sigaction(SIGBUS, &sa, NULL);
	if (argc < 3) {
		fprintf(stderr, "usage: tryslice <layer.dylib> <pack.dylib>\n");
		return 2;
	}
	// The layer first, as a lifted app loads them.
	if (!dlopen(argv[1], RTLD_NOW | RTLD_GLOBAL)) {
		printf("layer did not load: %s\n", dlerror());
		return 1;
	}
	if (!dlopen(argv[2], RTLD_NOW | RTLD_GLOBAL)) {
		printf("pack did not load: %s\n", dlerror());
		return 1;
	}
	dlopen("/usr/lib/swift/libswiftCore.dylib", RTLD_NOW | RTLD_GLOBAL);

	const int32_t *collection = dlsym(RTLD_DEFAULT, "$sSlMp");
	const int32_t *equatable = dlsym(RTLD_DEFAULT, "$sSQMp");
	const void *slice_conf = dlsym(RTLD_DEFAULT, "$ss18DiscontiguousSliceVyxGSlsMc");
	const void *index_conf = dlsym(RTLD_DEFAULT, "$ss18DiscontiguousSliceV5IndexVyx_GSQsMc");
	const void *slice_desc = dlsym(RTLD_DEFAULT, "$ss18DiscontiguousSliceVMn");
	const void *index_desc = dlsym(RTLD_DEFAULT, "$ss18DiscontiguousSliceV5IndexVMn");
	void *int_meta = dlsym(RTLD_DEFAULT, "$sSiMa");
	void *array_meta = dlsym(RTLD_DEFAULT, "$sSaMa");
	struct response (*get_generic)(size_t, const void *const *, const void *) =
	    (struct response (*)(size_t, const void *const *,
	                         const void *))dlsym(RTLD_DEFAULT, "swift_getGenericMetadata");
	const void *(*conforms)(const void *, const void *) =
	    (const void *(*)(const void *, const void *))dlsym(RTLD_DEFAULT,
	                                                       "swift_conformsToProtocol");
	const void *(*get)(const void *, const void *, const void *const *) =
	    (const void *(*)(const void *, const void *,
	                     const void *const *))dlsym(RTLD_DEFAULT, "swift_getWitnessTable");
	if (!collection || !equatable || !slice_conf || !index_conf || !slice_desc || !index_desc ||
	    !int_meta || !array_meta || !get_generic || !conforms || !get) {
		printf("missing: Collection %p Equatable %p slice Mc %p index Mc %p slice Mn %p "
		       "index Mn %p Int %p Array %p getGeneric %p conforms %p get %p\n",
		       (const void *)collection, (const void *)equatable, slice_conf, index_conf,
		       slice_desc, index_desc, int_meta, array_meta, (void *)get_generic,
		       (void *)conforms, (void *)get);
		return 1;
	}

	// Swift.Array<Int>, and its own Collection conformance, which is the second generic argument
	// the stand-in's signature asks for.
	struct response r = ((struct response (*)(long))int_meta)(0);
	r = ((struct response (*)(long, const void *))array_meta)(0, r.metadata);
	const void *array_collection = conforms(r.metadata, collection);
	printf("Swift.Array<Int> metadata %p, its Collection table %p\n\n", r.metadata,
	       array_collection);
	if (!array_collection) {
		printf("this OS does not report Array as a Collection, so nothing below can be asked\n");
		return 1;
	}
	const void *args[2] = {r.metadata, array_collection};

	int bad = 0;
	struct response slice = get_generic(0, args, slice_desc);
	printf("DiscontiguousSlice<Array<Int>> metadata %p state %ld\n", slice.metadata, slice.state);
	if (!slice.metadata) {
		printf("no metadata for the slice\n");
		return 1;
	}
	bad += check_table("DiscontiguousSlice<Array<Int>> : Collection", collection, slice_conf,
	                   slice.metadata, get);

	struct response index = get_generic(0, args, index_desc);
	printf("\nDiscontiguousSlice<Array<Int>>.Index metadata %p state %ld\n", index.metadata,
	       index.state);
	if (!index.metadata) {
		printf("no metadata for the index\n");
		return 1;
	}
	bad += check_table("DiscontiguousSlice<Array<Int>>.Index : Equatable", equatable, index_conf,
	                   index.metadata, get);

	// The claim this conformance makes is that the slice is empty. A collection whose startIndex
	// and endIndex are the same value of a type with one value is empty by construction, so what
	// is worth checking is that the index really has one value -- if it had storage, two indices
	// could differ and `==` always answering true would be a lie rather than a consequence.
	const struct vwt *iv = ((const struct vwt *const *)index.metadata)[-1];
	printf("\nIndex size %llu stride %llu -- %s\n", (unsigned long long)iv->size,
	       (unsigned long long)iv->stride,
	       iv->size == 0 ? "one value, so == is always true by construction"
	                     : "it has storage, so == always answering true would be wrong");
	bad += iv->size != 0;

	printf("\n%s\n", bad ? "the slice conformances are not usable"
	                     : "both conformances instantiate, and the slice is empty by "
	                       "construction");
	return bad ? 1 : 0;
}

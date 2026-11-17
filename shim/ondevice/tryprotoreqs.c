// What requirements a protocol has *on this OS*, and which of them the OS can answer itself.
//
//   tryprotoreqs <protocol Mp symbol>...
//
// A witness table is laid out by the protocol's requirement list, and the pack is compiled
// against the newest SDK. If a protocol gained a requirement since the OS being targeted, a
// conformance compiled here has a witness for it and the OS's protocol does not expect one, so
// the slots misalign -- which is worse than a null table, because it calls the wrong function
// instead of failing. Charts.ChartContent is the clear case: 5 requirements on iOS 17.0 against
// 8 in the iOS 27 SDK, the extra three being iOS 26 additions, one of which (_collectChartContent)
// the linker refuses outright.
//
// The default-implementation column is what makes that survivable. A conformance built at runtime
// with resilient witnesses is matched against this list by requirement address, and anything left
// unwitnessed is filled from the default recorded here -- so only the requirements shown without
// one have to be supplied. tryruntimeconf proves that end of it; this says how much work it is
// for a given protocol.
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>

int main(int argc, char **argv) {
	setvbuf(stdout, NULL, _IONBF, 0);
	if (argc < 2) {
		fprintf(stderr, "usage: tryprotoreqs <Mp symbol>...\n");
		return 2;
	}
	dlopen("/System/Library/Frameworks/SwiftUI.framework/SwiftUI", RTLD_NOW | RTLD_GLOBAL);
	dlopen("/System/Library/Frameworks/Charts.framework/Charts", RTLD_NOW | RTLD_GLOBAL);
	dlopen("/usr/lib/swift/libswiftCore.dylib", RTLD_NOW | RTLD_GLOBAL);
	for (int i = 1; i < argc; i++) {
		const int32_t *p = dlsym(RTLD_DEFAULT, argv[i]);
		if (!p) {
			printf("  %-34s ABSENT on this OS\n", argv[i]);
			continue;
		}
		// +12 NumRequirementsInSignature, +16 NumRequirements.
		int nreq = p[4], nsig = p[3];
		printf("  %-34s requirements %d (in signature %d) flags 0x%08x\n", argv[i], nreq, nsig,
		       (unsigned)p[0]);
		// The requirement array follows the header (6 words) and the signature's requirements,
		// each of which is {Flags, Param, union} -- three words, not four. Each requirement is
		// {uint32 Flags, int32 DefaultImplementation}, and a non-zero default is what a resilient
		// witness can leave to the OS instead of supplying itself -- the whole question for a
		// conformance built at runtime against a protocol whose newer requirements we cannot
		// compile a witness for.
		static const char *const kinds[] = {"BaseProtocol", "Method", "Init", "Getter", "Setter",
		                                    "ReadCoroutine", "ModifyCoroutine", "AssocTypeAccess",
		                                    "AssocConformanceAccess"};
		const int32_t *req = p + 6 + nsig * 3;
		unsigned with_default = 0;
		for (int r = 0; r < nreq && r < 32; r++) {
			unsigned flags = (unsigned)req[r * 2];
			unsigned kind = flags & 0xf;
			int32_t def = req[r * 2 + 1];
			printf("      [%2d] %-22s %-8s default %s\n", r,
			       kind < sizeof kinds / sizeof *kinds ? kinds[kind] : "?",
			       flags & 0x10 ? "instance" : "static",
			       def ? "yes" : "NO -- a witness must be supplied");
			if (def) {
				with_default++;
			}
		}
		printf("      %u of %d have a default implementation\n", with_default, nreq);
	}
	return 0;
}

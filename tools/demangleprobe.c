// Each symbol on stdin, one to a line, as this OS's own demangler prints it -- the text mklayer
// reads a result type from -- or an empty line where it cannot read the symbol. tools/scoreboard.py
// runs it on the phone for the symbols whose hazard is about a result, since the Mac's demangler
// reads manglings 17.0's does not, and the hazard work starts from what the phone sees.
//
//   xcrun --sdk iphoneos clang -arch arm64 -miphoneos-version-min=15.0 -O2 \
//       tools/demangleprobe.c -o build/demangleprobe
//   OSLIFT_PROBE_DIR=<a directory of yours> tools/runprobe.sh build/demangleprobe < symbols.txt
//
// Called as mklayer.c's demangle_one calls it: the leading underscore off, a 16 KB buffer.
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

typedef size_t (*getname_fn)(const char *, char *, size_t);

int main(void) {
	void *lib = dlopen("/usr/lib/swift/libswiftDemangle.dylib", RTLD_NOW);
	getname_fn demangle = lib ? (getname_fn)dlsym(lib, "swift_demangle_getDemangledName") : NULL;
	if (!demangle) {
		fprintf(stderr, "demangleprobe: no swift_demangle_getDemangledName on this OS\n");
		return 1;
	}
	static char line[8192], out[16384];
	while (fgets(line, sizeof line, stdin)) {
		line[strcspn(line, "\r\n")] = 0;
		size_t n = demangle(line[0] == '_' ? line + 1 : line, out, sizeof out);
		puts(n && n < sizeof out ? out : "");
	}
	return 0;
}

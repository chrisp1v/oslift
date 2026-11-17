// Checks what an _OBJC_CLASS_$_X symbol the app imports actually resolves to, with the pack and
// the layer loaded the way the app loads them.
//
//   tryobjcclasses <layer.dylib> <objc-symbols.txt> [pack.dylib]
//
// That a symbol resolves is not the question. An app references an availability-gated class weakly
// and tests it for nil; aliasing it to NSObject makes that test succeed, sends the app down a path
// the OS cannot support, and the first message ends the process:
//
//     +[NSObject feedbackGeneratorForView:]: unrecognized selector sent to class
//
// So NSObject is the one answer that is always wrong. Either the symbol does not resolve, which is
// the nil an availability check wants, or it resolves to a real class of its own name that the pack
// built. That identity is what this checks; it sends no message, so a class whose methods raise
// would still pass here.
#include <dlfcn.h>
#include <objc/runtime.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
	setvbuf(stdout, NULL, _IONBF, 0);
	if (argc < 3) {
		fprintf(stderr, "usage: tryobjcclasses <layer.dylib> <objc-symbols.txt> [pack.dylib]\n");
		return 2;
	}
	if (argc > 3 && !dlopen(argv[3], RTLD_NOW | RTLD_GLOBAL)) {
		printf("pack did not load: %s\n", dlerror());
		return 1;
	}
	void *h = dlopen(argv[1], RTLD_NOW | RTLD_GLOBAL);
	if (!h) {
		printf("dlopen FAILED: %s\n", dlerror());
		return 1;
	}

	void *nsobject = dlsym(RTLD_DEFAULT, "OBJC_CLASS_$_NSObject");
	void *nsmeta = dlsym(RTLD_DEFAULT, "OBJC_METACLASS_$_NSObject");

	FILE *f = fopen(argv[2], "r");
	if (!f) {
		perror(argv[2]);
		return 1;
	}
	char line[4096];
	unsigned nil_ok = 0, real_ok = 0, bad = 0;
	while (fgets(line, sizeof line, f)) {
		char *end = line + strlen(line);
		while (end > line && (end[-1] == '\n' || end[-1] == '\r')) *--end = 0;
		if (!*line || *line == '#') continue;
		const char *sym = line[0] == '_' ? line + 1 : line;
		int meta = !strncmp(sym, "OBJC_METACLASS_$_", 17);
		const char *leaf = strstr(sym, "$_");
		leaf = leaf ? leaf + 2 : sym;

		// RTLD_DEFAULT, not the layer handle: this is the search the app's own bind performs.
		void *p = dlsym(RTLD_DEFAULT, sym);
		if (!p) {
			printf("  nil      %-44s (availability check takes the fallback)\n", leaf);
			nil_ok++;
			continue;
		}
		if (p == (meta ? nsmeta : nsobject)) {
			printf("  WRONG    %-44s resolves to NSObject -- a message to it will raise\n", leaf);
			bad++;
			continue;
		}
		const char *name = meta ? "(metaclass)" : class_getName((Class)p);
		int named_right = meta || (name && !strcmp(name, leaf));
		printf("  %-8s %-44s real class \"%s\"\n", named_right ? "class" : "MISNAMED", leaf,
		       name ? name : "?");
		if (named_right) {
			real_ok++;
		} else {
			bad++;
		}
	}
	fclose(f);
	printf("objc classes: %u nil, %u real, %u wrong\n", nil_ok, real_ok, bad);
	return bad ? 1 : 0;
}

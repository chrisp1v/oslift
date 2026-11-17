// For each symbol the offline gap says this OS lacks but dlsym resolved, name the image that
// answered. Either the baseline over-reports and the symbol really is here, or something is
// loaded that should not be counted -- dladdr distinguishes those two without guessing.
//
//   whoanswers <dylibs.txt> <symbols.txt>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
	if (argc < 3) { fprintf(stderr, "usage: whoanswers <dylibs> <symbols>\n"); return 2; }
	char line[8192];

	FILE *l = fopen(argv[1], "r");
	unsigned opened = 0;
	while (l && fgets(line, sizeof line, l)) {
		char *e = line + strlen(line);
		while (e > line && (e[-1] == '\n' || e[-1] == '\r')) *--e = 0;
		if (*line && dlopen(line, RTLD_LAZY | RTLD_GLOBAL)) opened++;
	}
	if (l) fclose(l);
	printf("opened %u libraries\n\n", opened);

	// Everything already in the process, so an unexpected image shows up by name.
	printf("-- images loaded that are not under /System or /usr --\n");
	extern uint32_t _dyld_image_count(void);
	extern const char *_dyld_get_image_name(uint32_t);
	for (uint32_t i = 0; i < _dyld_image_count(); i++) {
		const char *n = _dyld_get_image_name(i);
		if (n && strncmp(n, "/System", 7) && strncmp(n, "/usr", 4)) printf("   %s\n", n);
	}
	printf("\n");

	FILE *f = fopen(argv[2], "r");
	if (!f) { perror(argv[2]); return 1; }
	unsigned n = 0, resolved = 0;
	while (fgets(line, sizeof line, f)) {
		char *e = line + strlen(line);
		while (e > line && (e[-1] == '\n' || e[-1] == '\r')) *--e = 0;
		if (!*line) continue;
		n++;
		const char *name = line[0] == '_' ? line + 1 : line;
		void *p = dlsym(RTLD_DEFAULT, name);
		if (!p) { printf("%-3u NULL      %.60s\n", n, line); continue; }
		resolved++;
		Dl_info info;
		if (dladdr(p, &info) && info.dli_fname)
			printf("%-3u %-46s %.56s\n", n, strrchr(info.dli_fname, '/')
			       ? strrchr(info.dli_fname, '/') + 1 : info.dli_fname, line);
		else
			printf("%-3u %-46s %.56s\n", n, "(dladdr found no image)", line);
	}
	fclose(f);
	printf("\n%u symbols, %u resolved\n", n, resolved);
	return 0;
}

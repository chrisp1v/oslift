// Prints abirewrite's candidates for every symbol on stdin, in the format the Python reference
// prints, so the two can be diffed over a whole gap:
//
//   tryabirewrite < gap.txt > c.txt
//   python3 -c 'import abi ...' < gap.txt > py.txt    (see the commit that added this)
//
// --unsendable also prints the @Sendable drops, which have no Python counterpart.
#include "abirewrite.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
	int unsendable = argc > 1 && !strcmp(argv[1], "--unsendable");
	char line[8192];
	unsigned with = 0;
	while (fgets(line, sizeof line, stdin)) {
		line[strcspn(line, "\r\n")] = 0;
		if (!*line) continue;
		char *older[4];
		size_t n = abirewrite_older(line, older, 4);
		char *sibling = abirewrite_method_sibling(line);
		char *plain = unsendable ? abirewrite_unsendable(line) : NULL;
		if (n || sibling || plain) {
			with++;
			printf("%s\n", line);
			for (size_t i = 0; i < n; i++) { printf("   older %s\n", older[i]); free(older[i]); }
			if (sibling) printf("   sibling %s\n", sibling);
			if (plain) printf("   unsendable %s\n", plain);
		}
		free(sibling);
		free(plain);
	}
	printf("%u with candidates\n", with);
	return 0;
}

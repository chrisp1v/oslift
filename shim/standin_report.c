// Reports the first time the app uses a modifier this OS does not have, and what was done about
// it. A dropped modifier is otherwise silent: the app composes a view tree without it and carries
// on. Once per name, because stand-ins are called from view bodies, which run on every change.
#include <stdio.h>
#include <string.h>

#define MAX_SEEN 64
#define MAX_NAME 128

void oslift_standin_reached(const unsigned char *name, long length, _Bool forwarded) {
	static char seen[MAX_SEEN][MAX_NAME];
	static unsigned count;
	if (!name || length <= 0 || length >= MAX_NAME) {
		return;
	}
	for (unsigned i = 0; i < count && i < MAX_SEEN; i++) {
		if (strncmp(seen[i], (const char *)name, (size_t)length) == 0 &&
		    seen[i][length] == '\0') {
			return;
		}
	}
	if (count >= MAX_SEEN) {
		return;
	}
	memcpy(seen[count], name, (size_t)length);
	seen[count][length] = '\0';
	count++;
	fprintf(stderr, "[oslift] the app used %.*s, which this OS does not have: the stand-in %s\n",
	        (int)length, (const char *)name,
	        forwarded ? "calls what this OS has in its place"
	                  : "returns the view unchanged");
	fflush(stderr);
}

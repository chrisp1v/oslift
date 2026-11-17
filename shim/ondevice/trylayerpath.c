// Names the layer each bundle would get, which needs its identifier out of Info.plist, and says
// which format that Info.plist is in: a binary one has to name a layer as an XML one does.
//
//   trylayerpath <app bundle>...
//
// Built with dyldhook/oslift_layer.c and oslift_needslift.c, the code SpringBoard runs.
#include "../../dyldhook/oslift_layer.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
	int failed = 0;
	for (int i = 1; i < argc; i++) {
		char plist[PATH_MAX];
		char head[7] = "";
		snprintf(plist, sizeof plist, "%s/Info.plist", argv[i]);
		FILE *f = fopen(plist, "rb");
		if (f) {
			fread(head, 1, 6, f);
			fclose(f);
		}
		char path[PATH_MAX];
		bool ok = oslift_layer_path(argv[i], path, sizeof path);
		const char *name = strrchr(argv[i], '/');
		printf("%-6s %-22s %s\n", strcmp(head, "bplist") ? "xml" : "binary",
		       name ? name + 1 : argv[i], ok ? path : "NO LAYER PATH");
		failed += !ok;
	}
	return failed != 0;
}

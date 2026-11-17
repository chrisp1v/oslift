// Reads back the protocol descriptors a layer synthesised: the flags, the requirement count, the
// name, that the TL symbol overlaps NumRequirements the way it does in a real descriptor, and that
// every promoted requirement resolves inside the record rather than outside it -- which is the
// thing 17.0's instantiateWitnessTable fatalErrors on.
//
//   tryprotocols <layer.dylib>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define BIND_DLSYM            1u
#define BIND_CLASS_CONSTRAINT 2u
#define CLASS_CONSTRAINT_BIT  0x00010000u
// The low half of 0x00020043: the kind and the resilient bit, which the class constraint and the
// special-protocol field above them do not touch.
#define PROTOCOL_LOW          0x0043u

struct bind { uint32_t slot, kind, arg; };
struct bind_table { uint32_t count, strings_offset; };

int main(int argc, char **argv) {
	setvbuf(stdout, NULL, _IONBF, 0);
	if (argc != 2) { fprintf(stderr, "usage: tryprotocols <layer.dylib>\n"); return 2; }
	void *h = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
	if (!h) { printf("dlopen FAILED: %s\n", dlerror()); return 1; }

	const struct bind_table *tbl = dlsym(h, "oslift_layer_binds");
	if (!tbl) { printf("no bind table\n"); return 1; }
	Dl_info info;
	if (!dladdr(tbl, &info) || !info.dli_fbase) { printf("dladdr failed\n"); return 1; }
	const unsigned char *base = info.dli_fbase;
	const struct bind *b = (const void *)((const unsigned char *)tbl + sizeof *tbl);
	const char *strs = (const char *)tbl + tbl->strings_offset;

	unsigned constraints = 0;
	for (uint32_t i = 0; i < tbl->count; i++) {
		void **slot = (void **)(void *)(base + b[i].slot);
		if (b[i].kind == BIND_DLSYM || b[i].kind == BIND_CLASS_CONSTRAINT) {
			void *p = dlsym(RTLD_DEFAULT, strs + b[i].arg);
			if (!p) { printf("  unresolved: %s\n", strs + b[i].arg); continue; }
			if (b[i].kind == BIND_CLASS_CONSTRAINT) {
				uint32_t *flags = (uint32_t *)(void *)(base + b[i].slot);
				uint32_t want = *(uint32_t *)p & CLASS_CONSTRAINT_BIT;
				*flags = (*flags & ~CLASS_CONSTRAINT_BIT) | want;
				printf("  class constraint from %s: %s\n", strs + b[i].arg,
				       want ? "class-constrained" : "not class-constrained");
				constraints++;
			} else {
				*slot = p;
			}
		} else {
			*slot = (void *)(base + b[i].arg);
		}
	}

	// The two protocols in this app's gap. Named here because the point is to read specific
	// records back, not to rediscover which ones the layer chose.
	static const char *protos[] = { "$s7SwiftUI15PreviewModifierMp", "$sSchMp" };
	unsigned ok = 0, bad = 0;
	for (unsigned k = 0; k < sizeof protos / sizeof protos[0]; k++) {
		const uint32_t *d = dlsym(h, protos[k]);
		if (!d) { printf("  %s not exported by this layer\n", protos[k]); continue; }
		uint32_t flags = d[0], nreq = d[4];
		const char *name = (const char *)((const char *)&d[2] + (int32_t)d[2]);
		char tlsym[512];
		snprintf(tlsym, sizeof tlsym, "%.*sTL", (int)(strlen(protos[k]) - 2), protos[k]);
		// Nothing in this app's gap imports a TL symbol, so not exporting one is right; the check
		// is only that an exported one lands on NumRequirements.
		const void *tl = dlsym(h, tlsym);
		int tl_ok = !tl || tl == (const void *)&d[4];
		// A requirement record sits inside the array, between +24 and +24+8*nreq.
		int reqs_inside = 1;
		for (uint32_t r = 0; r < nreq; r++) {
			const uint32_t *rec = &d[6 + r * 2];
			if (rec[0] > 8 || rec[1] != 0) reqs_inside = 0;
		}
		int sane = (flags & 0xffff) == (PROTOCOL_LOW) && nreq && nreq < 64 && name[0];
		printf("  %-30s flags=%#010x nreq=%u name=%s TL=%s reqs=%s\n", protos[k], flags, nreq,
		       name, tl ? (tl_ok ? "ok" : "WRONG") : "not imported",
		       reqs_inside ? "in range" : "OUT OF RANGE");
		if (sane && tl_ok && reqs_inside) ok++; else bad++;
	}
	printf("=> protocols %u ok, %u wrong; %u class constraint(s) inherited  %s\n",
	       ok, bad, constraints, (ok && !bad) ? "ALL OK" : "FAILURES");
	return (ok && !bad) ? 0 : 1;
}

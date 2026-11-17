// What a real protocol conformance descriptor is made of, field by field.
//
//   tryconfdesc <conformance Mc symbol>... [-- dylib...]
//
// The Charts conformances cannot be compiled: iOS 17.0's ChartContent has 5 requirements and the
// SDK's has 8, so a witness table laid out by the SDK's list misaligns against the OS's. Resilient
// witnesses are keyed by requirement *address* rather than by position, so a descriptor built on
// the device from the device's own requirement list sidesteps that -- but only if every constant
// in the trailing structures is known. This reads them off conformances the compiler emitted,
// rather than trusting a recollection of the ABI.
//
// Printed per descriptor: the flags decoded, where the type reference leads, which protocol
// requirement each resilient witness answers (by index into the protocol's own list, which is what
// the runtime matches on), and the GenericWitnessTable that drives instantiation.
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define TYPE_KIND_SHIFT 3
#define TYPE_KIND_MASK (0x7u << TYPE_KIND_SHIFT)
#define RETROACTIVE (1u << 6)
#define CONDITIONAL_COUNT_SHIFT 8
#define CONDITIONAL_COUNT_MASK (0xFFu << CONDITIONAL_COUNT_SHIFT)
#define HAS_RESILIENT_WITNESSES (1u << 16)
#define HAS_GENERIC_WITNESS_TABLE (1u << 17)
#define PACK_COUNT_SHIFT 24
#define PACK_COUNT_MASK (0xFFu << PACK_COUNT_SHIFT)

// A relative pointer is an offset from the field holding it. An indirectable one spends its low
// bit saying the offset leads to a pointer rather than to the thing itself.
static const void *rel(const int32_t *field, int indirectable) {
	if (!*field) {
		return NULL;
	}
	int32_t bit = indirectable ? (*field & 1) : 0;
	const void *at = (const uint8_t *)field + (*field - bit);
	return bit ? *(const void *const *)at : at;
}

int main(int argc, char **argv) {
	setvbuf(stdout, NULL, _IONBF, 0);
	if (argc < 2) {
		fprintf(stderr, "usage: tryconfdesc <Mc symbol>... [-- dylib...]\n");
		return 2;
	}
	int split = argc;
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--")) {
			split = i;
			break;
		}
	}
	for (int i = split + 1; i < argc; i++) {
		if (!dlopen(argv[i], RTLD_NOW | RTLD_GLOBAL)) {
			printf("%s did not load: %s\n", argv[i], dlerror());
			return 1;
		}
	}
	dlopen("/System/Library/Frameworks/SwiftUI.framework/SwiftUI", RTLD_NOW | RTLD_GLOBAL);
	dlopen("/usr/lib/swift/libswiftCore.dylib", RTLD_NOW | RTLD_GLOBAL);

	int bad = 0;
	for (int i = 1; i < split; i++) {
		const int32_t *c = dlsym(RTLD_DEFAULT, argv[i]);
		printf("%s\n", argv[i]);
		if (!c) {
			printf("    ABSENT\n");
			bad++;
			continue;
		}
		uint32_t flags = (uint32_t)c[3];
		unsigned kind = (flags & TYPE_KIND_MASK) >> TYPE_KIND_SHIFT;
		unsigned nconditional = (flags & CONDITIONAL_COUNT_MASK) >> CONDITIONAL_COUNT_SHIFT;
		unsigned npacks = (flags & PACK_COUNT_MASK) >> PACK_COUNT_SHIFT;
		printf("    at %p  flags 0x%08x\n", (const void *)c, flags);
		printf("    type kind %u, %u conditional, %u pack shapes%s%s%s\n", kind, nconditional,
		       npacks, flags & RETROACTIVE ? ", retroactive" : "",
		       flags & HAS_RESILIENT_WITNESSES ? ", resilient witnesses" : "",
		       flags & HAS_GENERIC_WITNESS_TABLE ? ", generic witness table" : "");

		const int32_t *proto = rel(&c[0], 1);
		printf("    protocol        %p  %s\n", (const void *)proto,
		       proto ? "" : "<- none, so nothing can witness it");
		// An indirect type reference is a plain offset to a pointer slot -- the kind says to
		// dereference it, not a low bit -- so reading it as indirectable would print the slot's
		// address and quietly agree with a descriptor whose offset was a byte out.
		const void *type_at = rel(&c[1], 0);
		printf("    type ref        %p%s\n",
		       type_at && (kind == 1 || kind == 3) ? *(const void *const *)type_at : type_at,
		       kind == 1 || kind == 3 ? " (through a slot)" : "");
		printf("    witness pattern %p\n", rel(&c[2], 0));

		// The protocol's requirement list is what the runtime matches resilient witnesses
		// against, so its base address is needed to name them.
		const int32_t *reqs = NULL;
		int nreq = 0;
		if (proto) {
			nreq = proto[4];
			reqs = proto + 6 + proto[3] * 3;
			printf("    protocol has %d requirements at %p\n", nreq, (const void *)reqs);
		}

		const uint8_t *p = (const uint8_t *)(c + 4);
		if (flags & RETROACTIVE) {
			p += sizeof(int32_t);
		}
		for (unsigned r = 0; r < nconditional; r++) {
			const int32_t *g = (const int32_t *)p;
			printf("    conditional[%u] flags 0x%08x param \"%s\"\n", r, (uint32_t)g[0],
			       (const char *)rel(&g[1], 0));
			p += 12;
		}
		p += (size_t)npacks * 8;

		if (flags & HAS_RESILIENT_WITNESSES) {
			uint32_t n;
			memcpy(&n, p, sizeof(n));
			p += sizeof(n);
			printf("    %u resilient witnesses\n", n);
			for (uint32_t w = 0; w < n; w++) {
				const int32_t *e = (const int32_t *)(p + (size_t)w * 8);
				const void *req = rel(&e[0], 1);
				const void *fn = rel(&e[1], 0);
				long idx = reqs && req ? ((const int32_t *)req - reqs) / 2 : -1;
				printf("        [%u] requirement %p", w, req);
				if (idx >= 0 && idx < nreq) {
					printf(" = protocol requirement %ld", idx);
				} else if (req) {
					printf(" <- outside this protocol's list");
				}
				printf("  witness %p", fn);
				// An associated type or associated conformance witness is not a function: the
				// slot holds a metadata pointer, or a mangled name with the low bit set, which
				// is what the compiler emits for anything it cannot name as an address. Printing
				// it is how the format is learnt rather than recalled.
				if ((uintptr_t)fn & 1) {
					const char *name = (const char *)((uintptr_t)fn & ~(uintptr_t)1);
					printf("  mangled name \"");
					for (int k = 0; k < 64 && name[k]; k++) {
						unsigned char ch = (unsigned char)name[k];
						if (ch >= 0x20 && ch < 0x7f) {
							putchar(ch);
						} else {
							printf("\\x%02x", ch);
						}
					}
					printf("\"");
				}
				printf("\n");
			}
			p += (size_t)n * 8;
		}
		if (flags & HAS_GENERIC_WITNESS_TABLE) {
			uint16_t size, priv;
			memcpy(&size, p, sizeof(size));
			memcpy(&priv, p + 2, sizeof(priv));
			const int32_t *g = (const int32_t *)(p + 4);
			printf("    generic witness table: %u words, private %u words, instantiation %s, "
			       "instantiator %p, private data %p\n",
			       size, priv >> 1, priv & 1 ? "required" : "not required", rel(&g[0], 0),
			       rel(&g[1], 0));
			if (nreq && size != (unsigned)nreq + 1) {
				printf("    NOTE: %u words against %d requirements + 1 -- the table size is not "
				       "the requirement count\n",
				       size, nreq);
			}
		}
	}
	return bad ? 1 : 0;
}

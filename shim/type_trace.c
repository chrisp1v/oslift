// Names the type a mangled-name lookup is working on, and the descriptor behind a lookup that
// jumps into data. Enabled by OSLIFT_TRACE_TYPES; OSLIFT_TRACE_TYPES=bad prints only the lookups
// that fail -- a null result, or a reference the runtime cannot call.
#include <dlfcn.h>
#include <mach/mach.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "oslift_shim.h"

// Symbolic references occupy this range of marker bytes, each followed by a 32-bit offset.
#define SYMBOLIC_FIRST 0x01
#define SYMBOLIC_LAST 0x17
#define SYMBOLIC_SIZE 5

// Kind 0x02 and 0x04 reach the descriptor through a pointer; the rest point at it directly.
#define SYMBOLIC_INDIRECT_CONTEXT 0x02
#define SYMBOLIC_INDIRECT_ACCESSOR 0x04

// Context descriptor layout: Flags, Parent, Name, AccessFunctionPtr, all but the first relative.
#define DESC_NAME_OFFSET 8
#define DESC_ACCESS_OFFSET 12
#define CONTEXT_KIND_MASK 0x1F
#define CONTEXT_KIND_PROTOCOL 3
#define CONTEXT_KIND_OPAQUE_TYPE 4
#define FIRST_TYPE_KIND 16

// A name longer than this is not one worth printing in full.
#define MAX_NAME_BYTES 256

static int trace_mode(void) {
	// 0 off, 1 every lookup, 2 only the ones carrying an uncallable reference.
	static int cached = -1;
	if (cached < 0) {
		const char *v = getenv("OSLIFT_TRACE_TYPES");
		cached = !v || !*v ? 0 : (strcmp(v, "bad") == 0 ? 2 : 1);
	}
	return cached;
}

// Reads here cannot fault: what is being followed is already suspected of not being what it
// claims, and a tracer that crashes while describing a fault reports nothing.
static const void *read_pointer(const void *at) {
	uintptr_t value = 0;
	mach_vm_size_t got = 0;
	if (!at || ((uintptr_t)at & 7)) {
		return NULL;
	}
	if (vm_read_overwrite(mach_task_self(), (vm_address_t)at, sizeof(value),
	                      (vm_address_t)&value, (vm_size_t *)&got) != KERN_SUCCESS ||
	    got != sizeof(value)) {
		return NULL;
	}
	return (const void *)value;
}

// The first four words of a descriptor, copied out if they can be read at all. Everything
// concluded about a descriptor is computed from this copy, because the pointer is what is in doubt.
static int read_descriptor(const void *desc, uint32_t out[4]) {
	mach_vm_size_t got = 0;
	return desc && !((uintptr_t)desc & 3) &&
	       vm_read_overwrite(mach_task_self(), (vm_address_t)desc, 4 * sizeof(uint32_t),
	                         (vm_address_t)out, (vm_size_t *)&got) == KERN_SUCCESS &&
	       got == 4 * sizeof(uint32_t);
}

static const void *relative_to(const void *field, int32_t delta) {
	return delta ? (const char *)field + delta : NULL;
}

// The descriptor a symbolic reference names, or NULL if the reference cannot be followed.
static const void *reference_target(const uint8_t *marker) {
	int32_t delta;
	memcpy(&delta, marker + 1, sizeof(delta));
	if (!delta) {
		return NULL;
	}
	const void *at = (const char *)(marker + 1) + delta;
	if (*marker == SYMBOLIC_INDIRECT_CONTEXT || *marker == SYMBOLIC_INDIRECT_ACCESSOR) {
		return read_pointer(at);
	}
	return at;
}

// A module, protocol or type descriptor carries a name at DESC_NAME_OFFSET; an extension or
// anonymous context does not, and reading one would print rubbish.
static int kind_has_name(uint32_t flags) {
	uint32_t kind = flags & CONTEXT_KIND_MASK;
	return kind == 0 || kind == CONTEXT_KIND_PROTOCOL || kind >= FIRST_TYPE_KIND;
}

// The type's name as Swift source writes it, module-qualified, right even for a generic
// instantiation that no symbol names. The buffer belongs to the runtime, which caches the name
// against the metadata and hands out the cached pointer, so it is copied out and never freed.
static int oslift_type_name(const void *metadata, char *out, size_t size) {
	TypeNamePair name = swift_getTypeName(metadata, true);
	if (!name.data) {
		return 0;
	}
	snprintf(out, size, "%.*s", (int)name.length, name.data);
	return 1;
}

// Where an ObjC protocol keeps its name: isa, then the name, as for a class.
#define OBJC_PROTOCOL_NAME_OFFSET 8

// Copies a name if what it points at reads as one: ASCII and NUL-terminated. Anything else says
// the relative pointer did not land on a string, which is the answer rather than a reason to crash.
static int read_name(const void *name, char *out, size_t size) {
	if (!name) {
		return 0;
	}
	size_t have = 0;
	while (have + 1 < size) {
		size_t want = size - 1 - have;
		mach_vm_size_t got = 0;
		// A read that crosses into an unmapped page fails whole, so it is narrowed until either
		// it lands or there is nothing left to try.
		while (want && (vm_read_overwrite(mach_task_self(), (vm_address_t)name + have, want,
		                                  (vm_address_t)(out + have),
		                                  (vm_size_t *)&got) != KERN_SUCCESS ||
		                got != want)) {
			want /= 2;
		}
		if (!want) {
			break;
		}
		for (size_t i = have; i < have + want; i++) {
			unsigned char c = (unsigned char)out[i];
			if (!c) {
				return i > 0;
			}
			if (c < 0x20 || c >= 0x7F) {
				return 0;
			}
		}
		have += want;
	}
	out[have < size ? have : size - 1] = '\0';
	return have > 0;
}

// Whether the runtime cannot get this type's metadata through its access function: it has none,
// or calling it would branch into data, which is checked before the call because the call does
// not come back.
static int access_function_is_broken(const void *desc, const uint32_t words[4],
                                     const char *name) {
	if ((words[0] & CONTEXT_KIND_MASK) < FIRST_TYPE_KIND) {
		return 0;
	}
	const void *fn = relative_to((const char *)desc + DESC_ACCESS_OFFSET,
	                             (int32_t)words[DESC_ACCESS_OFFSET / 4]);
	if (!fn) {
		// Not even a non-generic type does without one: a mangled name reaches metadata only
		// through it, so a descriptor with none fails every name that refers to it.
		fprintf(stderr, "[oslift] type trace: %s at %p has no access function\n",
		        name ? name : "?", desc);
		return 1;
	}
	Dl_info info;
	if (dladdr(fn, &info) && info.dli_fname) {
		return 0;
	}
	fprintf(stderr, "[oslift] type trace: %s at %p has access function %p, which is in no image\n",
	        name ? name : "?", desc, fn);
	return 1;
}

// Appends to out at *used and keeps *used inside the buffer. snprintf answers with what it would
// have written, and adding that up unchecked lets a name of many references run past the end: the
// size left wraps around, and the next write lands on the tracer's own stack.
static void append(char *out, size_t out_size, size_t *used, const char *format, ...) {
	if (*used + 1 >= out_size) {
		return;
	}
	va_list args;
	va_start(args, format);
	int n = vsnprintf(out + *used, out_size - *used, format, args);
	va_end(args);
	if (n > 0) {
		*used = *used + (size_t)n < out_size ? *used + (size_t)n : out_size - 1;
	}
}

// Prints the name as the runtime reads it -- text as text, each symbolic reference as the name of
// what it points at -- and returns 1 if any reference in it cannot be called.
static int describe(const char *name, size_t length, char *out, size_t out_size) {
	size_t used = 0;
	int broken = 0;
	size_t limit = length < MAX_NAME_BYTES ? length : MAX_NAME_BYTES;
	for (size_t i = 0; i < limit;) {
		if (used + 32 >= out_size) {
			append(out, out_size, &used, "...");
			break;
		}
		uint8_t c = (uint8_t)name[i];
		if (c >= SYMBOLIC_FIRST && c <= SYMBOLIC_LAST) {
			if (i + SYMBOLIC_SIZE > length) {
				append(out, out_size, &used, "<truncated>");
				break;
			}
			const void *desc = reference_target((const uint8_t *)name + i);
			uint32_t words[4];
			char found[96];
			if (!desc) {
				append(out, out_size, &used, "<unbound kind %u>", c);
				broken = 1;
			} else if (read_descriptor(desc, words) && kind_has_name(words[0]) &&
			           read_name(relative_to((const char *)desc + DESC_NAME_OFFSET,
			                                 (int32_t)words[DESC_NAME_OFFSET / 4]),
			                     found, sizeof(found))) {
				append(out, out_size, &used, "{%s}", found);
				broken |= access_function_is_broken(desc, words, found);
			} else if (read_descriptor(desc, words) &&
			           (words[0] & CONTEXT_KIND_MASK) == CONTEXT_KIND_OPAQUE_TYPE) {
				// An opaque type has no name of its own; the symbol it is exported under says
				// whose result it is, and whether the pack or the layer answers it.
				char what[256];
				oslift_describe_address((uint64_t)(uintptr_t)desc, what, sizeof(what));
				append(out, out_size, &used, "{opaque type at %s}", what);
			} else if (read_name(read_pointer((const char *)desc + OBJC_PROTOCOL_NAME_OFFSET),
			                     found, sizeof(found))) {
				// The marker range also covers metadata accessors, existential shapes and ObjC
				// protocols, and an ObjC protocol keeps a plain name where a descriptor keeps a
				// relative one.
				append(out, out_size, &used, "{objc %s}", found);
			} else {
				char what[160];
				oslift_describe_address((uint64_t)(uintptr_t)desc, what, sizeof(what));
				append(out, out_size, &used, "{kind %u at %p, which is %s}", c, desc, what);
				broken = 1;
			}
			i += SYMBOLIC_SIZE;
			continue;
		}
		out[used++] = (c >= 0x20 && c < 0x7F) ? (char)c : '.';
		i++;
	}
	out[used] = '\0';
	return broken;
}

// The name as the trace prints it, for a report made outside the trace: 1 if a reference in it
// cannot be called.
int oslift_describe_mangled_name(const char *name, size_t length, char *out, size_t size) {
	return describe(name, length, out, size);
}

// Called from swift_assoc_witness.c's one lookup path, which serves both the interposed entry
// point and the "2" form the shim itself defines, so both are reported the same way.
void oslift_trace_type_lookup(const char *name, size_t length, const void *result) {
	int mode = trace_mode();
	if (!mode) {
		return;
	}
	char text[MAX_NAME_BYTES * 4];
	int broken = describe(name, length, text, sizeof(text));
	if (mode == 1 || !result || broken) {
		// The image offset of the name, for tools/mangled.py to decode statically; the metadata
		// it resolved to, which is the only way a fault report's metadata address can be turned
		// back into a name, since a generic instantiation is in no image and has no symbol; and
		// the type's own Swift spelling, which tools/layoutcheck.py measures both layouts from.
		char at[160];
		oslift_describe_address((uint64_t)(uintptr_t)name, at, sizeof(at));
		char answer[64];
		if (result) {
			snprintf(answer, sizeof answer, "%p", result);
		} else {
			snprintf(answer, sizeof answer, "NULL, which the caller will read a witness table from");
		}
		char qualified[256];
		int named = result && oslift_type_name(result, qualified, sizeof qualified);
		fprintf(stderr, "[oslift] type trace: %s -> %s%s  [name at %s]%s%s\n", text, answer,
		        broken ? "  (carries a reference the runtime cannot call)" : "", at,
		        named ? "  is " : "", named ? qualified : "");
		fflush(stderr);
	}
}

// An associated type's witness-table slot holds the mangled name of the type, tagged with this
// bit, until the runtime first resolves it; the name can start with a byte saying it is written
// relative to the protocol.
#define ASSOC_MANGLED_NAME_BIT 1
#define ASSOC_MANGLED_NAME_PREFIX 0xFF
// A symbolic reference by absolute pointer: a marker and eight bytes.
#define SYMBOLIC_POINTER_FIRST 0x18
#define SYMBOLIC_POINTER_LAST 0x1F
#define SYMBOLIC_POINTER_SIZE 9

// Where a mangled name ends: its first nul that is not inside a symbolic reference.
static size_t mangled_length(const char *name) {
	size_t i = 0;
	while (name[i] && i < MAX_NAME_BYTES * 4) {
		uint8_t c = (uint8_t)name[i];
		if (c >= SYMBOLIC_FIRST && c <= SYMBOLIC_LAST) {
			i += SYMBOLIC_SIZE;
		} else if (c >= SYMBOLIC_POINTER_FIRST && c <= SYMBOLIC_POINTER_LAST) {
			i += SYMBOLIC_POINTER_SIZE;
		} else {
			i++;
		}
	}
	return i;
}

// Describes an associated type's witness while it is still a mangled name. The runtime resolves
// that outside swift_getTypeByMangledNameInContext, so a body type that fails there -- "failed to
// demangle witness for associated type 'Body'" -- otherwise reaches the log only as raw bytes, none
// of its references named.
void oslift_trace_associated_type(void *const *wtable, const void *conforming_type,
                                  const void *req_base, const void *assoc_type) {
	int mode = trace_mode();
	if (!mode) {
		return;
	}
	uintptr_t witness =
	    (uintptr_t)wtable[((uintptr_t)assoc_type - (uintptr_t)req_base) / sizeof(void *)];
	if (!(witness & ASSOC_MANGLED_NAME_BIT)) {
		return;
	}
	const char *name = (const char *)(witness & ~(uintptr_t)ASSOC_MANGLED_NAME_BIT);
	if ((uint8_t)name[0] == ASSOC_MANGLED_NAME_PREFIX) {
		name++;
	}
	char text[MAX_NAME_BYTES * 4];
	int broken = describe(name, mangled_length(name), text, sizeof(text));
	if (mode == 1 || broken) {
		char type[256];
		int named = oslift_type_name(conforming_type, type, sizeof(type));
		fprintf(stderr, "[oslift] type trace: an associated type of %s is %s%s\n",
		        named ? type : "?", text,
		        broken ? "  (carries a reference the runtime cannot call)" : "");
		fflush(stderr);
	}
}

// Under the full trace, every name the runtime's own lookup is asked for -- a nested one included,
// such as the dependent member type an associated type's witness names -- before it is looked up.
// The report after a lookup is never printed for one the runtime crashes inside, and this line is
// then the last thing the trace says.
void oslift_trace_type_request(const char *name, size_t length) {
	if (trace_mode() != 1) {
		return;
	}
	char text[MAX_NAME_BYTES * 4];
	describe(name, length, text, sizeof(text));
	char at[160];
	oslift_describe_address((uint64_t)(uintptr_t)name, at, sizeof(at));
	fprintf(stderr, "[oslift] type trace: looking up %s  [name at %s]\n", text, at);
	fflush(stderr);
}

// Reports a name before it is handed to the runtime, for the one case where the report afterwards
// would never be printed: the runtime's call into data does not return.
void oslift_trace_type_name(const char *name, size_t length) {
	if (!trace_mode()) {
		return;
	}
	char text[MAX_NAME_BYTES * 4];
	if (describe(name, length, text, sizeof(text))) {
		fprintf(stderr, "[oslift] type trace: %s  <- uncallable, about to be called\n", text);
		fflush(stderr);
	}
}

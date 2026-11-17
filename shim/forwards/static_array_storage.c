// Type metadata for `__StaticArrayStorage`, the isa of every array the compiler laid out
// statically, which iOS 17's standard library does not have; a zero word in its place leaves each
// of those arrays with a null isa and the first class-dispatched method on one branches to zero.
//
// The record is a copy of `__ContiguousArrayStorageBase`, the class it derives from, which has the
// right shape, instance size, superclass chain and value witnesses by construction, and whose
// vtable holds the base's "concrete subclasses must implement this" traps in exactly the four
// slots the real class overrides. Three of those four trap in the real class too; the fourth is
// the bridging path, which array_bridge.swift takes over before it can be reached. Copying a
// metadata record is sound because class initialisation does it too, so a method pointer stored in
// metadata cannot be signed against the address it is stored at.
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// OSLIFT_PROVIDES: _$ss20__StaticArrayStorageCN

// ClassMetadata, from include/swift/ABI/Metadata.h. A record states its own total size and where
// its address point falls within it, which is what makes it copyable without knowing anything
// else about the class.
#define META_CLASS_SIZE 56
#define META_CLASS_ADDRESS_POINT 60

#define STORAGE_BASE "$ss28__ContiguousArrayStorageBaseCN"
#define ARRAY_BRIDGE "$sSa10FoundationE19_bridgeToObjectiveCSo7NSArrayCyF"

// An array's single word is its storage object for a native array and a tagged pointer for one
// backed by NSArray, and the tag sits in bits a user-space address does not, so this separates a
// word that can be read from one that cannot.
#define VA_LIMIT ((uintptr_t)1 << 48)

extern uint8_t oslift_metadata_region[];
extern uint8_t oslift_metadata_region_end[];
extern uint8_t oslift_static_array_metadata[] __asm__("_$ss20__StaticArrayStorageCN");

static int built;

static uint32_t u32_at(const uint8_t *record, size_t offset) {
	uint32_t value;
	memcpy(&value, record + offset, sizeof(value));
	return value;
}

__attribute__((constructor)) static void oslift_build_static_array_metadata(void) {
	// OSLIFT_STATIC_ARRAY=0 puts the isa back to null, which is the crash this fixes: the switch
	// is for telling that crash apart from one this introduced, not for turning the fix off.
	const char *off = getenv("OSLIFT_STATIC_ARRAY");
	if (off && off[0] == '0') {
		fprintf(stderr, "[oslift] OSLIFT_STATIC_ARRAY=0: __StaticArrayStorage left as a zero "
		                "word, and every statically laid out array keeps a null isa\n");
		return;
	}
	const uint8_t *base = (const uint8_t *)dlsym(RTLD_NEXT, STORAGE_BASE);
	if (!base) {
		fprintf(stderr, "[oslift] %s is not exported on this OS, so a statically laid out "
		                "array keeps a null isa and faults on its first bridge\n", STORAGE_BASE);
		return;
	}
	uint32_t size = u32_at(base, META_CLASS_SIZE);
	uint32_t point = u32_at(base, META_CLASS_ADDRESS_POINT);
	size_t before = (size_t)(oslift_static_array_metadata - oslift_metadata_region);
	size_t after = (size_t)(oslift_metadata_region_end - oslift_static_array_metadata);
	if (!size || point > size || point > before || (size_t)(size - point) > after) {
		fprintf(stderr, "[oslift] __ContiguousArrayStorageBase metadata is %u bytes with its "
		                "address point at %u; the reservation holds %zu before and %zu after\n",
		        size, point, before, after);
		return;
	}
	memcpy(oslift_static_array_metadata - point, base - point, size);
	built = 1;
	fprintf(stderr, "[oslift] __StaticArrayStorage metadata cloned from "
	                "__ContiguousArrayStorageBase: %u bytes, address point %u\n", size, point);
}

// Whether this array's storage is one of the statically laid out objects, which is the same
// question as whether its isa is the record built above. Both firsts are reported: a static array
// that faults while this has seen none was bridged between two images of the shared cache, where
// the call was resolved when the cache was built and there is nothing left to hook.
int oslift_array_storage_is_static(const void *array) {
	static int announced, announced_static;
	if (!announced) {
		announced = 1;
		fprintf(stderr, "[oslift] the array bridge replacement is live\n");
	}
	uintptr_t word = (uintptr_t)array;
	if (!built || !word || (word & 7) || word >= VA_LIMIT) {
		return 0;
	}
	if (*(const uintptr_t *)word != (uintptr_t)oslift_static_array_metadata) {
		return 0;
	}
	if (!announced_static) {
		announced_static = 1;
		fprintf(stderr, "[oslift] a statically laid out array reached the bridge replacement\n");
	}
	return 1;
}

// Hooked at the function, not interposed: an interpose redirects only what dyld binds, and an
// array stored into NSUserDefaults inside a dictionary is bridged by the dictionary's own bridge
// in the shared cache, which calls the array's through a reference resolved when the cache was
// built. One hook here covers every route in, including `_bridgeAnythingToObjectiveC`, whose work
// for an array ends in this very function by way of the conformance's witness.
//
// Not Logos's %hookf: only the Substrate generator emits it, which would link Substrate into a
// library injected into every lifted app. Found at runtime instead, so its absence costs this one
// hook rather than the launch.
#define ELLEKIT_PATH "/var/jb/usr/lib/libellekit.dylib"

typedef void *(*array_bridge_fn)(const void *array, const void *element_metadata);
typedef void (*hook_function_fn)(void *target, void *replacement, void **original);

extern void *oslift_original_array_bridge(const void *array, const void *element_metadata)
    __asm__("_" ARRAY_BRIDGE);
extern void *oslift_array_bridge_replacement(const void *array, const void *element_metadata);

static array_bridge_fn hooked_original;

__attribute__((constructor)) static void oslift_hook_array_bridge(void) {
	void *ellekit = dlopen(ELLEKIT_PATH, RTLD_LAZY | RTLD_NOLOAD);
	if (!ellekit) {
		ellekit = dlopen(ELLEKIT_PATH, RTLD_LAZY);
	}
	hook_function_fn hook =
	    ellekit ? (hook_function_fn)dlsym(ellekit, "MSHookFunction") : NULL;
	if (!hook) {
		fprintf(stderr, "[oslift] no function hooking available (%s), so an array the compiler "
		                "laid out statically will only be bridged when the app bridges it "
		                "itself\n", ELLEKIT_PATH);
		return;
	}
	hook((void *)oslift_original_array_bridge, (void *)oslift_array_bridge_replacement,
	     (void **)&hooked_original);
	if (!hooked_original ||
	    (void *)hooked_original == (void *)oslift_array_bridge_replacement) {
		// Delegating to the replacement would recurse until the stack is gone, which takes the
		// fault handler down with it and reports nothing at all.
		fprintf(stderr, "[oslift] the array bridge hook gave back no way to call the original, "
		                "so it is not safe to delegate\n");
		hooked_original = NULL;
		return;
	}
	fprintf(stderr, "[oslift] array bridge hooked, original at %p\n", (void *)hooked_original);
}

// The element count out of the array's own header, because every route to `count` in Swift goes
// through `_ArrayBuffer`, which first asks whether the element type is a class -- and with no
// element type that reads a metadata record out of address zero. Measured: a known-native array's
// element address minus its storage pointer is 32.
#define ARRAY_COUNT_WORD 2

long oslift_array_count(const void *array) {
	uintptr_t word = (uintptr_t)array;
	if (!word || (word & 7) || word >= VA_LIMIT) {
		return -1;
	}
	return (long)((const uintptr_t *)word)[ARRAY_COUNT_WORD];
}

void oslift_report_unformable_element(long count) {
	static int announced;
	if (announced) {
		return;
	}
	announced = 1;
	fprintf(stderr, "[oslift] an array of %ld element(s) reached the bridge with no element type: "
	                "the type's metadata is null, so the OS's bridge would read a witness table "
	                "out of nothing%s\n",
	        count, count ? "" : " -- it is empty, so an empty NSArray is the answer");
}

void *oslift_real_array_bridge(const void *array, const void *element_metadata) {
	// The hook's trampoline, never the symbol: the symbol now leads back here.
	if (hooked_original) {
		return hooked_original(array, element_metadata);
	}
	return oslift_original_array_bridge(array, element_metadata);
}

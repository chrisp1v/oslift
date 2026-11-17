// Publishes the value witnesses swiftc wrote for standin_enum.swift's enum of one case, under the
// name mklayer binds an enum stand-in's witness word to: the table itself is internal to its
// object, and only the metadata is exported, which holds it in the word before.
//
// Copied once the pack is loaded, by a constructor that runs after the layer's binds are filled:
// shim/layer_binds.c is linked before the forwards, and its constructor writes this array's
// address, not what it holds, into the layer. Nothing reads through it until a stand-in is used --
// the one reader before then is a frozen stand-in's layout over a field of a stand-in enum, which
// takes the size, alignment, flags and extra inhabitants, and those of the zeros before the copy
// are the copy's but for the enum witnesses bit, which it does not read.
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// An enum's value witnesses: eight functions, size, stride, flags and extra inhabitants -- a
// struct's eleven words -- then getEnumTag, destructiveProjectEnumData and
// destructiveInjectEnumTag (%swift.enum_vwtable).
#define VALUE_WITNESS_WORDS 11
#define ENUM_WITNESS_WORDS 14
#define FLAGS_WORD 10
#define HAS_ENUM_WITNESSES 0x00200000u

extern const char oslift_standin_enum_metadata[] __asm__(
    "_$s14osliftforwards17OsliftStandInEnumON");

// Explicitly initialised, so the linker cannot make it a common symbol.
__attribute__((visibility("default")))
const void *oslift_standin_enum_witnesses[ENUM_WITNESS_WORDS] = { NULL };

__attribute__((constructor)) static void oslift_publish_standin_enum_witnesses(void) {
	const void *const *table =
	    ((const void *const *const *)(const void *)oslift_standin_enum_metadata)[-1];
	uint32_t flags;
	memcpy(&flags, &table[FLAGS_WORD], sizeof flags);
	if (!(flags & HAS_ENUM_WITNESSES)) {
		// The layer has bound the address already, so it is the empty tuple's words, as a stand-in
		// had before, rather than none.
		const void *empty = dlsym(RTLD_DEFAULT, "$sytWV");
		if (empty) {
			memcpy(oslift_standin_enum_witnesses, empty, VALUE_WITNESS_WORDS * sizeof(void *));
		}
		fprintf(stderr, "[oslift] the stand-in enum's table has no enum witnesses (flags %#x); "
		        "enum stand-ins get the empty tuple's\n", flags);
		return;
	}
	memcpy(oslift_standin_enum_witnesses, table, sizeof oslift_standin_enum_witnesses);
}

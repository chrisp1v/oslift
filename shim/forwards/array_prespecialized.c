// This OS's own pre-specializations of the array growth paths, where libswiftCore has them (17.0
// and later), for array_prespecialized.S to branch to; NULL where it does not (16.5, 15.x), and the
// pack's version in array_prespecialized.swift runs instead. Looked up in libswiftCore alone -- a
// handle-scoped dlsym -- so the pack's own definitions of the same names are never found here.
// The order is array_prespecialized.S's index.
#include <dlfcn.h>
#include <stdio.h>

#define OSLIFT_ARRAY_PRESPECIALIZED 14

void *oslift_array_os[OSLIFT_ARRAY_PRESPECIALIZED];

static const char *const names[OSLIFT_ARRAY_PRESPECIALIZED] = {
    "$ss15ContiguousArrayV15reserveCapacityyySiFyXl_Ts5",
    "$ss15ContiguousArrayV20_reserveCapacityImpl07minimumD013growForAppendySi_SbtFyXl_Ts5",
    "$ss15ContiguousArrayV034_makeUniqueAndReserveCapacityIfNotD0yyFyXl_Ts5",
    "$ss15ContiguousArrayV36_reserveCapacityAssumingUniqueBuffer8oldCountySi_tFyXl_Ts5",
    "$ss15ContiguousArrayV37_appendElementAssumeUniqueAndCapacity_03newD0ySi_xntFyXl_Ts5",
    "$ss15ContiguousArrayV12_endMutationyyFyXl_Ts5",
    "$ss22_ContiguousArrayBufferV20_consumeAndCreateNew14bufferIsUnique15minimumCapacity13growForAppendAByxGSb_SiSbtFyXl_Ts5",
    "$sSa034_makeUniqueAndReserveCapacityIfNotB0yyFyXl_Ts5",
    "$sSa12_endMutationyyFyXl_Ts5",
    "$sSa16_createNewBuffer14bufferIsUnique15minimumCapacity13growForAppendySb_SiSbtFyXl_Ts5",
    "$sSa37_appendElementAssumeUniqueAndCapacity_03newB0ySi_xntFyXl_Ts5",
    "$ss12_ArrayBufferV20_consumeAndCreateNew14bufferIsUnique15minimumCapacity13growForAppendAByxGSb_SiSbtFyXl_Ts5",
    "$ss12_ArrayBufferV19_getElementSlowPathyyXlSiFyXl_Ts5",
    "$ss12_ArrayBufferV13_copyContents12initializings16IndexingIteratorVyAByxGG_SitSryxG_tFyXl_Ts5",
};

__attribute__((constructor)) static void oslift_find_array_prespecializations(void) {
	void *runtime = dlopen("/usr/lib/swift/libswiftCore.dylib", RTLD_NOLOAD | RTLD_LAZY);
	unsigned own = 0;
	for (unsigned i = 0; i < OSLIFT_ARRAY_PRESPECIALIZED; i++) {
		oslift_array_os[i] = runtime ? dlsym(runtime, names[i]) : NULL;
		own += oslift_array_os[i] != NULL;
	}
	if (own < OSLIFT_ARRAY_PRESPECIALIZED) {
		fprintf(stderr, "[oslift] array pre-specializations: %u of %u this OS's own, the rest the "
		                "pack's\n", own, OSLIFT_ARRAY_PRESPECIALIZED);
	}
}

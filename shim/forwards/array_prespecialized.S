// The array growth pre-specializations iOS 17's runtime added (array_prespecialized.swift says why
// an app built for iOS 18 needs them), exported under their real names. Each branches to this OS's
// own where libswiftCore has one -- array_prespecialized.c fills oslift_array_os at load -- and to
// the pack's Swift version where it does not, before that table is filled included. Only x16 is
// used, the intra-procedure scratch register, so every argument register, x8 and x20 (self) reach
// the target as the caller set them.
//
// OSLIFT_PROVIDES: _$ss15ContiguousArrayV15reserveCapacityyySiFyXl_Ts5
// OSLIFT_PROVIDES: _$ss15ContiguousArrayV20_reserveCapacityImpl07minimumD013growForAppendySi_SbtFyXl_Ts5
// OSLIFT_PROVIDES: _$ss15ContiguousArrayV034_makeUniqueAndReserveCapacityIfNotD0yyFyXl_Ts5
// OSLIFT_PROVIDES: _$ss15ContiguousArrayV36_reserveCapacityAssumingUniqueBuffer8oldCountySi_tFyXl_Ts5
// OSLIFT_PROVIDES: _$ss15ContiguousArrayV37_appendElementAssumeUniqueAndCapacity_03newD0ySi_xntFyXl_Ts5
// OSLIFT_PROVIDES: _$ss15ContiguousArrayV12_endMutationyyFyXl_Ts5
// OSLIFT_PROVIDES: _$ss22_ContiguousArrayBufferV20_consumeAndCreateNew14bufferIsUnique15minimumCapacity13growForAppendAByxGSb_SiSbtFyXl_Ts5
// OSLIFT_PROVIDES: _$sSa034_makeUniqueAndReserveCapacityIfNotB0yyFyXl_Ts5
// OSLIFT_PROVIDES: _$sSa12_endMutationyyFyXl_Ts5
// OSLIFT_PROVIDES: _$sSa16_createNewBuffer14bufferIsUnique15minimumCapacity13growForAppendySb_SiSbtFyXl_Ts5
// OSLIFT_PROVIDES: _$sSa37_appendElementAssumeUniqueAndCapacity_03newB0ySi_xntFyXl_Ts5
// OSLIFT_PROVIDES: _$ss12_ArrayBufferV20_consumeAndCreateNew14bufferIsUnique15minimumCapacity13growForAppendAByxGSb_SiSbtFyXl_Ts5
// OSLIFT_PROVIDES: _$ss12_ArrayBufferV19_getElementSlowPathyyXlSiFyXl_Ts5
// OSLIFT_PROVIDES: _$ss12_ArrayBufferV13_copyContents12initializings16IndexingIteratorVyAByxGG_SitSryxG_tFyXl_Ts5

.macro OSLIFT_ARRAY_FORWARD index, emulation
	adrp	x16, _oslift_array_os@PAGE
	add	x16, x16, _oslift_array_os@PAGEOFF
	ldr	x16, [x16, #(\index * 8)]
	cbz	x16, 1f
#if __arm64e__
	// dlsym's answer is signed with the A key and a zero discriminator.
	braaz	x16
#else
	br	x16
#endif
1:
	b	\emulation
.endm

	.text
	.p2align 2

	.globl "_$ss15ContiguousArrayV15reserveCapacityyySiFyXl_Ts5"
"_$ss15ContiguousArrayV15reserveCapacityyySiFyXl_Ts5":
	OSLIFT_ARRAY_FORWARD 0, _oslift_ca_reserveCapacity

	.globl "_$ss15ContiguousArrayV20_reserveCapacityImpl07minimumD013growForAppendySi_SbtFyXl_Ts5"
"_$ss15ContiguousArrayV20_reserveCapacityImpl07minimumD013growForAppendySi_SbtFyXl_Ts5":
	OSLIFT_ARRAY_FORWARD 1, _oslift_ca_reserveCapacityImpl

	.globl "_$ss15ContiguousArrayV034_makeUniqueAndReserveCapacityIfNotD0yyFyXl_Ts5"
"_$ss15ContiguousArrayV034_makeUniqueAndReserveCapacityIfNotD0yyFyXl_Ts5":
	OSLIFT_ARRAY_FORWARD 2, _oslift_ca_makeUniqueAndReserveCapacityIfNotUnique

	.globl "_$ss15ContiguousArrayV36_reserveCapacityAssumingUniqueBuffer8oldCountySi_tFyXl_Ts5"
"_$ss15ContiguousArrayV36_reserveCapacityAssumingUniqueBuffer8oldCountySi_tFyXl_Ts5":
	OSLIFT_ARRAY_FORWARD 3, _oslift_ca_reserveCapacityAssumingUniqueBuffer

	.globl "_$ss15ContiguousArrayV37_appendElementAssumeUniqueAndCapacity_03newD0ySi_xntFyXl_Ts5"
"_$ss15ContiguousArrayV37_appendElementAssumeUniqueAndCapacity_03newD0ySi_xntFyXl_Ts5":
	OSLIFT_ARRAY_FORWARD 4, _oslift_ca_appendElementAssumeUniqueAndCapacity

	.globl "_$ss15ContiguousArrayV12_endMutationyyFyXl_Ts5"
"_$ss15ContiguousArrayV12_endMutationyyFyXl_Ts5":
	OSLIFT_ARRAY_FORWARD 5, _oslift_ca_endMutation

	.globl "_$ss22_ContiguousArrayBufferV20_consumeAndCreateNew14bufferIsUnique15minimumCapacity13growForAppendAByxGSb_SiSbtFyXl_Ts5"
"_$ss22_ContiguousArrayBufferV20_consumeAndCreateNew14bufferIsUnique15minimumCapacity13growForAppendAByxGSb_SiSbtFyXl_Ts5":
	OSLIFT_ARRAY_FORWARD 6, _oslift_cab_consumeAndCreateNew

	.globl "_$sSa034_makeUniqueAndReserveCapacityIfNotB0yyFyXl_Ts5"
"_$sSa034_makeUniqueAndReserveCapacityIfNotB0yyFyXl_Ts5":
	OSLIFT_ARRAY_FORWARD 7, _oslift_a_makeUniqueAndReserveCapacityIfNotUnique

	.globl "_$sSa12_endMutationyyFyXl_Ts5"
"_$sSa12_endMutationyyFyXl_Ts5":
	OSLIFT_ARRAY_FORWARD 8, _oslift_a_endMutation

	.globl "_$sSa16_createNewBuffer14bufferIsUnique15minimumCapacity13growForAppendySb_SiSbtFyXl_Ts5"
"_$sSa16_createNewBuffer14bufferIsUnique15minimumCapacity13growForAppendySb_SiSbtFyXl_Ts5":
	OSLIFT_ARRAY_FORWARD 9, _oslift_a_createNewBuffer

	.globl "_$sSa37_appendElementAssumeUniqueAndCapacity_03newB0ySi_xntFyXl_Ts5"
"_$sSa37_appendElementAssumeUniqueAndCapacity_03newB0ySi_xntFyXl_Ts5":
	OSLIFT_ARRAY_FORWARD 10, _oslift_a_appendElementAssumeUniqueAndCapacity

	.globl "_$ss12_ArrayBufferV20_consumeAndCreateNew14bufferIsUnique15minimumCapacity13growForAppendAByxGSb_SiSbtFyXl_Ts5"
"_$ss12_ArrayBufferV20_consumeAndCreateNew14bufferIsUnique15minimumCapacity13growForAppendAByxGSb_SiSbtFyXl_Ts5":
	OSLIFT_ARRAY_FORWARD 11, _oslift_ab_consumeAndCreateNew

	.globl "_$ss12_ArrayBufferV19_getElementSlowPathyyXlSiFyXl_Ts5"
"_$ss12_ArrayBufferV19_getElementSlowPathyyXlSiFyXl_Ts5":
	OSLIFT_ARRAY_FORWARD 12, _oslift_ab_getElementSlowPath

	.globl "_$ss12_ArrayBufferV13_copyContents12initializings16IndexingIteratorVyAByxGG_SitSryxG_tFyXl_Ts5"
"_$ss12_ArrayBufferV13_copyContents12initializings16IndexingIteratorVyAByxGG_SitSryxG_tFyXl_Ts5":
	OSLIFT_ARRAY_FORWARD 13, _oslift_ab_copyContents

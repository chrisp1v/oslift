// A stand-in for AsyncIteratorProtocol's protocol extension member next(isolation:), built as a
// dylib and handed to mklayer as the pack, so the layer's rotation has a target that records what
// it was handed. The pack's own member is no use for this: on 17.0 it dies in
// swift_getAssociatedTypeWitness before it reads an argument, Failure being an associated type
// this OS's AsyncIteratorProtocol does not declare.
//
// The probe calls it twice: directly, which is method convention, and through the requirement's
// dispatch thunk, which a caller enters in witness_method convention and the layer's rotation
// turns into method convention. Each call records x0-x8 and x20-x22, writes
// Optional<Int>.some(0x5150) through x0 and returns as a typed-throws async function does without
// throwing: x20 zero, then to the resume function at offset 8 of the context in x22.
//
// arm64, like the probe it runs in, whose resume pointers are not signed, and like mklayer, which
// only looks the symbols up.

	.section __TEXT,__text,regular,pure_instructions
	.globl "_$sScIsE4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF"
	.p2align 2
"_$sScIsE4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF":
	adrp	x16, _fwdprobe_member_regs@PAGE
	add	x16, x16, _fwdprobe_member_regs@PAGEOFF
	stp	x0, x1, [x16]
	stp	x2, x3, [x16, #16]
	stp	x4, x5, [x16, #32]
	stp	x6, x7, [x16, #48]
	stp	x8, x20, [x16, #64]
	stp	x21, x22, [x16, #80]
	mov	x17, #0x5150
	str	x17, [x0]
	strb	wzr, [x0, #8]
	mov	x20, #0
	ldr	x16, [x22, #8]
	br	x16

	.globl _fwdprobe_member_registers
	.p2align 2
_fwdprobe_member_registers:
	adrp	x0, _fwdprobe_member_regs@PAGE
	add	x0, x0, _fwdprobe_member_regs@PAGEOFF
	ret

	.section __DATA,__data
	.globl "_$sScIsE4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKFTu"
	.p2align 2
"_$sScIsE4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKFTu":
	.long	"_$sScIsE4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF" - "_$sScIsE4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKFTu"
	.long	64

	.p2align 3
_fwdprobe_member_regs:
	.space	96

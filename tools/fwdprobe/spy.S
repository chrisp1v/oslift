// Async functions written by hand, so the probe can see where a caller compiled against the new
// SDK puts each argument of an isolation: overload's shape -- above all the indirect result, which
// a register shuffle has to leave where it is. fwdprobe.swift declares them as
//
//     func fwdprobe_spy<T>(isolation: isolated (any Actor)?, _ a: Int, _ s: String, _ t: T)
//         async -> T?
//     func fwdprobe_spy_void(isolation: isolated (any Actor)?, _ u: UInt, _ b: Bool,
//                            _ c: AnyObject's class) async
//
// the first eight integer registers if the result buffer is one of them, the second five. Each
// records x0-x8, x20 and x22. fwdprobe_spy also records the word x6 points at, which is where a
// caller passing T by address puts it, and writes Optional<Int>.some(0x5150) through x0. Both
// return as an async function does: to the resume function its caller left at offset 8 of the
// context in x22, with x22 unchanged. A caller that reads 0x5150 back put its result buffer in x0;
// one that put it in x8 reads whatever was in its own buffer, and the write lands elsewhere.
//
// arm64 only: the probe is built for the slice App Store apps ship, whose resume pointers are not
// signed.

.macro record
	adrp	x16, _fwdprobe_spy_regs@PAGE
	add	x16, x16, _fwdprobe_spy_regs@PAGEOFF
	stp	x0, x1, [x16]
	stp	x2, x3, [x16, #16]
	stp	x4, x5, [x16, #32]
	stp	x6, x7, [x16, #48]
	stp	x8, x20, [x16, #64]
	str	x22, [x16, #80]
.endm

	.section __TEXT,__text,regular,pure_instructions
	.globl _fwdprobe_spy
	.p2align 2
_fwdprobe_spy:
	record
	ldr	x17, [x6]
	str	x17, [x16, #88]
	mov	x17, #0x5150
	str	x17, [x0]
	strb	wzr, [x0, #8]
	ldr	x16, [x22, #8]
	br	x16

	.globl _fwdprobe_spy_void
	.p2align 2
_fwdprobe_spy_void:
	record
	ldr	x16, [x22, #8]
	br	x16

	.globl _fwdprobe_spy_registers
	.p2align 2
_fwdprobe_spy_registers:
	adrp	x0, _fwdprobe_spy_regs@PAGE
	add	x0, x0, _fwdprobe_spy_regs@PAGEOFF
	ret

	// Their async function pointers: the entry, and a context large enough for the header the
	// caller writes into it (parent and resume function), which is all these use.
	.section __DATA,__data
	.globl _fwdprobe_spyTu
	.p2align 2
_fwdprobe_spyTu:
	.long	_fwdprobe_spy - _fwdprobe_spyTu
	.long	64

	.globl _fwdprobe_spy_voidTu
	.p2align 2
_fwdprobe_spy_voidTu:
	.long	_fwdprobe_spy_void - _fwdprobe_spy_voidTu
	.long	64

	.p2align 3
_fwdprobe_spy_regs:
	.space	96

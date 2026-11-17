// The handful of AArch64 instructions the layer's code is made of, encoded by hand. Every one that
// names another address takes it as an absolute and works out the PC-relative part itself, so a
// unit writes what it means -- this slot, that tail -- and the arithmetic is here once.
#ifndef OSLIFT_MKLAYER_ARM64_H
#define OSLIFT_MKLAYER_ARM64_H

#include <stdint.h>

static inline uint32_t adrp(unsigned rd, int64_t pc, int64_t target) {
	int64_t imm = ((target & ~0xfffLL) - (pc & ~0xfffLL)) >> 12;
	return 0x90000000u | (uint32_t)((imm & 3) << 29) | (uint32_t)((imm >> 2 & 0x7ffff) << 5) | rd;
}
static inline uint32_t add_imm(unsigned rd, unsigned rn, unsigned imm12) {
	return 0x91000000u | (imm12 << 10) | (rn << 5) | rd;
}
static inline uint32_t b_to(int64_t pc, int64_t target) {
	return 0x14000000u | (uint32_t)(((target - pc) >> 2) & 0x3ffffff);
}
static inline uint32_t movz_w(unsigned rd, unsigned imm16) {
	return 0x52800000u | (imm16 << 5) | rd;
}
static inline uint32_t ldr_x(unsigned rt, unsigned rn, unsigned off) {
	return 0xf9400000u | ((off >> 3) << 10) | (rn << 5) | rt;
}
static inline uint32_t br_x(unsigned rn) {
	return 0xd61f0000u | (rn << 5);
}
static inline uint32_t blr_x(unsigned rn) {
	return 0xd63f0000u | (rn << 5);
}
// ldur xt, [xn, #simm9]: a word at a negative offset, the value witnesses before a metadata.
static inline uint32_t ldur_x(unsigned rt, unsigned rn, int off) {
	return 0xf8400000u | ((uint32_t)(off & 0x1ff) << 12) | (rn << 5) | rt;
}
static inline uint32_t ldr_w(unsigned rt, unsigned rn, unsigned off) {
	return 0xb9400000u | ((off >> 2) << 10) | (rn << 5) | rt;
}
static inline uint32_t str_x(unsigned rt, unsigned rn, unsigned off) {
	return 0xf9000000u | ((off >> 3) << 10) | (rn << 5) | rt;
}
// movz xd, #imm16, lsl #(16 * hw).
static inline uint32_t movz_x(unsigned rd, unsigned imm16, unsigned hw) {
	return 0xd2800000u | (hw << 21) | (imm16 << 5) | rd;
}
// mov xd, xm, which is orr xd, xzr, xm.
static inline uint32_t mov_x(unsigned rd, unsigned rm) {
	return 0xaa0003e0u | (rm << 16) | rd;
}

// The rest are for code that loops over a value's bytes, whose branches are counted in
// instructions from the branch: `from` and `to` are indices into the same sequence.
static inline uint32_t cbz_x(unsigned rt, int from, int to) {
	return 0xb4000000u | (uint32_t)((to - from) & 0x7ffff) << 5 | rt;
}
static inline uint32_t cbz_w(unsigned rt, int from, int to) {
	return 0x34000000u | (uint32_t)((to - from) & 0x7ffff) << 5 | rt;
}
static inline uint32_t cbnz_w(unsigned rt, int from, int to) {
	return 0x35000000u | (uint32_t)((to - from) & 0x7ffff) << 5 | rt;
}
static inline uint32_t b_rel(int from, int to) {
	return 0x14000000u | ((uint32_t)(to - from) & 0x3ffffff);
}
// ldrb wt, [xn], #1 and strb wt, [xn], #1; ldrb wt, [xn].
static inline uint32_t ldrb_post(unsigned rt, unsigned rn) { return 0x38401400u | (rn << 5) | rt; }
static inline uint32_t strb_post(unsigned rt, unsigned rn) { return 0x38001400u | (rn << 5) | rt; }
static inline uint32_t ldrb(unsigned rt, unsigned rn) { return 0x39400000u | (rn << 5) | rt; }
// orr, and, eor and bic (rn & ~rm) of w registers.
static inline uint32_t orr_w(unsigned rd, unsigned rn, unsigned rm) {
	return 0x2a000000u | (rm << 16) | (rn << 5) | rd;
}
static inline uint32_t and_w(unsigned rd, unsigned rn, unsigned rm) {
	return 0x0a000000u | (rm << 16) | (rn << 5) | rd;
}
static inline uint32_t eor_w(unsigned rd, unsigned rn, unsigned rm) {
	return 0x4a000000u | (rm << 16) | (rn << 5) | rd;
}
static inline uint32_t bic_w(unsigned rd, unsigned rn, unsigned rm) {
	return 0x0a200000u | (rm << 16) | (rn << 5) | rd;
}
static inline uint32_t sub_imm(unsigned rd, unsigned rn, unsigned imm12) {
	return 0xd1000000u | (imm12 << 10) | (rn << 5) | rd;
}
static inline uint32_t add_x(unsigned rd, unsigned rn, unsigned rm) {
	return 0x8b000000u | (rm << 16) | (rn << 5) | rd;
}
// mov wd, wzr; and cset wd, eq or ne after a compare.
static inline uint32_t mov_w_zero(unsigned rd) { return 0x2a1f03e0u | rd; }
static inline uint32_t cset_eq(unsigned rd) { return 0x1a9f17e0u | rd; }
static inline uint32_t cset_ne(unsigned rd) { return 0x1a9f07e0u | rd; }
// cmp wn, #0.
static inline uint32_t cmp_w_zero(unsigned rn) { return 0x7100001fu | (rn << 5); }
// stp and ldp of two x registers at a signed offset, a multiple of 8.
static inline uint32_t stp_x(unsigned rt, unsigned rt2, unsigned rn, int off) {
	return 0xa9000000u | (uint32_t)((off / 8) & 0x7f) << 15 | (rt2 << 10) | (rn << 5) | rt;
}
static inline uint32_t ldp_x(unsigned rt, unsigned rt2, unsigned rn, int off) {
	return 0xa9400000u | (uint32_t)((off / 8) & 0x7f) << 15 | (rt2 << 10) | (rn << 5) | rt;
}

#endif

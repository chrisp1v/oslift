// Where in this OS's libswiftCore each Swift runtime relaxation goes, and what it writes there.
//
// Two sides read this. shim/swift_witness_patch.c runs the scans over the running OS's
// libswiftCore at load and writes what they answer; tools/tryrelax.c runs the same scans over a
// libswiftCore extracted from a shared cache, on a Mac, and tools/relaxcheck.py holds each OS's
// answer to the sites a person read in that OS's disassembly. Header-only and pure -- words in,
// rewrites out, nothing written and nothing printed -- so what the Mac checks is the code that
// ships rather than a copy of it, and the shim carries no harness.
//
// Every scan matches instruction shapes and relative distances, never addresses. That is what is
// supposed to carry them across OS versions, and it is a claim about each version that only a
// scan of that version's code can make good, which is what tools/relaxcheck.py is for.
#ifndef OSLIFT_SWIFT_WITNESS_SCAN_H
#define OSLIFT_SWIFT_WITNESS_SCAN_H

#include <stddef.h>
#include <stdint.h>

// Field accessors, so a match can insist the instructions talk about the same register.
#define RT(w) ((w) & 0x1F)
#define RD(w) ((w) & 0x1F)
#define RN(w) (((w) >> 5) & 0x1F)
#define RM(w) (((w) >> 16) & 0x1F)

#define NOP 0xD503201Fu

static inline int is_cbz64(uint32_t w) { return (w & 0xFF000000u) == 0xB4000000u; }
static inline int is_subs_reg64(uint32_t w) { return (w & 0xFFE00000u) == 0xEB000000u; }
static inline int is_ccmp_reg64(uint32_t w) { return (w & 0xFFE00C10u) == 0xFA400000u; }
static inline int is_bcond_any(uint32_t w) { return (w & 0xFF000010u) == 0x54000000u; }
static inline int is_bcond(uint32_t w, uint32_t cond) {
	return is_bcond_any(w) && (w & 0xF) == cond;
}
#define COND_HS 0x2u
#define COND_LS 0x9u

// and Wd, Wn, #0x1f
static inline int is_and_imm_1f(uint32_t w) { return (w & 0xFFFFFC00u) == 0x12001000u; }
// cmp Wn, #imm, with no shift
static inline int is_cmp_imm32(uint32_t w, unsigned imm) {
	return (w & 0xFFC00000u) == 0x71000000u && ((w >> 10) & 0xFFFu) == imm && RD(w) == 31;
}
// ccmp Wn, #0x1f, #4, cs
static inline int is_ccmp_1f_cs(uint32_t w) { return (w & 0xFFFFFC1Fu) == 0x7A5F2804u; }
static inline int is_bne(uint32_t w) { return (w & 0xFF00001Fu) == 0x54000001u; }
static inline int is_b(uint32_t w) { return (w >> 26) == 0x05u; }
// add Xd, sp, #imm
static inline int is_add_sp(uint32_t w) { return (w & 0xFF8003E0u) == 0x910003E0u; }
// strb Wt, [Xn, #0x10]
static inline int is_strb_16(uint32_t w) {
	return (w & 0xFFC00000u) == 0x39000000u && ((w >> 10) & 0xFFFu) == 0x10;
}
// ldrh Wt, [Xn, #imm] or ldurh Wt, [Xn, #simm]
static inline int is_ldrh_any(uint32_t w) {
	return (w & 0xFFC00000u) == 0x79400000u || (w & 0xFFE00C00u) == 0x78400000u;
}
static inline int is_cbz32(uint32_t w) { return (w & 0xFF000000u) == 0x34000000u; }
static inline int is_beq(uint32_t w) { return (w & 0xFF00001Fu) == 0x54000000u; }
// movz Xd, #0 -- the destination is irrelevant, the immediate is not.
static inline int is_movz_zero64(uint32_t w) { return (w & 0xFFFFFFE0u) == 0xD2800000u; }
static inline int is_bl(uint32_t w) { return (w & 0xFC000000u) == 0x94000000u; }
// ldr Wt, [Xn, #imm], unsigned offset
static inline int is_ldr_w_imm(uint32_t w) { return (w & 0xFFC00000u) == 0xB9400000u; }
// sub Wd, Wn, #1 with Wd and Wn the same register
static inline int is_sub_one32(uint32_t w, unsigned reg) {
	return (w & 0xFFFFFC00u) == 0x51000400u && RD(w) == reg && RN(w) == reg;
}
// ldp X2, X3, [Xn, #imm], signed offset: the two halves of a StringRef, as a call's arguments
static inline int is_ldp_x2_x3(uint32_t w) {
	return (w & 0xFFC00000u) == 0xA9400000u && RT(w) == 2 && ((w >> 10) & 0x1F) == 3;
}
// mov X0, Xm, which is orr X0, XZR, Xm
static inline int is_mov_x0(uint32_t w, unsigned from) {
	return (w & 0xFFE0FFFFu) == 0xAA0003E0u && RM(w) == from;
}
// movz W1, #imm, with no shift
static inline int is_movz_w1(uint32_t w) { return (w & 0xFFE0001Fu) == 0x52800001u; }
static inline int is_adrp(uint32_t w) { return (w & 0x9F000000u) == 0x90000000u; }
// ldr Xt, [Xn, #imm], unsigned offset
static inline int is_ldr_x_imm(uint32_t w) { return (w & 0xFFC00000u) == 0xF9400000u; }
// add Xd, Xn, #imm, with no shift
static inline int is_add_x_imm(uint32_t w) { return (w & 0xFFC00000u) == 0x91000000u; }
#define MOV_X6_X16 0xAA1003E6u
#define PACIZA_X16 0xDAC123F0u
#define MOVZ_X2_0 0xD2800002u
#define PACIBSP 0xD503237Fu
// blraaz Xn, or blr Xn where code is not signed
static inline int is_blr_to(uint32_t w, unsigned reg) {
	return (w == (0xD63F081Fu | (reg << 5))) || (w == (0xD63F0000u | (reg << 5)));
}

// The page an adrp at word `at` of text starting at `text_addr` leads to.
static inline uint64_t adrp_page(uint64_t text_addr, size_t at, uint32_t w) {
	int64_t imm = (int64_t)((((w >> 5) & 0x7FFFFu) << 2) | ((w >> 29) & 3u));
	if (imm & (1 << 20)) {
		imm -= 1 << 21;
	}
	uint64_t pc = text_addr + at * sizeof(uint32_t);
	return (pc & ~(uint64_t)0xFFF) + (uint64_t)(imm * 4096);
}

static inline int32_t branch_offset19(uint32_t w) {
	int32_t imm = (int32_t)((w >> 5) & 0x7FFFF);
	if (imm & (1 << 18)) {
		imm -= 1 << 19;
	}
	return imm * 4;
}

// Where the 19-bit branch at word `at` leads, as a word index, or -1 when that is outside the
// `words` scanned: a scan that followed it would be reading memory it was not given.
static inline ptrdiff_t branch_target19(const uint32_t *text, size_t words, size_t at) {
	ptrdiff_t target = (ptrdiff_t)at + branch_offset19(text[at]) / (int32_t)sizeof(uint32_t);
	return target >= 0 && (size_t)target < words ? target : -1;
}

// The encoders take word indices into the scanned text rather than addresses. A rewrite goes back
// at the index it was found at, so the distance between two words is the same in the copy a scan
// reads as in the image it patches, and the same on the Mac as on the device.
static inline uint32_t encode_bcond(size_t at, size_t target, uint32_t cond) {
	int32_t imm = (int32_t)((ptrdiff_t)target - (ptrdiff_t)at);
	return 0x54000000u | ((uint32_t)(imm & 0x7FFFF) << 5) | cond;
}

static inline uint32_t encode_b(size_t at, size_t target) {
	int32_t imm = (int32_t)((ptrdiff_t)target - (ptrdiff_t)at);
	return 0x14000000u | ((uint32_t)imm & 0x03FFFFFFu);
}

static inline uint32_t encode_cbz64(size_t at, size_t target, unsigned reg) {
	int32_t imm = (int32_t)((ptrdiff_t)target - (ptrdiff_t)at);
	return 0xB4000000u | ((uint32_t)(imm & 0x7FFFF) << 5) | reg;
}

// The same store with WZR as its source, so the flag is cleared instead of set.
static inline uint32_t with_zero_source(uint32_t store) { return (store & ~0x1Fu) | 31u; }

static inline uint32_t encode_cmp_imm1(unsigned reg) { return 0x7100041Fu | (reg << 5); }

// What a scan answers: every rewrite it would make, and enough about what it saw to tell "not in
// this image" from "in it, but not the shape this was reasoned about". More sites than this is
// already more than any OS has been measured to have.
#define OSLIFT_SCAN_MAX 8

struct oslift_rewrite {
	size_t at;          // the first word replaced, as an index into the text scanned
	unsigned count;     // how many words, at most four
	uint32_t words[4];  // what they become
	size_t site;        // the word the log names the site by
	size_t target;      // where the rewritten branch now leads
};

struct oslift_scan {
	// Sequences of the shape matched, before the checks that can still turn one away. Each scan's
	// comment says which checks those are.
	int candidates;
	int count;
	struct oslift_rewrite rewrite[OSLIFT_SCAN_MAX];
	// Why the last candidate was turned away, or that none matched at all.
	const char *why;
	// Set when the code was found and is a shape this relaxation recognises as one it does not
	// apply to, which is an answer rather than a failure to find one; `why` says what shape.
	int inapplicable;
	// The lookup scan's anchor, the requirement loop's kind check, and how many the text holds.
	int anchors;
	size_t anchor;
	// A data address a scan found, for a patch that writes a pointer there rather than words into
	// the text: in the address space of the `text_addr` the scan was given.
	uint64_t slot;
};

static inline void oslift_scan_reset(struct oslift_scan *scan) {
	scan->candidates = 0;
	scan->count = 0;
	scan->why = "no instruction sequence matched";
	scan->inapplicable = 0;
	scan->anchors = 0;
	scan->anchor = 0;
	scan->slot = 0;
}

static inline void oslift_scan_add(struct oslift_scan *scan, size_t at, const uint32_t *words,
                                   unsigned count, size_t site, size_t target) {
	if (scan->count >= OSLIFT_SCAN_MAX) {
		return;
	}
	struct oslift_rewrite *r = &scan->rewrite[scan->count++];
	r->at = at;
	r->count = count;
	for (unsigned k = 0; k < count; k++) {
		r->words[k] = words[k];
	}
	r->site = site;
	r->target = target;
}

// Makes instantiateWitnessTable skip a requirement descriptor the loader could not place, as it
// already skips a NULL one. From 17.0:
//
//     CBZ   X15, continue      ; NULL requirement descriptor -> skipped
//     SUBS  X16, X15, X28      ; else index into the protocol's own requirements
//     CCMP  X15, X11, #2, CS
//     B.HS  fatalError         -> B.HS continue
//
// iOS 16.5 compiles the same bound check with the comparison the other way round, which inverts
// the branch with it, and 15.0 the same way as 16.5:
//
//     CBZ   X0,  continue
//     SUBS  X16, X0, X12
//     CCMP  X10, X0, #0, CS    ; the limit against the descriptor, not the descriptor against it
//     B.LS  fatalError         -> B.LS continue
//
// So the operand position and the condition are matched as a *pair*. Either on its own would be a
// looser matcher than this needs to be: b.hs and b.ls after a ccmp are both ordinary, and it is
// the pairing that says this particular ccmp is comparing a requirement index against a count.
//
// A candidate is a sequence of that shape whose cbz lands inside the text. The function holds one
// such check; finding two means one of them is not it, and the caller patches neither.
static inline void oslift_scan_witness_check(const uint32_t *text, size_t words,
                                             struct oslift_scan *out) {
	oslift_scan_reset(out);
	for (size_t i = 0; i + 3 < words; i++) {
		if (!is_cbz64(text[i]) || !is_subs_reg64(text[i + 1]) || !is_ccmp_reg64(text[i + 2]) ||
		    !is_bcond_any(text[i + 3])) {
			continue;
		}
		// The cbz and the subs must be testing the same register -- the requirement descriptor.
		unsigned reg = RT(text[i]);
		if (RN(text[i + 1]) != reg) {
			continue;
		}
		uint32_t cond;
		if (RN(text[i + 2]) == reg) {
			cond = COND_HS;
		} else if (RM(text[i + 2]) == reg) {
			cond = COND_LS;
		} else {
			continue;
		}
		if (!is_bcond(text[i + 3], cond)) {
			continue;
		}
		ptrdiff_t skip = branch_target19(text, words, i);
		if (skip < 0) {
			continue;
		}
		out->candidates++;
		// The same condition, a new target: the branch that went to fatalError goes to the
		// continue the NULL case already uses.
		uint32_t word = encode_bcond(i + 3, (size_t)skip, cond);
		oslift_scan_add(out, i + 3, &word, 1, i + 3, (size_t)skip);
	}
}

// That immediate is how many requirement kinds the runtime knows, so it is a per-version number
// and not a constant: 15.0 and 16.5 bound at 4 and 17.0 at 5, Swift having gained a kind
// (SameShape) in 5.9. Both are accepted, and nothing else in the sequence differs.
#define REQUIREMENT_KINDS_MIN 4
#define REQUIREMENT_KINDS_MAX 5

// Whether the four words at `i` are a requirement's kind check:
//
//     AND   W8, W8, #0x1f      ; the requirement's kind out of its flags
//     CMP   W8, #5             ; 17.0; 15.0 and 16.5 compare against 4
//     CCMP  W8, #0x1f, #4, CS  ; ... or it is the Layout kind, which is 0x1f
//     B.NE  unknown kind
//
// One register throughout, read and written in place: anything else is not the sequence the
// patches were reasoned about.
static inline int oslift_is_kind_check(const uint32_t *text, size_t words, size_t i) {
	if (i + 3 >= words || !is_and_imm_1f(text[i]) || !is_ccmp_1f_cs(text[i + 2]) ||
	    !is_bne(text[i + 3])) {
		return 0;
	}
	int kinds = 0;
	for (unsigned k = REQUIREMENT_KINDS_MIN; k <= REQUIREMENT_KINDS_MAX; k++) {
		kinds |= is_cmp_imm32(text[i + 1], k);
	}
	unsigned reg = RD(text[i]);
	return kinds && RN(text[i]) == reg && RN(text[i + 1]) == reg && RN(text[i + 2]) == reg;
}

// How far past the kind check the requirement loop and its per-kind arms extend. Measured on 17.0,
// where the three tag tests sit 0x310, 0xe34 and 0x1020 bytes past it, a fourth of the same shape
// whose outcomes are neither the null path at 0x1518, and the next anywhere in the runtime 0x9148
// away. 15.0's three sit 0x1d8, 0x6b4 and 0x8cc past theirs and the next 0x6d98 away; 16.5's
// 0x1d8, 0x6b4 and 0x8d4, and 0x6ac4.
#define REQUIREMENT_LOOP_SPAN (0x2000 / 4)

// Treats a failed type lookup inside a requirement check as an unresolved type rather than an
// error, which is what lets a requirement naming an associated type this OS does not declare pass
// while every requirement whose types do resolve is still compared. Each site tests a three-way
// tag -- 0 a type, 1 a TypeLookupError, anything else already nulls the type -- and the same-type
// arm compares null against null and calls the requirement satisfied:
//
//     LDRH  Wt, [tag]
//     CBZ   Wt, hasType
//     CMP   Wt, #1          -> NOP          (when the branch leads to the null path)
//     B.NE  null            -> B null
//
//     CMP   Wt, #1                          (when the fallthrough is the null path)
//     B.EQ  error           -> NOP
//
// The sites are found relative to the kind check, which is what identifies the function: the shape
// alone also occurs in unrelated code. The first kind check in the text is the anchor, and how many
// there are is reported beside it: 17.0 has two, the second its pack-requirement path 0x16c
// further into the same function, whose span holds the same three sites.
//
// A candidate is a tag test inside the span; it becomes a rewrite only if one of its two outcomes
// is the null path.
static inline void oslift_scan_lookup_errors(const uint32_t *text, size_t words,
                                             struct oslift_scan *out) {
	oslift_scan_reset(out);
	for (size_t i = 0; i + 3 < words; i++) {
		if (oslift_is_kind_check(text, words, i)) {
			if (!out->anchors) {
				out->anchor = i;
			}
			out->anchors++;
		}
	}
	if (!out->anchors) {
		out->why = "no requirement kind check";
		return;
	}

	size_t anchor = out->anchor;
	size_t end = anchor + REQUIREMENT_LOOP_SPAN;
	if (end > words - 4) {
		end = words - 4;
	}
	for (size_t i = anchor; i < end; i++) {
		if (!is_ldrh_any(text[i]) || !is_cbz32(text[i + 1]) ||
		    !is_cmp_imm32(text[i + 2], 1) || !(is_bne(text[i + 3]) || is_beq(text[i + 3]))) {
			continue;
		}
		unsigned tag = RT(text[i]);
		if (RT(text[i + 1]) != tag || RN(text[i + 2]) != tag) {
			continue;
		}
		out->candidates++;
		ptrdiff_t target = branch_target19(text, words, i + 3);
		size_t fall = i + 4;
		// One of the two outcomes has to be the null path, or this is not a tag test.
		if (is_bne(text[i + 3]) && target >= 0 && is_movz_zero64(text[target])) {
			uint32_t new_words[2] = {NOP, encode_b(i + 3, (size_t)target)};
			oslift_scan_add(out, i + 2, new_words, 2, i, (size_t)target);
		} else if (is_beq(text[i + 3]) && is_movz_zero64(text[fall])) {
			uint32_t nop = NOP;
			oslift_scan_add(out, i + 3, &nop, 1, i, fall);
		} else {
			out->why = "a tag test with neither outcome the null path";
		}
	}
}

// What the unknown-kind block ends in, when it is not an unwind this patch can enter.
#define UNWIND_NOT_FOUND -1
#define UNWIND_RETURNS -2

// The instruction to enter the compiler's own unwind at, as a word index, or a negative
// UNWIND_* if this block is not the shape the patch depends on. *flag_store is the block's own
// store of the error flag, which is where the flag's register and byte offset come from rather
// than being assumed. Entering the unwind one instruction past that store leaves the flag clear,
// so the loop moves on to the next requirement; deriving the target this way is also what keeps
// the pack-requirement copy of the code, whose unwind decides on a register instead, from
// matching.
//
// UNWIND_RETURNS is a block that branches away straight from the flag store, with nothing
// restored in between. On 15.0 and 16.5 that branch is _checkGenericRequirements' own epilogue
// (`ldp fp, lr` ... `retab`, 0x1851302a4 in 15.0's cache): the requirement loop and the check are
// one function there, and the unknown kind returns its error from it. Entering that with the flag
// clear would return "satisfied" for every requirement after the skipped one, unchecked, and
// without the generic arguments and witness tables they add -- so it is told apart, not patched.
static inline ptrdiff_t unwind_entry(const uint32_t *text, size_t words, size_t block,
                                     uint32_t *flag_store) {
	unsigned flag_reg = 32;
	for (size_t w = block; w < words && w < block + 16; w++) {
		if (is_strb_16(text[w])) {
			flag_reg = RT(text[w]);
			*flag_store = text[w];
		}
		if (!is_b(text[w])) {
			continue;
		}
		if (w > block && flag_reg != 32 && text[w - 1] == *flag_store) {
			return UNWIND_RETURNS;
		}
		// An unwind that carries the outcome in the register it restores would read the skip as
		// a failure, so the flag must have been stored from a different register.
		if (w == block || !is_add_sp(text[w - 1]) || flag_reg == 32 ||
		    RD(text[w - 1]) == flag_reg) {
			return UNWIND_NOT_FOUND;
		}
		return (ptrdiff_t)w - 1;
	}
	return UNWIND_NOT_FOUND;
}

// Skips a requirement whose flags word is exactly SameType -- kind 1, no key argument, not a pack
// -- before its subject is resolved. Such a requirement contributes neither a generic argument nor
// a witness table, so not checking one is lossless where failing to resolve it loses the whole
// type. The masked kind is dead afterwards (the switch reloads the flags) and the switch already
// has a default case, so dropping the AND and the hasKnownKind test costs nothing:
//
//     LDR  W8, [X23]           ; requirement flags
//     AND  W8, W8, #0x1F       -> CMP  W8, #1
//     CMP  W8, #5              -> B.NE <on to the instruction after this block>
//     CCMP W8, #0x1F, #4, CS   -> STRB WZR, [X21, #0x10]
//     B.NE unknownKind         -> B    <the compiler's own unwind for this point>
//
// The store is not optional: the returned optional's has-value flag is uninitialised on entry and
// written only by whichever arm handles the requirement.
//
// A candidate is a kind check whose B.NE lands inside the text; it becomes a rewrite only if the
// block it leads to has the unwind_entry shape. When every candidate's block returns instead, as
// on 15.0 and 16.5, the scan says the relaxation does not apply to this runtime: that is a shape
// it recognises and declines, not one it failed to find.
static inline void oslift_scan_sametype(const uint32_t *text, size_t words,
                                        struct oslift_scan *out) {
	oslift_scan_reset(out);
	int returning = 0;
	for (size_t i = 0; i + 3 < words; i++) {
		if (!oslift_is_kind_check(text, words, i)) {
			continue;
		}
		ptrdiff_t block = branch_target19(text, words, i + 3);
		if (block < 0) {
			continue;
		}
		out->candidates++;
		uint32_t flag_store = 0;
		ptrdiff_t entry = unwind_entry(text, words, (size_t)block, &flag_store);
		if (entry == UNWIND_RETURNS) {
			returning++;
			continue;
		}
		if (entry < 0) {
			out->why = "the unknown-kind block is not the expected shape";
			continue;
		}
		unsigned reg = RD(text[i]);
		uint32_t new_words[4] = {encode_cmp_imm1(reg), encode_bcond(i + 1, i + 4, 0x1),
		                         with_zero_source(flag_store), encode_b(i + 3, (size_t)entry)};
		oslift_scan_add(out, i, new_words, 4, i, (size_t)entry);
	}
	if (returning && returning == out->candidates) {
		out->inapplicable = 1;
		out->why = "the requirement check returns an unknown kind's error from "
		           "_checkGenericRequirements itself, so there is no per-requirement unwind to "
		           "skip into";
	}
}

// Not a relaxation but the opposite: makes Demangler::demangleType fail on a name it cannot read
// to the end, where it answers with the last type it did read. It reads a type name one operator at
// a time onto a node stack, and when an operator fails -- a symbolic reference the resolver turns
// down, a marker this demangler has no case for -- it leaves the loop by the same exit as a name
// read to the end and returns the top of the stack. So "{HStack}y...GSi{zero record}y..." comes
// back as Swift.Int, and an app given the wrong type's metadata faults somewhere that says nothing
// about the name. The same function, from 15.0, 16.5 and 17.0:
//
//     BL    demangleOperator
//     CBZ   X0, popNode          -> CBZ X0, unreadable
//     ...                        ; push it, and loop while Pos < Text.size()
//   popNode:
//     LDR   W8, [X19, #0x60]     ; NodeStack's size
//     CBZ   W8, unreadable
//     SUB   W8, W8, #1           ; ... take the top node and return it, or if it is null:
//   unreadable:
//     LDP   X2, X3, [X19, #0x38] ; Text
//     MOV   X0, X19
//     MOV   W1, #Suffix          ; 0xbe on 15.0, 0xc8 on 16.5, 0xd2 on 17.0
//     BL    NodeFactory::createNode(Kind, StringRef)
//
// The rewrite sends a failed operator where a name with nothing readable at its start already
// goes: a Suffix node holding the whole text. That is no new answer for any caller -- each of the
// six in the runtime already gets it for a name whose first operator fails -- and the type decoder
// has no case for Suffix, so a lookup answers "unexpected kind" and null. Nodes left on the stack
// go when DemangleInitRAII restores the demangler's state, as they do after any name.
//
// A candidate is a call whose null result is tested by the next instruction, leading to a pop of
// that shape whose empty case builds a node from the text. The runtime holds one; finding two
// means one is code this was never reasoned about, and the caller patches neither.
static inline void oslift_scan_partial_demangle(const uint32_t *text, size_t words,
                                                struct oslift_scan *out) {
	oslift_scan_reset(out);
	for (size_t i = 0; i + 1 < words; i++) {
		if (!is_bl(text[i]) || !is_cbz64(text[i + 1]) || RT(text[i + 1]) != 0) {
			continue;
		}
		ptrdiff_t pop = branch_target19(text, words, i + 1);
		if (pop <= (ptrdiff_t)(i + 1) || (size_t)pop + 2 >= words ||
		    !is_ldr_w_imm(text[pop])) {
			continue;
		}
		unsigned count = RT(text[pop]), demangler = RN(text[pop]);
		if (!is_cbz32(text[pop + 1]) || RT(text[pop + 1]) != count ||
		    !is_sub_one32(text[pop + 2], count)) {
			continue;
		}
		ptrdiff_t unreadable = branch_target19(text, words, (size_t)pop + 1);
		if (unreadable < 0 || (size_t)unreadable + 3 >= words ||
		    !is_ldp_x2_x3(text[unreadable]) || RN(text[unreadable]) != demangler ||
		    !is_mov_x0(text[unreadable + 1], demangler) || !is_movz_w1(text[unreadable + 2]) ||
		    !is_bl(text[unreadable + 3])) {
			continue;
		}
		out->candidates++;
		uint32_t word = encode_cbz64(i + 1, (size_t)unreadable, 0);
		oslift_scan_add(out, i + 1, &word, 1, i + 1, (size_t)unreadable);
	}
}

// How far into swift_getTypeByMangledNameImpl its call to demangleType is looked for: 0x1fc bytes
// in on 15.0 and 0x1f4 on 16.5 and 17.0. getTypeByMangledNodeImpl, which calls no demangleType,
// sits 0x4e4, 0x4ec and 0x53c bytes before it, so a window this size never reaches from the one
// into the other.
#define LOOKUP_IMPL_SPAN (0x400 / 4)
// How far before the demangle fix's site demangleType starts: 0x108 bytes on 15.0 and 16.5, 0x110
// on 17.0.
#define DEMANGLE_TYPE_SPAN (0x200 / 4)
// How far past the wrapper's load of its override the call through it is: 0x26 words on 17.0.
#define OVERRIDE_CALL_SPAN 0x80

// Where the runtime keeps its own override of swift_getTypeByMangledName, so the shim can be that
// override. Every mangled-name lookup in the process passes this wrapper: the app's through
// swift_getTypeByMangledNameInContext, and the runtime's own for an associated type, an opaque
// type's underlying type, a requirement's subject and a field's type -- the ones no interpose
// reaches, and the ones SwiftUI depends on, since it gets a view's Body as an associated type
// whose opaque underlying type is a name. The wrapper, from 15.0, 16.5 and 17.0:
//
//     MOV   X2, #0
//     BL    swift_once            ; its Override, filled once from the override section
//     ADRP  X8, Override@PAGE
//     LDR   X26, [X8, Override@PAGEOFF]
//     ...
//     ADRP  X16, swift_getTypeByMangledNameImpl@PAGE
//     ADD   X16, X16, swift_getTypeByMangledNameImpl@PAGEOFF
//     PACIZA X16
//     MOV   X6, X16               ; the runtime's own implementation, handed to the override
//     ...
//     BLRAAZ X26                  ; the override, with the lookup's own arguments and x8
//
// swift_getTypeByMangledNode's wrapper is the same code with its own slot and implementation, so
// the one is told from the other by its implementation: getTypeByMangledNameImpl calls
// demangleType, whose operator loop the demangle fix found at `demangle_site`, and
// getTypeByMangledNodeImpl is handed a node and does not. On 15.0 the wrapper is not exported,
// which is why it is found this way rather than by name.
//
// A candidate is a wrapper of that shape. The scan answers with the one whose implementation calls
// demangleType, as a rewrite of no words whose site is the load of the slot and whose target is the
// implementation, and the slot's address in out->slot.
static inline void oslift_scan_lookup_override(const uint32_t *text, size_t words,
                                               uint64_t text_addr, size_t demangle_site,
                                               struct oslift_scan *out) {
	oslift_scan_reset(out);
	if (demangle_site >= words) {
		out->why = "no demangle site to tell the lookup wrapper by";
		return;
	}
	for (size_t i = 1; i + 2 < words; i++) {
		if (!is_bl(text[i]) || text[i - 1] != MOVZ_X2_0 || !is_adrp(text[i + 1]) ||
		    !is_ldr_x_imm(text[i + 2]) || RN(text[i + 2]) != RD(text[i + 1])) {
			continue;
		}
		unsigned override = RT(text[i + 2]);
		size_t impl = 0, call = 0;
		for (size_t k = i + 3; k + 3 < words && k < i + OVERRIDE_CALL_SPAN && !call; k++) {
			if (text[k] == MOV_X6_X16 && k >= 3 && is_adrp(text[k - 3]) && RD(text[k - 3]) == 16 &&
			    is_add_x_imm(text[k - 2]) && RD(text[k - 2]) == 16 && RN(text[k - 2]) == 16 &&
			    text[k - 1] == PACIZA_X16) {
				uint64_t page = adrp_page(text_addr, k - 3, text[k - 3]);
				uint64_t at = page + ((text[k - 2] >> 10) & 0xFFF);
				if (at >= text_addr && at < text_addr + words * sizeof(uint32_t) && !(at & 3)) {
					impl = (size_t)((at - text_addr) / sizeof(uint32_t));
				}
			}
			if (impl && is_blr_to(text[k], override)) {
				call = k;
			}
		}
		if (!call) {
			continue;
		}
		out->candidates++;
		// Whether the implementation calls the function the demangle site is in.
		int calls_demangler = 0;
		for (size_t k = impl; k < words && k < impl + LOOKUP_IMPL_SPAN && !calls_demangler; k++) {
			if (k > impl && text[k] == PACIBSP) {
				break;
			}
			if (!is_bl(text[k])) {
				continue;
			}
			int32_t imm = (int32_t)(text[k] << 6) >> 6;
			ptrdiff_t callee = (ptrdiff_t)k + imm;
			calls_demangler = callee <= (ptrdiff_t)demangle_site &&
			                  callee + DEMANGLE_TYPE_SPAN > (ptrdiff_t)demangle_site;
		}
		if (!calls_demangler) {
			continue;
		}
		out->slot = adrp_page(text_addr, i + 1, text[i + 1]) +
		            ((text[i + 2] >> 10) & 0xFFF) * sizeof(uint64_t);
		oslift_scan_add(out, i + 2, NULL, 0, i + 2, impl);
	}
	if (out->candidates && !out->count) {
		out->why = "no lookup wrapper's implementation calls demangleType";
	}
}

#endif

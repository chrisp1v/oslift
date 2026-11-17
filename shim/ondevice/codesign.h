// An ad-hoc code signature, written in place of spawning ldid.
//
// A jailbroken device will not load an unsigned Mach-O, and the kernel checks each page against
// the signature's hash for that page on first touch. An executable's cdhash has to be in the
// jailbreak's dynamic trustcache too; a dylib under /var/jb loads on the ad-hoc signature alone
// (dyldhook/oslift_build.c has the measurement). ldid is a package dependency and does this, but
// it is a process away, and every offset it needs is already known to whatever wrote the file.
//
// oslift_codesign_size says how much room to leave at the end of __LINKEDIT for a file of a given
// length; oslift_codesign_write fills it and hands back the cdhash, which a trustcache entry for an
// executable needs.
#ifndef OSLIFT_CODESIGN_H
#define OSLIFT_CODESIGN_H

#include <stddef.h>
#include <stdint.h>

// Pages are hashed at this size and the CodeDirectory records the shift, not the size.
#define OSLIFT_CS_PAGE_SHIFT 12
// A trustcache entry is 20 bytes, so the SHA-256 cdhash is truncated to that -- 40 hex digits and
// a terminator.
#define OSLIFT_CS_CDHASH_HEX 41

// The bytes a signature needs for a file whose signature begins at `code_limit`, given the
// identifier that will be recorded. Depends only on the length being signed, so it can be worked
// out before the signature region exists.
size_t oslift_codesign_size(uint64_t code_limit, const char *identifier);

// Writes the signature into `buf + code_limit`, which must have at least
// oslift_codesign_size(code_limit, identifier) bytes, and hashes `buf[0..code_limit)` into it.
// `exec_*` describe the executable segment, which for a dylib is __TEXT. `cdhash_hex` receives
// the cdhash, as a trustcache entry holds it. Returns false only if the arguments do not fit the
// region.
_Bool oslift_codesign_write(unsigned char *buf, uint64_t code_limit, size_t region,
                            const char *identifier, uint64_t exec_base, uint64_t exec_limit,
                            char cdhash_hex[OSLIFT_CS_CDHASH_HEX]);

// The executable segment is the process's own main binary: what ldid records for an MH_EXECUTE.
#define OSLIFT_CS_EXECSEG_MAIN_BINARY 0x1u

// The same, for an executable rather than a library: `exec_flags` goes in the CodeDirectory's
// executable-segment flags, which oslift_codesign_write leaves 0.
_Bool oslift_codesign_write_flags(unsigned char *buf, uint64_t code_limit, size_t region,
                                  const char *identifier, uint64_t exec_base, uint64_t exec_limit,
                                  uint64_t exec_flags, char cdhash_hex[OSLIFT_CS_CDHASH_HEX]);

#endif

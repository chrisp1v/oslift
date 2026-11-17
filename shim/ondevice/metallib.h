// Rebuilding a shader library the running OS is too old to load, on the device.
//
// The C port of tools/metaldowngrade.py's extract_modules, graft and downgrade, which the phone
// was measured to run with the same bytes as the Mac (docs/metal-on-device.md). The container work
// is byte manipulation; the bitcode work is Apple's toolchain, spawned: air-opt --air-downgrade
// per module, then air-lld to link the result into a fresh container.
#ifndef OSLIFT_METALLIB_H
#define OSLIFT_METALLIB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "metal_limits.h"

// Runs argv to completion with stdout discarded and stderr written to `stderr_path`, and answers
// the wait status, or -1 if it could not be started. The caller's, because starting the toolchain
// on the device can need a trustcache entry first and on a Mac never does.
typedef int (*oslift_metal_run_fn)(const char *const argv[], const char *stderr_path);

struct oslift_metal_tools {
	// air-opt, or the Mac's metal-opt, which execs it.
	const char *opt;
	// air-lld through a path whose last component is `metallib`. It dispatches on its own name:
	// as air-lld it links for air64-apple-macosx10.11.0 and drops iOS modules, as metallib it
	// writes the container graft expects. The name is the interface, not a flag.
	const char *linker;
	oslift_metal_run_fn run;
};

enum oslift_metallib_result {
	OSLIFT_METALLIB_REBUILT,
	OSLIFT_METALLIB_FAILED,
	// Stopped before finishing, for a reason that may not hold next time: the deadline passed, or
	// a tool could not be started or was killed rather than exiting. Worth trying again.
	OSLIFT_METALLIB_DEFERRED,
};

// Rebuilds `orig` for `row`. On REBUILT, *out is a malloc'd library of *out_len bytes. Otherwise
// `why` says what happened. Intermediate files go in a fresh directory under `tmp_parent`, removed
// before returning. `deadline` is CLOCK_MONOTONIC seconds, checked before each module; 0 for none.
enum oslift_metallib_result oslift_metallib_downgrade(const uint8_t *orig, size_t len,
                                                      const struct oslift_metal_limits *row,
                                                      const struct oslift_metal_tools *tools,
                                                      const char *tmp_parent, double deadline,
                                                      uint8_t **out, size_t *out_len, char *why,
                                                      size_t why_cap);

// What metaldowngrade.py checked with metal-objdump and metal-nm, which are not on the device:
// that every function the original names is still there, and that every tag the original's
// container declared -- its reflection list among them -- still is. False with `why` filled in.
bool oslift_metallib_verify(const uint8_t *orig, size_t orig_len, const uint8_t *rebuilt,
                            size_t rebuilt_len, char *why, size_t why_cap);

// CLOCK_MONOTONIC in seconds, the clock `deadline` is on.
double oslift_metal_now(void);

#endif

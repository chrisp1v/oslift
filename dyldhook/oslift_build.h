// Building the generated layer. The daemon's alone; SpringBoard only needs to know where the layer
// lives, which is oslift_layer.h.
#ifndef OSLIFT_BUILD_H
#define OSLIFT_BUILD_H

#include "oslift_layer.h"

// The layer for `bundle`, built if it is not already there, and the bundle's link pointed at it --
// or removed, on false. Safe to call from the launch window: it returns false rather than blocking
// indefinitely, and a false means launch without the layer rather than do not launch.
//
// On false, *stage names the step that failed, for the daemon's log: the generators' own
// diagnostics go to build.log beside the layer, and this is what says which of them to read.
bool oslift_ensure_layer(const char *bundle, const char **stage);

// The layer for an app extension: the containing app's layer (built over the whole bundle, so it
// already answers the extension's imports), with the extension's own links pointed at it. `stage`
// is as above.
bool oslift_ensure_extension_layer(const char *ext_bundle, const char *app_bundle,
                                   const char **stage);

// Removes every layer built for `bundle_id`, the directory name under OSLIFT_CACHE, so the next
// oslift_ensure_layer builds afresh. A layer whose build lock is held is left and counted in
// *busy. False if there is no such directory.
bool oslift_discard_layers(const char *bundle_id, unsigned *removed, unsigned *busy);

// Where to put a line about the build -- each generator's time, the coverage line, a stand-in
// written -- or NULL for nowhere, which is the default. The daemon has no StandardErrorPath, so a
// write to stderr from here goes nowhere at all. Set it to something that writes wherever the
// caller's own log goes.
extern void (*oslift_layer_log)(const char *line);

// There is deliberately nothing here about the jailbreak's trustcache. A dylib under /var/jb loads
// on its adhoc signature alone, so neither the layer nor a generated stand-in needs an entry, and
// nothing has to put one back after a reboot. oslift_build.c has the measurement. The Metal
// toolchain is executables, which do need entries, and osliftmetal adds them itself when it finds
// the toolchain killed at exec.

// The bundle's shader libraries this OS is too old to load, rebuilt by osliftmetal into
// OSLIFT_METALLIBS where the shim serves them from. For the launch window: works for at most
// `budget` seconds, and whatever is left over goes on the background queue below. True when the
// record beside the layer says every library is accounted for. On false, *stage says why not --
// out of time, no toolchain yet (one is then being fetched), or a failure.
bool oslift_ensure_metallibs(const char *bundle, double budget, const char **stage);

// The same with no time limit, for the prebuild sweep: queued, and run in the background one
// bundle at a time, so a launch never waits behind it.
void oslift_queue_metallibs(const char *bundle);

// Reaps finished background work and starts the next queued bundle. The daemon's loop calls it
// every time round.
void oslift_metal_tick(void);

#endif

// The generated layer: where it lives.
//
// One implementation for every caller. The SpringBoard hook names the bundle's link in
// DYLD_INSERT_LIBRARIES before the app spawns; the daemon builds the layer and points that link at
// it before it resumes the suspended process; the Settings pane names the layer an app's next
// launch will load. They have to agree exactly, so none of them computes a path itself. Building
// the layer is oslift_build.h's, which only the daemon links.
#ifndef OSLIFT_LAYER_H
#define OSLIFT_LAYER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Where oslift's files live. envhook names these to dyld and the daemon builds into them, so they
// are written down once, here, rather than restated on each side and kept equal by hand.
#define OSLIFT_LIB "/var/jb/usr/lib/oslift"
#define OSLIFT_LIBEXEC "/var/jb/usr/libexec/oslift"
#define OSLIFT_CACHE "/var/jb/var/cache/oslift"
// Stand-ins this device generated, kept apart from the ones the package ships so an upgrade
// replaces only its own files. A property of the OS rather than of an app, so one directory
// serves every bundle, beside the shipped one on DYLD_LIBRARY_PATH.
#define OSLIFT_STANDIN_GEN OSLIFT_CACHE "/standins"
// The stand-ins the package ships, reached through DYLD_LIBRARY_PATH and DYLD_FRAMEWORK_PATH.
#define OSLIFT_STANDIN_LIBS OSLIFT_LIB "/lib"
#define OSLIFT_STANDIN_FRAMEWORKS OSLIFT_LIB "/Frameworks"
#define OSLIFT_SHIM_PATH OSLIFT_LIB "/liboslift.dylib"
#define OSLIFT_REEXPORTS OSLIFT_LIB "/reexports.txt"
// The SDK's renames that change nothing but the identifier, for mklayer to alias to the older
// name this OS exports (tools/sdkmap.py writes it).
#define OSLIFT_RENAMES OSLIFT_LIB "/renames.txt"
// Libraries whose contents lived under another install name on older systems, from the SDK's
// `$ld$previous` directives (tools/ldprevious.py writes it): a stand-in the device writes for one
// of these re-exports the older library rather than standing empty.
#define OSLIFT_PREVIOUS OSLIFT_LIB "/previous.txt"
// The SDK's protocol extension members that return `some` of their own protocol, for mklayer to
// answer with `self` where the pack does not (tools/mkshim.py writes it).
#define OSLIFT_OPAQUE_SELF OSLIFT_LIB "/opaque-self.txt"
// What each new opaque result conforms to, for mklayer to take a donor for it only where the
// donor's underlying type conforms to the same (tools/mkshim.py writes it from the SDK's symbol
// graphs).
#define OSLIFT_OPAQUE_PROTOCOLS OSLIFT_LIB "/opaque-protocols.txt"
// Each new generic type's requirements that add a key argument, for mklayer to declare on the
// stand-in it writes (tools/mkshim.py writes it from the SDK's symbol graphs).
#define OSLIFT_GENERIC_REQUIREMENTS OSLIFT_LIB "/generic-requirements.txt"
// Each new @frozen type's stored layout, for mklayer to give its stand-in witnesses of the real
// size rather than the empty tuple's (tools/mkshim.py writes it; docs/ondevice-frozen.md).
#define OSLIFT_FROZEN_LAYOUTS OSLIFT_LIB "/frozen-layouts.txt"
// Each new resilient enum's case tags, for mklayer to write in the case symbols of an enum it
// writes the stand-in of (tools/mkshim.py writes it).
#define OSLIFT_ENUM_TAGS OSLIFT_LIB "/enum-tags.txt"
// Every @frozen type the SDK declares, for mklayer to lay a result of one this OS has out as the
// app does, whether or not the app reads its metadata (tools/mkshim.py writes it).
#define OSLIFT_FROZEN_TYPES OSLIFT_LIB "/frozen-types.txt"
// The pack's deliberate replacements of symbols an OS has, which the layer leaves in front; every
// other import this OS has is kept on this OS's own (tools/mkshim.py writes it).
#define OSLIFT_PACK_OVERRIDES OSLIFT_LIB "/pack-overrides.txt"
// The SDK's reviewed identifier-rename families (shim/ondevice/rename-families.txt, shipped beside
// the pack by tools/mkshim.py), which osliftfamily applies to each app's gap.
#define OSLIFT_FAMILIES OSLIFT_LIB "/rename-families.txt"
// The SDK's reviewed equivalent types (shim/ondevice/equivalents.txt), which mklayer answers a gap
// symbol with this OS's names through, with the families' renames.
#define OSLIFT_EQUIVALENTS OSLIFT_LIB "/equivalents.txt"
// The C and Objective-C global variables the SDK adds and what each holds, for mklayer to define
// them as data rather than as code stubs (tools/mkshim.py writes it from the SDK's symbol graphs).
#define OSLIFT_C_VARIABLES OSLIFT_LIB "/c-variables.txt"
// The conformances the SDK adds, by conforming type, gzipped, for mklayer to write each one of a
// stand-in the app's gap has whether or not the app imports it: the runtime looks a generic type's
// requirements up in the records (tools/mkshim.py writes it from the SDK's worklist).
#define OSLIFT_SDK_CONFORMANCES OSLIFT_LIB "/sdk-conformances.txt.gz"
// The Objective-C methods the SDK adds after iOS 13, for the shim to install in each lifted app
// where this OS lacks one (tools/selgap.py writes it; shim/method_standins.h says how it reads).
#define OSLIFT_OBJC_STANDINS OSLIFT_LIB "/objc-standins.txt"
// Beside each layer: what became of every symbol in its gap (mklayer --report).
#define OSLIFT_COVERAGE_FILE "coverage.json"
// Beside each layer: the aliases osliftfamily found for its gap, which mklayer publishes.
#define OSLIFT_FAMILY_ALIASES "family-aliases.txt"
// The generators the daemon spawns to build a layer.
#define OSLIFT_GAP_TOOL OSLIFT_LIBEXEC "/osliftgap"
#define OSLIFT_LAYER_TOOL OSLIFT_LIBEXEC "/mklayer"
#define OSLIFT_STUB_TOOL OSLIFT_LIBEXEC "/mkstubdylib"
#define OSLIFT_FAMILY_TOOL OSLIFT_LIBEXEC "/osliftfamily"
// The daemon's log, which the Settings pane shows.
#define OSLIFT_LIFTD_LOG "/var/mobile/Library/Logs/oslift-liftd.log"
// The daemon itself, where the package installs it (oslift_liftd_INSTALL_PATH under the rootless
// prefix). It runs itself with OSLIFT_LIFTD_PREBUILD to build layers off its own thread.
#define OSLIFT_LIFTD "/var/jb/usr/libexec/oslift_liftd"
#define OSLIFT_LIFTD_PREBUILD "--prebuild"

// Where a lifted app extension waits for the daemon (oslift_gate.h). A FIFO the daemon makes and
// nothing ever opens for reading, named to the extension's dyld as DYLD_PRINT_TO_FILE: dyld opens
// that path for writing before it maps a single library, and the open blocks until the daemon has
// hooked the process and interrupts it. Under the jailbreak's var/mobile, because that is the part
// of it an app extension's sandbox may open for writing, by the extension the jailbreak issues each
// process when it checks in, which its dyld does before this open.
#define OSLIFT_GATE_DIR "/var/jb/var/mobile/Library/oslift"
#define OSLIFT_GATE OSLIFT_GATE_DIR "/launch-gate"

// Posted by the Settings pane to have the daemon discard an app's layers and build them again.
// A notification carries no string, so the app goes in its state as oslift_layer_key() of the
// bundle identifier, and the daemon matches that against the directories under OSLIFT_CACHE.
#define OSLIFT_REBUILD_NOTIFICATION "com.oslift.rebuild"

// Shader libraries rebuilt for this OS, one file per input named after its bytes (shim/
// metal_prepared.h says why). osliftmetal writes them; the shim serves them from inside the app,
// which already reads this cache for the selector list beside its layer.
#define OSLIFT_METALLIBS OSLIFT_CACHE "/metallibs"
// Beside each layer: the rebuilt libraries that app's bundle uses, one name per line. Written when
// every library the bundle has is accounted for, so its presence means there is nothing left to do
// for this app version on this OS, and the union of them is what keeps a rebuilt library from
// being pruned.
#define OSLIFT_METALLIBS_RECORD "metallibs.txt"
// The tool that rebuilds them, and fetches and installs the toolchain that does the rebuilding.
#define OSLIFT_METAL_TOOL OSLIFT_LIBEXEC "/osliftmetal"
// Apple's Metal toolchain as osliftmetal installs it: bin/air-opt, bin/air-lld, bin/metallib, and
// lib/clang/<version>/lib/darwin. The toolchain's own layout, because air-lld opens its runtime
// library at ../lib/clang/<version>/lib/darwin relative to itself.
#define OSLIFT_METAL_TOOLCHAIN OSLIFT_LIBEXEC "/metal"
// A toolchain installed by hand, the same layout one level up: air-opt and metallib in
// /var/jb/usr/bin, the runtime in /var/jb/usr/lib/clang. Used when the fetched one is not there.
#define OSLIFT_METAL_HAND_INSTALLED "/var/jb/usr/bin"

// Where the layer for `bundle` belongs. Keyed on everything the layer is built from -- the
// bundle's executable, this OS build, the generators, the shim, the stand-ins it re-exports and the
// tables -- so an app update, an OS change or a new oslift is a different path rather than a stale
// file.
// False if the bundle cannot be read.
bool oslift_layer_path(const char *bundle, char *out, size_t cap);

// What SpringBoard inserts for `bundle`: OSLIFT_CACHE/<bundle id>/OSLIFT_LAYER_LINK, a link the
// daemon points at oslift_layer_path's file before it resumes the app, and removes when it has no
// layer to give. False if the bundle cannot be read.
#define OSLIFT_LAYER_LINK "liblayer.dylib"
bool oslift_layer_link(const char *bundle, char *out, size_t cap);

// The directory SpringBoard puts on `bundle`'s DYLD_LIBRARY_PATH for the stand-ins only this app
// needs: OSLIFT_CACHE/<bundle id>/OSLIFT_LAYER_LIBS, a link the daemon points at the layer's own
// directory of them where it has one. They are the OS's libraries the app links by @rpath and its
// bundle leaves out (osliftgap.c), which a shared directory cannot hold: it would come ahead of the
// copy another app ships. False if the bundle cannot be read.
#define OSLIFT_LAYER_LIBS "lib"
bool oslift_layer_libs(const char *bundle, char *out, size_t cap);

// Where a lifted app extension's stderr goes: OSLIFT_GATE_DIR/<bundle id>.stderr. An app's
// launchd job is given a StandardErrorPath (envhook.x), but the overlay an extension's job is
// built from carries environment only, so the extension's stderr is /dev/null and the shim's
// diagnostics and the Swift runtime's reason for an abort would be lost. envhook names this file in
// OSLIFT_STDERR_ENV and the shim points stderr at it as it loads; the daemon makes it, writable by
// the extension, while the extension waits on the gate, since the extension runs as mobile and
// cannot create a file in that directory. Beside the gate because that is where an extension's
// sandbox lets it write. False if the bundle cannot be read.
#define OSLIFT_STDERR_ENV "OSLIFT_STDERR_PATH"
bool oslift_extension_stderr(const char *bundle, char *out, size_t cap);

// Whether `name`, an entry of OSLIFT_CACHE/<bundle id>/, is one of the directories
// oslift_layer_path names: sixteen lowercase hex digits.
bool oslift_is_layer_dir(const char *name);

// A bundle identifier as 64 bits, for OSLIFT_REBUILD_NOTIFICATION's state. It only has to tell
// apart the handful of apps that have a directory under OSLIFT_CACHE.
uint64_t oslift_layer_key(const char *bundle_id);

#endif

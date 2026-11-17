# oslift

Install and run an App Store app built for a newer iOS than the device runs — with no
modification to the app.

Device: **iPhone 11 (iPhone12,1), iOS 17.0 build 21A329, Dopamine 3.0.11** (rootless).
Test case: **Goodnotes 7.1.30**, `MinimumOSVersion` 18.6, `DTSDKName` iphoneos27.1. Stock, it
never reaches a crash report of its own: installd refuses the install, and an installed copy
dies in dyld before any code in the process runs.

```
Library not loaded: /System/Library/Frameworks/ImagePlayground.framework/ImagePlayground
  (built for iOS 18.6 which is newer than running OS)
```

## The pieces

| | |
|---|---|
| `tweaks/OSLift/Tweak.x` | in appstored and installd: lets the newer build download and install at all |
| `tweaks/OSLift/envhook.x` | in SpringBoard and runningboardd: launches such an app suspended, with `DYLD_*` set |
| `dyldhook/oslift_liftd.c` | a root daemon: in that suspended window, builds the app's layer, patches the process's own dyld, then resumes it |
| `shim/`, `tools/mkshim.py` | the pack, `liboslift.dylib`: per SDK, built on the Mac |
| `shim/ondevice/` | what runs on the phone: `osliftgap`, `osliftfamily`, `mklayer`, `mkstubdylib`, `osliftmetal`, and the per-SDK data tables they read |
| `shim/oslift/` | real stand-in libraries for two files this OS does not have |

The Mac builds only what depends on the SDK alone. Everything specific to an app or to an OS is
made on the phone.

### How one launch goes

1. **Install.** `Tweak.x` rewrites the `iOS/x.y` token in appstored's User-Agent so the store
   hands over the newer build, and defeats `-[MIBundle isApplicableToCurrentOSVersionWithError:]`,
   which is installd's `MinimumOSVersion` gate. installd also notifies the daemon, which builds the
   new bundle's layer ahead of its first launch.
2. **Suspend.** `envhook.x` decides from the app's own `MinimumOSVersion`
   (`oslift_bundle_needs_lift`) whether this launch is one of ours. If it is, it sets bit 0 of
   `RBSLaunchContext.executionOptions`, which is what makes runningboardd put
   `WaitForDebugger` in the launchd job, and the process comes up stopped with dyld mapped and
   not yet executing. It also sets `DYLD_INSERT_LIBRARIES` (the app's layer, then the pack),
   `DYLD_LIBRARY_PATH` and `DYLD_FRAMEWORK_PATH` (the stand-ins), points the job's stderr at a log
   the app's sandbox could not write, and extends the launch watchdog.
3. **Build.** `oslift_liftd` finds a process that is in an app bundle, needs lifting by the
   same predicate, and is suspended having burned essentially no CPU time -- an app the user
   backgrounded is also suspended, so that last gate is what distinguishes a launch. If the bundle
   has no layer yet for this OS, this pack and these tables, it builds one (below). It also
   rebuilds, within a time budget, the shader libraries this OS's Metal is too old to load
   (`osliftmetal`).
4. **Patch.** It then patches two functions in that process's dyld: `Loader::resolveSymbol`, so
   every two-level import is resolved by a flat search and a symbol nothing supplies binds to
   absolute 0 instead of aborting the launch, and `Loader::makeSegmentsReadOnly`, so
   `__DATA_CONST` stays writable for 17.0's libobjc. Then it resumes the process.
5. **Bind.** dyld's flat search reaches the inserted layer first and the pack second, which answer
   for the symbols the OS libraries do not export.

Nothing on disk changes and nothing is re-signed: both patches are `mach_vm_write` into one
task, so a mistake costs one app launch. `docs/dyld-resolvesymbol-hook.md` is the detail -- the
dyld reverse engineering, the trampoline, and what each rewrite costs.

## The pack and the layer

**The pack**, `build/oslift/liboslift.dylib`, is built by `tools/mkshim.py` from the list of
everything an SDK adds over the oldest supported OS (`tools/sdkmap.py`'s `worklist.json`), so one
pack serves any app built against that SDK. It is arm64 alone. It holds:

- **forwards**: hand-written entry points where this OS has something that does the job
  (`shim/forwards/`, `shim/forwards6/`; 325 symbols for the 27.0 SDK). Most are the SE-0420
  `isolation:` overloads of the Concurrency API, which differ from the ones 17.0 has by an added
  `isolated (any Actor)?` parameter (`tools/abi.py`), and the Swift 6 `swift_*2` runtime calls;
  the rest include `IntentParameter`'s file initialiser, the Charts `LinePlot` and
  `BuilderTuple` records, iOS 18's subviews API on the variadic view tree (`subviews.swift`), and
  its scroll observation -- onScrollGeometryChange, onScrollPhaseChange and their types -- on the
  UIScrollView this OS's SwiftUI draws a ScrollView with (`scroll_observation.swift`, with the
  Objective-C half that finds and observes that scroll view in `scroll_observer.m`).
  `forwards6/` reproduces Swift 6 signatures the deployment target predates, so it is built for
  17.0 with availability checking off.
- **the runtime half** (`shim/*.c`, `*.x`): the load-time patches to libswiftCore, the bind
  filler and helpers a layer's code calls (`layer_binds.c`, `layer_helpers.c`), frozen value
  witnesses and a stand-in enum's (`forwards/standin_enum.c`), the Objective-C method stand-ins,
  the Metal hooks, and the diagnostics.
- the stand-ins that need a compiler: the types in `typegen.IMPLEMENTED` (`Swift.UInt128` and
  some SwiftUI, MetricKit and StoreKit types), and for each entry point the SDK's own inlinable
  code calls that no supported OS has, what that code does instead on an older OS
  (`tools/fallbacks.py`, which reports in `fallbacks.txt` beside the pack).
- the data tables the phone reads, written beside it: `opaque-self.txt`, `opaque-protocols.txt`,
  `generic-requirements.txt`, `frozen-layouts.txt`, `pack-overrides.txt`, `objc-standins.txt`
  (`tools/selgap.py`), `rename-families.txt` (only when reviewed for the pack's SDK) and
  `previous.txt` (`tools/ldprevious.py`, run by `shim/oslift/Makefile`). `reexports.txt`,
  `renames.txt` and `equivalents.txt` from `shim/ondevice/` ship with them.

For the 27.0 SDK that is 1,008 exported symbols in about 710 KB. Every build checks it with
`tools/packcheck.py` against the 16.5 and 17.0 baselines. It also re-exports two **stand-in
libraries** built by `shim/oslift/Makefile`, `lib/libswiftSynchronization.dylib` and
`Frameworks/ImagePlayground.framework`, compiled from a declaration. These need no hook: the files
are absent from the shared cache, so plain `DYLD_LIBRARY_PATH` / `DYLD_FRAMEWORK_PATH` redirection
reaches them (a cache-resident library cannot be displaced that way at all).

**The layer** is a dylib `mklayer` writes on the phone for one app on one OS, with no compiler,
in a few seconds. First `osliftgap` computes the app's gap -- every OS symbol any Mach-O in the
bundle imports that this OS cannot bind -- by opening the libraries and asking `dlsym`;
`mkstubdylib` writes an empty stand-in for each library the app needs and this OS lacks (or, for
one the SDK's `$ld$previous` directives say lived in an older library, such as the iOS 18 splits
of `libswiftDarwin`, one that re-exports it); `osliftfamily` applies the reviewed rename families
to the gap. Then `mklayer` gives each symbol the first answer that claims it, leaving what the
pack already resolves (`--provided-by`):

- a re-export of this OS's spelling: a moved symbol (`reexports.txt`), an identifier rename
  (`renames.txt`, the rename families), the same text under this OS's equivalent types
  (`equivalents.txt`, which can name a generic type applied to the newer type's parameters:
  `TabSection` is `Group`);
- a forwarder that closes up the registers of a dropped `isolated` parameter, rotates a dispatch
  thunk's convention, or calls this OS's function without an added Optional;
- records written byte by byte: type descriptors and metadata for types this OS lacks (a
  `@frozen` one gets its real size from `frozen-layouts.txt`), protocol descriptors, opaque result
  types (answered with `self`, with a donor of the same generic signature this OS exports that
  conforms to what the result does, or with an older sibling's concrete result), conformances of
  stand-ins, and initialisers built field by field from this OS's own type;
- a stub that logs the name and returns a typed default, for what nothing answers.

`coverage.json`, beside the layer, records one outcome per gap symbol and a hazard where the
outcome is a promise that breaks on use (`tools/coverage.py`). `docs/ondevice-layer.md` has the
units and the order they run in. `tools/scoreboard.py` writes the same report for every symbol the
SDK exports that the OS lacks, as this tree's `mklayer` answers it on the phone, and summarises it
in `reports/sdk-27.0-on-17.0.summary.txt`: the measure for an app not tried yet.

Some of what an app imports this OS has under an earlier name: 16.5's and 17.0's SwiftUI carry the
iOS 18 Tab API as `SelectableTabs`. `shim/ondevice/rename-families.txt` lists such renames, a
person's review of what `tools/renamefamilies.py` proposes for one SDK. `osliftfamily` applies it
to each app's gap, and a symbol whose renamed demangled name is exactly one export of this OS
becomes a re-export in the layer. 15.0's cache has none of the older names.

The pack and the stand-ins are arm64 alone. Everything that loads them runs arm64: the lifted app,
`mklayer`, which dlopens the pack and is built arm64 for that reason, and `osliftfamily`, which
runs beside it. The other tools, the two tweaks and the Settings pane stay fat: the tweaks load
into arm64e system processes.

### What this costs

- A fallback is only harmless while the app cannot reach it. `coverage.json` marks the ones that
  are promises. `tools/foldcheck.py` says which stubs are on a path the SDK's own availability
  fold leaves the app no way around, and `tools/weakcheck.py` the same for weak imports; those
  are the ones that need real work.
- Forcing `weakImport` turns a missing symbol from a named launch failure into an unnamed
  runtime one. Harmless for a function behind `if #available`; a crash on first dereference
  for Swift metadata, which is touched unconditionally during type instantiation.
- `__DATA_CONST` is writable for the life of a lifted process.

## Build

Host side, from the repo root:

```sh
make -s -C shim/oslift all                   # the stand-in libraries and previous.txt
python3 tools/selgap.py                      # the method stand-in table, beside the pack
python3 tools/mkshim.py --sdk-plan build/sdk/27.0/worklist.json --forwards-only
make -C tweaks/OSLift package FINALPACKAGE=1
```

`--forwards-only` is what ships. Without it the pack also defines nominal type descriptors that
the layer writes, and two definitions of one descriptor kill the app. `mkshim.py` plans against
the baselines the worklist names (`baseline/ios-16.5.json.gz`, `baseline/ios-17.0-full.json.gz`).
It compiles C and assembly against `/opt/theos/sdks/iPhoneOS16.5.sdk` and Swift against the
installed Xcode's iPhoneOS SDK, both for a 15.0 deployment target. Needs theos, that SDK and
`ldid`. Before it plans anything, mkshim runs `tools/relaxcheck.py`, which stops the build unless
the pack's patches to libswiftCore still find, in the 15.0, 16.5 and 17.0 caches under `work/`,
exactly the sites read in each one's disassembly; an OS whose cache is not there is reported as
unchecked. Of the Python tools only two have dependencies: `build_baseline.py` the `ipsw` CLI and
PyYAML, and `relaxcheck.py` `ipsw`, the first time it takes libswiftCore out of a cache.

`selgap.py` reads the installed Xcode's iPhoneOS SDK and writes `build/oslift/objc-standins.txt`,
every Objective-C method that SDK adds after iOS 13; the shim reads it at load, installing a row
where the running OS lacks the method and the app names the selector. It depends on no app and no
device, so it changes only with the SDK.

The inputs are derived, not checked in:

```sh
# once per SDK, on the host: what the SDK adds over the oldest supported OS
python3 tools/sdkmap.py          # build/sdk/<version>/worklist.json, shim/ondevice/renames.txt

# on the host: every export of a device's shared cache
python3 tools/build_baseline.py <dyld_shared_cache_arm64e> baseline/ios-17.0-full.json.gz \
    --os "iOS 17.0" --build 21A329
```

`mkshim.py` also takes one app's gap report in place of `--sdk-plan` (`tools/gapscan.py` on the
device, or `osliftgap --json`) and plans a pack for that app alone; `tools/cycle.sh --per-app`
uses that form. The phone computes each app's gap itself, so the report is only for that form and
for looking.

## Install

Needs a rootless jailbreak on iOS 15.0 or later, with the packages `control` depends on,
`mobilesubstrate` and `preferenceloader`. Only iOS 17.0 on an iPhone 11 under Dopamine has run
it. The 15.0 floor is what the private API the tweaks use supports: every class and selector they
hook or send to is in the 15.0, 16.5 and 17.0 shared caches (`tweaks/OSLift/PrivateAPI.h`). No
15.x or 16.x device has run it.

`make package FINALPACKAGE=1` in `tweaks/OSLift` builds the release package: optimised, without
`DEBUG`, its plists converted to binary. Plain `make package` builds the debug one.

```sh
# on the device, as root
dpkg -i com.oslift.oslift_0.3.0_iphoneos-arm64.deb
killall SpringBoard          # or respring from the package manager
```

That stages the pack and its data tables, the stand-in `lib/` and `Frameworks/` under
`/var/jb/usr/lib/oslift`, the daemon at `/var/jb/usr/libexec/oslift_liftd`, the generators
(`osliftgap`, `osliftfamily`, `mklayer`, `mkstubdylib`, `osliftmetal`) in
`/var/jb/usr/libexec/oslift`, `com.oslift.liftd.plist` in `/var/jb/Library/LaunchDaemons`, and the
Settings pane. A tweak loads when its process starts, so the hooks in appstored, installd and
runningboardd take effect the next time each of those starts; a userspace reboot restarts all of
them at once. Then install the app from the App Store and open it. Layers, generated stand-ins and
rebuilt shader libraries go under `/var/jb/var/cache/oslift`.

## Settings

Settings > OSLift:

| | key in `com.oslift.oslift` | default |
|---|---|---|
| Enabled | `enabled` | on |
| Claimed iOS: the version the App Store is told a download is for | `version` | 18.7 |
| Claim It for Updates: the same for update checks, so updates needing a newer iOS are offered | `updates` | off |
| per app, Lift This App | `app:<bundle id>` | on |

Below those, one group for each app oslift has built a layer for: when the layer its next launch
will load was built, how many of the symbols this iOS lacks it answers (from `coverage.json`
beside the layer), and Rebuild Layer, which has the daemon throw the layer away and build it
again. An app turned off launches as iOS alone would launch it, which for an app that needs a
newer iOS means it does not start. Diagnostics > Daemon Log shows the end of the daemon's log.

A change applies from the next launch, without a respring: every process that reads these keys
does it through `tweaks/OSLift/OSLiftPrefs.c`, which rereads the domain when
`com.oslift.oslift/prefs` is posted. Settings posts it; a value written another way, such as with
`defaults`, is picked up once that notification is posted or the reading process restarts.

## What to report

When an app does not install or open, send:

- the app, its version, and whether it came from the App Store or was sideloaded;
- the device, the iOS version and build (Settings > General > About), the jailbreak and its
  version, and `dpkg -s com.oslift.oslift | grep Version`;
- the app's group from Settings > OSLift, which has its coverage line;
- the three logs below, taken right after the failed attempt, and any crash report for the app
  from Analytics Data, under Analytics & Improvements in Settings' privacy section.

| | |
|---|---|
| `/var/mobile/Library/Logs/oslift.log` | the install hooks |
| `/var/mobile/Library/Logs/oslift-liftd.log` | one line per process the daemon examined, and why; layer builds and rebuilds |
| `/var/mobile/Library/Logs/oslift-stderr.log` | the lifted app's own stderr, which is where the Swift runtime names what it could not build |

The layer itself, with its `build.log` and `coverage.json`, is under
`/var/jb/var/cache/oslift/<bundle id>/`.

## The loop

`tools/cycle.sh` is the only driver: build, install, launch, wait, pull the log, diagnose.

```sh
export OSLIFT_HOST=127.0.0.1 OSLIFT_PORT=2222 OSLIFT_USER=mobile OSLIFT_PASS=alpine
export OSLIFT_BUNDLE=com.goodnotesapp.x
export OSLIFT_APP=work/app-extract/Payload/Goodnotes.app   # for diagnosis
tools/cycle.sh                                       # build, install, launch, diagnose
tools/cycle.sh --no-build --timeout 20
tools/cycle.sh --env "SWIFT_DEBUG_FAILED_TYPE_LOOKUP=1"
```

It waits for the process to leave rather than sleeping, so an app that is still alive at the
timeout is the pass. It then opens a document in the app (`tools/opendoc.py`, through ios-mcp) and
compares the app's `coverage.json` with the one accepted for that app and OS in `reports/`
(`tools/coverage.py diff`; `--accept-coverage` records a new one). Needs `sshpass` and an `iproxy`
tunnel (or a reachable device). `--per-app` plans the pack from `OSLIFT_GAP` instead of the SDK's
worklist (`OSLIFT_WORKLIST`). `--env` writes
`/var/jb/usr/lib/oslift/extra-env`, which `envhook.x` merges into the next lifted launch, one
`KEY=VALUE` per line.

Diagnosis of what it brings back is `tools/diagnose.py` (what faulted and which call produced
the bad value), `tools/symbolicate.py` (every address in the report named, from a local copy of
the device's cache in `OSLIFT_CACHE`) and `tools/layoutcheck.py` (types the app and this OS
disagree about the size of). `tools/runprobe.sh <binary>` signs, trust-caches and runs a locally
built probe on the device, which is how `layoutcheck.py` takes its measurements.
`tools/tabprobe/run.py` and `tools/fwdprobe/run.py` build a probe, write a layer for it with this
tree's `mklayer` and check the layer's answers on the phone: iOS 18's Tab API, and the generated
forwarders against the pack's hand-written ones. `tools/recordprobe/run.py` does it for the records
-- stand-ins' conformances and class metadata -- and writes each lifted app's layer again from the
inputs liftd kept, diffing its coverage against the accepted one. `tools/subviewsprobe/run.py` does
the same for iOS 18's subviews API with this tree's pack inserted in place of the installed one,
`tools/geomprobe/run.py` for the geometry and scroll observation modifiers (its probe also builds
for Mac Catalyst, where the same checks run on iOS 27's own implementation),
`tools/opaqueprobe/run.py` for the opaque results answered with self past View's own extensions
(the opaque tables are taken from beside the pack it is given), `tools/rangesetprobe/run.py` for
RangeSet and DiscontiguousSlice against the lines the same probe prints on macOS 27,
`tools/packprobe/run.py` for types over a parameter pack whose names hold Swift 6's pack
conformance (`HX`), on the phone with and without the pack against macOS 27's runtime, and
`tools/retprobe/run.py` for the typed defaults a stub gives back; it also runs the apps' cached
inputs through this tree's mklayer and compares their coverage with `reports/`. `retprobe` and
`tools/scoreboard.py` take `--tables`, a directory of tables built with a pack here to use in place
of the installed ones, and `tools/fwdprobe/run.py --pack` a pack built here.

## Layout

| path | |
|---|---|
| `tweaks/OSLift/` | the two tweaks, their one preferences reader, the daemon's launchd job, and the package |
| `tweaks/OSLift/settings/` | the Settings pane |
| `dyldhook/` | the dyld patches (`oslift_hookcore.c`, `oslift_hook.s`), the daemon, the layer builder it calls (`oslift_build.c`), and the shared `needs lift` predicate |
| `shim/` | the pack's own sources: the runtime half, stub landing pad, and the on-device diagnostics |
| `shim/forwards/`, `shim/forwards6/` | the hand-written forwards |
| `shim/ondevice/` | the phone's generators (`mklayer*.c`, `osliftgap.c`, ...), the per-SDK tables, and `try*.c` test programs for the device |
| `shim/oslift/` | the stand-in libraries for files this OS has none of |
| `tools/mkshim.py` | plan + build `liboslift.dylib`; the code generators beside it feed it |
| `tools/sdkmap.py` | once per SDK: everything the SDK adds over the oldest supported OS |
| `tools/gapscan.py` | on the device: what does this app import that this OS lacks (the phone does this itself; for a per-app pack) |
| `tools/build_baseline.py` | every export of a device's shared cache, as a baseline |
| `tools/checklift.py` | resolve every import against a baseline the way dyld would, two-level or `--flat` |
| `tools/coverage.py` | show or diff a layer's `coverage.json` |
| `tools/scoreboard.py` | the layer's report for the SDK's whole gap, written on the phone, and its summary |
| `tools/cycle.sh` | the development loop |
| `tools/probe_dyld_mechanisms.sh` | which dyld mechanisms can reach an absent library vs an absent symbol (runs on macOS) |
| `baseline/`, `work/`, `build/` | derived; not checked in |
| `reports/` | the accepted `coverage.json` per app and OS, and the SDK-wide scoreboard |
| `docs/` | `ondevice-layer.md` is the entry to the layer; `ondevice-records.md` is the dated log |

## Status

Run on the iPhone 11 under iOS 17.0, each from an App Store build installed through the tweak:
Goodnotes 7.1.30 and its update 7.1.34 (opens a document and takes ink), ChatGPT 1.2026.293
(sends a message and renders the answer on the pack's subviews backport; Settings and its pages
open) and Ice Cubes 2.1.6 (loads its live timeline, scrolls, switches tabs), and Google Sheets
1.2026.44102 up to its sign-in. On an iPad Pro (iPad14,3) under iOS 16.5 (20F66, Dopamine 2.4.9):
Goodnotes 7.1.36, the App Store's iOS 26 variant, opens its library and its documents
(`reports/com.goodnotesapp.x-16.5.coverage.json`; `docs/ondevice-records.md`, 2026-11-17, says what
16.5 needed). 15.0 is checked on the Mac only (`tools/packcheck.py` against its baseline,
`tools/relaxcheck.py` against its cache); no device has run it.

Known gaps:

- A symbol answered with a stub or a zero word is a feature that is gone, not one that works, and
  each is a fault waiting for a code path that reaches it. `coverage.json` lists them per app, and
  its hazards are the ones that fail on use. Turning the reachable ones into real implementations
  is the remaining work.
- `shim/ondevice/equivalents.txt` and `rename-families.txt` are reviewed by hand for one SDK; a
  new SDK starts without them.
- The daemon's CPU-time gate is deliberately loose (20 ms) rather than zero, because exec
  accounting may charge a new task some system time before it runs anything, and rejecting a
  real launch hangs the app on its splash screen. Every decision logs the figure it saw, so it
  can be tightened against real numbers.

`baseline-prereinstall/` is the state of the device in October, before the first reinstall, when
Goodnotes was still modified by an import rewrite since deleted. It is kept as history; the
App Store update since has run on the hook and the layer alone (`docs/ondevice-records.md`).

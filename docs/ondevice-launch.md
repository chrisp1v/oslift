# Launching the app on a layer the phone made

Status: this is the first experiment, and it settled one rule that still holds -- a layer must not
define what the pack already answers, and `mklayer --provided-by <pack>` is how it knows. The launch
is no longer an experiment. `envhook.x` inserts the app's layer link
(`<cache>/<bundle id>/liblayer.dylib`, which the daemon points at the right layer before the app
resumes) and then `liboslift.dylib`, so the layer's definitions win, and the daemon builds the layer
itself (`dyldhook/oslift_build.c`); the README has the sequence. A library only this app needs -- an
`@rpath` one its bundle leaves out (`docs/ondevice-gap.md`) -- is written into the layer's
directory, and `envhook.x` puts `<cache>/<bundle id>/lib` on the app's `DYLD_LIBRARY_PATH`, a second
link the daemon points at that directory with the first, or removes where the layer has none. The figures below are from the
first Goodnotes gap, with the pack of that day.

No launchd work is needed to try this, and no tweak rebuild either. `tweaks/OSLift/envhook.x`
already builds the app's launch environment from `SpringBoard` and `runningboardd` -- the last
points a tweak can reach, since launchd loads none -- and it is already gated on
`MinimumOSVersion > this OS`, which is the condition a general version of this would want anyway.

Two things make it a safe experiment. The hook inserts whatever file is at `OSLIFT_SHIM`, so
swapping that file swaps the layer. And `OSLiftApplyExtraEnvironment` runs *before* the shim is
appended to `DYLD_INSERT_LIBRARIES`, so an `extra-env` line naming another library puts it ahead of
the shim in the loader set, where its definitions win. Both are reversible by putting a file back.

## what happened

    shim alone (baseline)        alive at 25s
    generated layer alone        died after 1s
    generated layer, then shim   died after 16s

The layer is structurally fine: dyld accepted it in the real launch path, and the app got through
dylib initialisation into its own startup -- Juice, Bugsnag, network calls -- before dying. So the
Mach-O, the trie and the signature are all good in the place that matters.

It dies because the layer is only stubs. With the shim behind it the shim's own fallbacks engage
and the log says what goes wrong:

    [Bugsnag] [INFO] Sending launch crash synchronously.
    [oslift] associated type named in a mangled name for type 0x0 has no descriptor on this OS
    [oslift] missing associated type answered with any Error (default)

`type 0x0` is the tell. The layer gives every data-kind symbol a zero word, and some of those
symbols are what the real build answers with a stand-in, so the Swift runtime ends up holding a
null type descriptor. Bugsnag catching the crash is also why the shim's own handler reported no
fatal signal: the app installs its own.

## what actually broke it

Not the stand-ins. Skipping all 63 of them changed nothing -- still 16s. And `type 0x0` turns out
to appear in a *healthy* run too, so it was never the tell; it is the shim's ordinary
associated-type fallback.

What broke it was the layer shadowing the **forwards**. The real build answers 155 gap symbols by
forwarding to an older entry point that does the work; the layer classified those as code stubs
and returned zero from them, which is a worse answer than the one already there. A layer carrying
only the 227 symbols the real build also stubs runs the app exactly as the shim does: alive, 123
oslift log lines, the same as baseline.

So a layer must not define what the pack already answers, and the device does not need a list to
know which those are -- it can ask the pack. `mklayer --provided-by <pack>` dlopens it and skips
any gap symbol it resolves. From the 508 the phone computed, minus what the pack answers:

    pack.dylib     exported 229
    derived.dylib  exported 227  (code 220, data 7)

227, code 220 and data 7, is the real build's stub set exactly, derived on the phone with nothing
handed to it. On that layer the app is alive with the same 123 log lines.

## the whole thing, on the phone

    osliftgap   installed bundle -> 59 mach-os, 12344 OS imports, 508 gap   0.801 s
    mklayer     gap minus what the pack answers -> 227 exports              0.027 s
    ldid -S, jbctl trustcache add
    launch      alive, 123 oslift log lines, 15 stub hits

The one Mac-built artifact left in that loop is the pack of forwards, a property of the SDK
rather than of any app and so part of building the tweak, not of running it. In the run above the
pack was stood in for by a stub library while the real forwards came from the shim behind it, so
what is proven is the selection and the generation. The pack built with `mkshim.py --forwards-only`
is what replaced the shim entirely.

## the number the stand-ins leave

Of the 125 data-kind symbols in the gap, 63 want a real record rather than a zero word:

    Mn  39   nominal type descriptor
    Mc  17   protocol conformance descriptor
    WP   3   witness table
    N    2   metadata
    Mp   2   protocol descriptor

The other 62 -- 42 `WC`, 18 `QOMQ`, and two singletons -- are genuinely inert as zero.

Writing an `Mn` and its metadata by hand works, static and generic both (see
[ondevice-typedesc.md](ondevice-typedesc.md)), and the layer writes them now. The `Mc`
conformances were the harder 17, and `docs/charts-conformances.md` is about four of them.

## App extensions

An app built for a newer iOS carries extensions -- a widget, a share or notification service, an
intents or content extension -- and each is its own Mach-O with the same iOS floor, linking the
app's `Frameworks`. So an extension needs lifting exactly as the app does, and until this it was
the gap: liftd never saw the Claude or Ice Cubes widget, and both died in dyld at launch (the
crash reports under `/var/mobile/Library/Logs/CrashReporter/`, e.g. the Goodnotes
`WidgetExtension` on `WidgetKit`'s `TimelineProvider.relevance`, the ChatGPT `Widgets` on
`MarketplaceKit`).

### How an extension is launched, and why the app's two levers do not reach it

An app is launched by FrontBoard, which fills an `FBProcessExecutionContext`; runningboardd turns
that into the launchd job, reading the launch context's `executionOptions` (bit 0 -> the job's
`WaitForDebugger`, the suspension oslift needs) and `_additionalEnvironment` (the job's
`EnvironmentVariables`, where oslift's `DYLD_*` go). An **extension** is launched by its host --
chronod for a widget through ExtensionKit, pkd/PlugInKit for the others -- and runningboardd takes
a different path for it. From the 15.0, 16.5 and 17.0 shared caches, all three have
`-[RBLaunchdJobManager createAndLaunchWithIdentity:context:error:]` branch on
`-[RBSProcessIdentity isExtension]` to `-[RBLaunchdJobManager _createAndSubmitExtensionJob:UUID:error:]`,
which calls `+[OSLaunchdJob submitExtension:overlay:domain:error:]` (AppServerSupport) and sends
launchd `{type, handle, path (the .appex), overlay}` -- not the app's full job data. launchd
(`/sbin/launchd`, not in the cache; read from the phone, 17.0 21A329) builds the extension's
XPCService job from the **bundle's own Info.plist** and spawns it through `xpcproxy`. That builder
reads neither `executionOptions` (no `WaitForDebugger`) nor `_additionalEnvironment`. That
asymmetry is the whole reason extensions were never lifted.

What the overlay *does* carry to the process is environment.
`-[RBLaunchdInterface instancePropertiesFromOverlay:]` reads `overlay["XPCService"]["EnvironmentVariables"]`
(and `_SandboxProfile`) and `-setEnvironmentVariables:`, `createInstance:` sends launchd those as
`"envvars"`, and the live widget job proves they reach the process: `launchctl print
pid/<chronod>/com.anthropic.claude.ClaudeWidgetExtension` already shows
`EXTENSION_KIT_EXTENSION_TYPE` and `XPC_SERVICE_NAME` in its `environment`, both overlay-supplied.
launchd's own environment filter (the `DYLD_`/`LD_LIBRARY_PATH` check in its service parser) blocks
`LD_LIBRARY_PATH` and eleven `DYLD_PRINT_*` names, but **not** `DYLD_INSERT_LIBRARIES`,
`DYLD_LIBRARY_PATH`, `DYLD_FRAMEWORK_PATH` or `DYLD_PRINT_TO_FILE`. So the overlay's
`XPCService.EnvironmentVariables` is where a lifted extension's `DYLD_*` go, and
`envhook.x` hooks `-[RBSLaunchContext extensionOverlay]` in runningboardd to put them there, for an
extension that needs lifting and the user allows (`OSLiftExtensionExecutable`,
`OSLiftLiftedOverlay`). The executable it keys on is the overlay's
`XPCService.ProgramArguments[0]` (the `.appex` binary), falling back to the context's
`executablePath`/`_overrideExecutablePath`.

### The gate: a suspension built from the environment

Without `WaitForDebugger`, the extension would run on through dyld before the daemon could hook it.
In its place oslift gives the extension a **gate**: `DYLD_PRINT_TO_FILE` names a FIFO
(`/var/jb/var/mobile/Library/oslift/launch-gate`, `oslift_gate.h`) that nothing opens for reading.
`dyld4::ProcessConfig::Logging` opens that path `O_WRONLY|O_CREAT|O_APPEND` while it reads its
configuration -- before it maps any inserted library or binds any import (checked in the 15.0 and
17.0 `/var/jb/basebin/gen/dyld`) -- and an `O_WRONLY` open of a reader-less FIFO blocks. That is
the window, the same point in dyld the app's suspension gives. The jailbreak's
`getAMFI` returns `0xff`, so `DYLD_PRINT_TO_FILE` is honoured for a sandboxed App Store extension
just as `DYLD_INSERT_LIBRARIES` is for an app; the FIFO sits under `/var/jb/var/mobile`, which a
checked-in process is granted write to (the sandbox extension Dopamine issues, consumed in dyldhook
before the log open). If the open is ever denied or fails it returns at once, dyld carries on
unhooked, and the extension crashes as it did before -- no worse than today, never a hang from the
gate alone.

The daemon (`oslift_liftd`) makes the FIFO at startup (`oslift_gate_prepare`) and, in its existing
sweep, recognises a gated extension by its path (`.appex` under `PlugIns`/`Extensions`,
`oslift_extension_app`) and finds the one thread blocked opening the gate (`oslift_gate_waiter`: a
single-thread process whose saved pc follows an `svc #0x80` with the gate's path in `x0`/`x1`). It
builds -- or, from the prebuild sweep, already has -- the **containing app's** layer, which
`osliftgap` writes over the whole bundle, the extension's own Mach-Os included, so it already
answers the extension's imports; it points the extension's own links (keyed on the extension's
bundle id, what `envhook` named) at that layer (`oslift_ensure_extension_layer`). Then it hooks the
extension's dyld exactly as it hooks an app's -- `resolveSymbol` to a flat search,
`makeSegmentsReadOnly` neutered -- and releases the gate: `oslift_gate_release`
(`thread_abort`, not the restarting `thread_abort_safely`) makes the blocked open return `EINTR`,
dyld leaves its configuration with no log file and binds through the patched loader. An extension
the daemon cannot hook is released anyway, so the worst case is the ordinary unhooked crash rather
than a process hung forever on the gate.

The gate's detection and release are proven on the device without launching anything
(`shim/ondevice/trygate.c`): a child blocks on the FIFO with the same `open` dyld makes,
`oslift_gate_waiter` finds its thread, `oslift_gate_release` makes the open return `EINTR` (errno
4) and the child goes on -- `PASS` on the iPhone 11 (17.0), run trust-cached as root through
`tools/runprobe.sh`.

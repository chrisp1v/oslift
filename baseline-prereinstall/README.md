# Pre-reinstall baseline, 2026-10-24

The state of the device while Goodnotes 7.1.30 was still *lifted* (import ordinals repointed at
the shim by the since-deleted `tools/lift.py`). Captured because a reinstall destroys it and it is
the only known-good reference to diff a hook-only launch against.

`run-lifted-120s.log` — one launch, alive at 120s, no build step. 0 fatal signals, 0 Fatal error,
0 unresolved imports, 0 stand-in calls. Reached the app library UI.

`liftd.log` — the dyld-hook daemon. Every launch logs `hooked, __DATA_CONST left writable,
resumed`, so the hook fires and the process survives it. That is the hook's *delivery* proven, not
its sufficiency: the lift is also present in this run, so either mechanism could be binding.

## What the lift did to the main executable

Ten `LC_LOAD_DYLIB` path strings overwritten with `/var/jb/usr/lib/oslift/liboslift.dylib`. The
dylib count is unchanged (142 -> 142), so all ten were reused slots, not appended commands:

    /System/Library/Frameworks/ImagePlayground.framework/ImagePlayground
    /usr/lib/swift/libswift{_Builtin_float,_errno,_math,_signal,_stdio,_time}.dylib
    /usr/lib/swift/libswift{Synchronization,sys_time,unistd}.dylib

All ten are absent on 17.0, which is why they were the slots chosen. Also lifted:
`GN6DesignSystemFont`, `Matft_CBC1DF2C021_PackageProduct`,
`HandwritingSynthesis_1A9B76625A00955D_PackageProduct` (one slot each).

## Why the reinstall is lower risk than it looks

After a reinstall those ten paths come back, and the dyld hook does not help: it patches
`resolveSymbol`, which is about symbols, not about loading an image. They resolve instead by
leaf-name fallback to `DYLD_LIBRARY_PATH` / `DYLD_FRAMEWORK_PATH`, which works only because all
ten are absent from the shared cache. All ten stand-ins are installed under
`/var/jb/usr/lib/oslift/{lib,Frameworks}`.

That fallback is already proven in this very run. Fourteen images in the bundle reference an absent
dylib and were *never* lifted, ten of them loaded in-process:

    GN6DesignSystemColor, GN6DesignSystemColorTokens, GNHandwritingSynthesis, GNDRM,
    Geometry, GNAILanguages, HandwritingCommon, BaselineEstimation,
    HandwritingBeautificationCore, OnnxRuntimeShared

So only the *symbol* half is unproven post-reinstall.

## Two findings that are not symbol problems

The MSL 3.2 shader failure did not occur in 120s. It is not a launch blocker; it is gated behind
opening a document.

Four images a nib asks for by name fail to load (`newDocumentPopover/flashcards`,
`selector_selected`, `irregularsize/thumbnail_star_mini`, `optionlist`). All four exist, in
`GN6App_GN6App.bundle/Assets.car` — not in the `GN6AppLibraryUI` bundle whose nib references them,
which ships no catalog at all. A 17.0-vs-18.6 resource-resolution difference, cosmetic, and
outside what a symbol shim can reach.

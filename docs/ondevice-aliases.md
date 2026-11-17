# An alias is a name, not a function

Some of what the pack used to carry was not an implementation at all. Measuring the 42
hand-written code forwards in `liboslift.dylib` of that day by what the compiler emitted for each:

    4 bytes (one branch)       12
    8-16 bytes (trampoline)     3
    20-64 bytes (small body)    4
    >64 bytes (real logic)     23

A four-byte forward is a single `b`. Nothing is computed; it says "the thing the app asks for is
this other thing that is already here". That is a pair of names, and Mach-O has a way to publish a
pair of names: a re-export entry in the export trie, where the terminal says *this symbol is that
symbol in library N* and dyld resolves it at load. No trampoline, no slot to fill, no fixup, and
no code in the layer at all -- which matters, because everything else the writer emits deliberately
has no imports.

`shim/ondevice/reexports.txt` is that table, ten rows today: `swift_task_isCancelledWithFlags`,
the `objc_claimAutoreleasedReturnValue` and `swift_isUniquelyReferenced` families, and the iOS 18
UIKit and SwiftUI members `UIListContentConfiguration.header`/`footer`,
`UIBackgroundConfiguration.listCell` and `ButtonRole.close`/`confirm`. The first run on the phone
published six of them:

    re-exported to this OS: 6 alias(es) across 3 libraries

`dladdr` on each resolved symbol names the library that answered, and it is the real one rather
than the layer. So the app asking for iOS 18's `UIListContentConfiguration.header` reaches
UIKitCore's `plainHeader` directly. Those were zero-returning stubs before.

The same mechanism serves the other name tables, which `mklayer` reads the same way:
`renames.txt` (`tools/sdkmap.py` writes it: identifier-only renames the SDK marks `renamed:`),
the reviewed `rename-families.txt` that `osliftfamily` turns into a per-app alias table, and the
equivalent types in `equivalents.txt` (`mklayer_alias.c`, `mklayer_match.c`, `mklayer_equiv.c`).

## two things the table must not do

**Name a symbol no app imports.** The first version of this table was read off the shim's
`PROVIDES` markers, which include `swift_conformsToProtocol2` and two siblings. The `2` is
oslift's own, naming a wrapper the shim installs over a runtime entry point -- no app asks for it,
so an alias would publish a symbol nothing wants. `mklayer` only writes an entry for a name that is
in the gap, which is what made this visible. The file's header says so.

**Assume the target is findable.** `dlsym` answers only for images the process has loaded, so a
target in UIKit is invisible until UIKit is open. Five of the six resolved to nothing on the first
run for exactly that reason. `osliftgap --libs` writes the OS libraries it opened to compute
the gap and `mklayer --libs` opens the same set, which is the same lesson the gap itself taught.

## what it leaves

The 23 forwards over 64 bytes were all one family -- `withCheckedContinuation(isolation:)`,
`TaskLocal.withValue`, `AsyncIterator.next(isolation:)`, `withTaskGroup`, the AppIntents builders.
Async thunk bodies: the compiler allocates the context, reabstracts the closure and repacks the
continuation. There is no name pair that expresses that, and a bare branch to the pre-`isolation:`
overload passes an argument in a register the older function uses for something else.

Such a forward stays Swift in the pack (`shim/forwards6/concurrency_isolation.swift`). The
neighbouring case, a forward that only closes up the registers of a dropped parameter, is a
forwarder the layer writes itself (`mklayer_forward.c`; `tools/fwdprobe/run.py` checks them against
the pack's hand-written ones). The pack is 246 hand-written symbols today, not a table and 30
functions, because the SDK-wide pack carries every forward any app built for it may reach.

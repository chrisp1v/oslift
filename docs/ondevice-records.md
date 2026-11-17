# The records the layer writes itself

## Index

A dated engineering log, oldest first, kept as it was written. Each entry says what was found at the
time; where a later entry corrects it the line below says where. For the code as it is now read
`README.md` and [ondevice-layer.md](ondevice-layer.md). Figures in an entry (gap sizes, byte counts,
timings) are those of the app and OS it was measured on that day.

- The records the layer writes itself (the opening) -- plain, generic and class stand-ins,
  protocols and aliases written on the phone from a 508-symbol Goodnotes gap
- the shapes are derivable, so they are derived -- arity measured by the phone's demangler
- a generic is a pattern and two instructions -- the generic descriptor and its instantiation function
- a protocol, and the one bind kind that was needed -- synthesised protocols; `BIND_CLASS_CONSTRAINT`
- an ObjC class the layer must NOT invent -- nil is the right answer for a weak class (corrects an
  earlier version of itself)
- what the pack has to stop defining -- why `mkshim --forwards-only` exists; two definitions of one
  descriptor kill the app
- nobody runs any of this by hand -- the daemon prebuilds layers; the signing step it describes
  (`ldid` under a shell) was replaced by "the layer signs itself", and the trustcache by "Correction"
- opening a document, from a script -- `oslift_launch`, `oslift_open`; judging a run by the process list
  is not enough
- the lock screen is not a wedged device
- would any of this load on a different iOS? -- `packcheck.py`; `OSLIFT_MAY_BE_ABSENT`. Its closing
  remark that the pack's contents are built from a per-app gap is superseded by "The gap report comes
  off the phone now" and by the SDK-planned pack ("One pack per SDK runs Goodnotes")
- a class is a descriptor, once you ask what the app wants from it
- the parameter pack, and the word the trampoline nearly lost
- nothing is refused any more; what is left -- "the 17 conformance descriptors are research" is
  superseded by [charts-conformances.md](charts-conformances.md): all seventeen were real by the
  entries that follow
- the gap report comes off the phone now -- `osliftgap --json`. "What is still a Mac artifact" is
  superseded: `selgap.py` became a table beside the pack ("The method stand-ins are a file beside the pack")
- the layer signs itself -- `codesign.c`. Its claim that the cdhash must reach the trustcache is
  corrected in "Correction: a dylib never needed a trustcache entry"
- The build cost 26 s, and none of it was where the shape of the problem suggested -- the
  method-stand-in retry loop; the selector list that was never read
- The iOS 16.5 acceptance test, most of it without a 16.5 device -- relaxation matchers, the
  Observation stand-in. Its closing "mkstubdylib is the candidate to move on-device" is done in the
  next entry
- The last Mac dependency is gone: the device writes its own stand-ins -- `osliftgap --absent`,
  `mkstubdylib`. "Trust-caches every slice" and the two-slice stand-ins are superseded: dylibs need no
  trustcache entry, and the pack and stand-ins are arm64 alone now
- Nothing put the cdhashes back after a reboot -- RETRACTED by the entry two below
- An empty stand-in is not always enough, and the condition is not the one I guessed -- the rule is
  the re-export plus the fallback, which is `previous.txt` today
- Correction: a dylib never needed a trustcache entry, and the reboot worry was mine -- the current
  position; only a spawned executable needs one (`tools/runprobe.sh`, the Metal toolchain)
- The first document opened, and the screen is now part of the test -- `opendoc.py`, ios-mcp
- A class send was never caught, and the layer never rebuilt -- the forwarding net, the layer key
- The layer answers more, the report says how, and the shaders are rebuilt on the phone -- coverage
  outcomes, typed defaults, `osliftmetal`. "Fetching the toolchain has not run on the phone" is
  superseded by "The toolchain download ran on the phone", in "Online, Goodnotes found a generic stand-in"
- What iOS 15.0 needs: a pack that loads there, and the runtime a release older -- the register
  forms of retain and release are the layer's now ("Register forms on the phone")
- Online, Goodnotes found a generic stand-in no mangled name could reach; graphs draw -- also the
  toolchain download on the phone
- ChatGPT, an App Store update, and the records a second app needed -- "the current stop is the
  requirement count" was resolved by the key requirements; the frozen layouts ChatGPT then needed are
  in [ondevice-frozen.md](ondevice-frozen.md). `opaque-self.txt` has 484 rows now, not 445
- The runtime relaxations are checked on every build, and hold on 15.0
- The method stand-ins are a file beside the pack -- `objc-standins.txt`
- Ice Cubes: a lookup that answered Swift.Int, and a view this OS cannot form -- the demangler fix and
  the EmptyView rewrite in `mangled_rewrite.c`. "Not yet seen: Ice Cubes itself" is answered by the
  next three entries
- iOS 18's Tab API on 17.0, answered by what it means -- `mklayer_match.c`, `_construct.c`, `_equiv.c`,
  `_drop.c`. Its "TabSection conforms with a neutral table" reasoning is corrected in "TabSection is
  its tabs"
- Ice Cubes' Body witness: the override saw it, and the reader stopped
- The pack's opaque type descriptors are the phone's now -- the current state of opaque results:
  `mklayer_opaque.c`, `mklayer_donor.c`; `opaquegen.py` is the reference for the donor key and
  counts donors for the build report, and the pack's
  `shim/forwards/opaque_type.c` became `witness_table_bind.c`. Supersedes the opaque-stand-in
  parts of the ChatGPT and Ice Cubes entries
- TabSection is its tabs: a generic equivalence -- `equivalents.txt` type rows naming a generic type;
  the current state of TabSection
- A donor conforms to what the result does -- `opaque-protocols.txt`; the current state of opaque
  donors. Answers "What the key still cannot say" in the opaque-descriptors entry two above
- iOS 18's subviews API, on the variadic tree it wraps -- `shim/forwards/subviews.swift`,
  `tools/subviewsprobe`; the current state of Group(subviews:) and ForEach(subviews:)
- A frozen type's metadata symbol is its stand-in's metadata -- `K_STANDIN_METADATA`; ChatGPT
  sends a message and gets its answer
- Register forms on the phone -- `mklayer_regform.c`; the pack keeps the two its own code calls
- The generated fallbacks and register forms on the phone; Google Sheets the fourth app
- onGeometryChange with an old and a new value, and onScrollVisibilityChange --
  `shim/forwards/geometry_change.swift`, `tools/geomprobe`, and `tools/uiprobe.py`, the runner the
  SwiftUI probes share
- safeAreaBar is safeAreaInset, and CGFloat moved to CoreFoundation -- a rename family row and a
  type equivalence
- A stub's default by the shape of its result -- the census of what stubs give back SDK-wide
  (`tools/resultcensus.py`), the defaults measured on swiftc's output, `tools/retprobe`; the
  current state of `mklayer_stubs.c`'s return classes. Gives the narrower integers' Optionals
  that "Typed defaults for Optionals" left out
- mklayer on the SDK's whole gap, and the scoreboard -- `tools/scoreboard.py`,
  `reports/sdk-27.0-on-17.0.summary.txt`
- The record hazards: conformances built from a stand-in's bytes, class stand-ins as classes, the
  requirement table's empty rows -- the current state of `mklayer_conform.c`'s tables, class
  stand-ins and protocols the layer writes for its own records; `tools/recordprobe`. Corrects "a
  class is a descriptor" above: the hard half is built now, for ChatGPT's allocation
- iOS 18's scroll observation, on the UIScrollView 17.0 draws -- onScrollGeometryChange,
  onScrollPhaseChange and their types in `shim/forwards/scroll_observation.swift` and
  `scroll_observer.m`; `tools/geomprobe`'s scroll checks, and the same probe on iOS 27 through
  Mac Catalyst
- Results through x8, built from the type's metadata (6 November 2026) -- `default:metadata`,
  `oslift_default_value` in `shim/layer_helpers.c`, which results an app takes through x8 read off
  its imports, and the scoreboard's imports made an app's. Answers "a struct or enum 17.0 has that
  the SDK keeps resilient" in "A stub's default by the shape of its result"
- The conformance phase back to a second, and conformances from what the gap says (2026-11-06)
  -- `os_sym()` and `proto_written`'s table; RawRepresentable, option sets and mirrors built from
  facts the gap names; a reason for every refusal; `withdraw`
- Opaque results past View's extensions (2026-11-06) -- the current state of `opaque-self.txt`:
  every member's place read off its own declaration (`opaquestandin.member_locations`), a type's
  own member answered with self, protocols 17.0 lacks; `tools/opaqueprobe`, trylayer's opaque and
  member checks. Corrects "The members need where Self arrives" in the opaque-descriptors entry:
  ten of its places were another overload's
- pushToStartTokenUpdates is the OS's own stream, waiting for a token (6 November 2026) --
  `shim/forwards/push_to_start.S`, the Claude app's launch crash; retprobe takes the Claude app
- The async sequence operators' next(isolation:), their Failure, and RangeSet whole (6 November
  2026) -- the eight forwards in `concurrency_isolation.swift` and why swiftc crashed on them
  ([typed-throws-forwards.md](typed-throws-forwards.md) is the current account), Failure for this
  OS's own sequences in `assoc_recover.c`, `shim/forwards/range_set.swift` and
  `tools/rangesetprobe`; corrects typed-throws-forwards.md's "swiftc cannot compile the signature"
- Results by their layout, modify coroutines, and 17.0's own values (7 November 2026) -- swiftc's
  convention for SIMD vectors, C aggregates and Optionals by their payload, measured; `layout_of`,
  `laid_out_ret`, `init_ret` and the modify coroutines in `mklayer_stubs.c`; operators' names;
  retprobe's new checks
- Every function stubbed, == of an empty stand-in, an empty Text, throwing first, a faster build
  and what the Claude app has on screen (7 November 2026) -- the classifier's function suffixes,
  `default:self`, `default:equal`, `default:text`, `throw_plan` over typed stubs,
  `tools/swiftcache.py`, `theos-tools.mk`, `OSLIFT_DUMP_UI`; the Claude app past launch
- App extensions lifted: the launch path, a FIFO gate, and the daemon that hooks them (2026-11-08)
  -- extensions launch through `_createAndSubmitExtensionJob` with an overlay, not the app's levers;
  `DYLD_PRINT_TO_FILE` on a reader-less FIFO holds them in dyld; `oslift_gate.c`,
  `-[RBSLaunchContext extensionOverlay]`, `trygate`
- A pack's conformance in a type's name (8 November 2026) -- `HX` and `HO`, what 17.0's demangler
  has and Swift 6 writes; mangled_tree.h's packs and retroactive conformances, the override's
  rewrite, why a failed lookup gives up; `tools/packprobe`, `tryunformable survey`,
  `mangled.py --newer`

`docs/ondevice-typedesc.md` showed a type stand-in is bytes. This is the rest of them: the
generic types, the protocol descriptors, the ObjC classes, and the shapes table that says which
is which -- all written on the phone, from the gap, with no file handed over.

    gap                      508 symbols                                   0.6 s
    shapes derived           34 measured, 1 nothing spells out
    stand-ins written        19 plain + 11 generic + 4 class, 41 bind slots
    deferred, counted        none
    protocols synthesised    2, with 8 requirements promoted
    ObjC classes             5 left nil, 3 left to the pack
    aliases                  6 across 3 libraries
    binds filled at launch   41 of 41, 0 unresolved
    app                      alive

The whole build is 3.1 s on the phone and nothing on the Mac touches it.

## the shapes are derivable, so they are derived

A descriptor's generic arity is not in its own mangled name. `typegen.measure` recovers it by
looking at how every *other* symbol in the gap spells the type out and taking the largest
argument list -- so `shim/ondevice/standins.txt` was a file the device had to be given, and a
new OS version was a trip back to the Mac.

iOS 17.0 exports `swift_demangle_getDemangledName` from `/usr/lib/swift/libswiftDemangle.dylib`,
and it prints exactly the text that algorithm parses:

    _$s7SwiftUI16GlassButtonStyleVMn -> nominal type descriptor for SwiftUI.GlassButtonStyle

So `components`/`_arguments`/`shape_in`/`measure` are now C in `mklayer`, and the table comes out
byte-identical to the one typegen produced -- all 38 rows. 495 of the 508 gap symbols demangle;
the other 13 are not Swift.

Two details that decide whether the output matches. The symbols are walked in **sorted** order,
because `measure` keeps the first of equal-sized uses and the gap file's order is a hash walk.
And the argument slice after a comma starts at the comma's next character, so it carries a
leading space -- which is why the `each ` test in the original misses ` each A`. Replicated
rather than fixed: the point was to reproduce the table, and a quiet improvement here would be a
different answer with no way to tell which was right.

`Synchronization.Atomic` is correctly unmeasured in both: nothing in the gap spells its arity,
so it falls through to a zero word.

## a generic is a pattern and two instructions

A static record cannot answer a generic: the runtime instantiates one per set of type arguments.
The layer carries the 48-byte descriptor, a 16-byte metadata pattern, a 128-byte instantiation
cache, and the instantiation function -- which swiftc writes as two instructions and this writes
as four, because the layer has no imports and has to load the allocator out of a slot:

    movz w3, #8*nparams
    adrp x16, PAGE(slot)
    ldr  x16, [x16, OFF(slot)]
    br   x16

x0-x2 (descriptor, arguments, pattern) pass straight through; x16 is IP0, call-clobbered and
never an argument register.

**No new bind kind was needed for this.** Every pointer in the descriptor and the pattern is an
intra-image relative int32 the writer computes at layout time. The only two words that are not
-- the empty tuple's value witnesses and the allocator -- are both `dlsym`, which kind 1 already
does, and one slot of each serves every generic, so the whole group costs two binds.

On device all ten instantiate: distinct per type argument, cached when asked twice, `state 0`
complete, and named `osliftlayer.Charts.LinePlot<Swift.Int>` and so on.

## a protocol, and the one bind kind that was needed

The descriptor layout is `tools/protogen.py`'s, measured from a protocol this OS does have. The
delicate part is the requirement symbols: `mklayer` leaves `Tq`/`Tl`/`Tn` undefined because
17.0's `instantiateWitnessTable` *skips* a NULL requirement descriptor but `fatalError`s on a
non-NULL one outside the protocol's array. Defining one is only correct when the layer also
synthesises its protocol, because then it genuinely is inside the array -- so exactly the
requirements of a synthesised protocol are promoted and no others, and 44 null becomes 37.

This is where a third bind kind earns its place. The class-constraint bit decides whether `any P`
is one word or five, and it is a `uint32` field copied out of the refined protocol's own
descriptor rather than a pointer store, so `BIND_CLASS_CONSTRAINT` reads it at load.
`Swift.TaskExecutor` gets its bit from `Swift.Executor`; `SwiftUI.PreviewModifier` refines nothing
this OS has, and says so instead of guessing.

**A known undercount, reported rather than silent.** An associated-type requirement spells the
type before the protocol:

    _$s4Body7SwiftUI15PreviewModifierPTl

so it does not start with the protocol's prefix, and protogen's rule never matched it either.
`PreviewModifier` has two of those. They stay NULL, which is the safe side of that `fatalError`,
but `NumRequirements` then says 3 where the protocol has 5.

## an ObjC class the layer must NOT invent

This section used to recommend the opposite, and the correction is the point.

`_OBJC_CLASS_$_X` is a symbol whose *address is the class object*, not a pointer to one, so
`objc_allocateClassPair` has no slot to fill and copying the 40-byte `objc_class` into static
storage fails differently. That made a re-export look like the whole answer:

    _OBJC_CLASS_$_UICanvasFeedbackGenerator -> _OBJC_CLASS_$_NSObject

Zero code, zero binds, derived from the symbol prefix, and all 8 resolved into libobjc. **It
killed the app on opening a document:**

    +[NSObject feedbackGeneratorForView:]: unrecognized selector sent to class
    *** Terminating app due to uncaught exception 'NSInvalidArgumentException'

Five of the eight are **weak** references from UIKit. An app references an availability-gated
class weakly and tests it for nil, so nil is the answer it was compiled to handle -- the alias
makes that test succeed and sends it down a path 17.0 cannot support. The claim that
`objc_standins.m`'s forwarding net catches the fallout was wrong twice over: that net covers
classes the pack *builds*, by name, and an aliased class resolves by name to NSObject, which the
pack rightly refuses to install methods on; and a class method has no instance to forward from.

The other three are **strong**, and the pack already builds real classes for them -- mkshim's
`stub 32 (code 14, data 9, objc 3)` is exactly those. `--provided-by` excluded `K_OBJC` from its
question, which hid that, so the layer claimed all eight and would have shadowed three working
classes with NSObject. It asks about them like anything else now.

So the layer leaves every one of them alone: the weak ones become the nil their availability check
wants, the strong ones belong to the pack. `tryobjcclasses` asserted the old behaviour and
**passed**, which is why this shipped -- it checked that each symbol resolved to NSObject's class
object and called that OK, when resolution was never the question. It fails on NSObject now.

## what the pack has to stop defining

`mklayer --provided-by` skips whatever the pack resolves, which is right -- a stub that shadows a
working forward is how a layer makes an app worse. But it means the layer can only own a record
the pack does not define, and loading both is not an alternative: two definitions of one Swift
nominal type descriptor killed the app in two seconds, isolated cleanly against a stubs-only
layer that lived.

So `mkshim --forwards-only` drops the type stand-ins and the protocol descriptors from the pack
entirely rather than stubbing them, the same way an absent dylib's symbols are dropped. Measured
by asking the pack itself, which is the question that decides what the layer may own: of the 508
gap symbols, the records `--provided-by` hands back to the pack fall from 388 to 125, and what the
layer writes for itself goes from almost nothing to 19 plain and 10 generic stand-ins. The only
app-facing nominal type descriptor the pack still exports is `Swift.UInt128`; the three others left
in it are `osliftforwards`' own internal types, which no app can ask for.

`typegen.IMPLEMENTED` is the exception and stays in the pack. The layer writes *empty* structs,
and those are the types whose real size the app depends on -- handing `Swift.UInt128` to the
layer would give the app a 0-byte UInt128.

## nobody runs any of this by hand

The loop is the tweak now. installd's version gate posts `com.oslift.prebuild`, the daemon walks
`/var/containers/Bundle/Application/*/*.app` and builds a layer for every bundle that needs one,
and a launch finds it already there:

    prebuild, no app launched    3.09 s
    launch window                no build logged -- cache hit
    binds filled                 41 of 41
    app                          alive

The same walk runs at daemon startup, which is what covers apps installed before the tweak and
apps installed while it was down. A per-bundle `flock` keeps the sweep and a launch from writing
one path twice, and the wait on it is bounded: this runs with the app suspended, so a builder that
wedges has to cost one degraded launch rather than hang the app.

Three things had to be right before the daemon produced a file at all, and all three were invisible
because the generators write their diagnostics to a stderr nothing is reading:

- `mklayer --provided-by` **dlopens** the pack, and the pack links against
  `libswiftSynchronization`, which this OS does not have. Its stand-in is only reachable through
  `DYLD_LIBRARY_PATH`, and the generators were spawned with a `NULL` envp -- an empty environment.
- `osliftgap` is deliberately left without those paths. It decides what this OS is missing, and a
  stand-in on its search path would answer for a library that is genuinely absent.
- the signing step ran `/bin/sh`, and **iOS 17.0 has no such file**. The shell is the jailbreak's
  `/var/jb/bin/sh`; dash's built-in PATH already covers `/var/jb`, so ldid and sed resolve with no
  environment at all.

`oslift_ensure_layer` now names the stage it failed at, which is the only reason the second one was
found as quickly as the first.

## opening a document, from a script

The crash above was on a path no oslift-side check reached, because the test loop only ever
launched the app and watched the process list. It is scriptable after all:

    oslift_launch com.goodnotesapp.x --foreground
    oslift_open 'goodnotes6://x-callback-url/notebook/new'

`Info.plist` declares six URL schemes, `goodnotes6` among them. It looked like it declared none
because this device's `plutil` cannot write to stdout -- `-o -` fails with "setting output file is
not supported" -- and an error read as an empty list. The same misreading had `waitapp.sh` unable
to find the app's executable, which is why runs reported `never started`.

What a run has to check, learned the hard way: the process being in the list is not survival. The
process that "passed" at 40 s raised at 90. `diagnose.py` now recognises an uncaught ObjC
exception and exits non-zero on one, and `cycle.sh` fails the run on that status -- it used to
print and carry on, and only with an extracted `.app` on hand at all.

## the lock screen is not a wedged device

Worth writing down, because it cost most of a session. After a respring SpringBoard refuses a
foreground open:

    FBSOpenApplicationErrorDomain code 7 ("Locked")
    "Unable to launch com.apple.Preferences foreground because the device is locked."

`uiopen` and `oslift_open` both go through that path, so every app stops launching until someone
types the passcode, and nothing in the oslift logs says why. A background open is not subject to
the check and still execs the app, which is the part that matters here -- dyld runs, the layer
loads, the binds are filled. FrontBoard wants a trusted client for it ("Un-trusted clients may not
open applications in the background"), so `tools/oslift_launch` carries
`com.apple.springboard.launchapplications`, the entitlement lsd itself has.

`idevicesyslog` is how all of this was read. With three devices attached it defaults to the first
one, which is a different phone on a different iOS -- pass `-u <udid>`.

## would any of this load on a different iOS?

`tools/packcheck.py <dylib> <baseline>` answers it statically, per slice: every load command
present on that OS or shipped as a stand-in, every ordinal import exported by that library there,
every self-ordinal import answered through the re-export closure, every flat import present
somewhere. The pack is linked against the newest SDK, so `-Wl,-U` only ever bought a build error
for a symbol missing from the *SDK* -- a different question from whether the device has it.

For iOS 16.5 the answer was two symbols out of 246, both of one API:

    _$ss31withThrowingDiscardingTaskGroup...  and its Tu entry point

`DiscardingTaskGroup` is 17.0 API, the type included, so nothing on 16.5 could use it. But a
non-weak flat import that the OS lacks makes dyld refuse the entire image, so 16.5 would have
lost every app's forwards over an API none of them could call. `OSLIFT_MAY_BE_ABSENT` weakens
those imports after the link, which is OS-neutral -- where the symbol exists it still binds -- so
one pack binary now resolves on both baselines.

Worth recording because the plan expected the opposite: **the per-OS cost was never the link
line.** `-Wl,-U` already emits ordinal 254, `BIND_SPECIAL_DYLIB_FLAT_LOOKUP`; `-undefined
dynamic_lookup` would have changed no runtime binding and only thrown away the build-time error.
What remains Mac-side is the pack's *contents* -- `mkshim` builds from a gap JSON and a `selgap`
walk of an extracted `.app`, both artifacts of one (app, OS) pair -- not how it is linked.

## a class is a descriptor, once you ask what the app wants from it

Four records were refused as classes, and with a forwards-only pack that meant **nobody defined
them** -- they sat among the layer's nulls, invisible because Goodnotes never reaches MetricKit on
this device. What the app asks decides the work:

    MetricKit.HitchTimeRatio          Mn only
    MetricKit.AveragePixelLuminance   Mn only
    MetricKit.SignalBars              Mn only, named as a generic argument elsewhere
    MetricKit.MetricManager           Mn, plus an Ma and an init that are their own gap symbols

So nothing instantiates them, and class metadata the ObjC runtime has to accept -- the hard half
-- is work for nobody. The descriptor alone is the whole job.

The layout was measured, not recalled. `Swift.AnyKeyPath` is a non-generic stdlib class this OS
has; read next to `Swift.Int`, it says the kind byte is the struct's with Class in place of
Struct, and that the `0x8000` every OS class descriptor carries is `Class_HasVTable`:

    struct   0x51          class, no vtable   0x50
    enum     0x52          class + vtable     0x80000050   <- AnyKeyPath, ManagedBuffer

That bit is what makes the runtime read a trailing vtable header. A stand-in has no vtable, so it
stays clear and eleven words is a complete record -- flags, parent, name, no accessor, no fields,
a null superclass, 2 negative and 11 positive metadata words, no members, no fields, no field
offset vector. All four read back as kind 16 with the layer's module as parent.

Generic classes stay refused: their metadata pattern is where the class shape stops being a
variation on the struct one.

Two sizing conditions were keyed on `n_standin` while the thing they sized -- the
`_oslift_layer_binds` name -- gets written for any bind table at all. That is the same mismatch
that once wrote 992 bytes past `__LINKEDIT` and had dyld refuse the layer without a word. Both
key on the bind table itself now.

## the parameter pack, and the word the trampoline nearly lost

A pack parameter passes as *two* generic arguments -- its shape class and the pack -- and
everything downstream counts key arguments rather than parameters:

                        T<A0>        P<each A>
    numKeyArguments         1            2
    generic flags      0x0000       0x0001   HasTypePacks
    fieldOffsetVector       3            4
    last param           0x80         0x81   Type -> TypePack
    trailing                -    GenericPackShapeHeader{1,1}
                              + PackShapeDescriptor{kind 0, index 1, shape 0}

Read off `public struct T<A0> {}` and `public struct P<each A> {}` compiled for
arm64-apple-ios17.0, with `P<B, each A>` to confirm the pack's index counts after the non-pack
parameters and the shape class. The trampoline's `w3` is the extra data size at one word per key
argument, so counting parameters there would have under-allocated the metadata by a word -- the
kind of thing that reads fine and corrupts later. Only one trailing pack is accepted; anything
else is refused rather than guessed at.

`trypackdesc` checks the written record against those values, with the plain generic beside it as
the control that says the check discriminates.

## nothing is refused any more

    stand-ins written   19 plain + 11 generic + 4 class
    refused             none

## what is left

The 17 `Mc` conformance descriptors, which is research rather than a shape to copy. A class descriptor has a different tail and metadata the ObjC
runtime has to accept; a pack parameter changes `numKeyArguments` and adds a trailing pack-shape
region, so neither is another flag on what is here. Both are refused and counted rather than
described as something they are not -- which is the bug this work started from: every stand-in
was written as a struct, and `swift_getTypeName` only walks the name and parent chain, so four
classes and an enum read back correctly named and wrongly shaped.

## the gap report comes off the phone now

`mkshim` built the pack from `work/gap-goodnotes.json`, a Mac artifact made by `gapscan.py` over
an extracted copy of one app for one OS. The phone already did the same walk for the layer --
`osliftgap` reads every Mach-O the bundle ships, pulls the chained-fixups import table out of each,
keeps what comes from the OS and asks dyld which of those it cannot answer -- but wrote only a flat
list of symbols, which is less than the pack builder needs.

Two things were being parsed and thrown away. The import's **library ordinal**, which says which
dylib a symbol was expected from, and its **weak bit**, which decides everything: a strong
reference to a symbol this OS lacks makes dyld refuse the whole image, and a weak one is allowed to
bind to null. They sit next to each other in `dyld_chained_import` and its addend forms, which is
why the name offset shifts by 9 in the narrow formats -- the weak bit is the ninth.

`osliftgap --json` now writes the gap as the report `mkshim` reads, and `oslift_layer.c` asks for
it during the build it already does, so it costs nothing: the walk has finished by then. One
binary importing a symbol strongly settles it for the whole bundle, whichever other binary imports
it weakly, since the strong reference is the one that stops the load.

Verified against the known-good artifact, which is the same standard `mkshapes` was held to:

    mac 508 symbols, liftd 508 symbols
    library and strength identical: True
    strong absent dylibs identical:  True

and then by building the pack from each and comparing what it exports:

    pack from the mac gap     348 exports
    pack from the device gap  348 exports
    difference                none

The device finds five more absent dylibs than the Mac did -- `libswift_math`, `libswiftunistd`,
`libswift_Builtin_float`, `libswift_time`, `libswiftsys_time`, all weakly linked. That is the more
authoritative answer, since it comes from an actual `dlopen` on the target OS rather than a
baseline comparison, and it is inert: none of the 508 is attributed to any of them, so the set
`plan_types` treats as already answered does not move.

End to end from a clean `.deb` install with the cache emptied and nothing done by hand:

    cache after prebuild   gap.json  gap.txt  liblayer.dylib  libs.txt
    app                    alive through a deep-link document open, diagnose clean, 166 lines
    layer binds            31 of 31
    Charts conformances    4 of 4 built
    conformances           17 real, 0 zero, 0 absent

**What is still a Mac artifact.** `selgap.py` runs over an extracted `.app` to find the ObjC
selectors this OS lacks, and it is Python, which the device does not have -- so it would need the
same C port `osliftgap` got. The Mac also still compiles the pack, which is where it belongs:
that is the "once ever" side of the architecture line, as long as what it compiles is not derived
per app. The gap no longer is.

## the layer signs itself

A jailbroken device will not load an unsigned Mach-O: the cdhash has to be in the jailbreak's
dynamic trustcache, which is rebuilt every boot, and the kernel checks each page against the
signature's hash for that page on first touch. That was four processes -- `ldid -S` to sign,
`ldid -h` to report the hash, `sed` to pull it out of the report, and a shell to hold the
pipeline together, and not `/bin/sh` either, since iOS 17.0 has no such file.

`mklayer` already had everything needed. It builds the whole file in one buffer and knows every
offset, so `shim/ondevice/codesign.c` writes the CodeDirectory in place before the file is
written at all. The signature is the last thing in `__LINKEDIT`, so its own offset is the code
limit and its size follows from that offset alone -- there is no circularity, because the hashes
only ever cover bytes that precede it.

What the format needs, measured against an independent reader rather than recalled:

| | |
| --- | --- |
| byte order | big-endian throughout; a little-endian length reads as an enormous blob and the kernel rejects the image without saying which field was wrong |
| version | `0x20400`, the first with the executable-segment fields, which arm64 wants even for a library |
| hashes | SHA-256, one per 4096-byte page; the last page is hashed at its real length, not padded |
| special slots | none -- they are for entitlements, requirements and the info plist, and a generated layer has none |
| cdhash | SHA-256 of the CodeDirectory blob, truncated to the 20 bytes a trustcache entry holds |

The check that matters is that something else reads it the same way. `ldid -h` parses the blob
this writes and reports the identical hash:

    our cdhash                 fea742742191587be1898eb66b066d2f3f337480
    Identifier=liblayer
    CodeDirectory v=20400 size=801 flags=0x2(adhoc) hashes=22+0 location=embedded
    CDHash=fea742742191587be1898eb66b066d2f3f337480

and then the kernel: `jbctl trustcache add` that hash, `dlopen` the layer, and all of its
stand-ins resolve. A wrong page hash would not survive the first touch of that page.

`mklayer --cdhash` writes the hash to a file rather than to stdout, so the one thing still
spawned -- `jbctl trustcache add` -- needs no report parsed to find it. `ldid` is no longer a
package dependency.

End to end from a clean `.deb` install with the cache emptied:

    cache after prebuild   cdhash.txt  gap.json  gap.txt  liblayer.dylib  libs.txt
    app                    alive through a deep-link document open, diagnose clean
    oslift log             128 lines, unchanged
    layer binds            31 of 31
    conformances           17 real, 0 zero, 0 absent
    trystandins 14/0  trygenericlayer 5/0  tryclasslayer 4/0  tryprotocols 2/0
    tryobjcclasses 5 nil, 3 real, 0 wrong   tryslice and trychartslive green

## The build cost 26 s, and none of it was where the shape of the problem suggested

A cold launch missed the 20-second watchdog and liftd correctly ran the app unhooked. The
total was the only number there was, so the first explanations were about the process rather
than the program: a launchd daemon's children get worse scheduling than a shell's, and the
same `mklayer` on the same arguments had been timed at 10 s by hand against 24.7 s here.
Raising the spawned child's QoS class to `QOS_CLASS_USER_INITIATED` changed it by nothing --
24.57 s, to the hundredth. Raising the daemon thread's own, on the theory that a child cannot
be scheduled better than its parent, was built and then never needed.

**Two measurements, both cheap, ended it.** The generators' stderr now lands in a file beside
the layer, so what they say is readable at all; and `mklayer` times its own phases. The
breakdown was not a slower version of the expected one:

    phase pack dlopen          15.42 s
    phase gap + provided-by     0.40 s
    phase libs dlopen           8.94 s
    phase aliases + protos      0.00 s
    phase demangle              0.00 s
    phase sort                  0.01 s
    phase measure               0.01 s
    phase emit + sign           0.00 s
    phase write                 0.00 s

Writing the layer is 0.4 s. The 24.4 s is two `dlopen`s, and the captured log said why: 864
copies of one line.

`objc_standins.m` retries the whole method stand-in table as images arrive, which it has to --
a class a row names may belong to a framework the app has not loaded yet. Every retry redid
all of it. Loading the pack brings in 865 images, so the table ran 865 times, and one pass
rebuilt the selector index from scratch (re-reading a 53009-line file, or re-walking every
loaded image), walked 1781 rows twice, and called `class_copyMethodList` -- a malloc and a
copy per class in the chain -- to ask whether a class answers `methodSignatureForSelector:`
itself. The second phase was the same cost again, once per library opened.

A finished row is now never looked at again, a class chain is walked once ever, and the index
is built once and released as soon as every row's answer is in hand. `install_signature_nets`
is gone, because the net can be installed from the lookup the row already needs.

    mklayer      24.82 s -> 1.27 s     pack dlopen  15.42 -> 0.49 s
    prebuild     26.24 s -> 2.53 s     libs dlopen   8.94 -> 0.31 s
    cold launch  layer built in 2.55 s, hooked and resumed, no fallback
    layer        87152 bytes, 308 exports -- byte-identical

The QoS calls were reverted. They were written for a cause that measurement refuted, and
shipping code that demonstrably does nothing is worse than not having tried it.

**The lesson is about which number to get next.** A per-process total cannot distinguish one
phase expanding from all of them, and that distinction is the whole difference between a bug
in the program and a property of its environment. Two prints were worth more than two
hypotheses, and the hypotheses were the expensive ones -- each cost a build, an install and a
device cycle to disprove.

### The selector list had never once been read

Found in the same log. `osliftgap --selectors` writes the whole bundle's selectors beside the
layer precisely because the shim cannot see them all at launch, and the shim located that file
by matching the path the daemon wrote, `/var/jb/var/cache/oslift/`. But `/var/jb` is a symlink
into `/private/preboot/<boot hash>/dopamine-<rand>/procursus`, and that is the path the loaded
image reports -- so the match never succeeded, the read failed silently on every launch, and
the fallback answered from whichever of the bundle's 29 images happened to be loaded when the
constructors ran. Four stand-ins short, and three of the four are on `UIResponder` subclasses,
where the forwarding net does not reach because `UIResponder` overrides
`doesNotRecognizeSelector:`.

The layer is found by `dladdr` on its own exported bind table now, which is what
`shim/layer_binds.c` already did, and the read happens once from the constructor: `dlsym`
inside dyld's add-image callback re-enters dyld with its own lock held.

    method stand-ins   69 added, 995 skipped as not named by this app, out of 1781
    selectors          53009, from the list the layer build wrote
    the four restored  -[PHAssetChangeRequest setCaption:]
                       -[UIDocumentViewController launchOptions], -[... setLaunchOptions:]
                       -[UINavigationItem setAttributedTitle:]

Regression, cache cleared so the cold path is included:

    cold launch        osliftgap 1.23 s, mklayer 1.24 s, jbctl 0.07 s, layer in 2.55 s
    app                alive through a deep-link document open, diagnose clean, 169 lines
    layer binds        31 of 31
    conformances       17 real, 0 zero, 0 absent
    Charts             4 of 4 built
    trystandins 14/0  trygenericlayer 5/0  tryclasslayer 4/0  tryprotocols 2/0
    tryobjcclasses     5 nil, 3 real, 0 wrong (all eight; --provided-by lists only the five)
    packcheck          every binding resolves on iOS 17.0 21A329 and iOS 16.5 20F66

## The iOS 16.5 acceptance test, most of it without a 16.5 device

This plan's acceptance test is that adding a second OS version costs zero Mac work, and the
answer on file was "needs a 16.5 device". That was true of the launch and false of almost
everything else. No 16.5 device is attached -- an iPhone 11 on 17.0 and a HomePod -- but a
16.5 shared cache and an export baseline are on disk, and between them they answer every
question the test asks except the launch itself. **Three real defects came out of asking, two
of which would have stopped the app dead.**

Every check below runs 17.0 as a control. A check that cannot fail is worth nothing, and the
first version of `oscheck` "failed" on five rows of 17.0 -- the system the device demonstrably
runs -- because two manglings were hand-counted wrong and dyld's symbols are not exports.

### What holds on 16.5, measured

    the demangler mklayer derives shapes with         present
    eight Swift runtime entry points                  present
    nine protocol descriptors                         present
    the six alias targets in reexports.txt            present
    Charts.BuilderEmpty + both its witness tables     present
    132 of 132 libraries the app's images load        resolve
    every pack binding (packcheck)                    resolves

`Charts.BuilderEmpty` mattered most of those: all four Charts conformances fill their slots
from its witness tables, so without it on 16.5 that whole answer would have been 17.0-only.

**The dyld hook is not a per-OS table, and now that is checked rather than asserted.** liftd
reads `resolveSymbol` and `makeSegmentsReadOnly` out of dyld's own `LC_SYMTAB` by name. Both
mangled names are in 16.5's dyld, as local symbols, exactly as in 17.0's -- and 17.0's
addresses end in the offsets liftd logs, `+0x34bc0` and `+0x35334`, which is what says the
static read and the device agree.

**The requirement counts are the same on both**, read out of the descriptors in each cache:
ChartContent 5, AxisMark 2, Collection 24. Those are the numbers `tryprotoreqs` measured on
the device, so the two methods agree. The runtime-sizing design is therefore sound here and
not exercised differently -- worth saying plainly rather than claiming the OS-independence
earns something between these two versions specifically.

### The Swift runtime relaxations were broken on 16.5

`shim/swift_witness_patch.c` matches instruction shapes and distances, never addresses, and
that is what is supposed to carry them across OS versions. Nothing had ever tested it: the
only way to run those scans was to launch an app.

`tools/tryrelax.c` links the shipping translation unit with its constructor suppressed and
runs the real scans over a libswiftCore extracted from any cache. On 17.0 it reproduces the
device log line for line -- same 4576848-byte text, same five sites -- which is what makes its
answer for another cache worth having. On 16.5 it matched **nothing at all**, and both reasons
were the matcher being narrower than the thing it describes:

    17.0   cbz x15 / subs x16,x15,x28 / ccmp x15,x11,#2,cs / b.hs fatal
    16.5   cbz x0  / subs x16,x0,x12  / ccmp x10,x0,#0,cs  / b.ls fatal

The same bound check with the comparison written the other way round, which inverts the branch
with it. Operand position and condition are matched as a pair now, which is *tighter* than
accepting either alone: `b.hs` and `b.ls` after a `ccmp` are both ordinary, and it is the
pairing that says this particular `ccmp` compares a requirement index against a count. The
patch keeps whichever condition it found instead of hardcoding one.

The second was one immediate. The requirement loop's anchor bounds the kind against the number
of kinds the runtime knows, and Swift gained one between 5.8 and 5.9, so 16.5 compares against
4 where 17.0 compares against 5. Nothing else in the sequence differs.

Both fixed and checked in both directions: 16.5 now patches the bound check and all three type
lookup sites, every one inside `_checkGenericRequirements` and anchored the way 17.0's are; and
17.0 on the device is byte-identical to before, same five addresses.

### libswiftObservation would have stopped the first launch

The app's own executable carries a **strong** `LC_LOAD_DYLIB` for
`/usr/lib/swift/libswiftObservation.dylib` and imports 58 symbols from it. The library is in
17.0's shared cache and absent from 16.5's, and a strong reference to a library with no file
makes dyld refuse the whole image. On 16.5 the app would not have launched, and nothing in any
log would have said which of its 132 libraries was at fault.

An empty stand-in ships now. There is nothing to forward to -- none of the 58 exists anywhere
on 16.5, so they are gap symbols and the layer stubs them like any other; what was missing was
only a file at that path. It is inert on 17.0, where the shared cache answers and a file on
`DYLD_LIBRARY_PATH` cannot shadow it, and the proof is that the app still binds all 58 and
runs with 31 of 31 layer binds.

The ten older stand-ins exist because the app's SDK is newer than every OS oslift supports.
This is the first that exists because one supported OS is older than another, and that is a
new category: a newly supported *older* OS can need a stand-in that no current one does.
`oscheck --libs` is what finds them, and it names all eleven when pointed at an empty stand-in
directory, so it is not a check that cannot fail.

### What a 16.5 device is still needed for

Honestly: the launch. The hook installing in dyld, the generators running against 16.5's real
runtime, the app drawing. The gap there will be larger than 17.0's -- 58 Observation symbols
alone -- and every one of those is written on the phone, so no Mac work follows from it. The
one piece of Mac work a new OS can still cost is a stand-in dylib for a library that OS lacks,
which `oscheck --libs` now reports instead of leaving it to a silent launch failure, and which
`shim/ondevice/mkstubdylib.c` is the obvious candidate to move on-device.

## The last Mac dependency is gone: the device writes its own stand-ins

The 16.5 analysis above ended with one piece of Mac work left -- a stand-in dylib for
`libswiftObservation`, which 16.5 lacks and the app references strongly -- and recorded
`mkstubdylib.c` as "the obvious candidate to move on-device". Shipping that stand-in by hand was
a workaround for a mechanism that did not exist yet. It exists now, and the hand-built one has
been deleted.

A library the shared cache has no file for resolves through `DYLD_LIBRARY_PATH`. Which libraries
those are is knowable only on the OS that is missing them, so `osliftgap --absent` reports them
with the strength that decides whether they matter -- weak dyld leaves unbound, strong makes it
refuse the whole image -- and liftd generates one for each strong row that has no file, signs it,
trust-caches every slice, and leaves it in a directory of its own so a package upgrade replaces
only what it shipped.

**Nothing is exported, and that is the whole trick.** The symbols belong to the layer, and
`oslift_hookcore.c` already rewrites every two-level library ordinal to `-2`, a flat lookup across
every loaded image. So a bind naming the absent library finds its answer in the layer, and what
was missing was never the symbols: it was a file.

### Four defects, each found by running it

- **A thin arm64 slice.** The app is arm64 and was satisfied; mklayer, built for both and running
  as arm64e, dlopens the pack, which depends on these, and failed with *"mach-o file, but is an
  incompatible architecture"*. Both slices now, each signed over its own bytes since they differ
  in cpusubtype, and **both** hashes trust-cached -- the kernel checks the slice it maps, so
  trusting only the first leaves the other unloadable.
- **`mh.ncmds` said 8 while nine load commands were written**, so `LC_DYSYMTAB` sat past the end
  of what any reader would look at. Pre-existing, and harmless only because nothing had asked
  dyld to load one of these. Ten now, with the signature.
- **`struct entry` collides with the one POSIX `<search.h>` declares**, which `codesign.h` reaches
  through the iOS SDK. Nine errors from adding one include.
- **envhook gated the generated directory on being populated, behind a `dispatch_once`.** The
  shipped mirrors can afford that and this cannot: the daemon fills this directory while the
  device is running, so SpringBoard cached "empty" for the life of the boot and the app launched
  without the path. dyld's error listed every directory it tried with this one absent, and a
  respring was the only way back. Named unconditionally now -- the cost is one failed probe per
  library against an app that does not start.

### Two readings that were artifacts, not evidence

Worth recording because both looked like findings and sent me the wrong way for a while. I
concluded the staging directory held a stale `OSLiftEnv.dylib` from `strings .theos/_/... | grep
-c` returning 0 -- but the path does not exist between packages, so `strings` failed and `grep`
counted an empty stream. Then I concluded the installed dylib lacked the new path from the same
shape of command on the device, where **`strings` is not installed at all**: `command not found`,
empty stream, `0`. The package had been correct both times. `grep -ac` on the binary gave 4, and
the real cause was the `dispatch_once` above.

A zero from a command that failed looks exactly like a zero from a measurement. Both of these
would have been caught by checking the command worked on a case that should answer non-zero.

### Verified by making 17.0 need it

The mechanism cannot be confirmed where nothing is missing, so the shipped `libswift_errno`
stand-in was deleted, which makes that library genuinely absent on 17.0 as well, and the cache
wiped **without a respring**:

    generated a stand-in for /usr/lib/swift/libswift_errno.dylib
    stand-ins: 1 generated, 3 already there, 1 declined (the framework, said out loud)
    mklayer 1.14 s -- the pack's dlopen resolves against it
    app alive through a deep-link document open, diagnose clean
    31 of 31 layer binds, 69 method stand-ins, Charts 4 of 4

That is the harder case than 16.5's: the shipped `libswift_errno` re-exports a real library and
answers four symbols, while the generated one answers none -- and the app still ran, because the
flat-lookup hook found them in the real `libswiftDarwin`. Restored, it costs nothing: `0
generated, 4 already there`.

`codesign` agrees with both of our cdhashes, slice by slice. A framework is declined out loud
rather than passed over, since its layout is a directory and this writes dylibs -- and that is the
one remaining shape that would still need a Mac, which `oscheck --libs` reports as a failure while
reporting an absent dylib as one the device would write for itself.

    iOS 17.0   132 of 132 libraries resolve
    iOS 16.5   132 of 132, one of them device-generated

## Nothing put the cdhashes back after a reboot

Found by asking what had never been run rather than what had. `uptime` says **7 days 23 hours**,
so no reboot has happened with a layer in the cache for the whole of this work, and the jailbreak
trustcache had accumulated 7002 entries from rebuilds -- 22 copies of the current layer's hash
alone, since every `jbctl trustcache add` appends and the layer is deterministic.

That trustcache is kernel memory. A reboot empties it while every layer and generated stand-in is
still sitting in the cache, and the only code that adds hashes is the build path --
`oslift_ensure_layer` returns as soon as it finds the layer. So on the first boot after anything
was cached, nothing would have put them back. This file states the invariant five sections up
("every slice's cdhash must reach it on every boot regardless of who computes it") and the code
did not honour it.

`oslift_trust_cached_hashes()` walks the cache at daemon startup -- once per boot, and the daemon
starts after the jailbreak, which is exactly when the trustcache is fresh. Verified by reloading
it against a populated cache:

    re-trusted 1 cdhash(es) from 1 cached file(s)

A generated stand-in's hashes now sit beside the library rather than in the app's cache directory,
because that is what makes them re-addable without knowing which app's build first needed them --
and *beside* rather than named after, since a framework's binary and a dylib can share a basename.

**Not confirmed by an actual reboot.** Dopamine is semi-untethered, so a reboot leaves the device
unjailbroken until someone opens the app, and `jbctl trustcache clear` empties the jailbreak's own
caches along with ours. The fix is correct either way -- `proc_set_debugged` may well make the
trustcache redundant for the app's own dylibs, and if so this costs one spawn per cached app at
boot and nothing else -- but which it is remains untested.

## An empty stand-in is not always enough, and the condition is not the one I guessed

The generator declines nothing now: a framework is the same dylib one directory deeper, with its
install name the whole path, so reproducing `Foo.framework/Foo` is the entire difference.

Testing that found the real limit. Deleting the shipped ImagePlayground stand-in on 17.0 -- where
the library genuinely is absent -- made the device write a correct empty framework, signed and
trust-cached, and then **mklayer died inside the pack's constructor** and the
`ImagePlaygroundViewController` class stand-in went missing with it (2 methods added, not 3).

The pack *re-exports* ten libraries, so its own exports include them and its constructors want
them. Whether empty is enough turns on whether those symbols exist anywhere else on that OS:

    libswift_errno      re-exports the real libswiftDarwin, which 17.0 has
                        -> generated empty one worked, app ran, mklayer 1.14 s
    ImagePlayground     declares types that exist nowhere
                        -> mklayer died in the pack's constructor

So "a framework needs a Mac" was never the rule -- it was a guess that happened to name the one
case in front of me. The rule is the re-export plus the fallback, and `oscheck --libs` reads the
pack's load commands for the first half, flags both, and says which question to ask about the
second. `libswiftObservation`, the one library absent on 16.5, is re-exported by nothing and is
correctly the device's to write.

Generation only ever runs where nothing ships, and the shipped set comes first on the search path,
so it cannot quietly replace a richer stand-in with an empty one. What stays in `shim/oslift` is
exactly what has to be more than empty, and none of it is per-OS.

Both checks run from `cycle.sh` now, against the library list the device wrote for the app. The
first version of the library check crashed a run over a baseline whose meta has no `n_images`, and
under `--quiet` its passing output was an empty line -- indistinguishable from a check that did not
run, which is how the one before it had gone unnoticed.

## Correction: a dylib never needed a trustcache entry, and the reboot worry was mine

The section above says nothing put the cdhashes back after a reboot, and treats that as a bug. The
fix was real code for a failure that cannot happen, and the premise behind it -- stated in this
file as far back as the Phase 7 notes, that "every slice's cdhash must reach it on every boot
regardless of who computes it" -- is **wrong for a dylib**. It is true of a spawned executable,
which is a different thing, and the claim was the second over-applied.

The question came from outside: all current jailbreaks are semi-untethered, so a reboot leaves the
device unjailbroken and you re-jailbreak anyway -- does any of this matter? Settling it properly
gave a better answer than the one I was defending.

**Measured, three ways.** A layer built with different flags, so its content and therefore its
cdhash differ from anything ever added:

    its cdhash in the trustcache        0 occurrences
    the normal layer's, for comparison  24
    dlopen + all 14 stand-ins resolved  from an ordinary spawned process, never marked debugged
    app launched with it in place       alive, 176 log lines, 0 signature errors

And the plainest evidence was in front of me the whole time: **nothing has ever trust-cached this
tweak's own OSLift.dylib or OSLiftEnv.dylib** -- there is no postinst, and the dev loop only added
the pack and the stand-ins -- and they load into SpringBoard and installd on every boot. No
jailbreak trust-caches every tweak dylib individually. Dopamine accepts an adhoc signature under
/var/jb, so the signature mklayer and mkstubdylib write is what does the work.

Removed: the jbctl spawn per layer build, the two per generated stand-in, the startup walk that
re-added them, and the dev loop's adds for the pack and stand-ins. 7096 entries had accumulated
over one session from a deterministic layer being re-added 24 times. `tools/runprobe.sh` keeps
its add, because a probe is an executable and that is the case the trustcache is for.

**What this says about the earlier section.** "Nothing put the cdhashes back after a reboot" was a
correct reading of the code and a wrong reading of what the code needed to do. I found it by asking
what had never been run, which was the right question; I then built the fix without testing the
premise, which the 7-day uptime should have prompted rather than excused -- a path that has never
run in 8 days and breaks nothing is evidence about the requirement, not just about the coverage.

## The first document opened, and the screen is now part of the test

Every run before this one judged Goodnotes by proxies: the process still in the list at 60 s, a
count of log lines, a diagnose step that only knows the faults oslift reports. None of them can
tell an app drawing a document from one sitting on its library -- and every run had been the
latter. The library was never empty either: I read `Documents/` in the container, found no
notebooks and concluded there were none, when the app keeps them elsewhere and had two.

**The harness.** ios-mcp (github.com/witchan/ios-mcp, 1.2.8 from the author's release) runs in
SpringBoard and answers MCP on port 8090, forwarded over USB with `iproxy`. It gives screenshots,
the accessibility tree and taps. `tools/opendoc.py` opens a document through it and fails the run
unless the same process is still in front afterwards, saving the screen; `cycle.sh` runs it every
time. Two things it had to learn: Goodnotes restores open documents as tabs on relaunch, and a tab
names its document just as the library entry does, so it reaches the library through Home first.
Home's label is not localised; the library's are ("Dokument „oslift-test“").

**What it found on its first run.** Opening any document killed the app within a second:

    signal          SIGBUS, a write into OnnxRuntimeShared's read-only pages
    where           swift::_getWitnessTable, via a CGRect: Hashable query
    cause           the CGRect: Hashable copy kept its generic witness table's PrivateData
                    offset unrebased, so the runtime's cache landed 0x2ad3c bytes past it
    check           original PrivateData + the copy's displacement = the fault address, exactly

No crash report existed for it: the kernel logged `Corpse failure, too many` and ReportCrash had
been running for ten days. `OSLIFT_FAULT_REPORT` is what named it, which is what it was built for.

**After the fix,** the PDF page renders, and a stroke drawn on it by hand renders and survives a
relaunch. That is the first evidence that handwriting input and ink rendering work on 17.0 --
seen, not inferred. `nextDrawable` still returns nil on some CAMetalLayer, and the report says why:
`drawableSize 0x0, bounds 0x0`, a layer with no size, not an allocation failure. Since ink draws,
it is not the ink layer; which layer it is remains open.

**Found while refactoring to the ios-logos-tweak skill's practice,** by reading every file rather
than searching them:

- `bundle_identifier` scanned Info.plist for `<string>`, which only the XML format has, so a
  bundle with a binary Info.plist was marked for lifting and launched without its layer,
  silently. Files and Clock showed no layer path before the fix and one after. How many apps
  that reaches is smaller than I first wrote: I claimed an App Store install usually has the
  binary format and that Goodnotes worked only as a repacked XML copy. Measured on this phone,
  all 23 third-party App Store installs -- Goodnotes among them, with the same App Store markers
  -- are XML; the binary ones are 8 bundles without those markers, Apple's own apps among them,
  and one sideload.
- Swift's root class was given `doesNotRecognizeSelector:` with an object-returning encoding.
- The Logos version of the Metal hooks guarded `%init` with a plain flag; two threads making their
  first device together would have made every `%orig` call itself. It is `dispatch_once` now.
- `setIdentity:` lifted the environment and then handed it to the hooked `setEnvironment:`, which
  lifted it again.

The rest was the skill's practice applied: private API declared once and typed (`PrivateAPI.h`,
each selector checked against both caches), `%property`, `%c()`, class-level availability checks,
the Metal hooks as Logos on the internal generator so the shim gains no Substrate dependency, one
header for what the shim's files share, and SpringBoard no longer linking the daemon's build code
(`oslift_build.c`). What stays hand-written says why where it is: the forwarding net, the ElleKit
function hook, the dyld hook, and the lookups that must survive a missing symbol.

## A class send was never caught, and the layer never rebuilt

**The forwarding net covered instances only.** It replaced NSObject's instance methods and said
in a comment that this covered a send to a class too, because the metaclass chain ends at
NSObject. The chain does end there, but it passes NSObject's own class methods of the same names
first, and CoreFoundation defines both sides. The self-test, extended with a class send, showed it
on the phone: `-[UITextView …]` answered with zero, `+[UITextView …]` raised. The net is now Logos
-- `%hook NSObject` with both `-` and `+` methods, and `%new` on Swift's root -- and both sends
answer. Measured on 17.0, Swift's root owns `-doesNotRecognizeSelector:` (Swift's fatalError) and
none of the others on either side, so the method added there with a wrong encoding (above) was
never added at all; `class_addMethod` declines a method the class owns. The per-class wrappers
stay on the runtime, because their classes come from a generated table at runtime. They are one
per class now: a single shared wrapper picked its original from the receiver, which a call to
super does not change, so a wrapped override calling super into another wrapped class recursed.

**A new oslift never reached an app that had launched once.** The layer's cache key was the app's
executable and SystemVersion.plist, so installing a new mklayer or shim left every cached layer as
the old one wrote it. The key now covers the generators, the shim, reexports.txt and the shipped
stand-ins, and a build removes the directories it supersedes. On the phone the daemon rebuilt
Goodnotes after the package install, and again at launch after the loop replaced the shim.

**Layer stubs report.** A stub in the generated layer returned 0 and logged nothing, and an async
one returned instead of aborting. Both now reach the shim's reporter through bind slots: Goodnotes
fills 33 of 33, and `trylayer` checks every stub both ways (814 of 814). No stub was reached while
opening the test document, so the log has no "missing symbol used" line yet; that says nothing
about other paths through the app.

## The layer answers more, the report says how, and the shaders are rebuilt on the phone

**Coverage is measured, per symbol.** `mklayer --report` writes what became of every gap symbol
beside the layer, and `cycle.sh` fails a run when an answer falls back to a stub or a hazard
appears, against `reports/<app>-<os>.coverage.json`. It found things the old totals hid, each
fixed and checked on the phone:

- three async function pointers were zero words, which resolve to the record itself, because the
  pack answered their entries with stubs that had no Tu; they now point at an abort stub that
  names them;
- thirteen metadata accessors handed back null metadata, because their types had no descriptor
  in the gap; twelve now return a stand-in's metadata (`trylayer`: 12 of 12), and Goodnotes'
  hazards fell from 18 to 6;
- sudo's prompt, which has no newline, fused with the first line of anything read back from the
  phone, and the filter deleted both: every library list the loop fetched had lost its first
  entry;
- a symbol the pack only stubs was counted as answered and left alone; the layer now answers it
  itself, and is ahead of the pack in dyld's flat search.

**Stubs return their type's default.** From the phone's own demangler: 0.0 for a Double, the
empty string's two words for a String, the runtime's empty Array, Dictionary and Set singletons,
zero for integers and pointers. Checked with constructed stubs of every class: 12 of 12 return
their default after reporting. Generic or opaque results, metadata accessors and types it cannot
size stay zero-word stubs and are flagged.

**Aliases from rewritten names.** A newer SDK's @Sendable changes the mangling and not the call;
the layer re-exports such a symbol to the OS's spelling when that resolves into a library the app
links, a function and its Tu together. Three constructed variants of 17.0 exports each landed on
the OS's own address. Goodnotes has none: its candidates are new in 18 or answered by the pack.

**An empty gap is an answer.** A test app at MinimumOSVersion 18.0 that imports nothing new
failed its build every launch; it now gets an empty layer, built once (0.53 s). The same app
answered the question of the needs-lift cache: an update installs into a new bundle container
(1168C747 to 450468DB), so a verdict cached by path cannot outlive it. Measured on an installd
update through ios-mcp, not an App Store one.

**Shaders without the Mac.** The daemon rebuilds an app's too-new shader libraries itself
(`osliftmetal`, the C port of `metaldowngrade.py`), with the toolchain installed by hand. Its four
Goodnotes libraries match the Mac's byte for byte (dafdc6f5, 7644ed70, 68b1fba0, 53488949), the
app is served them rather than clamped copies, and ink draws. Fetching the toolchain on a phone
without one is built and checked on the Mac only (download, decrypt, extract, thin, sign: the
cdhashes match `codesign`'s); it has not run on the phone.

**The Settings pane works without a respring.** Turning Goodnotes' switch off left its next launch
untouched by the daemon, and the app died as stock 17.0 has it; turning it back on lifted the
next launch. Rebuild Layer discarded and rebuilt a layer (0.52 s), the coverage line reads
"415 of 508 missing symbols answered, 6 hazards", and the daemon log page opens at the end.
runningboardd's hook no longer clears bit 2 of executionOptions (a launch that only builds the
dyld closure); a lifted launch after a userspace reboot was still suspended and hooked, so
ordinary launches do not carry that bit.

**One pack per SDK runs Goodnotes.** The pack planned from the iPhoneOS 27.0 SDK rather than from
Goodnotes' gap opens the document, takes ink and reports no fault, with the layer writing the
rest on the phone.

## What iOS 15.0 needs: a pack that loads there, and the runtime a release older

The package declares `firmware (>= 15.0)` and the tweak's private API was checked on 15.0, 16.5
and 17.0; nothing else had been. No 15.x device is attached. A 15.0 shared cache and its dyld are
(iPhone12,1, 19A346, this project's device model), and they answer most of what the floor asks.
**The pack could not have loaded on 15.0, so no lifted app would have started; and the app's gap
there included every retain it makes.** Both are fixed. What is left is listed with the reason.

Every check below was run against 17.0 and 16.5 as well, and every new check was first pointed
at the artefact it was written for, to see it fail.

### The baseline

`build_baseline.py` over the 15.0 cache, unchanged: 2361 images, 1,920,811 exported symbols,
none failed, written beside the others as `baseline/ios-15.0.json.gz` (untracked). It needs
PyYAML, which none of this Mac's python3 interpreters has any more; it ran under
`~/marker-env/bin/python3`. An absence in it is an absence in the cache: `ipsw dyld symaddr`
finds no `swift_retain_x19` or `swift_isUniquelyReferenced_nonNull` in 15.0's libswiftCore and
no `objc_retain_x19` in its libobjc, and does find `objc_retain` and
`swift_isUniquelyReferenced_nonNull_native`.

### The pack did not load on 15.0

packcheck on 15.0, built as the loop builds it:

    per-app pack, built for 16.5     AppIntents absent; 6 imports unbound in each slice
    SDK pack, built for 16.5         AppIntents, Charts, CoreTransferable absent; 6 and 4 unbound
    both, now                        every binding resolves; those three absent and weak-linked
    16.5, 17.0                       every binding resolves, before and after

The six, per slice: `swift_retain_x19` and `swift_release_x8`, which `forwards6/av_load.swift`
calls because it is compiled for 17.0; Foundation's `Array._bridgeToObjectiveC()` and
`String.data(using:allowLossyConversion:)` and CGFloat's descriptor, which 15.0 keeps in
libswiftFoundation and libswiftCoreGraphics and 16.0 moved into Foundation and
libswiftCoreFoundation; and AppIntents' `AppShortcut` and StoreKit's `Message.Reason`, which are
iOS 16. All strong, so neither mklayer's plain dlopen of the pack nor the app would load it.

The pack is now built for 15.0 (`TARGET_OS` in mkshim). The SDK's tbds carry `$ld$previous`
entries that name the older libraries below 16.0, and 16.5 and 17.0 still answer there --
libswiftFoundation re-exports Foundation on both. The two forwards that use iOS 16 API say so
with `@available`, which makes their references weak, and the linker then writes AppIntents' load
command weak because nothing imports from it strongly. Compared with the same packs built for
16.5: the per-app pack keeps its 705 exports and 399 imports with those six the only ones
changed; the SDK pack keeps its 2365 and 412 with three moved and nine iOS 16 references made
weak. Every Swift forward and the generated stand-in sources of both plans compile to identical
instructions -- the SDK plan's opaque stand-ins differing only in six of those references being
weak -- except `winback.swift`, whose call to the now weak initializer is no longer a tail call.

**Three more that the pack's own check could not see.**

- *The stand-in it re-exports.* libswiftSynchronization, built for 17.0, imports
  `swift_getTypeByMangledNameInContext2` strongly: present on 17.0, absent on 16.5 and 15.0. The
  pack re-exports it, so mklayer's dlopen of the pack loads it too, and on both older OSes would
  fail and write no layer. The copy built on 2026-10-24, which the loop installs, has the import;
  the 16.5 section above passed because packcheck had only ever been pointed at the pack. Built for
  15.0 it calls the older form, which the shim interposes as it answers the new one, and that call
  is the only instruction that differs in either slice; ImagePlayground's stand-in, rebuilt the
  same way, disassembles identically. They now rebuild when their Makefile changes, and the loop packchecks every shipped
  stand-in against every baseline, quietly unless one fails.
- *The slice an arm64 app loads.* packcheck read imports only out of chained fixups and counted
  slices by machoimports' headers. The SDK pack's arm64 slice -- the one Goodnotes, an arm64 app,
  loads -- binds through LC_DYLD_INFO opcodes, because `-undefined dynamic_lookup` turns chained
  fixups off for arm64; so that slice was checked against nothing and credited with arm64e's
  imports. Reading them with `dyld_info -imports` gives the same six per slice for the old
  per-app pack, and found what the same blind spot hid: `OSLIFT_MAY_BE_ABSENT` could not weaken
  an opcode slice, so `withThrowingDiscardingTaskGroup` was a strong flat import in arm64 that
  16.5 and 15.0 lack. `-fixup_chains` keeps the same exports and imports less `dyld_stub_binder`,
  those two now weak, and mkshim fails if a slice cannot be weakened. No arm64 process loads the
  pack unhooked today -- mklayer runs arm64e, and the hook makes every import in the app weak --
  so this had no effect yet; it made the check wrong.
- *rpaths read as libraries.* Pointed at the tweak's own binaries, packcheck read dyld_info's
  `-rpaths:` section as four absent libraries. Fixed, all eight -- OSLift, OSLiftEnv, the Settings
  bundle, liftd, osliftgap, mklayer, mkstubdylib, osliftmetal, as built in the main checkout --
  bind on 15.0, CydiaSubstrate aside, which is the jailbreak's.

### The runtime the app calls is a release newer than 15.0's

Goodnotes' gap, every OS import nothing on that OS exports, from the bundle's own import tables
and resolved flat as the hook resolves them (the device's count differs slightly; 17.0's says
508):

    17.0    507
    16.5    830
    15.0   1825    of the 1318 more than 17.0, 238 in the runtime libraries (libswiftCore,
                   libswift_Concurrency, libobjc, libSystem, libc++, two overlays), and 195 of
                   those missing on 15.0 alone

A stubbed SwiftUI modifier costs a feature; a stubbed retain costs the app. The runtime ones that
have an exact answer now have one:

- **The register forms of retain and release.** Goodnotes imports 46 `swift_retain_xN` /
  `swift_release_xN` and 41 `objc_retain_xN` / `objc_release_xN`, all strongly; 15.0 has none.
  Read off 16.5 and 17.0: `swift_retain_x19` is `mov x0, x19` (16.5: `x8`) and then swift_retain's
  own body, `objc_retain_x19` is `ands x0, x19, x19` and then objc_retain's, and every slow path
  is an ordinary C function entered with nothing saved -- RefCounts::incrementSlow, the hooked
  `_swift_retain`, objc_msgSend with `@selector(retain)` in x1, objc_retain_full. A caller can
  rely on nothing the standard convention does not give it, so `mov x0, xN; b base` is the same
  function. `shim/forwards/register_variants.S` defines all 152 that 16.5 and 17.0 export, the
  bridgeObject pair included; on those two the pack's copies replace the OS's for the app, at
  one branch each.
- **`__swiftImmortalRefCount`**, an absolute symbol, `0x80000004ffffffff` on 16.5 and 17.0.
  Goodnotes' executable binds it 16,378 times into the refcount words of its static objects;
  unanswered, the hook would bind them to 0, an ordinary count of one that a release can take
  to the deallocator. 15.0's swift_retain and swift_release already read that value as immortal
  -- the increment overflows into UseSlowRC, and `cmn w1, #1` finds the low 32 bits all ones --
  and 15.0's dyld returns an absolute export as `kind = 2` with its value. The pack exports it.
- **`objc_claimAutoreleasedReturnValue`**, aliased in `reexports.txt` to
  `objc_retainAutoreleasedReturnValue`. 17.0's claim differs only in the handshake it accepts
  from the callee and falls back to objc_retain, so both return the object at +1; 15.0's takes
  the +1 handoff from thread-local storage and never looks at its caller.
- **`swift_isUniquelyReferenced`, `_nonNull`, `_nonNull_bridgeObject`**, aliased to the NonObjC
  forms. 16.5's send an object that is not a native Swift one to
  `dlsym(RTLD_DEFAULT, "objc_isUniquelyReferenced")` and answer false when it is null, and 15.0's
  libobjc has no such function; for native objects and tagged pointers 15.0's
  `swift_isUniquelyReferencedNonObjC_nonNull` makes the same checks in the same order.

That is 92 of the 195. Left, and why:

    Duration, DurationProtocol, InstantProtocol       libswiftCore           29 strong
    swift_getExtendedExistentialTypeMetadata          libswiftCore            1 strong
    Clock, ContinuousClock, SuspendingClock,
      ExecutorJob, Task.sleep(until:tolerance:clock:),
      GlobalActor.assertIsolated and the like         libswift_Concurrency   38 strong
    OSAllocatedUnfairLock's descriptor                libswiftos              1 strong
    macho_for_each_slice                              libSystem               1 strong
    std::bad_function_call's destructor, typeinfo,
      vtable                                          libc++                  3 strong
    weak imports                                      libswiftCore, Concurrency  25 + 5

These are API, not ABI: nothing older does the same thing, so an exact answer would be a
reimplementation, and constrained existentials (`swift_getExtendedExistentialTypeMetadata`) need
runtime support 15.0 has none of. The layer answers them as it answers any gap symbol, with stubs
and stand-ins that report when reached, which is not the function. Goodnotes imports
ContinuousClock and Duration strongly; whether its launch reaches them is a device question. The
43 runtime symbols 16.5 lacks as well -- prespecialized Array members, `makeStream`, discarding
task groups -- are not new to 15.0 and are as they were.

### Libraries

Of the 132 libraries Goodnotes' images load, 15.0 has no file for 22 (16.5: 11, 17.0: 10). Five
of the strong ones ship (ImagePlayground, Synchronization, errno, signal, stdio); ten are weak,
which dyld leaves unbound; seven are strong and new: AppIntents, Charts, `_GroupActivities_UIKit`,
`_PhotosUI_SwiftUI`, libswiftObservation, libswiftRegexBuilder, libswift_StringProcessing. The
device writes an empty stand-in for each (`osliftgap --absent`, then liftd), and empty is enough:
the pack re-exports none of them, so their symbols are the layer's. `oscheck --libs` agrees, 132 of
132. (Its list of "would generate" includes the weak ones, since a library list carries no
strength; the device generates only for strong ones.)

Charts is one of the seven, so the four Charts conformances cannot be built on 15.0: oscheck's
Charts rows are 0 of 5, and `charts_conformances.c` logs each as MISSING and builds none. That
needs Charts, not a fix.

### The dyld hook needs nothing per OS

Both symbols are in 15.0's dyld by the same names; resolveSymbol starts with `pacibsp`, keeps
`x3` and `x5` in `x28` and `x25` as 16.5's and 17.0's do, dispatches on `w28 + 3` through the same
four-entry table, and tests `w25` in all three not-found branches before `Diagnostics::error`;
makeSegmentsReadOnly is a 136-byte void function that starts with `pacibsp`, as on the other two.
So the trampoline means the same there and liftd finds both by name: the table and the rest are
in docs/dyld-resolvesymbol-hook.md. Also measured in 15.0's dyld: an app with
`DYLD_INSERT_LIBRARIES` never gets a prebuilt loader (`dontUsePrebuiltForApp` tests the field
`addEnvVar` fills from that variable), so its binds do go through resolveSymbol; 15.0's cache
carries no copy of dyld to switch to, unlike 16.5's and 17.0's; and it reads the pack's
arm64e chained-fixup format (12) and the app's (6).

What the hook depends on in Dopamine, none of it checkable without a 15.x device:

- `/var/jb/basebin/gen/dyld`, which liftd reads the offsets from. On 17.0 the app's dyld image is
  that file (the 2026-10-22 crash report names `.../procursus/basebin/gen/dyld`). If the
  Dopamine that runs 15.x on this phone keeps a byte-patched copy of 19A346's dyld there, liftd's
  startup line should read `resolveSymbol +0x12020, makeSegmentsReadOnly +0xeae8`; if the file is
  missing it logs `fatal: resolveSymbol=+0x0` and exits.
- `/var/jb/basebin/jbctl proc_set_debugged <pid>`, before the text writes; and
  `jbctl trustcache add`, which osliftmetal and runprobe.sh use for executables.
- launchd honouring `WaitForDebugger` from `RBSLaunchContext.executionOptions` bit 0, Dopamine
  passing `DYLD_INSERT_LIBRARIES` and the two path variables to an App Store app, and an adhoc
  signature being enough for a dylib under `/var/jb` (measured on 17.0 only).

### What a 15.x device is still needed for

The launch, as with 16.5: the hook installing, the generators running against 15.0's runtime,
the seven stand-ins written, and how far a gap of 1825 lets Goodnotes get. Shader libraries
downgraded to 15.0's row of `metal_limits.h` (AIR 2.4, container 6) have not been produced on any
device either. And the 103 runtime symbols above: which of them Goodnotes reaches decides whether
15.0 is a floor for this app or only for the pipeline.

## Online, Goodnotes found a generic stand-in no mangled name could reach; graphs draw

**The phone came online and Goodnotes crashed.** A Swift async job (Goodnotes+0x79fb004) looked
up `RangeSet<Int>` by mangled name -- an indirect reference to the descriptor, then `ySiG` --
got null metadata and read its value witnesses at -8. The layer's generic stand-ins had no
metadata access function: `swift_getGenericMetadata`, which trygenericlayer tested, does not need
one, but the demangler calls it for a bound generic. Each generic stand-in now has one, and
`trymangledgeneric`, which looks a stand-in up the way the app does, returns `RangeSet<Int>` where
it returned null. The path most likely ran once, right after the phone came online, which is
why no run before or since reached it; RangeSet now has real storage and members in the pack.

**Math graphs draw.** With Math Assist's suggestions on, `y = x` written with the pen and tapped
offers "Graph einsetzen", and the inserted graph draws its grid, axes and the line through the
origin in this OS's Charts style. Before the LinePlot and BuilderTuple forwards it drew nothing.
`trychartslive`: LinePlot's witness table comes out of `swift_getWitnessTable` with all five
slots the pack's.

**Export and search work, and what looked like a hang was the network.** Exporting a page as a
PDF waited two minutes offline for the handwriting-recognition resources a searchable PDF needs,
then exported without them behind an alert; online, search finds the test document's text. The
"Could not load the … image referenced from a nib" lines are the app's own: the images are in a
different bundle's catalog than the nib that names them, or in none.

**The toolchain download ran on the phone.** Over a Personal Hotspot, which iOS marks
expensive, the downloader refused, as it should for 800 MB, and said "offline", which it now
does not: it names the metered network and takes `--allow-metered` from a person. Allowed once:
downloaded in 324 s, decrypted and extracted in 10 s, the same cdhashes as the Mac's build, the
download removed after install, and Goodnotes' four shader libraries rebuilt by the fetched
toolchain byte-identical to the Mac's.

**The zero-size Metal layer is offscreen.** `nextDrawable` fails for a
`RendererInterface.SharedRendererView`, 0x0 and in no window, inside a paging item of the same
size: a page renderer for a page that is not on screen, asking for frames anyway. Ink and the
visible page draw, and it costs nothing at rest: with a document open and idle, Goodnotes sat at
0.0% CPU and logged no failed drawable in ten seconds -- the failures come in a burst while a
document opens and renders. So there is nothing to guard; whether iOS 18 asks the same way has not
been checked.

## ChatGPT, an App Store update, and the records a second app needed

**ChatGPT 1.2026.293 (MinimumOSVersion 18.0) reached its conversation screen.** Nine faults
stood in the way, met in this order, and all but the first were fixed by a generator rather than
by a forward, so each fix answers the same kind of symbol in every app:

- `IntentParameter`'s file initialiser takes `[UTType]` where 17.0's takes `[String]`. A forward in
  the pack, `shim/forwards/intent_file_parameter.swift`, maps each type to its identifier and calls
  17.0's own through a bodiless `@_silgen_name` declaration: the parameter is `_const`, which
  rejects anything but a literal in source.
- An entity initialiser whose name differs from 17.0's only by `Yt`, `_const`. It has no ABI
  effect, so the layer aliases it: mklayer looks the `_const`-less spelling up in the library's
  export trie and finds 17.0's.
- An iOS 18 Spotlight call that is async. Async stubs used to abort; they now resume the caller
  through the resume function at context+8, with the same typed default a sync stub returns in
  x0/x1/d0 and x20 zero for "did not throw". That turned 15 of ChatGPT's 25 aborting stubs into
  defaults.
- `hoverEffect`'s opaque type: the pack's stand-in planner read the return type off the wrong
  overload. It now matches the overload by argument labels before falling back to the name.
- Stand-ins with no access function: the descriptor's accessor field was zero, so any mangled
  name containing a plain stand-in failed to resolve. Every stand-in has one now.
- `View.gesture`'s opaque result. A protocol extension member whose `some P` is `Self` is answered
  with `self` on the phone: the layer writes the opaque type descriptor (flags `0x000200c4`, the
  member's generic parameters, the opaque parameter bound to P, and an accessor that returns the
  Self argument, `ldr x0, [x0, #8*(1+n)]`). Which members qualify is per-SDK data,
  `opaque-self.txt` (445 rows for the 27.0 SDK), since the mangling does not say.
- A stand-in used as a `View`, and a modifier's body. A stand-in has no storage, so it borrows the
  conformance of a type with none: `EmptyView`'s for View, `EmptyModifier`'s for ViewModifier,
  copied into the layer at load (`BIND_WITNESS_TABLE`). The runtime does not read a dlopened
  image's `__swift5_proto` on its own -- the records were well formed and
  `swift_conformsToProtocol` answered null until `swift_registerProtocolConformances` was called
  with them.
- Null metadata from generic stand-ins: an imported generic `Ma` now resolves to the stand-in's
  access function as a plain one does.

**The current stop is the requirement count.** `GroupElementsOfContent<Subviews: View, Content:
View>` takes four key arguments, two metadata and two witness tables; more than three reach the
access function as a pointer in x1. The stand-in declared two, so it read that pointer as
metadata. The requirements come from the SDK's symbol graphs (`sdkmap.py`'s `key_requirements`):
199 of the 27.0 SDK's new generic types state theirs in an order that is certain, 244 do not
(a nested type's, a dependent member's, or two protocols on one parameter), and those are left
unwritten rather than written wrong. The pack's own compiled stand-ins take them already --
`GlassEffectContainer`'s descriptor now reads params 1, requirements 1, key arguments 2,
requirement flags `0x80` -- and `generic-requirements.txt` carries them to mklayer.

**Goodnotes updated itself from the App Store, 7.1.30 to 7.1.34 (MinimumOSVersion 18.6), with no
Mac step.** The update check was spoofed, the install allowed, and liftd prebuilt the new bundle's
layer in 3.20 s; the shader libraries were already prepared, being content-addressed and
unchanged. The first launch came from the new container, filled 128 of 128 binds, opened the test
document and drew ink. Before this, SpringBoard computed the layer's cache key itself, and an
update to oslift could leave it naming a layer the new daemon never built, so the app ran with
none. The key is the daemon's alone now: SpringBoard inserts a fixed per-app link,
`<cache>/<bundle id>/liblayer.dylib`, and the daemon points it at the right layer before the app
resumes.

    coverage, 3 November           Goodnotes 7.1.34   ChatGPT 1.2026.293
    gap                            555                865
    generated on the phone         100                201
    typed defaults                  53                 62
    the pack                       154                136
    deliberately empty              47                 69
    stubs                          201                397

## The runtime relaxations are checked on every build, and hold on 15.0

`shim/swift_witness_patch.c` is the most version-sensitive thing the pack carries: it rewrites
instructions in the running OS's libswiftCore where an instruction shape says to. Twice now a
shape read off one OS missed another -- 16.5's -- and nothing in the build could see it. 15.0
had never been scanned.

The scans are now pure functions in `shim/swift_witness_scan.h` -- words in, rewrites out,
nothing written or printed -- and the patch file only finds the image, makes the pages
writable, writes what they answer and logs it. `tools/tryrelax.c` includes the header and
nothing else of the shim, so the Mac runs the code that ships. `tools/relaxcheck.py` builds it
with the host's clang, takes libswiftCore out of each cache in `work/` with `ipsw`, and holds
each build's sites as read in its disassembly; `mkshim.py` runs it before planning and stops on
any difference. In a git worktree it finds the main checkout's `work/`.

Every site, found exactly once, at its unslid cache address:

                          15.0 19A346          16.5 20F66           17.0 21A329
    witness  bound check  0x185115084 b.ls     0x18112ebec b.ls     0x18154fa7c b.hs
    lookup   kind check   0x18512f680 (#4)     0x18114e8dc (#4)     0x1815750bc (#5), 2 of them
    lookup   subject      0x18512f858          0x18114eab4          0x1815753cc
    lookup   same-type    0x18512fd34          0x18114ef90          0x181575ef0 (b.eq form)
    lookup   base class   0x18512ff4c          0x18114f1b0          0x1815760dc
    sametype kind check   declined             declined             0x1815750bc

**15.0 needed no matcher change.** Its bound check is 16.5's form, `cbz x1 / subs x11, x1, x14 /
ccmp x15, x1, #0, cs / b.ls`, at instantiateWitnessTable + 832, and the b.ls it redirects went to
the fatalError "generic witness table at %p contains out-of-bounds requirement descriptor". Its
kind check bounds at 4, as 16.5's does, Swift 5.5 knowing the same four kinds; its three tag
tests are in `_checkGenericRequirements`, each `ldrh / cbz / cmp #1 / b.ne` to a `mov xN, #0` --
the subject, the other side of a same-type requirement (`mov x8, #0; cmp x25, x8; b.eq`), and
the base class -- as on the other two. So the bug is present there and the patches mean the same.

**17.0's second kind check is not a second function.** It is the pack-requirement path at
`_checkGenericRequirements` + 872, 0x16c past the first, and anchored on either the span holds
the same three sites. A fourth tag test in that span, 0x1815765d4, has neither outcome on the
null path and is left alone, as it always was.

**sametype does not apply to 15.0 or 16.5, and now says so.** Its rewrite clears the error flag
and enters the compiler's per-requirement unwind. On 15.0 and 16.5 there is none: the
unknown-kind block stores its error and branches to `_checkGenericRequirements`' own epilogue
(`ldp fp, lr` ... `retab`, 0x1851302a4 and 0x18114f508), the loop and the check being one
function there. Entering that with the flag clear would return "satisfied" for every requirement
not yet checked, without the generic arguments and witness tables they add. The scan already
refused it, as an unknown shape; it now recognises the shape, and `OSLIFT_PATCH=sametype` logs
that the relaxation does not apply instead of that it failed. The default, witness and lookup, is
unaffected.

**A witness match that is not unique is not patched.** On no OS is there more than one, but a
matcher loosened to accept any operand order and condition without the register pairing finds
two on 15.0, and the shim now leaves both alone rather than redirect a branch in code nobody
read. Without the register pairing alone it still finds one everywhere: it is the operand and
condition pairing that pins it.

The check fails when it should. Reintroducing either of 16.5's original defects -- a kind bound
of 5 only, or 17.0's operand order only -- fails the 15.0 and 16.5 rows and passes 17.0's; a
lookup branch one word late fails all three; losing the epilogue recognition fails 15.0 and 16.5
on sametype; a build no row was read for is checked for shape and named. The refactor changed
nothing: the old and new code applied to private copies of each OS's text leave it
byte-identical (7, 7 and 10 words with sametype), and on the phone, `tools/relaxprobe.c` built
around each and run from a directory of its own wrote the same words -- 6 by default, 10 with
sametype -- at 17.0's addresses in the table above, slide 0x1180000, with the same log lines.

The dyld hook is not matched by shape: liftd finds both functions by name, and `oscheck --dyld`
checks the names. What the trampoline does assume is that resolveSymbol's first instruction can
run from another address. It is `pacibsp` in 15.0's dyld, 16.5's in-cache copy and the phone's
`gen/dyld`; makeSegmentsReadOnly, whose first instruction liftd overwrites with `ret`, starts
with `pacibsp` in all three as well, so nothing has signed LR when the `ret` runs.

## The method stand-ins are a file beside the pack

`selgap.py`'s rows were a generated header compiled into both slices of the pack. They are
`objc-standins.txt` now, staged beside the pack and read by the shim at load
(`shim/method_standins.h`), so the pack is the same code whichever SDK the table came from and a
new SDK is a new file. Same rows, same conditions: the 1778 rows parsed from the file equal the
header's field for field, and a probe on 17.0 installs the same six methods with either pack --
`-[UIColor linearExposure]` answering zero, and `-[UIToolbarAppearance prominentButtonAppearance]`
and its setter as this OS's `doneButtonAppearance` pair, IMP for IMP. A missing, empty or
unreadable table is one log line and the three rows written into the shim.

    pack      arm64 1129824 -> 1015224 bytes, arm64e 1162664 -> 1031552, fat 2335360 -> 2088528
    table     88497 bytes of text, read and split in 0.21 to 0.27 ms on the phone
    exports   2459 per slice, unchanged

**The linker's merged strings were worth 13% of every pass.** The first build read the table in
0.2 ms and still loaded 12 ms slower in the probe, 241 ms against 229. The retry that runs as
images arrive looks every waiting row's class up by name, and the compiled table's names had been
merged into one copy per class, where the file gave each row its own. 300 passes over the table
took 42.4 ms from one copy per row, 37.0 ms from one per class and 38.0 ms from the compiled-in
strings. A row now shares its class's name with the row before it, and the dlopen is 224 to 229 ms
against 226 to 229.

## Ice Cubes: a lookup that answered Swift.Int, and a view this OS cannot form

**Ice Cubes (MinimumOSVersion 18.5) died in HStack._makeView with a null generic argument.** The
type trace had the cause one line earlier: the lookup of its root view's type,
`{HStack}y{TupleView}y...{ForEach}ySay{SidebarSections}GSiADyAKySayAIGSi{kind 2 at liblayer.dylib+0x8050}y{Tab}...`,
answered 0x1dc3db7f0, which is `$sSiN`, Swift.Int. SwiftUI then read HStack's Content out of
Int's metadata. liblayer+0x8050 is `$s7SwiftUI10TabContentPAAE5badgeyQrSiFQOMQ`, the opaque result
of iOS 18's `TabContent.badge(_:)`, which the layer answers with a zero record (coverage:
`zero-data`).

**The runtime answered with the last type it had read.** Two pieces of 17.0's libswiftCore, read
in its disassembly:

- `ResolveAsSymbolicReference` (0x18155be18) takes a context reference to a protocol (kind 3), an
  opaque type (kind 4) or anything with bit 4 of its kind set, which is every type, and returns
  null for anything else. A zero record's kind is 0. 15.0's resolver makes the same three tests.
- `Demangler::demangleType` (0x18158ad10) reads the name one operator at a time onto a node stack.
  When `demangleOperator` returns null its `cbz x0` leaves the loop by the exit a name read to the
  end takes, and the function pops and returns the top of the stack. Just before the reference the
  stack held `Si`. `swift_getTypeByMangledNameImpl` checks only that the node is not null.

The same happens wherever such a name is looked up, the runtime's own lookups included.
`mangled_rewrite.c` had already seen it once, `_DictionaryStorage<String, CAAction>` coming back as
String, and worked around it for the one marker it knew.

**The demangler now fails such a name.** The `cbz` is sent to the block that a name whose first
operator fails already reaches: `createNode(Suffix, Text)`, for which the type decoder has no case.
Every caller of demangleType already had to take that answer, so no caller sees anything new. The
function is the same on all three OSes, and the scan finds it once on each. Among 605, 993 and
1091 `bl; cbz x0` pairs, the pop that follows it pins it on its own.

**A View this OS cannot form is answered with EmptyView.** Failing honestly still takes the whole
type down with one leaf. Where the reference sits in an argument whose parameter's only
requirement is View, mangled_rewrite.c answers that argument with EmptyView, and with EmptyModifier
where the requirement is ViewModifier. The layer already uses both as neutral witnesses. The
innermost such argument is the one replaced. For Ice Cubes that should be TabView's Content: the
badge is inside ForEach, which constrains nothing, and inside `TabContentBuilder<V>.Content<C>`,
whose C has to be TabContent.

It could not be done in `_checkGenericRequirements` or `_gatherGenericParameters`. The type decoder
returns as soon as an argument fails, before it builds the bound generic whose requirements say
what the argument has to be. Nor could it be done only in the shim's wrappers: SwiftUI gets a view's
Body as an associated type whose opaque underlying type the runtime looks up itself. What every
lookup does pass is the runtime's own compatibility override for `swift_getTypeByMangledName`. The
wrapper loads an `Override` static once and, if it is set, calls it with the lookup's arguments
and the runtime's implementation: x0 the request, x1/x2 the name, x3 the arguments, x4/x5 the
substitution functions, x6 the implementation, x8 the answer. In 17.0's libswiftCore, 18 call
sites go through that wrapper: associated types, both opaque type paths, requirements, fields, and
the InContext entry points. The shim fills the slot with a trampoline that rewrites at most the
name and tail-calls the implementation. A name none of whose references the resolver turns down
costs one pass over its bytes.

The two wrappers, Name's and Node's, are the same code. The scan tells Name's apart by its
implementation, which calls demangleType. On 15.0 that wrapper is a C++ function nm does not
export, which is why the slot is found by scan and not by symbol:

                            15.0 19A346          16.5 20F66           17.0 21A329
    demangle operator loop  0x18513f524          0x181160264          0x18158ae20   b4000120 -> b4000200
    override lookup slot    0x1d9a8bf48          0x1dd979158          0x1d9453260
      its implementation    0x185123b4c          0x181141498          0x181562d6c

`shim/mangled_tree.h` reads the name the way the demangler does and writes it back out with every
back-reference spelled out, so one argument can change without renumbering the rest. Reading a
back-reference wrong would make a different type, so `tryunformable model` holds the reader to the
runtime. Every name in SwiftUI's `__swift5_typeref` that resolves without context, 3639 of them,
is read, written back out and looked up again. All 3639 give the same metadata. The first run had
three rewrites that did not resolve again, though none came back as a different type. Two
outgrew the 16 KB they were written into: a Section of nested StaticIfs, whose spelled-out
back-references are what make it long. The third was an Array of a labelled tuple. Identifiers
are substitutions, which is what makes `AA` name a module, and a tuple's labels are identifiers.
The reader had not counted them. A name the reader does not read is left to fail.

**On the phone** (`shim/ondevice/tryunformable.c`; the pack as the part type lookups go through,
since the whole pack does not build on this tree today). Each case was looked up through the
interposed entry point and through InMetadataState, which only the override reaches. The two
gave the same metadata in every case:

    case                                            17.0 alone        with the pack
    Si, then a zero record                          Swift.Int         NULL, said once by name
    HStack<TupleView<(Text, Int, zero's opaque)>>   Swift.Int         HStack<EmptyView>
    TabView<Int, zero's opaque> (Ice Cubes' shape)  Swift.Int         TabView<Int, EmptyView>
    _ViewModifier_Content<zero's opaque>            NULL              <EmptyModifier>
    Array<zero's opaque>                            NULL              NULL, said once by name
    View.opacity's opaque type, zero for Self       NULL              ModifiedContent<EmptyView, _OpacityEffect>
    a body's opaque type over the HStack above      Swift.Int         HStack<EmptyView>
    HStack<an empty slot>                           (aborts)          HStack<EmptyView>

The body case is the path SwiftUI takes to an app's view. Its underlying type is looked up inside
the runtime, and the report names that lookup. The override costs nothing measurable: 0.37 to
0.41 us per lookup with it, 0.37 without, for a name with no references. With two references,
0.57 to 0.58 against 0.56 to 0.57. 17.0's InMetadataState has nothing in front of the wrapper to
cache the answer. relaxprobe on the phone writes the seven words relaxcheck has for 17.0 and finds
the slot at 0x1da5d3260, which is 0x1d9453260 plus the slide.

**Not yet seen:** Ice Cubes itself. Its binary is encrypted on disk, so the full root name has not
been read: the trace prints 256 bytes of it. Past those, the reader may meet an operator it does
not read, a function type or an existential. Then the name fails, said by name, and Ice Cubes still
stops there. If it reads, the next stop is probably `TabView.init(selection:content:)` for
TabContentBuilder content. The layer answers it with a stub that logs and returns a zero word,
leaving the TabView it should build in x8 unwritten.

## iOS 18's Tab API on 17.0, answered by what it means

17.0's SwiftUI carries the Tab API privately: `SelectableTabs` is TabContent, `Tab<A, B, C>` is
there with `value`, `content` and `tabItem` fields, `_BadgedTabs` is what `badge(_:)` makes. The
rename families (`rename-families.txt`, osliftfamily) alias what differs by identifiers alone. What
they cannot -- an initialiser 17.0 never exported, a result that is `some` in one and concrete in
the other, a type the SDK added that is one 17.0 has -- the layer now answers by reading the gap
symbol's demangled text in this OS's names and comparing it with this OS's exports below the same
context (`mklayer_match.c`): the families' renames, read directly with `--families` and learnt from
any type-level `--alias` row besides, and the reviewed equivalences of `equivalents.txt`
(`--equivalents`). Nothing below names Tab.

    unit / outcome                      what it answers                                   Ice Cubes
    mklayer_construct.c  memberwise     an OS type's initialiser 17.0 does not export,         2
                                        built field by field from its field descriptor and
                                        metadata by the pack's oslift_construct
    mklayer_opaque.c     opaque-concrete  `some P` whose older sibling returns a concrete      2
                                        type: the member re-exported to it, the descriptor's
                                        underlying type that type, its conformance looked up
                                        by the pack's oslift_opaque_witness
                         opaque-self    (existing) now also for a renamed protocol             2
    mklayer_equiv.c      equivalent     a symbol whose text with renames and equivalences      8
                                        is exactly one export; an equivalent type's own
                                        descriptor, whose access function returns the
                                        other's metadata
    mklayer_drop.c       drop-optional  the older function without one added Optional,         2
                                        forwarded with that register taken out
    mklayer_conform.c    conformance    a stand-in's conformance with no donor, its witness    1
                                        table built from the protocol's requirements
    mklayer_stubs.c      default:standin  a function returning a stand-in, which has no       35
                                        storage: nothing to write is its value

Ice Cubes' Tab family, 51 gap symbols, with main's mklayer and the family table against this one:
32 stubs, 4 zero words, 34 hazards before; 15 stubs and 16 hazards after, every one of the 15 a weak
import the app reaches only under `#available(iOS 26)`: six `Tab<Never, ...>` initialisers (17.0
spells that Tab with ImplicitTabIdentifier, not an equivalence of Never), four with a
LocalizedStringResource title and two with a LocalizedStringKey one and a role (a frozen type whose
registers the text does not say), both `ForEach.create` and `Section.create`. Whole app: 139 hazards
to 92.

**Memberwise.** 17.0's field descriptor for Tab: `value: x`, `content: q_`, `tabItem: q0_`, three
key arguments and no requirements. `init(value:content:label:)` matches a value of A, a closure
producing B and one producing C to them; `init(value:role:content:label:)` drops `role: TabRole?`,
an Optional of a stand-in, which has nothing to destroy. The layer's thunk saves x0-x7, points at
the caller's stack arguments and calls `oslift_construct` with the plan: the metadata from
`swift_getGenericMetadata` and the arguments the plan names, each field's offset from the
metadata's field offset vector, the value taken with its type's initializeWithTake (an initialiser
owns its arguments), each closure called with the field as its indirect result and its context in
x20. Read back through the OS's reflection metadata: `Tab<Item, Text, Text>: value=search,
content=Text(...), tabItem=Text(...)`, and the same for the role overload with `value=profile`.

**Concrete opaque results.** `TabContent.badge(_:) -> some TabContent`, renamed, is 17.0's
`SelectableTabs.badge(_:) -> _BadgedTabs<A>` up to the result. Both return through x8 and take
Self's metadata and witness table, so the member is a re-export; the descriptor is written with
`7SwiftUI11_BadgedTabsVyxG` as its underlying type (mangled without substitutions and checked by
demangling it back) and an accessor that hands the opaque arguments to `oslift_opaque_witness`,
which instantiates `_BadgedTabs<Self>` and asks `swift_conformsToProtocol` -- the conformance is
conditional, and the lookup checks and instantiates it. This is tried before the opaque-self table,
which lists badge too: self would satisfy the type and draw no badge. Read back:
`_BadgedTabs<Tab<Item, Text, Text>>: count=7, base=...`; hosted, the tab bar item reads `home/3`.

**Equivalences.** `DefaultTabLabel` is `Label<Text, Image>` (17.0's same initialisers build that),
`SidebarAdaptableTabViewStyle` is `DefaultTabViewStyle` (the tab bar, which is what the sidebar
style is without room for a sidebar; both empty structs). A function whose text, so replaced, is an
export is re-exported; the type's descriptor, where nothing re-exports it, is a stand-in whose
access function returns the other type's metadata, resolved by mangled name once by the pack's
`oslift_equivalent_metadata`; and the type's conformances the app imports have to be the other
type's exports, or the equivalence is taken back out for that app: ChatGPT imports
`DefaultTabLabel : View`, which for Label<Text, Image> is conditional, so ChatGPT keeps its stand-in
and its layer is unchanged. `Tab("Home", systemImage:, value:)` read back:
`Tab<Item, Text, Label<Text, Image>>`.

**The TabViewStyle donor was wrong, and the probe said so.** Borrowing DefaultTabViewStyle's
witness table for a SidebarAdaptableTabViewStyle stand-in, as EmptyView's is borrowed for View,
aborts in AttributeGraph on the first update: its `_makeView` types attributes for
`_TabViewValue<DefaultTabViewStyle, _>` and is handed the other. With the equivalence the style is
DefaultTabViewStyle throughout and the same root renders.

**Neutral witness tables.** TabSection conforms to TabContent with no donor. (The reason given
here first, that on an iPhone its sections are sidebar-only and contribute nothing, was wrong:
see "TabSection is its tabs" below. The neutral table still answers a stand-in with no
equivalence.) SelectableTabs' descriptor on 17.0 has eight
requirements: three associated conformances, three associated types, two getters. Answered as a
generic witness table (flags 0x20000, one per conforming type, since the runtime caches what it
resolves in the table): `_IdentifiedView` is `7SwiftUI9EmptyViewV`, `Body` is `\xffx` (the
conforming type, in the protocol's context), `TabIdentifier` is `q1_`, the parameter the
conformance's own `D == B.TabValue` names; each associated conformance is an accessor calling
`swift_conformsToProtocol`; `_identifiedView` writes nothing, `body` copies self. Read back:
`TabValue Item, _IdentifiedView EmptyView, Body TabSection<...>; is TabContent true`. The first
build put the names on odd addresses, so the low bit that marks a word as a mangled name carried
into the address and the runtime returned the name as metadata; they are on two bytes now, as swiftc
emits them.

**ForEach.create is not reached on 17.0.** The SDK's ForEach initialisers are inlined into the app
as `if #available(iOS 26) { self = ForEach.create(...) } else { <the View initialiser, then
unsafeBitCast> }` (SwiftUICore's interface), so Ice Cubes imports `create` weakly and takes the
else branch; nothing here spoofs availability. Calling 17.0's `ForEach<..., C: SelectableTabs>
.init<A1>(_:content:)` from it would need its key arguments, and those are not the text's: swiftc
6.4 drops `ID: Hashable` from `create(_:content:)`'s (made redundant by `ID == Data.Element.ID,
Data.Element: Identifiable`) and passes no metadata for ID in `create(_:id:content:)` (the KeyPath
argument carries it), measured from the IR of the same generic signatures. Left as stubs; the
`member` rows of `equivalents.txt` are where such a pairing and its measured layout would go.

**Verified on the phone.** `tools/tabprobe/run.py` builds an iOS 27 SDK probe at a 17.0
deployment target and runs it with a layer written by this tree's mklayer with liftd's arguments,
osliftfamily's table and both pack helpers linked into the probe (the installed pack predates
them): tab, role, badge, placement, label, role-label, section and style read back as above, an
ImageRenderer of Ice Cubes' root view in shape renders 390x844, and a UIHostingController in a
window holds a UITabBar with items `home/3`, `search/-`, `profile/-`. Byte identity: Goodnotes'
and ChatGPT's layers from this mklayer and main's, both with liftd's arguments and the family
table, are identical; their reports differ only in 32 and 83 stubs now reported `default:standin`.

## Ice Cubes' Body witness: the override saw it, and the reader stopped

**With both patches in, Ice Cubes aborted instead of faulting:** "failed to demangle witness for
associated type 'Body' in conformance 'Ice_Cubes.AppView: View' from mangled name '\x02\xdd^5' -
TypeDecoder.h:1359: Node kind 210 ... unexpected kind". Kind 210 is 17.0's Suffix, the demangle
fix's answer. The witness name is the root view type itself, which within its own module is
mangled with the underlying types in place of its opaque results. It begins `02 dd 5e 35 00`,
which is where the printed name stops.

**It was not a path the override misses.** The stack runs SwiftUI → swift_getAssociatedTypeWitness →
its slow implementation → `swift_getTypeByMangledName` + 0x208, the return address just past the
wrapper's `blraaz x26`, the call to the override → the implementation →
`swift_getTypeByMangledNode` → the decoder → `createDependentMemberType` → the inner witness lookup
for AppView's Body, through the same wrapper, which failed. On 17.0 `swift_getTypeByMangledNode` has
two callers: `swift_getTypeByMangledNameImpl`, after the override has seen the text, and
`getObjCClassByMangledName`. Its own override would only ever see a node already made from a name
that failed. The line before the abort was the override's report on that name. It printed the
name first and its verdict last, and the verdict was cut off with the rest, so the line was taken
for a type trace. The verdict now comes first.

**The reader read the zero record the wrong way.** Ice Cubes' executable is encrypted only for
0x1000 bytes at 0x17000, so the name at +0x11143b2 can be read from the file. It is 2972 bytes
with 233 references, resolved through the executable's fixups and the layer's coverage. Four of
the references are zero records, `badge` and `tabPlacement` twice each. The reader stopped at byte
0xfd with "a bound generic of something that is not a nominal type". It had taken the first
badge record for a type, which adds a substitution where an opaque descriptor adds none, so every
back-reference after it named the wrong node. The read failed well before the `Qo` that would have
flipped the guess. A zero record in a view type is the opaque result of a member this OS lacks, so
that is now the first reading. A read that stops for any other reason counts through the readings
of the unusable references before the stop. Ice Cubes' name now reads into 907 nodes. It is written
back out with TabView's Content as EmptyView: 3919 bytes, 204 slots. The limits are raised: 1024
nodes was too close.

**On the phone**, `tryunformable` now asks for a View conformance's Body through
`swift_getAssociatedTypeWitness`. Its witness table is the runtime's layout, in writable memory, and
its Body is the HStack name with Int before a zero record:

    17.0 alone                                   Swift.Int
    the pack, its override left out              failed to demangle witness for associated type
                                                 'Body' ... Node kind 210 ... unexpected kind
    the pack                                     HStack<EmptyView>

A zero record where a type stood, the reading tried second, also answers HStack<EmptyView>. The
model check over SwiftUI's names is unchanged, 3639 of 3639.

**What remains for Ice Cubes.** The section before this one gives Ice Cubes' badge a real opaque
descriptor, `_BadgedTabs<Self>`, and the Tab API real answers. Its layer on the phone, built before
those, still has the zero records, so the next launch either takes the rewrite above, TabView with
nothing in it, or, with a layer rebuilt by that mklayer, no rewrite at all. The other reference in
the name to something this OS lacks is `SidebarAdaptableTabViewStyle`, outside the TabView's content.
That section answers it as DefaultTabViewStyle.

## The pack's opaque type descriptors are the phone's now

The pack exported 1,622 opaque type descriptors (`...QOMQ`) for the 27.0 SDK, in three kinds.
1,015 were names for donors: `tools/opaquegen.py` keyed every descriptor by the generic signature
it read off the demangled name -- the member's context, how many generic parameters it declares,
its where clause with the parameters as positions -- picked up to four descriptors the supported
OSes export with the same key, and emitted a 256-byte anchor under each missing name. The shim's
`oslift_bind_opaque_descriptors` dlsym'd the first donor present at load and, from dyld's
image-added callback, rewrote every `__got` word of every image that held an anchor to the donor's
address. A copy was never possible: a descriptor's pointers are 32 bits relative to themselves and
the donor's context is gigabytes away in the shared cache. 600 were 300 compiled stand-ins, each
exported under its own name and the real one: `tools/opaquestandin.py` compiled a declaration of
the same signature returning `self`, 251 of them with the member's own symbol by `@_silgen_name`.
Two of those have a body that asks this OS for something, popoverCore's. 7 belong to the pack's
type stand-ins. And mklayer_opaque.c already wrote a self-answered descriptor on the phone for
any row of `opaque-self.txt` the pack did not answer.

**A donor is a re-export.** `mklayer_donor.c` keys this OS's own descriptors the same way -- every
one exported by an OS image loaded in mklayer, which is the app's libraries and what they link --
ranks them as opaquegen did, and exports the app's name as "this symbol is the donor's in library
N". dyld binds every reference to the donor's address, which is the word the shim wrote, with
nothing in the pack and nothing rewritten after load. The C key was held to the Python one on the
Mac: the 3,513 descriptors 17.0 exports and the SDK's 1,766, demangled by swift-demangle, give
byte-identical keys and modules. On the phone the pool is read only when a gap has a descriptor
left: 0.06 to 0.08 s per layer.

**The key took generic views' bodies for non-generic donors.** The demangler prints a generic
type's members without its parameters -- `SwiftUI.Form.body`, Form being Form<Content> -- so a
member of a non-generic type is keyed the same as Form's, and the shortest donor for every such
descriptor was a generic view's body: Form's, Chart's, Link's, List's, on the Mac as on the phone.
`tryopaquelayer` resolving Image.widgetAccentedRenderingMode(_:)'s type through Form.body, as
Goodnotes and ChatGPT name it with no arguments: null. So the donor's own descriptor is asked
now: for a non-generic context, its parent has to declare exactly the member's own parameters.
The same name through `SwiftUI.HelpLink.body`: EmptyView, and its View table the runtime's.
Goodnotes' layer passes over 50 donors in all for this, ChatGPT's 16.

**The members need where Self arrives.** A self-answered member copies self into its result with
Self's value witnesses, so it has to find Self's metadata, which comes after the formal
parameters. mklayer counted that from the demangled signature and refused any parameter type it
could not size: given every member the Mac compiles, it writes 69 of 254. The Mac compiles those
declarations anyway, so it lowers them to IR as well and reads `%Self`'s place off the
`define`: the next of x0-x7 for an integer or a pointer, of v0-v7 for floating point, the stack at
natural size and alignment past those. That is a third column of `opaque-self.txt`, `x2` or
`sp+16`: 219 members in a register and 35 on the stack, from x0 behind a CGFloat in d0 to
`sp+32` for imagePlaygroundSheet. Unoptimised, because the optimiser merges members with one body
into thunks that lose their arguments' names: at -O, 32 of the 251 could not be read. The
member's code loads Self from the stack where the table says, nothing having moved sp. A member
the app calls without naming its result in a type imports no descriptor, which ChatGPT's popover
overloads do; it is written all the same. And a protocol extension in a module whose name repeats
words of the protocol's -- `_Translation_SwiftUI`, mangled `013_Translation_aB0` -- is read now;
it was taken for no extension, and Ice Cubes' translationPresentation went to a donor.

**One member was compiled against the wrong declaration.** opaquestandin read a member's result off
the first declaration of its name and labels in any extension: ToolbarContent.hidden(_:), `some
ToolbarContent`, is declared ahead of CustomizableToolbarContent.hidden(_:), which is `some
CustomizableToolbarContent`. Four members of the latter were compiled to return the former, so
the descriptor's conformance was to the wrong protocol. A member's own extensions are searched
first now, and the self table has 484 rows, 39 more.

    pack                      main 56e3da6       this
    bytes                     1,062,272          441,136
    exports                   2,472              553
    opaque descriptors        1,622              11      the type stand-ins' 7, popoverCore's 2 twice
    shim at load              1,015 rows swept   7      over every image's __got, conformances only

The pack lost 1,613 descriptor names, the 249 members it compiled, 49 compiled member functions,
nine autolink markers the stand-ins' imports added and `oslift_bind_opaque_descriptors`. mklayer
dlopens it in 0.14 s where it took 0.20 to 0.21. The build is 50 s against main's 51.

On the phone, osliftgap and osliftfamily as installed with the daemon's arguments, then the
installed mklayer against the installed pack and this one against this pack, each with the
daemon's arguments and environment:

                      Goodnotes 7.1.34     ChatGPT 1.2026.293     Ice Cubes
                      main    this         main    this           main    this
    pack              154     121          136     82             68      46
    opaque-self       1       31           5       59             2       27
    opaque-donor      0       4            0       3              0       0
    stub-report       112     112          159     158            69      67
    zero-data         49      48           115     113            32      31
    hazards           120     120          215     214            92      90

Every descriptor and member the pack answered is the phone's: 33, 54 and 22 of them, none a stub
or a zero word. Seven more the pack did not answer are now: three stub-reports and two zero words
in ChatGPT and Ice Cubes became self-answered, and Goodnotes' onHingeChange(isEnabled:_:) and
ChatGPT's toolbarVerticalBehavior(_:), not in the 27.0 SDK, found View.frame()'s descriptor.

**Probed both ways an app reaches them.** `tryopaquelayer` loads a layer written from a gap of
these and the pack, and resolves each descriptor by name and asks it for its conformance with the
key arguments a caller passes: self-answered View.toolbarItemHidden(_:), View.glassEffect(_:in:)
with a Capsule, CustomizableToolbarContent.hidden(_:) on a ToolbarItem; donors for
toolbarVerticalBehavior (ModifiedContent<Text, _FrameLayout>), widgetAccentedRenderingMode
(EmptyView) and SpeechTranscriber.results (`Speech.SpeechDetector.results`, an AsyncStream): each
Self, or the donor's own answer at the donor's address, with the runtime's own witness table.
`tryopaquemembers`, compiled against the 27.0 SDK and run with the layer and the pack inserted,
calls toolbarItemHidden (Self in x1), labelIconToTitleSpacing (x0, the CGFloat in d0),
dismissalConfirmationDialog (sp+8), chartZAxisLabel (sp+16) and CustomizableToolbarContent.hidden,
and each returns the very value it was called on, usable through its conformance. With
dismissalConfirmationDialog's row changed to `sp+0` the same probe dies on SIGSEGV.

**What the key still cannot say** is the protocol a result conforms to. MXMetricManager.metricReports
is `some AsyncSequence`; nothing in 17.0's MetricKit has its key, and its donor is HelpLink.body, a
View, so its conformance to AsyncSequence is null -- the Mac's choice, Chart.body, was a View too.
`tryopaquelayer` carries it as known. And a member of a generic type is keyed as a member of a
non-generic one, so it now meets a donor whose context takes no arguments where the app's name
gives some. Both need the SDK to say it, which is a table neither has yet. One ChatGPT descriptor
has no key at all, ManagedApp's `configurations(_:) async`: 17.0's demangler reads it, and the
key's grammar, the Python's as much as this, takes no effect after the parameters. It stays a zero
word as before. Not run: an app launched with this package, which is the main session's.

## TabSection is its tabs: a generic equivalence

**Ice Cubes launched to a white screen and an empty tab bar.** Signed out it builds
`TabView { ForEach(sections) { TabSection(section.title) { ForEach(tabs) { Tab(...) } }
.tabPlacement(.sidebarOnly) } }`, every tab inside one section, and the layer answered
TabSection with the neutral table above: a section that holds nothing. Apple's tab navigation
article says the opposite for iOS: a section's secondary tabs show in the tab bar, and only its
header does not. 17.0's SwiftUI has `Group<A>: SelectableTabs where A: SelectableTabs`, with
`init(content:)`, its access function and that conformance exported, so equivalents.txt now says
`TabSection<Header, Content, Footer, Value>` is `Group<Content>`: `type 7SwiftUI10TabSectionV
7SwiftUI5GroupVyq_G`.

**A generic equivalence takes three things a plain one did not.**

    piece                     how                                                     where
    the metadata              the generic stand-in's descriptor stays, so the          mklayer_equiv.c
                              runtime gathers TabSection<Text, X, EmptyView, Y>'s
                              four arguments by it; its access function passes the
                              one Group takes to Group's access function, out of
                              the array x1 points at (four key arguments)
    the initialisers          built memberwise as Group: the content closure into      mklayer_construct.c
                              Group's one field, the title destroyed with its own
                              metadata's destroy witness (an initialiser owns it)
    the conformance           a generic witness table whose instantiation function     mklayer_conform.c,
                              hands the runtime's new table to the pack's              layer_helpers.c
                              oslift_equivalent_witness, which copies in Group's own
                              table for the type -- requirements and the private
                              words where its condition's table is kept

The memberwise planner learned the generic signatures of a member's own: which parameters are
passed, from the clause before the parameter list and every same-type requirement (`A ==
SwiftUI.Text` fixes A, so TabSection's init takes B, D and its own A1 in x3-x5). Only an
equivalence lets it drop a parameter; for any other type a parameter no field takes is still a
refusal.

**The record has to name Group, not the stand-in.** With the stand-in's descriptor as the
record's type, Ice Cubes drew its tab bar, but the probe's `associated()`, which asks the
conformance for TabValue, faulted at null in `SubstGenericParametersFromMetadata`: 17.0's
`swift_getAssociatedTypeWitnessSlowImpl` finds the conforming type by matching the metadata's
descriptor against the record's, and the metadata is Group's. The record now names Group's
descriptor through a bound slot (an indirect type reference, flags 0x8), and is still left out of
`__swift5_proto`, where it would compete with Group's own.

**Read back** (tools/tabprobe, `section` and the new `host-signedout`, Ice Cubes' signed-out shape
with a String title): `Group<ForEach<Array<Item>, String, Tab<Item, Text, Text>>>`, TabValue Item,
`_IdentifiedView` the ForEach of tagged items, `is TabContent true`; hosted, the tab bar holds
`home/3`, `search/-`, `profile/-`. On the phone Ice Cubes 2.1.6 now shows its timeline under
"Im Trend · mastodon.social" with a tab bar of Timeline and Einstellungen, and switches to its
settings. Its timeline reports a loading error: the phone had no network, which CloudKit's -1009 in
the same log says.

**Open.** `TabSection("Title")` with a literal takes the LocalizedStringKey initialiser, whose
title arrives in four registers (a frozen String, Bool and Array), and dropping it means rebuilding
it in memory to destroy it; it stays a stub, and the probe's other roots, which use literals, fault
on it. `tabPlacement(.sidebarOnly)` is answered as the tab itself, so a sidebar-only tab shows in
the bar: Ice Cubes shows Settings, which iOS 18 may hide on an iPhone; that is unverified.


## ChatGPT: a popover answered as `self`, and accessibility modifiers with an `isEnabled:` flag

**The corrupt Display was never in ChatGPT's state.** A static read of the binary (fault frames,
then `AttachmentsButton.body`) showed SwiftUI copying the body's own result: ChatGPT calls iOS
18.0's `popover(item:attachmentAnchor:content:)` from its inlined copy of the SDK's public
`popover(item:attachmentAnchor:arrowEdge:content:)`, which below 18.1 names 17.0's arrowEdge
overload's result as its underlying type -- `ModifiedContent<Self, ItemPopoverPresentationModifier>`
-- while the layer answered the 18.0 overload as a lone member returning `self`. Nothing wrote the
modifier half, and SwiftUI later retained whatever the stack held there (0x100 was a saved register
of a stale frame). The two 18.0 overloads are now bodied stand-ins in the pack
(`tools/opaquestandin.py` BODIES), calling 17.0's arrowEdge overloads with `.top`, the edge the
SDK's own pre-18.0 branch uses. BODIES is keyed on the protocol, the member and every label now,
since TabContent has a `popover(item:attachmentAnchor:arrowEdge:content:)` too. On the phone:
"the app used SwiftUI.View.popover ... the stand-in calls what this OS has in its place", and the
crash is gone.

**Next, `accessibilityLabel(_:isEnabled:)`.** iOS 18 gave the accessibility modifiers an
`isEnabled:` flag; ChatGPT imports three that are 17.0's same modifiers without it, and they were
reporting stubs that left their `ModifiedContent` result unwritten -- the next segfault, in
ModifiedContent's copy. A `parameter` row in equivalents.txt now names a parameter the SDK added
whose one value is the older member's behaviour (`parameter accessibility isEnabled Swift.Bool`),
and mklayer_drop.c forwards to the older member without it, reported as `drop-parameter`. The
older text is rebuilt without labels when only underscores are left -- the demangler prints
`(_: A1, isEnabled: Swift.Bool)` but `(A1)`. The Text-label variant stays a stub: a frozen Text in
registers is not a parameter the drop unit counts. Disabled, the label is applied anyway, which
only VoiceOver sees.

**Then a message.** With both fixed ChatGPT stays up on its conversation screen; sending "hi"
(`tools/opendoc.py --send hi`, now a probe step) kills it within a second: its message row's Body
holds `ForEach<SubviewsCollection, Subview.ID, Subview>`, and the stand-in SubviewsCollection has
no RandomAccessCollection conformance, so the runtime refuses the type. The iOS 18 subviews API has
a private 17.0 predecessor, `_VariadicView`; backporting it is the next step.

## A donor conforms to what the result does

**The key chose a View for an AsyncSequence.** `MetricManager.metricReports`, which Goodnotes
imports with `diagnosticReports`, is `some AsyncSequence<MetricReport, Never>`. The key says nothing
of that, and its donor was HelpLink.body: code iterating the result would have asked the descriptor
for its AsyncSequence table and been handed View's, for EmptyView. The SDK says what each result
conforms to, so the Mac writes it down and the phone holds every donor to it.

**The table.** sdkmap reads each declaration's `some` off its symbol graph -- a function's
signature result, a property's type after its name -- and records on its worklist entry the
descriptor of each protocol it names (`opaque_protocols`), with the generic parameters of the type
the declaration is a member of (`context_params`). Generic arguments of the protocol are
constraints, not conformances, and a marker protocol has no table: the standard library's four are
left out, and so are the 94 protocols the SDK exports no descriptor for, every one `@_marker` in its
interface (AppIntents' schema protocols), which the graphs do not say. mkshim writes
`opaque-protocols.txt` beside the pack; the daemon passes it as `--opaque-protocols` and keys the
layer on it.

    _$s9MetricKit0A7ManagerC13metricReportsQrvpQOMQ	0	$sSciMp
    _$s7SwiftUI20GlassEffectContainerV4bodyQrvpQOMQ	1	$s7SwiftUI4ViewMp

925 descriptors, every one naming a single protocol: the 27.0 SDK has no `some P & Q` of two
protocols with tables, only `some Sendable & AsyncSequence<...>`, which is AsyncSequence. Three
results bound by a class (NetworkExtension's NEAppExtensionConfiguration) have no row, and nor do
the 1,400 descriptors the graphs have no declaration for, SPI and underscored members; those are
chosen for as before.

**The check reads the donor's own descriptor.** An opaque type descriptor's generic requirements
are its member's signature's, then its own parameter's: one conformance with a witness table for
each protocol its underlying type conforms to, in the order the compiler sorts protocols, which is
the order of the conformance accessors after the underlying type, where the app's code asks for
each by position. The parameter is the last and the deepest, and a requirement names its
parameter by mangling (`x`, `q_`, `qd__`, `qd0__`), so it is the deepest one any requirement
names; the number of accessors, the descriptor's kind flags less the type, says whether that was
it. A donor qualifies only if that parameter conforms to exactly the row's protocols -- one more,
and another protocol's table could sit where the app looks. All 3,513 of 17.0's descriptors read
this way: 3,505 with one protocol, 3 with two (SiriKitFlow's), 5 with a class bound and none.

**A member of a generic type is keyed as one of a non-generic type**, so the old check gave it
donors whose context takes the member's own parameters only, and a name supplying the type's
arguments as well never resolved through them. Now the donor's context has to declare both. The
app's code also passes the type's witness tables, for protocols the table does not name, so the
donor's context may take nothing but its parameters' metadata, which come first in both.

**The fallback.** A descriptor no donor qualifies for stays the zero word it was before donors.
The pack's lookups already handle one: the demangler patch fails the name, said once by name, and
`mangled_rewrite.c` answers it with EmptyView where the argument has only to be a View (both in the
Ice Cubes entry above). A donor of another protocol forms a type, and its first protocol call goes
through another protocol's witness table; a null at first use is the safer of the two, and the
outcome stays one the report already has, `zero-data`.

**Against 17.0, on the Mac.** The phone's choice was modelled against 17.0's shared cache with
`ipsw` and the same reading of each candidate's descriptor, ranked by module and length (which
libraries an app links is the one input left out). Of the SDK's 1,766 descriptors 17.0 lacks, 608
have a row and 1,287 a candidate. The key and the old check allow 994,200 descriptor-donor pairs
over 2,380 of 17.0's descriptors; the protocols refuse 95,352 of them and the context 44,310. The
first choice changes for 121:

    gets one of its protocol                 81   51 AsyncSequences: Speech.SpeechDetector.results,
                                                  where a View's body or a Sequence was
                                                  11 generic views' bodies: KeyPathToggle.body
                                                  8 Sequences, 7 ResolverSpecifications, 4
                                                  TransferRepresentations
    none, stays a zero word                  40   24 generic contexts no donor takes, 13 protocols
                                                  17.0 lacks, 3 with no donor that conforms

Goodnotes' two MetricKit descriptors take Speech.SpeechDetector.results, an AsyncSequence in a
library Goodnotes links; widgetAccentedRenderingMode's keeps HelpLink.body, a View as its row says,
and onHingeChange's, not in the 27.0 SDK, has no row. The check itself was run on macOS against
what swiftc emits: an AsyncSequence result, `some Hashable & Comparable` read as Comparable then
Hashable, `some Equatable & Hashable` as Hashable alone, a marker, a class bound and an Objective-C
protocol as none, two opaque parameters refused, a nested generic type's result at `qd0__`, and a
name through a zero word resolving to null. mklayer builds as the package builds it with `-Wall
-Wextra` and nothing to say; the pack is byte for byte the one main's worklist gives.

**What it does not say.** A donor's associated types are its own: SpeechDetector.results yields
SpeechDetector.Result where metricReports promises MetricReport. A donor is a type that forms for a
member the availability check keeps the app from calling, and its protocol is what a body type
holding it needs; its elements would matter only to code this OS cannot reach. Not run: the phone.
`tryopaquelayer` now expects MetricKit's to be an AsyncSequence donor or the zero word.


## Typed defaults for Optionals, geometry and two-word results

Reporting stubs whose result the writer could not size left their registers as they were, and both
of the night's ChatGPT crashes came from such a result. Across the three apps 283 stubs carried
that hazard; three groups have a value that is well defined and was measured, not assumed, on
swiftc's own output (an `-O` function returning each):

    Int?, UInt?, Int64?, UInt64?, Double?, CGFloat? as nil   x0 = 0, w1 = 1 (the tag)
    Bool?, an Optional of a two-case enum as nil             w0 = 2
    String? as nil, Int128, UInt128                          x0 = x1 = 0
    CGPoint, CGSize, CGVector, CGRect, EdgeInsets, the       v0-v3 = 0
      UIKit edge insets (up to four doubles)

`UInt32?` puts its tag at bit 32 of x0, so the narrower integers are left out. Each typed tail has
room for four result instructions now. On the phone the classes took 18 of Goodnotes' stubs, 21 of
ChatGPT's and 5 of Ice Cubes'; Goodnotes' hazards went from 120 to 102. Goodnotes' regression,
Ice Cubes' timeline, a post's detail and ChatGPT up to its first message all ran on it. The one
Goodnotes run that ended early on the first launch after the install did not come back in the next.

**An opaque parameter's name.** mklayer_opaque.c named a self-answered opaque type's parameter
`qd<n-1>__`, reading the mangling's first index as the parameter's position. It is the depth: the
member's own parameters are `qd__`, `qd_0_`, `qd_1_` (depth 1), and the opaque type's is `qd0__`
(depth 2, index 0) for any member declaring generic parameters, as 17.0's `alert<A, B>` shows. Only
members with two or more were spelled wrong.

## iOS 18's subviews API, on the variadic tree it wraps

**ChatGPT aborted the moment a message was sent:** "failed to demangle witness for associated type
'Body' in conformance 'ChatGPTMessageRow.MessageRowContent<...>: View' ... subject type x does not
conform to protocol RandomAccessCollection". The row is a `Group(subviews:)` with
`ForEach(subviews)` inside, and the layer's stand-ins for SubviewsCollection and Subview had no
storage and no conformances: zero words for the four collection conformance descriptors, and stubs
that left their results unwritten for Group(subviews:), ForEach(subviews:) and the subscript.

**The pack has the API now** (`shim/forwards/subviews.swift`), built on what it wraps:
`_VariadicView.Tree`, a `_VariadicView_MultiViewRoot` and `_VariadicView_Children`, public on 15.0,
16.5 and 17.0 alike. None of the types is @frozen, so these layouts are the pack's to choose. The
SDK's own tbd names a `base` of exactly these types in Subview and SubviewsCollection.

    type                        holds                                       its View conformance
    Subview                     _VariadicView_Children.Element              the element's
    Subview.ID                  the element's AnyHashable id                -
    SubviewsCollection          _VariadicView_Children                      the children's
    SubviewsCollectionSlice     the children and bounds, the base's indices a ForEach of itself
    ForEachSubviewCollection    an Array of Subview                         -
    GroupElementsOfContent      the content and the transform               a Tree whose root calls
                                                                            the transform

`@_originallyDefinedIn(module: "SwiftUI", iOS 15.0)` has swiftc mangle all of it as SwiftUI's: the
SDK's names come out with nothing aliased, and lookups by name find the types in a module context
called SwiftUI. Two things measured on the object file. The version has to be the type's
availability, here the deployment target: a later one, as the SDK's 18.2 is, gives every name a
`$ld$hide$os<version>$` sibling for each version in between. And a conformance
declared in an extension is mangled as this module's (`...VAA4View14osliftforwardsMc`), so every
conformance is on its declaration. Each View requirement is handed to the wrapped value's own
conformance through its witness table. Called by name, swiftc bound `_VariadicView_Children`'s
`_makeView` to the default implementation the interface shows, not to the witness 17.0 has.
Group(subviews:) and ForEach(subviews:) are `@_silgen_name` static functions. Their IR signatures
match the initialisers': the result in x8, then the view, the closure, two metadata and two View
tables.

The View tables an app imports as tables (WP) are anchors in `subviews_conformances.c`. ChatGPT
passes SubviewsCollection's to ForEach(subviews:). `witness_table_bind.c` writes the runtime's table
for the pack's conformance into every __got slot holding one. The anchors are plain data, not in the
stub section, so the layer leaves them alone.

**ForEach(subviews:) is exact only for a view whose subviews are already values.** Its result is
17.0's own ForEach over a collection made in the initialiser. An arbitrary view's subviews exist
only in the graph, later. The subviews of a SubviewsCollection, a slice or a Subview are their own
elements. Both of ChatGPT's call sites (0x7540b0c, 0x7561c84) pass the collection Group(subviews:)
handed them: the View table in x6 is SubviewsCollection's, from __got 0xaad1fc0. Any other view gets
an empty collection and one line on stderr. The section API stays the layer's. ChatGPT's two
ForEach(sections:) sites (0x1050308, 0x6f1b970) take an app view, which is the same case. So does
Subview.containerValues: 17.0 has no ContainerValues to wrap.

**ChatGPT's layer**, written by this mklayer from the installed layer's gap, libs and family
aliases, against the pack before and after: 30 symbols became the pack's, and hazards went from 211
to 202. Three SectionConfiguration getters returning SubviewsCollection went from `default:standin`
to `stub-report`, because SubviewsCollection now has storage a stub cannot give. A
SectionConfiguration comes only from ForEach(sections:), which is itself a stub.

**On the phone**, `tools/subviewsprobe/run.py` copies this tree's pack beside the probe and inserts
it, under a layer this mklayer writes with liftd's arguments. 24 of the probe's 25 gap symbols are
the pack's; the 25th is ForEach.create, which is iOS 26 and behind `#available`.

    collection        SubviewsCollection count 3, 3 distinct ids, element Subview, indices 0..<3;
                      rendered 200x200, 3 band(s) of ink
    typename          7SwiftUI7ForEachVyAA18SubviewsCollectionVAA7SubviewV2IDVAGG
                      -> SwiftUI.ForEach<SwiftUI.SubviewsCollection, SwiftUI.Subview.ID,
                      SwiftUI.Subview>, is View true
    row-body          Group<GroupElementsOfContent<Three, VStack<ForEach<SubviewsCollection,
                      Subview.ID, ModifiedContent<Subview, ...>>>>>, is View true
    row               hosted: 3 laid out (180,413 28x20) (181,435 28x20) (175,458 40x20),
                      one below another
    foreach-subviews  hosted: the same three
    slice             hosted: 2 laid out (181,424 28x20) (175,447 40x20)
    unsplit           ForEachSubviewCollection<Subview> count 0, and the line on stderr

The probe is linked `-no_data_const`. liftd's makeSegmentsReadOnly patch keeps an app's __got
writable, and a probe launched without it does not get that. Without the flag the binder could not
write the probe's __got, and `unsplit` died passing the zero anchor as Subview's View table. Any
image whose __got stays read-only would do the same.

The pack went from 443,120 to 537,584 bytes and from 560 to 648 exports: __TEXT is two 16 KB pages
larger and __LINKEDIT three. Found on the way and not changed here: the anchors typegen generates
are in the stub section, so the layer writes its own answer for them. Goodnotes' accepted coverage
has `$ss7UInt128VSHsWP` as `zero-data`. Not run: ChatGPT itself with this pack, which is the main
session's.

## A frozen type's metadata symbol is its stand-in's metadata

**ChatGPT, on the subviews pack, died 21 s after launch under its home view's body**, before the
composer was on screen: `swift_checkMetadataState` faulted at 0 on `liblayer.dylib+0x8090`, which
is `$s7SwiftUI11ScrollPhaseON`. An app reads a frozen type's metadata symbol (`<type>VN`, `<type>ON`)
directly, with no accessor, and the layer answered it as zero-data: a zero word the runtime took
for a class whose descriptor is null. The descriptor (`Mn`) was already a frozen stand-in, enum of
5 cases, and its metadata already written -- `md_addr` was reserved "for the N and Ma spellings" --
but only `Ma` was pointed at it.

Now a direct metadata symbol whose type has a plain stand-in is `K_STANDIN_METADATA`, an exported
address equal to the stand-in's `md_addr`, and a type the app reaches only through that symbol gets
a synthetic descriptor exactly as an accessor-only one does. A generic has no metadata symbol of its
own, so only plain stand-ins qualify. All three apps had such symbols, every one zero-data:
ScrollPhase and `AttributeScopes.CoreTextAttributes.LineHeightAttribute` in ChatGPT, and
`LimitedAvailabilityToolbarContent` in ChatGPT and Ice Cubes. All three are now `standin`.

**Verified on the phone:** ChatGPT launches, `--send hi` sends, the answer renders, and it is in front
20 s later with no fault. The log has both View tables of the subviews entry above bound in one
slot each, no "failed to demangle" and no "shows nothing". Missing symbols it reaches:
`Subview.containerValues` and the `ContainerValues` subscript (stubs, no fault seen),
deleteAppEntities, prefersNonBlinkingTextInsertionIndicator, ScrollAnchorRole.sizeChanges and
CustomHoverEffect. Goodnotes (document, ink, undo) and Ice Cubes (live timeline) pass. Accepted:
all three coverage reports; ChatGPT's three `SectionConfiguration` getters went from
`default:standin` to `stub-report`, as the subviews entry says they would.

ChatGPT's Settings, whose rows showed their icons and values with no titles on the tree before the
subviews pack, now show every title (Personalisierung, E-Mail-Adresse, Abonnement, ...), and its
pages open (Speicher reads 1,3 MB). Not traced to which of the two changes did it; the titles were
absent from layout rather than untranslated -- the separators started at the values -- which is
what a row built from subviews that rendered nothing looks like. `onGeometryChange(for:of:action:)`
with an old and a new value, still answered as `self` (17.0 has `_GeometryActionModifier`, new
value only), was suspected and is not the cause.

## The SDK says what to do on an older OS: stand-ins generated from its own branches

The popover fix above was the SDK's own code written out by hand: SwiftUI's public
`popover(item:attachmentAnchor:arrowEdge:content:)` is `@export(implementation)` and branches on
18.1 and 18.0, and below 18.0 it calls 17.0's arrowEdge overload with `arrowEdge ?? .top`.
`tools/fallbacks.py` now writes such stand-ins from the interfaces, and opaquestandin's `BODIES`
table is gone (`tools/foldcheck.py` reads which members are answered this way off the plan's
`fallback` entries instead).

**What it reads.** A tokenizer that knows strings (interpolations, multi-line, raw), nested
comments, regex literals, attributes and operators, so a bracket is only ever counted where it is
one; `#if` reduced to the branch this compiler takes (`compiler(>=...)`, `$Feature`, `os(iOS)`,
`arch(arm64)`; anything else is refused); declarations with their contexts, signatures and bodies.
The 27.0 SDK's 285 interfaces read with no refusal: 79,340 declarations, 16,398 printed bodies,
330 availability checks in them. Each check is a branch: `if #available` arms, a guard (the code
after it is the newer branch), `#unavailable` (the newer code is what follows), the statements after
an arm that returns, and an if expression whose arms are values.

**What it makes.** For a branch above 15.0, the newer code has to hand back one call, E, through
`return`, as an expression, `self =` or `self.init(...)`. E is looked up in the interfaces the
wrapper's module can see -- SwiftUICore's ForEach.init cannot see SwiftUI's ForEach initialisers --
and overloads are told apart as Swift ranks them: never the wrapper itself, the parameter types of
the arguments that are the wrapper's parameters, no default left out, not `@_disfavoredOverload`,
the wrapper's own constraints. E's symbol comes from the symbol graphs where the SDK's library
exports it, else from the library's exports demangled and matched on context, name, labels and
parameter types (the graphs leave out every name that begins with an underscore, which is most of
what these bodies call). E has to be on no supported OS; the fallback is the branches after E's,
less those no supported OS reaches or that call what one lacks, and a branch some supported OS
reaches keeps its own check (as Section.init's 17.0 tuple layout would). The stand-in is E's
declaration with that as its body:

- a wrapper parameter E was passed is bound to E's parameter; one passed inside an expression is
  bound by finding the one value of it that gives E's argument, where its type has few
  (popoverCore gets `arrowEdges: arrowEdge.map { .init($0) }`, and arrowEdge is the edge, or nil,
  whose set equals it); any other takes its default (popover's 18.0 overloads get `arrowEdge: nil`,
  so `arrowEdge ?? .top` is `.top`). A parameter with none is a refusal.
- a call the fallback makes that source outside the module cannot -- an `@usableFromInline
  internal` declaration, or an overload of the wrapper itself, which source here resolves to the
  wrapper -- is declared by its symbol, its opaque result named with `@_opaqueReturnTypeOf`, as the
  hand-written preludes did. An initialiser is a static function taking its parameters `__owned`:
  without that, swiftc refused to deserialize ForEach's internal init through the declaration,
  since an init consumes what a function borrows.
- the result is E's, so an opaque one's descriptor names the fallback's type, and is published
  under E's descriptor's name; an async one's function pointer under E's.

It is accepted only where everything checks: each call it resolves is on 15.0, 16.5 and 17.0, it
type-checks, and its object imports nothing those three baselines lack and the pack does not
define (halved until each failure is alone). Where E has a body of its own, swiftc takes a
definition under E's name for E's serialized body and refuses the closures in ours, so those are
named ours and published as E's by the linker's alias list.

**Bodies of their own.** The same case with one branch: a declaration the SDK prints the body of,
introduced after 17.0, whose symbol the library exports. Of 741 such bodies 361 are entry points no
supported OS has. `onGeometryChange(for:of:action:)`, whose new-value-only body is
`modifier(_GeometryActionModifier<T>(...))`, is not one of them: no library exports that overload,
and the one ChatGPT imports, with an old and a new value, has no body.

    against 15.0, 16.5, 17.0       branches   bodies
    stand-in                       27         158      CloudKit 18, SwiftUI 5, SwiftUICore 3,
                                                       Foundation 1; Spatial 121, SwiftUICore 31,
                                                       Accelerate 4, CoreVideo 2
    a hand-written forward's       5          0        WindowGroup.init(id:title:lazyContent:) x4,
                                                       swift_willThrowTypedImpl
    nothing newer called           13         -
    refused                        272        203
      the fallback traps           209        5        AppIntents' schemas: fatalError
      E is on 17.0 (or 16.5)       17         -        the pack, searched first, would replace it
      E's result is used by more   11         -        StoreKit `originalPlatform.rawValue`
      swiftc rejected it           10         33       StoreKit's `backing` is an internal type
      calls what an OS lacks       4          83       `_productDescriptionHidden` (17.0)
      E or a callee has no symbol  6          9
      an internal inlined callee   2          27
      E takes `some P`             6          2        LimitedAvailability*Content
      the compiled stand-in
        imports what one lacks     -          9
      an initialiser that sets
        its storage itself         -          14
      an overload not chosen       1          19
      other                        6          1        two wrappers fall back differently
                                                       (Section.create), a module absent on
                                                       15.0, a subscript, ...

The 13 checks not counted ask for a version 15.0 has, or for another platform only.

**The apps.** ChatGPT imports ToolbarItemPlacement._title (`.principal`) and three
`ForEach.create`, all reporting stubs until now; Goodnotes `CKContainer._shareParticipant(
forUserRecordID:)` and its async function pointer (an aborting stub), and two `ForEach.create`; Ice
Cubes two `ForEach.create`. The four popover stand-ins, generated now, are imported by all three
(Ice Cubes the isPresented two). Refused there: `Section.create(isExpanded:content:header:footer:)`
(two wrappers pass it different arguments, so one fallback is not the SDK's for both),
`swift_task_deinitOnExecutor` (Builtin types), and Ice Cubes' StoreKit `priceStorage` and
`currencyStorage` (their fallback reads an internal `BackingValue`). ForEach.create, `_title` and
`_shareParticipant` sit behind a 26.0 or 27.0 check, which these apps, built for 18.x, make at run
time: on 17.0 the stand-ins answer a weak import rather than a call. The popovers are reached:
Goodnotes, built for 18.6, folds the 18.1 check and calls popoverCore.

**The popovers are the hand-written ones.** The pack exports the same eight symbols (four entry
points, four descriptors). Compiled with the pack's flags and disassembled with relocations, main's
`standin_opaques.swift` and the generated source call the same two 17.0 symbols
(`...arrowEdge7content...AA0J0Oqd__yctAaBRd__lF` and `...AA0I0Oqd_0_qd__cts12IdentifiableRd__...`),
each twice; the 18.0 overloads pass `mov w4, #0x0`, `.top`, in both. popoverCore's edge is found
by the preimage instead of osliftArrowEdge (first edge in the set): the same for every argument the
SDK's wrapper passes (nil or one edge), `.top` rather than the first edge for a set of several.

**Build.** The pack: 185 stand-ins, 712,160 bytes against 538,576, 1,008 exports against 649; most
of it is Spatial's float types. packcheck: every binding resolves on 15.0, 16.5 and 17.0. mkshim
writes `fallbacks.txt` beside the pack, one line per branch and body and the counts above; `python3
tools/fallbacks.py --app <coverage.json>` prints the same for the SDK alone. The build takes 75 s
against 50. Not run: the phone, which is the main session's.

## Register forms on the phone

The pack carried all 152 register forms of retain and release (`swift_retain_x19` and the rest,
"What iOS 15.0 needs" above) for every app on every OS, although an app only reaches them on 15.x:
16.5 and 17.0 export the same set, and the layer leaves an import the OS has on the OS's own. Each
form is `mov x0, xN` and a branch to its base function, which every supported OS has, so the
layer writes it instead: `mklayer_regform.c` takes a gap symbol named `<base>_x<N>`, for the
six bases and the registers each has a form for (x1-x15 and x19-x28, and x0 for the Objective-C
pair), and writes its stub, then `adrp`/`ldr` of a slot bound by `BIND_DLSYM` to the base, `cbz`
back to the stub while the slot is empty, `mov x0, xN`, `br x16`. One slot per base, not per
form. The outcome is `register-form`, with "target" and "register".

The pack keeps the two its own code calls -- `forwards6/av_load.swift`, compiled for 17.0, calls
`swift_retain_x19` and `swift_release_x8` -- as `.private_extern`, so the pack loads on 15.0 and
no app import binds to them. A forward that starts calling another form fails packcheck against
15.0 until it is added there. The pack went from 712,160 to 704,496 bytes and exports no form.

**Checked on the Mac, not on a phone:** no gap on 16.5 or 17.0 has a form in it, and no 15.x
device is attached. mklayer built for macOS takes `_swift_retain_x19`, `_swift_release_x3`,
`_objc_retain_x0`, `_objc_release_x28` and `_swift_bridgeObjectRetain_x22` as forms and leaves
`_swift_retain_x16` (x16 has none) and `_swift_retainCount` as stubs. trylayer has a `register`
check: unarmed, a form names itself through its stub; armed by the shipped `layer_binds.c`, its
slot holds the base function dlsym finds; and called from assembly with a marker in the register
the report gives and the slot swapped for a spy, it hands the spy the marker in x0. On a copy of
that layer retagged for macOS: 9 of 9, the five forms included. oscheck finds the six bases on
17.0, 16.5 and 15.0, and packcheck passes on all three.

## The generated fallbacks and register forms on the phone; Google Sheets the fourth app

The package with tools/fallbacks.py's stand-ins (pack 704,496 bytes, the 158 own-body stand-ins
kept) and the layer's register forms, installed on the iPhone 11 on 17.0:

- **ChatGPT** sends "hi" and its bubble reads exactly that; in front 20 s later, no fault. Its
  attachments menu opens, and the log says the app used
  `SwiftUI.View.popover(item:attachmentAnchor:content:)` and the stand-in "calls what this OS has
  in its place" -- the generated one now, on the path the old crash took. 4 better:
  `ToolbarItemPlacement._title` and three `ForEach.create`, stub-report to pack.
- **Goodnotes** opens its document; a stroke drew 150 pixels of ink and undo took it back; no
  fault. 4 better: two `ForEach.create`, and `CKContainer._shareParticipant(forUserRecordID:)`
  with its async pointer, which were an aborting stub. Its pen settings open; no popover stand-in
  was logged there, so where Goodnotes reaches popoverCore is not found yet.
- **Ice Cubes** launches and stays; 2 better (`ForEach.create`).
- **Google Sheets 1.2026.44102** (requires 18.0), the fourth app and the first not mostly SwiftUI:
  146 gap symbols, 12 hazards; launches, stays in front 25 s with no fault, and pages through its
  onboarding to the sign-in, which is the owner's to do. Its report is accepted as the first one.
- **The forwarder probe** passes every family, the same as the pack; trylayer 44, 36, 36 and 42
  of the same on its four layers.
- **The register forms**: 17.0 has every form, so no app's gap holds one here. mklayer and trylayer
  built for iOS and run on the phone with the five-form gap: 9 of 9 -- each form names itself
  unarmed, its slot holds 17.0's own base function once `layer_binds.c` arms it, and it hands the
  marker in its register to that slot in x0. Still not run on 15.x, for want of a device.

All four coverage reports are accepted.

## onGeometryChange with an old and a new value, and onScrollVisibilityChange

`View.onGeometryChange(for:of:action:)` whose action takes the old and the new value is iOS 18, a
plain entry point with no inlinable body, and ChatGPT imports it. The layer answered it as `self`:
the view laid out as before and the action never ran. iOS 18 builds it on `_GeometryActionModifier2`,
which 17.0 lacks; 17.0 has `_GeometryActionModifier` (iOS 16), which the one-value overload is built
on and the SDK back-deploys.

What iOS 18 does, measured on macOS 27 where both overloads are the system's, with a view 100
points wide that becomes 150: the one-value action gets 100, then 150; the old/new one gets
(100, 100), then (100, 150). The first old value is the first value itself.

`shim/forwards/geometry_change.swift` is a forward with the SDK's generic signature, published with
its opaque result descriptor under the SDK's two names (`OSLIFT_ALIAS`). Its modifier wraps
`_GeometryActionModifier` on 16.0 and later, and a `GeometryReader` behind the view on 15.x, and
passes the value it last handed the action as the old one. That value is kept by a closure over a
captured variable held in `@State`, not by a class: a Swift class declared in the forwards gets no
Objective-C class data in the pack's link, and the linker stops on it ("null objc class data").

`tools/geomprobe` checks both overloads on the phone through a layer this tree's mklayer writes and
this tree's pack: `one-value: 100.0 150.0`, `old-new: 100.0>100.0 100.0>150.0`, the same as macOS 27;
both gap symbols are the pack's. The probe runner the subviews probe had is now `tools/uiprobe.py`,
which both use; the subviews probe gives the same seven results through it.

`View.onScrollVisibilityChange(threshold:_:)` (iOS 18), imported by Goodnotes and ChatGPT, was the
same kind of answer: `self`, the action never called. Measured on macOS 27: the action gets each
view's visibility on first layout and again at each change; a view in no scroll view is visible;
and visibility is the share of the view's frame, offset included, inside the scroll view's bounds --
a 40-point view moved 30 points out is not visible at a threshold of 0.9. It is answered in the
same file, as the old/new geometry change above over that share -- the frame in the `.scrollView`
space against `bounds(of: .scrollView)`, as Apple's own example for onGeometryChange computes it.
Those are 17.0 APIs, referenced weakly behind the availability check (`OSLIFT_UNDEFINED` /
`OSLIFT_MAY_BE_ABSENT`); before 17.0 a view counts as visible. One file and not two because each
forward is compiled as a module of its own, so one cannot call another's members.

The probe's `scroll-visibility` check, a view at the top of a scroll view and one 2,000 points below
it, scrolled to the bottom: `bottom false top true | bottom true top false` on the phone, the same
calls in the same order as on macOS 27. All four gap symbols are the pack's.

## safeAreaBar is safeAreaInset, and CGFloat moved to CoreFoundation

`View.safeAreaBar(edge:alignment:spacing:content:)` (iOS 26) was answered as `self` in ChatGPT, Ice
Cubes and Google Sheets: the bar it shows never showed. Its two overloads are byte for byte 17.0's
`safeAreaInset(edge:alignment:spacing:content:)` but for the identifier, and Apple's documentation
calls it "similar to" safeAreaInset, adding only that it extends the edge effect of the scroll
views it insets -- iOS 26's look, which no older OS has. It is a row in rename-families.txt: not a
rename Apple made, but the older public member doing the job. Checked as the Tab family was: of the
6 SDK symbols naming it, 4 are an export of 17.0, 16.5 and 15.0 once renamed; the other 2 spell
CGFloat `CoreFoundation.CGFloat`.

That spelling is the 27.0 SDK's: CGFloat is declared in CoreFoundation there, and an older API
taking or returning one is spelled anew for an app built with it. A `type` row in equivalents.txt
says CoreFoundation's CGFloat is CoreGraphics'. Run on the phone by this tree's mklayer with liftd's
flags and ChatGPT's libraries over all 274 such symbols: 28 become `equivalent` (20 of them former
stub-report, 4 default:zero, 4 zero-data), hazards 76 to 56; with the six safeAreaBar symbols, all
six are `equivalent`, the CoreFoundation-spelled two included, resolving to safeAreaInset and its
opaque result descriptors. None of the four test apps spells CGFloat the new way; apps built with
Xcode 27 will.

`tools/modulemoves.py` looks for every such move, so the next one is not found by accident: a type
of a module an app can import that the older OS lacks -- by its descriptor, or, where the descriptor
kept the old module as CGFloat's does, by its name in the symbols that use it -- whose name below
the module the older OS has in another importable module; each candidate counted by how many of the
SDK's missing symbols become exactly an export of the older OS once the module is swapped in their
demangled text. Against 17.0 (30 s): 104 candidates, 32 answering at least three symbols. CGFloat is
first (42 of the 283 that name it, all libraries counted). The rest read as namesakes, not moves:
LiveCommunicationKit's Conversation and GroupActivities', ImageIO's Font and PaperKit's or SwiftUI's,
JournalingSuggestions' Logger and os.Logger, a struct ControlSize and an enum one (the tool says
when the kind differs); RealityFoundation's Entity and RealityKit's may be a move, answering 5, with
nothing read that says the two are laid out alike. So the tool proposes and a row is read before it
is added, as with rename families; a type with the same name on both sides whose descriptor
changed -- a struct become an enum -- is left out as a layout change.

## A stub's default by the shape of its result

The night's crashes were all one thing: a stub gave back a value of the wrong kind. A zero word
where a Color holds a pointer, metadata answered with zeros, an opaque result answered as `self`
that the app had laid out bigger. Across the four accepted reports, 175 distinct stubs had a
result the writer could not size (`result-unknown`), 21 one written through x8 (`indirect-result`)
and 28 async entries or their function pointers aborted (`async`).

**The census.** `tools/resultcensus.py` reads the 466,818 symbols the 27.0 SDK exports and 17.0
lacks, classifies them as `stub_classify` does, demangles the Swift code with the Mac's
demangler and reads each result as `return_class` does; what nothing answers it sorts by shape,
from the SDK's interfaces (frozen or not, an enum's payloads), 17.0's exports (which types it
has) and frozen-layouts.txt. Of 160,711 Swift code symbols, 13,821 are metadata accessors and
8,569 are static property descriptors (`vpZ`, which end in `Z` and are classified code); that
leaves 138,321 stubs. Before this change 52,696 of them had a typed default; with the defaults
below, 105,760 do, by class (now, before):

    zero              56,962   36,204    void, nil of an Optional class or collection, a frozen
                                         enum's first case, and the integers and pointers
    standin           27,121        0    a type 17.0 lacks with no storage
    string             5,087    5,084
    nil bytes          4,456        0    an Optional of such a type, through the result pointer
    empty-array        3,794    3,788
    zero-pair          2,652    2,642
    float              2,437    2,393
    nil-tagged         1,020      996
    empty-dictionary     702      702
    nil-byte             479      466
    empty-set            421      421
    words                378        0    the narrow integers', Float?, Decimal?, Data?
    scalars              204        0    frozen plain data in registers, Decimal
    defaultValue          29        0    lookups by key
    nil-pair              18        0    Int128?, UInt128?

and the 32,561 without one, largest first:

    a class reference, Swift or Objective-C                             8,804
    a struct 17.0 has that the SDK keeps resilient                      5,487
    a generic parameter or a member of one                              1,938
    an opaque result                                                    1,888
    an Optional of a resilient struct 17.0 has                          1,878
    a frozen struct 17.0 has                                            1,723
    an imported C type                                                  1,630
    a coroutine or an addressor (modify, read)                          1,381
    a type neither the SDK's interfaces nor 17.0 declares               1,140
    a function                                                            913
    a tuple                                                               704
    an enum without payloads 17.0 has, resilient                          612

The stand-in rows count every type 17.0 lacks; an app's layer gives them only where its gap names
the type, so they are an upper bound. Async entries that resume their caller: 2,302 of 3,230,
against 1,620. In the four apps' accepted reports, 211 distinct functions carried a result hazard;
the census reads 74 of them as answered now, and the rest are led by the same shapes: a resilient
struct 17.0 has (85), an opaque result (15), a class (9).

**What swiftc does, measured.** A library built with `-enable-library-evolution` and a client of
it, both `swiftc -O -target arm64-apple-ios17.0`, and the SDK's own types:

    a resilient struct or enum               through x8: the caller calls the type's accessor,
                                             reads its size from the value witnesses (+0x40) and
                                             allocates; E's case 1 is `strb #1, [x8]`
    E? (three cases) nil                     `strb #3, [x8]` -- the case count
    R? (Int, Int8: no spare bits) nil        `str xzr, [x8]`, then 1 at [x8 + 9]: the tag byte
                                             after the payload
    Empty? (a resilient struct of nothing)   `strb #1, [x8]`
    a frozen enum, FE? nil                   w0 = the case; w0 = the case count
    frozen plain data                        two words x0, x1; three x0-x2; eight Int8s merged
                                             into x0; two Floats s0, s1; five words, or four
                                             Doubles and an Int, through x8
    FP3? (three words) nil                   x0-x2 = 0, w3 = 1
    Int128? nil                              x0 = x1 = 0, w2 = 1
    C?, AnyObject? nil                       x0 = 0
    [Int]?, [String : Any]?, Set<String>?    x0 = 0
    UInt8?, Int16?, UInt32?, Float?,         w0 = 0x100, 0x10000; x0 = 1 << 32 for the last
      Unicode.Scalar? nil                      three -- Float? in x0, not s0
    Character? nil                           x0 = x1 = 0
    Decimal; Decimal? nil                    x0, x1, w2 = 0; x0 = x1 = 0, x2 = 1 << 32
    Data? nil                                x0 = 0, x1 = 0xf000000000000000
    an async function's indirect result      its address arrives in x0 -- stored to the
                                             context at entry, a free function and a class
                                             method alike -- and the caller is resumed through
                                             the context's second word; x20 = 0 if it throws
    lookup<K: P>(K.Type) -> K.Value,         x8 the result, x0 the metatype, x1 K, x2 K's table
      CV.subscript<K: P>(K.Type) -> K.Value    for P, self in x20; P's defaultValue is
                                             [x2 + 0x10], called with x0 = x20 = K, x1 = the
                                             table, and x20, callee-saved, kept around the call

Every instruction the stubs and tails below write by hand was assembled by clang and compared:
the same words.

**What a stub gives now** (`mklayer_stubs.c`, `enum ret` in `mklayer.h`):

- *void*: a setter, `didSet`, `willSet` and a deallocating deinit are `default:zero`.
  `result_of` takes the first arrow outside brackets now, not the last: a function returning
  `() -> ()` returns a closure, which six stubs SDK-wide (none in the four apps) were given a zero
  for. A subscript getter's result is what follows its own arrow.
- *no storage* (`RET_STANDIN`): a stand-in matched with its `(extension in M):` taken off as the
  descriptor's name has it (UIKit's ReservedRegion.Kind, LayoutRegion, UISlider.TrackConfiguration
  were missed), and a struct whose descriptor -- the pack's for a type it compiles, else this OS's
  -- declares no stored properties (`td[5] == 0`): nothing is written however it is returned.
  GlassButtonStyle, GlassProminentButtonStyle, GlassEffectContainer and the MetricKit types the
  pack compiles are that. An async one resumes now; it aborted.
- *nil of an Optional of a stand-in* (`RET_ZERO_BYTES`): a type of no bytes and no spare values
  leaves the Optional its own tag byte, 1, written through x8, or x0 for an async entry. Not where
  frozen-layouts.txt has a row for the type, which a stand-in that could not take it leaves
  empty, nor where the app reads the stand-in's metadata symbol (`VN`), which it does only for a
  type it compiled frozen: a frozen type the SDK's table has no row for (51 of them, 7 Optional
  results SDK-wide, none in the four apps) is empty here while the app returns it in registers,
  with nothing in x8 to write through.
- *frozen types 17.0 lacks*, by the row of frozen-layouts.txt for the type's text whether or not
  the gap names it (ChatGPT's `String.UTF8View.span` has no Span in its gap): an enum is its first
  case, w0 = 0; plain data with no spare values is zero, in x0-x3 and v0-v3 when every property is
  one scalar and there are at most four (`RET_ZERO_SCALARS`), through the result pointer when its
  data needs more than four words; between the two, merged integers and separate floats cannot be
  told apart, and it stays unknown. An Optional of a frozen two-case enum is `RET_NIL_BYTE`.
- *Optionals*: of a class or AnyObject, of an Array, a Dictionary or a Set, x0 = 0; Int128? and
  UInt128? x0 = x1 = 0, w2 = 1 (`RET_NIL_PAIR`); Character? as String?; the narrow integers,
  Float?, Unicode.Scalar?, Decimal? and Data? by `RET_WORDS`, three words the stub puts in x9-x11,
  which its tail keeps across the reporter in its frame and returns in x0-x2. Decimal itself is
  `RET_ZERO_SCALARS`.
- *a lookup by key* (`RET_KEY_DEFAULT`, `default:defaultValue`): `<A where A: P>(A.Type) ->
  A.Value`, a subscript getter or any function, where P requires `static var defaultValue:
  Value`. The stub makes a frame, keeps x20, loads K's getter from the table at P's requirement
  -- 8 * (1 + its index) in the layer's own descriptor for a protocol it synthesises, whose
  requirements are sorted, or in this OS's, whose requirements dladdr names -- calls it with the
  measured registers, restores x20 and ends on the plain tail. ChatGPT's ContainerValues subscript,
  which it reads in every chat for its @Entry values, handed back uninitialised memory.

The report says how where an outcome's word covers more than one shape: `"ret"` is `zero-pair`,
`nil-tagged`, `nil-byte`, `nil-pair`, `scalars`, `words` with the words, `bytes` with the bytes and
the tag, or `witness` with its offset. `default:defaultValue` is the one new outcome; coverage.py
and the Settings pane count every `default:` as an answer already.

**trylayer** calls each typed stub as swiftc does, from assembly: x0-x8 and d0-d3 junk, x20 a
marker it must keep, a buffer of 0xaa in x8 (or x0 for an async entry) where the report says it
writes through the result pointer, an async context in x22 whose resume word points at a landing
of trylayer's own, and for a key lookup a table whose slot is a spy that must be handed K in x0
and x20, the table in x1 and the buffer in x8. Then the value the report gives -- the bytes, the
tag, the guard after them untouched -- with the reporter slots empty and filled. A typed async
stub was checked as an aborting one before, and its trap check would have failed it; nothing had
run trylayer on an app's whole layer, where it called opaque members and generic access
functions as code stubs. Those are counted as defined now.

**On the phone.** `tools/retprobe/run.py --apps` runs this tree's mklayer on each app's cached
inputs (`/var/jb/var/cache/oslift/<bundle>/<key>/`) with liftd's own arguments and tables, diffs
the report with `reports/`, and writes the same layer without `--zero` for trylayer. Without the
`RET_WORDS` class:

                    hazards     result-unknown   async     trylayer, the whole layer
    Goodnotes       98 -> 72    81 -> 55         4 -> 4     881 of 881 (129 typed)
    ChatGPT        176 -> 129   96 -> 59        21 -> 11   1,368 of 1,368 (203 typed)
    Ice Cubes       82 -> 65    53 -> 44        11 -> 3     553 of 553 (70 typed)
    Google Sheets   12 -> 7      6 -> 3          2 -> 0     205 of 205 (26 typed)

with nothing worse and no new hazard. `--probe` builds `tools/retprobe/retprobe.swift`, which
calls an API 17.0 lacks for each shape and uses the result, writes its layer from its own gap and
runs each check in a process of its own, against this tree's layer and one the installed mklayer
writes from the same gap:

    check                     this tree   installed      what it calls
    setter                    returned    returned       UIBarButtonItem.badge = nil
    optional-class            nil         nil            Badge.backgroundColor: UIColor?
    no-storage                returned    returned       UIBarButtonItem.Badge.count(3)
    optional-standin          nil         a badge        UIBarButtonItem().badge
    frozen-scalars            0           4348539392     "abc".utf8.span.count
    nil-pair                  nil         Swift.Int128() decodeIfPresent(Int128.self)
    key-default               42          8431916749     ContainerValues[ProbeKey.self]
    async-optional-standin    nil         exit 255       ExternalPurchaseCustomLink.token(for:)
    async-no-storage          returned    exit 255       AgeRangeService.requestAgeRange

The installed layer's `nil` for a UIColor? and its two `returned`s are luck the stub did not
promise -- oslift_missing's own 0 in x0, and nothing read.

`RET_WORDS`, Decimal and Character? came after that run, and the phone dropped off USB before
the next. They were run on the Mac instead, as the register forms were: mklayer and trylayer built
for macOS on arm64, the layer retagged for macOS with `vtool` and signed again, on a gap of the
apps' own symbols for each -- Activity.pushToStartToken and an async `data() -> Data?` with its
function pointer, Transaction.price (Decimal?), billingPrice (Decimal), UTF8Span's iterators'
`next()` (Character?, Unicode.Scalar?), a UInt32? getter and a setter: 25 of 25, the async one
resumed with its three words. retprobe's `nil-words` check (Data? through
`Activity<ProbeAttributes>.pushToStartToken`) and the apps' numbers with these classes are still
to be run on the phone.

**What stays a hazard, and why.**

- A non-optional class reference has no safe default: nil is a crash on first use. 8,804 SDK-wide,
  nine in the four apps (MetricManager(), SpeechTranscriber(...), SystemLanguageModel.default,
  UIAction(...)).
- A struct or enum 17.0 has that the SDK keeps resilient -- Date, UUID, DateInterval,
  Product.SubscriptionPeriod, Measurement<Unit>, UIButton.Configuration -- comes back through x8
  as a value of 17.0's own type. A payload-free enum's first case, or the zeros of plain data with
  no spare values, would be right, but only for a resilient type: a frozen one comes back in
  registers, and writing through x8 there writes through whatever x8 held. The phone cannot tell
  the two apart. 17.0 exports the same symbols for both (`N`, `Ma`, `Mn` for 429 of 487 frozen
  and 2,315 of 2,411 resilient non-generic types the SDK and 17.0 share), and a descriptor has no
  frozen flag. A table of the SDK's frozen types beside frozen-layouts.txt would let these through
  (about 8,600 SDK-wide with their Optionals, 93 of the apps' 211).
- An opaque result whose descriptor is not answered with `self` (16 in the apps), a generic one
  other than a lookup by key (9), a tuple, a function, an existential.
- A type 17.0 lacks that the app's gap does not name: no stand-in, and no way here to tell a type
  that is absent from one whose library is not loaded. The app holds no metadata for it, so its
  own code cannot call the function with a buffer of the type's size: IntentModes for the
  AppIntent.supportedModes default, IntentExecutionTargets, ReservedRegion.QueryOptions.
- Names 17.0's demangler cannot read -- `isolated(any)` and `~Copyable` are newer than it -- so
  no result is read at all: `_TaskModifier2.init` and `_TaskValueModifier2.init` in all four apps,
  Iterable's members in ChatGPT.
- A frozen type 17.0 has (Text, ProposedViewSize, ModifiedContent), and imported C types other
  than Decimal (CMTime?).
- The existing `two_case_enum_optional` gives `w0 = 2` for any Optional of a two-case enum 17.0
  has, which is right for a frozen one (HorizontalEdge?) and not for a resilient one, which comes
  back through x8. The same table would settle it.
- Not a hazard the report shows, but a risk the new defaults carry: an Optional of one of the 51
  frozen types `tools/frozenlayout.py` leaves out of its table, which the app returns in
  registers, is given nil through x8 unless the app reads the type's metadata symbol. None of the
  four apps has one, and seven results SDK-wide are such an Optional; the table writing those types
  as rows the encoder refuses would close it.

**Found on the way.**

- A stand-in enum has the empty tuple's value witnesses, which are not an enum's: an app that makes
  one of its cases through `destructiveInjectEnumTag` reads past them. retprobe's first async
  check, `ExternalPurchaseCustomLink.showNotice(type: .browser)`, faulted building `.browser`
  before the stub was reached, and was moved to AgeRangeService.
- `stub_classify` (and mkshim's and trylayer's copies) takes a static property descriptor `vpZ`
  for code, and a subscript setter (`is`), a modify coroutine (`vM`) and a non-allocating
  initialiser (`fc`) for data: ChatGPT's ContainerValues subscript setter is a zero word.

## mklayer on the SDK's whole gap, and the scoreboard

`reports/` says what four apps get. An app not tried yet imports some other part of the SDK, so
the measure is the SDK's whole gap: every name the 27.0 SDK's libraries export that 17.0's cache
does not -- each worklist entry's `symbols`, less every export in `baseline/ios-17.0-full.json.gz`
-- 393,987 symbols from 514 libraries. Taking each entry's `mangled` name as well gives 466,818,
but 72,831 of those are USR manglings no library exports: a type's mangling with no suffix, a
property's `vp`, an initialiser's `fc`. `tools/scoreboard.py --with-mangled` reproduces that
list; the Mac timings below were taken on it.

**mklayer was quadratic.** Built for the Mac, with liftd's tables and no pack or libraries, on
random slices of the 466,818 names; the instructions retired, which other work on the Mac did not
move, beside the time:

    symbols   before                                      after
    5,000       0.56 s       3.75 G instructions          0.25 s    0.54 G
    20,000      6.13 s      53.4 G                        0.38 s    2.16 G
    100,000   377 s      1,213 G                          1.51 s   11.8 G
    466,818   hours                                       6.36 s   62 G

At 20,000 the time went to the sort (2.43 s) and the measure (2.25 s); at 100,000 to aliases and
protocols (134 s), the sort (134 s) and the measure (86 s). The old build on all 466,818 spent
5,444 s in aliases and protocols alone, on a Mac other work was loading as well, and was still
sorting when this was written; the 100,000 figures squared out come to two and a quarter hours on
a quiet one. After, every phase at 466,818 is under 2 s on a quiet Mac.

Every step that wanted a symbol by name walked the table for it: `find_sym()` and nine walks of
its own -- the async pairs, the Tu records' targets, the alias tables and rewrites, a stand-in's
accessor and synthetic descriptor, a conformance's stand-in, an async function's pointer, the TL
descriptors. They are a hash of the names now, a repeated name keeping its first index as the
walk did. `standin_plan` sorted with an exchange sort, now `qsort`, and measured each descriptor
by asking `shape_in()` about every other symbol; it reads each use once now, looks each
identifier after a '.' up a prefix at a time among the descriptors' second components, and asks
`shape_in()` only about a descriptor that could follow that '.', in the same order, so the last of
the largest still sets the pack. A protocol's requirements are one run of the names in order,
found by bisection; `standin_type()` and the stubs returning a stand-in ask a hash of the
stand-ins by type name, built once they are planned.

**On the phone it was dlsym.** The first run of the whole gap on the phone took 231 s: 185 s in
the gap's loop and 19 s keeping imports on this OS's own, both dlsym on the pack's handle, which
searches the pack and every image it loads and costs 0.45 ms a symbol whether or not anything has
it. The names every loaded image exports are hashed first now (0.06 s with the pack loaded), and
dlsym is asked only about a gap symbol among them; an import is asked about only where the pack's
own trie has it, the one way dladdr can place the answer in the pack. The whole gap now takes
16.7 s on the phone and at most 477 MB (`mklayer` says both as it ends): 5.8 s aliases and
protocols, 4.9 s opaque donors, 1.8 s conformances, 1.2 s measuring, the rest under a second each.
ChatGPT's whole build went from 3.0 s to 0.4 s.

**Fixed tables turned the SDK away.** 512 libraries for `--libs` (17.0 opens 563 of the SDK's),
64 export prefixes in `match_exports` (41,262 lookups past the 64th), 32 `_const` indices (68,345
past the 32nd) and osliftfamily's 512 libraries in a gap.json (the SDK's names 514). They grow
now; on the whole gap that is 21 answers more, 12 drop-parameter, 1 drop-optional and 8
conformances, which an app importing them would have had. The opaque-self protocols (64), the
generic requirements' protocols (64), the alias libraries (64) and the learned renames (128) were
not reached and are as they were.

**One library kills the process that opens it.** `/usr/lib/libglInterpose.dylib`, the frame
debugger's OpenGL ES interposer, is in the SDK's `.tbd`s; mklayer died in its dlopen with nothing
on stderr, and a probe opening the 740 one by one found no other. No app can have it loaded, so
the scoreboard leaves it out of `--libs`.

**The four apps are byte for byte the same.** For each, the old mklayer (bffb4e3) and the new,
built as the package builds them and run through `runprobe.sh` on the phone with the inputs cached
under `/var/jb/var/cache/oslift/<bundle>/<key>/` and liftd's argv and environment, wrote the same
layer and coverage.json -- and both equal what the daemon wrote there:

    app          gap   layer                       coverage.json
    Goodnotes    555   100,336 bytes c68ac791...   55,400 bytes 5ef5e8fd...
    ChatGPT      865   152,912 bytes 72824389...   88,497 bytes dcb6b0c1...
    Ice Cubes    361    90,688 bytes 389b26a3...   41,642 bytes 7136ef5d...
    Sheets       146    46,352 bytes e384ef4b...   14,838 bytes 157045d1...

The logs are the same but for timings and the pack's own addresses. So were the Mac's layers and
reports, old and new, at 5,000, 20,000 and 100,000 symbols, and those with the export hash and
with plain dlsym, macOS's SwiftUI standing in for the pack, at 100,000 and 466,818 symbols
(96,862 of them "pack").

**The scoreboard.** `tools/scoreboard.py` writes the gap, every library of the SDK as `--libs`
(739 install names, of which 17.0 opens 563), every export the worklist names as `--imports`
(438,142; they change the layer, not the report), derives the family aliases with osliftfamily
as liftd does (60 rows), runs this tree's mklayer on the phone with liftd's argv less the
generated stand-ins, and summarises the report it pulls back. The report came out byte for byte
the same in three runs on the phone: the first after the tables grew, one with the four fixed
tables left instrumented, and the final tree's.

    outcome            symbols
    answers             46,770   11.9%   standin 35,682, protocol 8,436, opaque-donor 898,
                                         opaque-self 838, pack 453, conformance 342, alias 73
    typed defaults      75,891   19.3%   zero 37,724, standin 24,430, string 5,074, ...
    fallbacks          271,326   68.9%   zero-data 140,921, stub-report 106,975, objc-nil 10,928,
                                         null 7,554, asyncptr 3,365, stub-abort 1,583
    hazards             94,889           result-unknown 53,735, null-witness-table 32,764,
                                         async 3,347, indirect-result 2,776, null-metadata 2,167,
                                         requirements-* 100

By shape, half the gap is records (196,669, 23% answered: the stand-ins and protocols), and the
getters, initialisers and functions are two thirds typed defaults; 59,230 are C and Objective-C,
four of them answered (by the pack) and the rest stubs or nil classes. SwiftUICore (45,535),
FinanceKit (27,874), RealityFoundation, USDKit and AppIntents have the largest gaps.

**What the result hazards are made of**, read with the phone's own demangler as mklayer reads
them (`tools/demangleprobe.c`), is where the typed-results work starts:

- Of 53,735 result-unknown, 21,000 have no result type in their text at all: 16,295 setters and
  1,321 modify coroutines, whose demangled text has no arrow for `result_of` to find; 1,784 deinits;
  1,626 static stored variables (`vpZ`), which `stub_classify` takes for code because of the `Z`;
  237 operators whose names hold a `<` or `>` (`..>`), which throw `result_of`'s bracket count. A
  setter or a deinit returns nothing, so these are RET_ZERO's to have. 742 are manglings 17.0's
  demangler cannot read at all -- 263 of them return `()` by the Mac's reading. The rest are 10,600
  types, led by `AppIntents.EntityProperty<A>` (1,379), `IntentParameter<A>` (578), `Date?`,
  `Date`, `Data`, `URL?`, `UUID`, `A?`, `NSNotificationName`, `NSPredicate` and `os.Logger`.
- Of 2,776 indirect-result, 1,347 are `some` and 822 `A`; the rest are other parameters and their
  associated types.
- Of 1,583 async entries (and their 1,764 pointer records), the results are spread over 667 types,
  `A` the most common at 50; 46 the phone cannot read.

The summary is `reports/sdk-27.0-on-17.0.summary.txt`; the whole report, one line a symbol, is
`reports/sdk-27.0-on-17.0.coverage.json.gz` (3.4 MB, 43 MB unpacked).

## The record hazards: conformances built from a stand-in's bytes, class stand-ins as classes

The four accepted reports held 68 record hazards, 64 distinct: 44 conformance descriptors answered
with a zero word (`null-witness-table`), 10 metadata accessors returning null (`null-metadata`), 7
generic stand-ins whose requirements were not declared (`requirements-unknown`) and 3 whose
requirements named a protocol nobody had (`requirements-unresolved`). Each is a record the runtime
follows, so each is a crash wherever the app reaches it, as ScrollPhase's metadata symbol was in
ChatGPT.

**Why the conformances were zero words.** Four causes, read off the code and the build logs:

- *The stand-in was never found.* `standin_of` matched a conformance to its stand-in by the
  stand-in's mangling followed by `y` (generic arguments) or `AA` (a protocol of the same module).
  A protocol of the standard library is spelled as a substitution -- `SQ` Equatable, `SH` Hashable,
  `SE`/`Se` Codable -- and one of another module by its name (`s10SetAlgebra`), so `DeviceHinge.
  Status : Equatable` and every FinanceKit `Codable` never reached the planner, and the build log
  said nothing of them. The conforming type is read off the demangled text now and looked up among
  the stand-ins by name.
- *The protocol was never found.* `match_descriptor` spelled `Swift.Equatable` as `$ss9EquatableMp`,
  which nothing exports. It falls back to the standard substitutions, `S` or `Sc` and a letter, the
  one the demangler names `Swift.<name>`.
- *The table refused anything but associated types and getters.* Equatable's one requirement is a
  static method; Hashable's first is its base protocol.
- *The type had no stand-in.* `IntentModes.Current`, and `ScrollGeometry`, `MeshGradient` and
  `EmptyMatchedTransitionSourceConfiguration` in Google Sheets: the app imports the conformance and
  nothing else of the type. Such a type gets a descriptor of its own now, as one reached only
  through its accessor already did -- only where this OS lacks it: a lookup that fails says so only
  where the module's library is open in mklayer, or this OS has no such library (`match_os_lacks`).
  Built for the Mac with no library open, the first version wrote its own `Swift.Decodable`.

**Why the class accessors were null.** A class stand-in was its descriptor alone ("a class is a
descriptor", above), and a class reached only through its accessor had none at all. What the apps
do with the metadata, read off their code:

    Goodnotes  0x1079519c4, 0x107d181bc  MetricManager's accessor -> x20 -> MetricManager(), the
                                         allocating init, a stub: passed along, never read
    ChatGPT    0x6d620a8, 0x6d6210c      ASCredentialDataManager's and ASCredentialUpdater's, then
                                         0x14cccc: ldr w1, [x0, #0x30]; ldrh w2, [x0, #0x34];
                                         b swift_allocObject -- size and alignment out of the
                                         metadata -- then the initializing init
    ChatGPT    0x173dc6c                 AssetInventory's -> self of a static async member

ChatGPT's allocation faults on a null at 0x30. Both of its sites sit behind an availability check
17.0 fails, but the check is the app's to make, and a deployment target past the class's
introduction folds it. An Objective-C class pair under a Swift wrapper would name and cast, and has
no instance size where ChatGPT reads one. So a class stand-in is what swiftc writes for `public
class C {}` at an iOS 17 target, read off its assembly: three words before the address point
(layout string, destroyer, `$sBoWV`), then the metaclass, SwiftObject as superclass, the empty
method cache, the read-only data with the Swift bit (2), Swift refcounting, a 16-byte instance
aligned to 8, its own size and address point, the descriptor; and a metaclass and two `class_ro_t`
that the Objective-C runtime registers it from. A class in no image's class list is unknown to that
runtime, so the access function hands it over once, through `swift_once` and
`swift_instantiateObjCClass` (`objc_readClassPair`), and returns the metadata, complete. A class the
SDK's table says is generic keeps the descriptor alone: one metadata is not one per set of
arguments, and an accessor's name spells no arguments to measure.

**Why the requirements were unknown.** `generic-requirements.txt` had 130 of its 278 rows `?`; 91
of them for reasons that were no uncertainty in the SDK:

    a generic type none of whose requirements adds a key argument: the worklist     51
      writer leaves out an empty field, and mkshim read the missing list back as
      one whose order is not certain (TimeDataSource, GenerationGuide, TabSection)
    a standard library protocol's USR, s:SL or s:SB, which does not end in P        30
    a superclass requirement, MetricKit's DimensionType: Dimension                 10

sdkmap keeps `"requirements": []` for a generic type now, spells a standard protocol's descriptor
through `protocol_stem`, and passes over superclass, layout and Objective-C protocol requirements,
none of which adds a key argument. The SDK's interfaces agree for the first group: `public struct
TabSection<Header, Content, Footer, SelectionValue>` has no constraint of its own. 39 rows stay
`?`, each needing the canonical signature's order rather than the graph's: two protocols on one
parameter (18), a dependent member (`V.Stride: BinaryFloatingPoint`, 14), a same-type requirement
(8), a nested type's parameters at two depths (7), some rows with two of these. The table here is
the installed one with each row recomputed from the cached graphs by this sdkmap and mkshim; the
next pack build writes it.

**Why the requirements were unresolved.** `StaticControlConfiguration<A: ControlWidgetTemplate>`
names a protocol 17.0 lacks and ChatGPT never imports; `SubscriptionStoreContentView<A:
SubscriptionStoreContent>` one Ice Cubes imports as a descriptor with none of its requirements, so
proto_plan had nothing to promote and left it a zero word. The layer writes a descriptor for a
protocol its own records name and nothing declares (`proto_written`): the gap's own symbol where the
app imports it, else one for the layer's use alone, not exported -- with no requirements, since this
OS's code asks nothing of the protocol and the app reaches each requirement through a dispatch
thunk, a stub here. 73 of the table's rows name such a protocol.

**What a stand-in's conformance is now.**

    base protocol          the stand-in's own conformance to it, built the same way, which the
                           runtime realises into the word when it instantiates the table
    == and <               memcmp of the two values for Self's size, as a Bool
    hash(into:)            Hasher.combine(bytes:) over self
    hashValue              _hashValue(for:), which hashes into a hasher of its own through the
                           hash(into:) above
    encode(to:)            nothing encoded, nothing thrown
    init(from:)            Self's size of zeros, the decoder destroyed as swiftc's own helper
                           does -- only for a value of plain data: no storage, or frozen POD
    description,           the empty string
      debugDescription
    allCases               the empty array
    Identifiable.ID        the type itself, Hashable as above; `id` copies self
    a default              left to the runtime, which fills the word from the protocol
    ShapeStyle             ForegroundStyle's table, as EmptyView's for View
    a protocol the layer   a table of the record alone
      writes with none

The record says it has resilient witnesses, none listed, which is what swiftc emits for a
conformance to the standard library and what has `swift_getWitnessTable` fill a zero word with the
protocol's default and realise a base protocol's word. Read off 17.0's descriptors on the phone:
Hashable's `_rawHashValue(seed:)`, Comparable's `<=`, `>=`, `>`, all four of Error's and
CaseIterable's `AllCases` have defaults; `==`, `<`, `hash(into:)`, `hashValue`, `encode(to:)`,
`init(from:)` and the descriptions do not. The witnesses' registers come from swiftc's IR: `==` has
the two values' addresses in x0 and x1 and Self in x2; a getter self in x20 and Self in x0;
`hash(into:)` the hasher in x0, self in x20, Self in x1; `init(from:)` its result in x8, the decoder
(owned) in x0, Self in x1. Bytes are what the layout puts there, padding included, so two values
the real type calls equal can compare unequal; nothing compares equal that is not.

Refused, and still a zero word:

- *Shape from Rectangle.* What 17.0 exports as Rectangle's Shape table is the pattern its
  conformance is instantiated from, its Animatable base's word zero until the runtime fills it;
  copied, it hands a stand-in's caller a null Animatable table. trylayer found the zero. A donor is
  taken only where every word of its exported table is filled now.
- *A body that is the type itself where a default builds it.* With defaults allowed, ToolbarContent
  came out with `Body` the stand-in, `body` returning self and `_makeToolbar` the protocol's
  default, which makes the body's toolbar -- the same type again, for ever. Such a table is refused.

**Checked on the phone** (`tools/recordprobe/run.py`, run with the recomputed requirement table):

    the probe   9 gap symbols, its own layer: AttributedString.WritingDirection, a frozen enum of
                one byte, and MetricManager
                trylayer: 5 conformances, 1 class, 9 of 9
                equatable     true false true     == of .leftToRight with itself, with
                                                  .rightToLeft, of .rightToLeft with itself
                hashable      2 true true         a Set of four holds two; one hash for one value
                caseiterable  0
                codable       [{}] 2 true         JSONEncoder of [r]; JSONDecoder of [1, 0] gives
                                                  two of the first case
                class         osliftlayer.MetricKit.MetricManager Optional<MetricKit.MetricManager>
                              false 0 true        named, an Optional's argument, no NSObject is
                                                  one, an empty array of them, one identity

    trylayer on each app's records, armed by the shipped binder (frozen layouts compiled in):
                Goodnotes 95 of 95, Sheets 26 of 26, ChatGPT 211 of 211, Ice Cubes 104 of 104 --
                35 conformances whose tables the runtime makes, finds again and whose requirements
                behave, 8 classes allocated from and released

trylayer's code check stops on an app's stubs today, HEAD's too (a `default:zero` stub of
`KeyedDecodingContainer.decode(_:forKey:)` hands back no name, and the reporter pass dies after it),
so the probe hands it the records alone; the stubs are the typed returns' to check.

**The four apps**, each layer written again from liftd's inputs with liftd's arguments, diffed
against the accepted reports: nothing worse, no new hazard.

    app          hazards     record hazards   better
    Goodnotes    98 -> 93     6 -> 1           3
    Sheets       12 -> 9      3 -> 0           5
    ChatGPT     176 -> 143   45 -> 13         33
    Ice Cubes    82 -> 72    14 -> 4          11

With the installed requirement table instead, the same but for the seven `requirements-unknown`
stand-ins: 96, 9, 146 and 73, every check passing. Besides the hazards, witness tables the apps import for the presentation sizings and
ZoomNavigationTransition became conformances, and the descriptors of SpeechModule,
ControlWidgetConfiguration and SubscriptionStoreContent protocols. What stays, 17 conformances and
one accessor:

    SetAlgebra             ReservedRegion.QueryOptions, IntentModes: 21 requirements, more than a
                           table here holds, and no neutral union or insert
    AttributedStringKey    ConfidenceAttribute, LineHeightAttribute: a static `name` with no
                           default, and an empty one would key every such attribute alike
    FormatStyle            Date.FormatStyle.Attributed, AnchoredRelativeFormatStyle: format(_:)
    Shape                  ConcentricRectangle, DefaultGlassEffectShape: Animatable and View as
                           bases, which dladdr does not name in SwiftUI's part of the cache, and a
                           path(in:) with no neutral answer
    ToolbarContent         DefaultToolbarItem, ToolbarOverflowMenu: the body refused above
    Sequence, Collection   RangeSet.Ranges: next() and 24 requirements
    an existing type       Duration.UnitsFormatStyle : DiscreteFormatStyle, [A] : Generable and
                           its two bases: no stand-in to conform; the record would name this OS's
                           type, and Generable's requirements the app imports
    the pack's             BuilderTuple : AxisContent; RangeSet's accessor, whose descriptor the
                           pack aliases (aliases.txt) without its accessor -- the pack's to alias

**SDK-wide.** Of the 466,818 symbols the 27.0 SDK exports that 17.0 lacks, 33,000 are conformance
descriptors, 8,087 witness tables, 2,148 class metadata accessors and 278 generic types' rows in
the requirement table. The conformances are to 1,272 protocols, half of them to four: Equatable
6,136, Hashable 4,191, Encodable 3,174, Decodable 3,158; then RawRepresentable 1,037,
CustomStringConvertible 954, Identifiable 503, CaseIterable 467. 23,118 are a type 17.0 lacks
conforming to a protocol it has. Every Mc and CMa went through mklayer on the phone, HEAD's and this
one, as eleven gaps of about 3,200 with all 296 of 17.0's public frameworks open, liftd's tables
and the recomputed requirement table:

                                    HEAD      now
    conformance descriptors            0   24,260   18,280 to the standard library, 1,208 to
                                                    another protocol 17.0 has (donors, built
                                                    tables), 4,772 to one it lacks, written
                                                    with no requirements
      still a zero word           32,955    8,695   2,909 a type 17.0 has, or Clang imports: no
                                                    stand-in to conform; 4,228 a stand-in whose
                                                    protocol has no answer -- RawRepresentable
                                                    1,037, ExpressibleByArrayLiteral, SetAlgebra
                                                    and OptionSet, Sequence and the collections,
                                                    SwiftUI's primitive view protocols; 1,558 a
                                                    generic type's, conditional or with its
                                                    requirements uncertain
    class metadata accessors           0    2,061
      still null                   2,147       86   generic classes
    (37 conformances and 1 accessor are the pack's, 8 conformances a generic equivalent's.)

A protocol 17.0 lacks is written with no requirements only where the app imports none of them; in
an app that imports one's requirements, its conformances stay zero words, so the 4,772 are what a
single gap of conformances gets. The witness tables were not run: 156 are View, ViewModifier or
ShapeStyle tables of a new type, answered by the donors' tables, 68 the standard library's, and
5,226 a new type's to SwiftUI's own protocols, which a built table answers only where the pattern
needs nothing filled in. Of the requirement table's rows, 39 stay uncertain and 73 name a protocol
the layer now writes.

Not run: the apps launched on these layers, which is the main session's to install, and the
accepted reports are left as they were; the recomputed requirement table is in no pack yet.

## iOS 18's scroll observation, on the UIScrollView 17.0 draws

`View.onScrollGeometryChange(for:of:action:)` (Goodnotes, ChatGPT, Google Sheets) and both
`View.onScrollPhaseChange(_:)` overloads (Goodnotes, ChatGPT) were answered as `self`: no action
ever ran. The types they hand over were stand-ins without storage: ScrollGeometry's getters were
`default:float` stubs returning zeros, `ScrollPhaseChangeContext.geometry` a `default:standin`, and
`ScrollPhase.==` a `default:zero` stub -- false for every pair, so `newPhase == .idle` never held.
17.0 has no API for a scroll view's live state; its SwiftUI draws a ScrollView as a
`HostingScrollView` and a List as a collection view, both UIScrollViews.

**What iOS 18 does, measured.** On macOS 27 (AppKit), and on iOS 27's UIKit implementation run
through Mac Catalyst -- an executable built `-target arm64-apple-ios18.0-macabi` against the macOS
SDK's `System/iOSSupport`, in an app bundle, since UIKit there wants an application and a scene.
The iOS simulator was the first choice, but `simctl spawn` hung on this Mac for every program,
`/bin/echo` included. A ScrollView of content 2,200 tall:

- each action runs once at first layout, before onAppear -- the phase one with (idle, idle), the
  geometry one with (value, value) -- and then on each change of the transformed value or phase;
- scrollTo without animation changes the geometry only; inside withAnimation, and for UIKit's own
  animated setContentOffset, idle -> animating, a geometry change each frame, then
  animating -> idle after the last one;
- the phases follow the scroll view's delegate, read by calling SwiftUI's delegate
  (`SwiftUI.ScrollViewHelper`) directly: willBeginDragging -> interacting, didEndDragging without
  deceleration -> idle, with it -> decelerating, didEndDecelerating -> idle. The context's
  velocity is the one handed to willEndDragging, unconverted -- points per millisecond, `(3, -1.5)`
  came back `(3, -1.5)` -- at the change to decelerating, and `(0, 0)` at every other change, never
  nil;
- a modifier on a view inside a scroll view's content, with no scroll view of its own, never runs;
  on a VStack of two ScrollViews, only the first one's;
- the geometry is UIKit's: contentOffset the scroll view's (-41 at rest under a 41-point title
  bar), contentInsets its adjustedContentInset, containerSize its bounds less those insets,
  visibleRect its bounds, and bounds the offset with the container's size. Right to left, with a
  leading margin of 10 on content 2,200 wide in 300: offset 0 at rest and 1,910 at the far end,
  visibleRect from -10 -- the UIKit offset mirrored as `contentSize - x - containerSize`, the rect
  as `contentSize - maxX`;
- from the public initialiser, visibleRect and bounds are both the offset with the container's
  size; setting contentOffset or containerSize moves or sizes visibleRect by as much
  (a live geometry 40x60 wider than its container, set to 100x100, gives 140x160); `==` compares
  all five fields; ScrollGeometry is 112 bytes; ScrollPhase hashes its case index, and its
  debugDescription is the case's name.

What 17.0 does, from a probe with no lift: SwiftUI animates scrollTo inside withAnimation with
UIKit's own scroll animation -- KVO of contentOffset each frame at 60 Hz, `_isAnimatingScroll`
true -- and the flag clears about 0.1 s after the last frame. The scroll view of a window-filling
ScrollView is the window's size, under the status bar, with an adjusted top inset of 48 and no
contentInset.

**Built** (`shim/forwards/scroll_observation.swift`, `scroll_observer.m`). The types are declared
in the pack under SwiftUI's names, as subviews.swift's are (`@_originallyDefinedIn`, library
evolution), with iOS 18's layout and members; ScrollPhase is the `@frozen` five-case enum, so its
`Mn` and `N` are the pack's now and the layer's frozen stand-in is no longer written. The three
modifiers are this module's, published under the SDK's names with their opaque result
descriptors (`OSLIFT_ALIAS`). Each puts a view behind the modified view, Objective-C because a
Swift class cannot be declared in the pack:

- it finds the scroll view by frame: from its own superview up, at each ancestor depth first in
  subview order, the first UIScrollView whose class (or a superclass) is SwiftUI's, not a text
  view, and whose frame less its safe-area insets lies within this view's frame -- the modified
  view's. It stops at an enclosing scroll view or a view controller's root view, does not search
  into a scroll view it did not take, and looks again on layout, on each SwiftUI update, and on a
  timer while nothing is found or the one found leaves the window. It can take a sibling's scroll
  view laid entirely over the modified view, and miss one SwiftUI draws larger than its frame
  other than under the safe area;
- it observes contentOffset, contentSize, contentInset, frame and bounds by KVO, reads the phase
  off UIKit's state (isDragging, isTracking, isDecelerating, `isScrollAnimating` from 17.4 or
  `_isAnimatingScroll`, which 15.0, 16.5 and 17.0 have) on each change and on a display link
  while the phase is not idle, and starts that display link from a gesture recognizer that fails
  the moment a touch begins, so a touch that has not moved anything shows as tracking. The
  velocity is the pan's when it ends, in UIKit's documented points per second, divided by 1,000
  and turned along the offset: on Catalyst UIKit's private `_verticalVelocity` read 745 where
  willEndDragging was handed 0.53;
- it delivers on the main queue's next turn, a phase change separately and geometry changes in
  one turn as the last, since KVO arrives inside whatever set the offset -- SwiftUI's own updates
  among them -- and an action changing state there is a change during a view update.

The same two files, with the types renamed, built into the Catalyst probe in place of iOS 27's
modifiers print what iOS 27 prints for every programmatic check below, but for a first geometry
iOS 27 reports before layout settles. Under synthesised trackpad scrolls on Catalyst the change
to interacting comes at the same event, offset 27, as iOS 27's; the momentum after it stays
interacting here, because Catalyst's UIKit keeps dragging through it, where iOS 27 says
decelerating. Touch on a phone is not that path, and is not measured.

Found on the way: the 5-argument initialiser and visibleRect's setter mangle as iOS 18's internal
ones but are internal here, and listing them in `OSLIFT_PROVIDES` failed mkshim's published-names
check; UIViewRepresentable's `_layoutOptions` requirement and default (17.0 only) are referenced by
the representable's conformance and are weak (`OSLIFT_MAY_BE_ABSENT`), which the runtime passes
over on 15.x and 16.x as it does for any app built with a newer SDK; and an Objective-C array
literal would have imported `NSConstantArray`.

**On the phone**, `tools/geomprobe/run.py` with this pack: the probe's 32 gap symbols are all the
pack's, and every check prints iOS 27's line but for the differences already named and the
animation's frames, which on 17.0 ease where the probe asked for linear:

    scroll-geometry    [off 0,0 size 100x2200 insets 0,0,0,0 container 100x400 visible 0,0
                       100x400 bounds 0,0 100x400] | 1800 | 1796.5 1770 ... 3.5 0
    scroll-transform   false>false | false>true | true>false
    scroll-phase       idle>idle at 0 v 0,0 | | idle>animating at 1800 v 0,0
                       animating>idle at 0 v 0,0
    scroll-phase-pair  idle>idle | | idle>animating animating>idle
    scroll-margins     [off 0,-30 size 100x2200 insets 30,0,30,0 container 100x340
                       visible 0,-30 100x400 bounds 0,-30 100x340] | 1830 | ... -30
    scroll-rtl         [off 0,0 size 2200x100 insets 0,10,0,0 container 290x100
                       visible -10,0 300x100 bounds 0,0 290x100] | 1910 | ... 0
    scroll-window      [off 0,-48 ... insets 48,0,0,0 container 100x796 visible 0,-48 100x844
                       ...] | 1356 | ... -48
    scroll-list        [off 0,0 size 300x1815 ...] | 1395 | 35
    scroll-inner       no calls
    scroll-first       [off 0,0 size 100x1000 ...]
    scroll-types       iOS 18's description, setters, ==, isScrolling and hashes

The List is scrolled without animation: 17.0 throws "Failed to create work interval" animating a
collection view's scroll in a probe process, with no lift and no modifier. The three earlier
checks print what they did.

**The apps**, through this tree's mklayer (main at 6ece023 merged) on the phone over each
installed gap with liftd's arguments, against main's pack and this one (the layers written under
the agent directory, the installed ones untouched): Goodnotes 7 symbols to `pack` (ScrollPhase
`==`, two getters, the two-value modifier and the geometry one with their descriptors), Google
Sheets 8 (four getters, the metadata accessor, the Equatable conformance descriptor, the modifier
and its descriptor), ChatGPT 18 (ScrollPhase `==`, `Mn`, `N`; five getters, ScrollGeometry's
accessor, descriptor and Equatable conformance; the context's geometry getter; all three
modifiers and their descriptors). Ice Cubes imports none. No other outcome changed, and the hazard
counts did not move (63, 4, 94, 52): main's mklayer already builds the Equatable conformance as a
`conformance`, which the accepted reports have as a zero word. With the mklayer before the merge,
Sheets went from 12 hazards to 11 and ChatGPT from 176 to 175 on that descriptor. None of the
apps was run.

The pack went from 735,888 to 797,904 bytes and 864 to 926 exports: __TEXT one 16 KB page,
__LINKEDIT three. packcheck: every binding resolves on 15.0, 16.5 and 17.0. 15.x and 16.x get the
same code; their SwiftUI also draws a ScrollView as a UIScrollView, and nothing here is newer than
15.0 but the weak `_layoutOptions`. No 15.x or 16.x device has run it. Left to the layer: the
SDK's internal ScrollGeometry members (`zero`, `size(_:)`, `translate`, the view-transform
initialisers) and `onScrollGeometryChange(for:prefersLast:of:action:)`, which is not in the
interface and no app imports.

## The Claude app, C variables, and back-deployed bodies (2026-11-05)

**The fifth app.** The Claude app (com.anthropic.claude 1.261030.19, MinimumOSVersion 18.0, built
with iphoneos27.1) was installed from the App Store on the phone through oslift's hooks, and liftd
built its layer at install: 791 gap symbols, 92 hazards, its six shader libraries handled on the
phone (two rebuilt, four already loadable). Launched, it died within two seconds, three launches out
of three, in two ways.

*An async stub aborting.* Two launches ended in `oslift_missing.cold.1` called from
libswift_Concurrency, after "missing symbol used:
_$ss23withDiscardingTaskGroup9returning9isolation4bodyxxm_ScA_pSgYixs0bcD0VzYaXEtYalF" -- Swift 6's
`withDiscardingTaskGroup(returning:isolation:body:)`, whose non-isolated original 17.0 has. The
throwing one was already forwarded in shim/forwards6/concurrency_isolation.swift; this one is now,
the same way (98eb40d, checked by tools/fwdprobe against macOS 27's own: identical lines). Across
the SDK it was the last stubbed isolation overload of the group entry points but
`withTaskPriorityEscalationHandler(operation:onEscalated:isolation:)`, iOS 26 and so behind an
availability check on 17.0.

*A C variable read as a pointer.* The other launch faulted in `objc_msgSend` sending `-length` to
0x9114a400b0000020, from `String._unconditionallyBridgeFromObjectiveC(_:)`, from the app inside a
`dispatch_once`. The app's code there, read from its image dumped decrypted
(OSLIFT_DUMP_DECRYPTED=1), is `adrp x8; ldr x8, [x8, #0x290]; ldr x0, [x8]`, and that __got slot
binds `_NSUserActivityTypeLockedCameraCapture`, a weak import from LockedCameraCapture (iOS 18). A C
name does not say whether it is a function or a variable, so `stub_classify` made it a code stub,
and the "NSString" the app loaded was the stub's first two instructions: 0xb0000020 (adrp x0) and
0x9114a400 (add x0, x0). Leaving it undefined would fault the same way, on the load through a null
slot, since the app does not check a weak variable it has no availability reason to doubt.

tools/sdkmap.py already marks these entries `kind: c-variable`; nothing carried that to the phone.
tools/mkshim.py now writes c-variables.txt beside the pack from the symbol graphs: every C or
Objective-C global variable the SDK adds and what it holds. A variable whose Swift type is String,
CFString, NSString or a typedef whose `init(rawValue:)` takes one (followed through typedefs of
typedefs, as VNAnimalBodyPoseObservationJointName is VNRecognizedPointKey) is a string: 943 of the
SDK's 1,012. Thirty are one word of plain data, thirty-nine larger (CMTag, UTType references,
AVCapture structs) and given 64 zero bytes. shim/ondevice/mklayer_cvar.c defines a string as a
word pointing at a constant CFString of the variable's own name -- the record clang writes for a
literal, its class `__CFConstantStringClassReference` and its two pointers into the layer bound
at load -- which is the value Apple's string constants have by convention, and which, unlike nil,
also survives being an Objective-C dictionary key. Everything else is zeros of the size the table
gives. Outcomes `default:own-name`, and `default:zero` with `"variable"` (not `"bytes"`, which the
typed stubs' reports already use: trylayer read five FinanceKit `default:nil` stubs as variables
until the key was changed).

Claude's own inputs through this tree's mklayer on the phone, with the table: its five C
variables (four `HKQuantityTypeIdentifierDistance*` and the LockedCameraCapture one) go from
`stub-report` to `default:own-name`, nothing else changes; trylayer, with two variables of plain
data the SDK adds added to the gap (an 8-byte AccessorySetupKit timeout and a 64-byte AVCapture
white balance), checks 1,193 of 1,193, the variables among them zero unarmed and, armed, holding
CFStrings equal to their names.

**Back-deployed bodies.** A `@backDeployed(before:)` declaration's body is what a client runs on an
OS before that version, and its library exports the symbol only from that version on:
`Product.SubscriptionPeriod.monthly` says `@available(iOS 16.4)` and `@backDeployed(before: iOS
18.0)`, so 17.0 lacks it, and an app with an 18.0 deployment target calls the library's symbol
directly. tools/fallbacks.py took a body only when `@available` alone put it after the newest
supported OS, and skipped these; it now takes the later of the two (`exported_from`). That adds
twenty stand-ins, among them `PurchaseOption.introductoryOfferEligibility(compactJWS:)` (ChatGPT,
Ice Cubes) and `AVAsynchronousKeyValueLoading.value(of:)` (Goodnotes, ChatGPT, Claude). The eight
`SubscriptionPeriod` statics were then refused by swiftc: their body is `Self(unit: .month, value:
1)`, an `@usableFromInline internal` initialiser, and `candidates()` did not read a bare `Self(...)`
as the enclosing type's initialiser, so it was never redirected to its symbol. It is now, and all
eight yield.

**Which hazards an app gets to.** tools/introduced.py reads when the SDK says each symbol's
declaration was introduced -- its own entry, an accessor's property, a dispatch thunk's function,
else its nearest enclosing declaration where that is newer than the OS -- and `tools/coverage.py
reach <report> <deployment target>` splits a report's hazards by it. An app calls API up to its
deployment target with no availability check; API after it sits behind an `#available` the older
OS answers false. All five apps have an iOS 18 floor (Goodnotes 18.6, Ice Cubes 18.5, ChatGPT,
Sheets and Claude 18.0). Of their hazards on 17.0, reached: Goodnotes 11 of 63, ChatGPT 31 of 94,
Ice Cubes 16 of 52, Sheets 2 of 4, Claude 47 of 92; most of the rest are iOS 26 API, the others
symbols the symbol graphs do not document (internal exports, `@usableFromInline` declarations,
conformance records), reached only through inlined SDK code if at all. SDK-wide, of the 49,320
hazards the scoreboard counts on the current tree, about 4,700 are public API introduced in 17.1
to 18.x, and most of the remainder are undocumented internal exports such as SwiftUICore's.

## The App Store's iOS 26 variant, and launches FrontBoard does not make (2026-11-06)

**What the tester's iPad ran.** A tester on an iPad Pro (iPad14,3) with iOS 16.5 sent nine
Goodnotes crash reports. All nine are dyld refusing the executable before it ran: two on
`ImagePlayground.framework`, seven on `@rpath/libswiftCompatibilitySpan.dylib`. Their Goodnotes was
7.1.34 (3985257.119485645), the executable's LC_UUID d1005030-e975-30d2-8b49-04e3473ad42e -- the
same build, byte for byte, as this phone's -- but the crash reports' `storeInfo.applicationVariant`
said `1:iPad14,3-A:26`, where this phone's iTunesMetadata.plist said `1:iPhone12,1:18`, and liftd
read its MinimumOSVersion as 26.0 where this phone's said 18.6.

The App Store thins an app for the OS the device reports, and oslift's appstored hook reports Claimed
iOS (18.7 unless set) in the buy request's User-Agent. Reproduced here: Claimed iOS set to 26.0,
Goodnotes offloaded (Settings, General, iPhone Storage; its documents stay) and installed again
gave `1:iPhone12,1:26`, MinimumOSVersion 26.0, the same executable, and no
`Frameworks/libswiftCompatibilitySpan.dylib` -- its `Frameworks/` otherwise as the iOS 18
variant's -- and launched, the tester's dyld failure word for word, on 17.0. Built against the 27.0
SDK for iOS 18.0, code that uses `Span` links `@rpath/libswiftCompatibilitySpan.dylib` and the app
carries it; built for 26.0, the same code imports those records from `libswiftCore`. So an app that
needs iOS 26 never names the library, and the variant is the only way an app meets it without it.

**The library.** What the apps take from it is little: Goodnotes and its Collections framework
`$ss10OutputSpanVMa`, ChatGPT's framework `$ss4SpanVMa` and `$ss4SpanVMn`, type records the layer
already writes with their frozen layouts (`Span` 16 bytes, `OutputSpan` 24). osliftgap skipped every
`@rpath` library as the app's own; it now resolves one through the image's and the executable's
rpaths (docs/ondevice-gap.md), and one the bundle has no copy of is the OS's library at
`/usr/lib/swift`, so its imports enter the gap and `--absent` names it with its `@rpath` name. liftd
writes its stand-in into the layer's own directory and points `<cache>/<bundle id>/lib` at it, which
envhook puts on that app's DYLD_LIBRARY_PATH: in the shared stand-in directory it would come ahead
of the copy ChatGPT ships. On the phone, the iOS 26 Goodnotes: 556 gap symbols (one more than the
iOS 18 variant's, `$ss10OutputSpanVMa`, answered `standin`), 191 of 191 binds, its document opened,
141 pixels of ink drawn and undone, no fault. ChatGPT, which carries its copy, computes the same 865
symbols and nothing new absent, and sends "hi"; Ice Cubes and Sheets launch.

**Launches FrontBoard does not make.** After a userspace reboot the system launched ChatGPT by
itself (pid 282) and liftd suspended and hooked it, but it stopped in dyld on MarketplaceKit: no
stand-in paths in its environment. The environment was added only by the FrontBoard hook in
SpringBoard, and a launch runningboardd makes by itself -- prewarming an app, waking it in the
background -- never passes through FBProcessExecutionContext, while the RBSLaunchContext hook in
runningboardd still asked for the suspension. The tester's first two crashes have the same shape:
liftd hooked them, and their reports show no oslift variable in the dyld configuration.
RBLaunchdJobManager builds the job's EnvironmentVariables from `-[RBSLaunchContext
_additionalEnvironment]` alone, in 15.0's cache (`_generateDataWithIdentity:context:`) and 17.0's
(`_addSharedPropertiesToData:forIdentity:context:`, then `_addAppPropertiesToData:...` adding HOME
and the temporary directory); `-environment` is read in neither. envhook now hooks that getter in
runningboardd too and appends the lifted environment, which is idempotent for a launch FrontBoard
already lifted.
On the phone, after the next userspace reboot, the system again launched ChatGPT by itself (pid
4863, suspended once started, no tap); its environment, read with `ps eww`, had the layer and the
shim in DYLD_INSERT_LIBRARIES, the stand-in framework directories and its own `lib` link, and when
the app was brought forward it was that process that ran -- 368 of 370 binds -- and sent "hi".

## Results through x8, built from the type's metadata (2026-11-06)

The commonest result hazard left was a type 17.0 has that the app gets back through x8: Date (683
stubs SDK-wide), UUID, URL, Data, Locale.Currency?, os.Logger?; in the four apps StoreKit's offers
and subscription periods, FinanceKit's dates and identifiers, MetricKit's date intervals, and the
initialisers of classes 17.0 lacks. The stub left the caller's buffer as it found it, and a class's
initialiser returned null. A value of such a type can be made on the phone with no table of types,
out of what the runtime holds already: the type's metadata and, on 17.0, its field records.

**Which results come back through x8.** Only a type whose size the app does not know; a frozen one
small enough comes back in registers (ProposedViewSize in x0-x3, Data in x0 and x1), and writing
through x8 there writes through whatever x8 held. No descriptor says which a type is, and the SDK's
interfaces are not on the phone. The app's imports are, and swiftc tells the two apart in them: a
non-generic struct or enum whose size it does not know it reaches only through the type's metadata
accessor (`Ma`), and one it lays out it refers to by its metadata symbol (`N`)
(`isTypeMetadataAccessTrivial` in IRGen, read rather than measured). Measured on the four apps'
imports.txt against the SDK's interfaces as tools/frozenlayout.py's Registry reads them:

    non-generic types reached through Ma    874   749 the SDK keeps resilient, 117 not declared in
                                                  an interface, 8 frozen
    referred to by N                        153   140 frozen, 13 not declared
    both                                      0

The eight frozen ones each hold a resilient type -- RoundedCornerStyle in RoundedRectangle,
UnevenRoundedRectangle and Capsule, BlendMode in _BlendModeEffect, TaskPriority in _TaskModifier,
SymbolEffectConfiguration in _IndefiniteSymbolEffectModifier, and the two _Inset wrappers of those
shapes -- so the app does not know their size either, and returns them through x8 too. Date, UUID,
URL, DateInterval and Locale.Currency are imported as `Ma` by every app that uses them, Data as `N`.
So the rule is the app's own view, read off its imports as app_compiled_frozen reads its gap: a
result whose type the app reaches through the accessor and not the metadata comes back through x8,
and so does an Optional of it (`read_accessors` in mklayer_stubs.c). The same rule corrects
`two_case_enum_optional`, which gave w0 = 2 to an Optional of any two-case enum 17.0 has: one the
app reaches through its accessor is resilient, and its Optional comes back through x8. None of the
four apps has one (HorizontalEdge? is frozen, and imported by its descriptor alone); SDK-wide 22 --
ColorScheme?, LayoutDirection?, LegibilityWeight?, Image.TemplateRenderingMode?, all resilient in
the 27.0 interfaces -- go from `default:nil` to `default:metadata`.

**What 17.0 carries.** A probe calling each type's access function and reading its descriptor on
the phone: Foundation, StoreKit, SwiftUI, Network, RealityKit, MusicKit and the rest carry field
records for their public and private types (Date `_time: Sd`, UUID `uuid`, a tuple of 16 bytes,
Product.SubscriptionOffer's seven fields, Locale.Currency's two Strings, PurchaseOption's `value`,
an enum with payloads). Of the 120 types most often behind `result-unknown` SDK-wide, the 106 that
17.0 has gave, by the helper below: 27 zeros, 40 values field by field, 4 an enum's case, and 35
nothing -- a field that is an object reference (24: URL's NSURL, Color's provider box,
AttributedString's guts, UIButton.Configuration's ObjCImplWrapper), zero being an extra inhabitant
(6: OpaquePointer, ObjectIdentifier, a metatype field), an existential (2), Never, an enum without
enum witnesses, and a function; nil of an Optional of every one of them.

**Built** (`shim/layer_helpers.c`; the plan in `shim/layer_plan.h`). The pack's
`oslift_default_value(plan, x8, name)` reports the name through oslift_missing first, then gets the
type's metadata through its descriptor's access function and builds what swiftc's own code would
through the type's value witnesses: nil of an Optional by the payload's storeEnumTagSinglePayload;
an enum's first case without a payload by destructiveInjectEnumTag, or with every case carrying one,
the first case's payload built in place and its tag injected over it; a struct field by field at
the offsets its metadata gives, each field's type resolved from its record with
swift_getTypeByMangledNameInContext in the struct's context -- String as the empty string, the
collections as the runtime's empty singletons, a metatype as its one instance -- down to plain data
with no parts, zero where getEnumTagSinglePayload says zero is not one of its extra inhabitants; a
whole value of plain data is zeroed first, padding included. A reference, a function, an
existential, an indirect case, Never, a weak or unowned field or a type nested deeper than twelve
refuses, and destroys what it had built. A class stand-in with no stored properties, rooted at
SwiftObject as the layer writes it, is a fresh instance from swift_allocObject, returned in x0
owned; not one standing in for an Objective-C class (`__C.`), which is called through objc_msgSend,
where an instance with no methods is an unrecognised selector and nil is zeros -- SDK-wide 537
such results stay hazards. A runtime refusal is logged once per plan with why.

mklayer (`stub_plan_built_returns`, after the stand-ins and the pack's types) takes a result
`return_class` and the stand-ins left unknown, finds the type's descriptor -- this OS's by dlsym,
the pack's for a type it compiles, the stand-in's own for a class -- and asks the pack's
`oslift_default_check` on the phone what the helper builds for it, the same code built once into a
scratch buffer and destroyed. Nothing: the stub stays `stub-report`, its hazard kept, and the build
log says which field and why:

    no value built from the metadata of __C.UIButton.Configuration: _$sSo8UIButtonC5UIKitE13...
          _implWrapper: UIKit.ObjCImplWrapper<__C.UIButtonConfiguration>: a reference, which has
          no value but an object
    no value built from the metadata of SwiftUI.SubviewsCollection: _$s7SwiftUI20Section...
          children: list: SwiftUI.ViewList: an existential, which has no value of its own

Otherwise the outcome is `default:metadata`, its `"ret"` nil, zero, case, fields or instance and
its `"type"` the descriptor. The stub is twelve instructions: load the helper's slot, plan, x8 and
its own name into x0-x2 and tail-call it, so the helper returns to the caller with x0 its instance
or 0 and x20 and x21 as they came; with the slot empty -- no pack -- it falls to the plain stub. The
plan is the descriptor word, bound by name (`BIND_DLSYM`, or `BIND_IMAGE_RELATIVE` for a class
stand-in's) and the flags; the slot is bound to `oslift_default_value`. Async entries are left
alone.

**What a class's caller gets, read off the apps.** MetricManager() in Goodnotes,
SpeechTranscriber(...) in ChatGPT, SystemLanguageModel(...), SystemLanguageModel.default and
LanguageModelSession(...) in Ice Cubes returned null. (ChatGPT's SpeechAnalyzer(...) still does: it
never names the class's metadata, so the layer writes no stand-in to make an instance of.) Null is
passed along and retained harmlessly, and every member the app calls on these classes is a dispatch
thunk or method symbol of the gap, a stub that reads no self; but `type(of:)`, a cast, a print, an
Objective-C collection and anything reading the isa fault on it. retprobe's `built-instance` shows
it: the installed layer's `MetricManager()` exits 255 at `type(of:)`; this tree's prints the type,
has an identity, goes into an NSArray and is released through the stand-in's own destroyer.

**trylayer** calls a built result as swiftc does -- x0-x8 and d0-d3 junk, x20 a marker, a buffer of
0xaa in x8 -- and with the helper's slot empty wants the plain stub: its name back, nothing written.
Armed, with shim/layer_helpers.c compiled in, the app's libraries opened and the pack opened local
(a type it compiles, Transaction.Offer.PaymentMode, is only its), it holds the value to the type's
own value witnesses: nil by getEnumTagSinglePayload, zero byte for byte, the case by getEnumTag, a
struct copied with initializeWithCopy and both copies destroyed, none an extra inhabitant, nothing
past its size, x0 zero; an instance whose class object_getClass says is the stand-in's metadata,
released again. The first armed run on Ice Cubes found SubscriptionPeriod's padding left at 0xaa --
the check builds into zeroed memory, the stub into the caller's -- which is why a value of plain
data is zeroed whole first now.

**On the phone**, against this tree's pack (836,176 bytes), with main at e579edb merged:

`tools/retprobe/run.py --probe`, each check in a process of its own:

    check                this tree                        installed
    built-nil            nil                              3.5319476104e-314
    built-nil-storekit   nil                              exit 255
    built-date           0.0 true 1                       3.5322678756e-314 false 2
    built-uuid           00000000-...-000000000000 true 1 ED1F19AA-0100-0000-F91F-19AA01... false 2
    built-case           global true true 1               global true true 1
    built-fields         true 1 described                 false 2 described
    built-instance       MetricKit.MetricManager true 1   exit 255

-- Date.FormatStyle.input(after:) as Date?; PurchaseIntent.offer, Product.SubscriptionOffer?;
Date.nextUp, compared with and hashed beside Date(timeIntervalSinceReferenceDate: 0); UUID.random
beside the UUID of sixteen zero bytes; CoordinateSpace.scrollView, `== .global`, isGlobal, hashed;
PurchaseOption.winBackOffer(_:), compared with itself, hashed and described through Mirror;
MetricManager(). The installed layer's `global` is the stack's luck, as its `nil` for a UIColor?
always was; its PurchaseOption is not equal to itself. Every earlier check prints what it did. The
stand-in's type prints `MetricKit.MetricManager` unqualified, its descriptor being named for the
whole dotted type in the layer's module. trylayer on the probe's layer: 70 of 70. Run again with
main at 88f491d merged and its package installed, this tree's column is the same line for line; the
installed one's CoordinateSpace exits 255 this time and its PurchaseOption happens to print
`true 1 described` -- the buffer's luck either way.

`--apps`, each app's current inputs through this tree's mklayer with liftd's arguments, diffed with
the accepted reports, and trylayer on the same layer written without --zero:

    app          hazards (this change)   default:metadata          trylayer
    Goodnotes    63 -> 56                7: 2 nil, 3 zero, 1        884 of 884
                                         fields, 1 instance
    ChatGPT      94 -> 73                21: 3 nil, 13 zero, 4      1,364 of 1,364
                                         fields, 1 instance
    Ice Cubes    52 -> 36                16: 4 nil, 7 zero, 2       565 of 565
                                         fields, 3 instance
    Sheets        4 -> 4                 none                      196 of 196

nothing worse, no new hazard. The merge of main gives besides: Goodnotes and ChatGPT
AVAsynchronousKeyValueLoading.value to `pack` (an indirect-result each), Ice Cubes and ChatGPT
introductoryOfferEligibility to `pack` (a result-unknown each), a C variable each in Goodnotes and
Sheets -- so the reports' own totals are 55, 71, 35 and 4. Goodnotes' inputs are the App Store's
iOS 26 variant's now, one symbol more in its gap (OutputSpan's accessor). The same, with main at
88f491d merged, against the reports it accepted and the inputs its package's liftd wrote: nothing
moved. The accepted reports are left as they were; no app was launched on these layers.

The four apps' built results: StoreKit's Transaction.Offer.paymentMode (the pack's PaymentMode?),
.type (OfferType), Transaction.currency, .currencyStorage and Storefront.currency
(Locale.Currency?), PurchaseIntent.offer (SubscriptionOffer?), PurchaseOption.winBackOffer and
.billingPlanType, the five SubscriptionPeriod statics and CommitmentInfo.period; FinanceKit's
transactionDate, asOfDate and two accountIDs; MetricKit's two timeRanges;
OpenURLAction.Result.systemAction, ToolbarItemPlacement.subtitle, ToolbarDefaultItemKind.search,
LimitBehavior.alwaysByOne and WidgetLocation.carPlay; and the five class initialisers and getter
above. Each is a value of its type and not the API's own -- SubscriptionPeriod.yearly is zero days
-- as every typed default is. Still
hazards in the apps, refused with their reasons in the build log: Speech's AttributedString,
SectionConfiguration's SubviewsCollection, UIButton.Configuration's four glass styles; and, never
asked, SpeechAnalyzer's initialiser, the types 17.0 lacks with no stand-in (IntentModes,
IntentExecutionTargets, ReservedRegion.QueryOptions), Measurement<A> and the generic and opaque
results.

**The whole SDK** (`tools/scoreboard.py`, this tree's mklayer and pack on the phone, 247 s with the
copy). The scoreboard's imports were every export the worklist names, so every new type's accessor
and metadata both, and no type 17.0 has: the rule would have built nothing. An app imports one or
the other, so the scoreboard gives it now what an app that uses every type imports
(`metadata_imports`): for each struct and enum the SDK's .tbd files export an accessor of, `Ma`
where the interfaces keep it resilient, `N` where they freeze it -- 5,410 and 809, the 11,693 the
Registry does not place given neither. A frozen type holding a resilient one gets its `N` there and
is not counted, though an app would reach it through its accessor.

                         before (811e6fa)   now
    hazards                  49,320        42,867
      result-unknown         31,229        24,780
      indirect-result         2,885         2,883
      async                   2,169         2,167
    default:metadata              0         6,459   1,191 nil, 848 zero, 86 case, 775 fields,
                                                    3,559 instances of a class stand-in

6,437 stubs went from `stub-report` with result-unknown to `default:metadata`, and the 22 Optionals
of resilient two-case enums from `default:nil`; the rest of the difference is main's merge (12
result-unknown and two indirect-results to `pack`, 714 C variables to `default:own-name`). Most
common: Date 683, UUID 327, URL? 279, SwiftUI._ViewOutputs 123, DateComponents 66, DateInterval
57, EnvironmentValues 50. What is left at the top of result-unknown is what the rule or the helper
does not reach: Data (309, frozen, returned in registers), os.Logger (192, an OS_os_log reference),
NSNotificationName and NSPredicate (imported Objective-C), URL (183, an NSURL reference), and
EntityProperty<A>, IntentParameter<A> and A?, generic.

packcheck: every binding of this pack resolves on 17.0, 16.5 and 15.0. oscheck knows the names the
helper links -- String's metadata, the collections' descriptors, SwiftObject, swift_getTypeName,
swift_allocObject -- present on all three; the layer binds a built result's descriptor by a name
mklayer found with dlsym on the same OS, and the pack's oslift_default_value.
## The conformance phase back to a second, and conformances from what the gap says (2026-11-06)

The record-hazard work above took the whole SDK's "phase conformances" on the phone from 1.75 s to
94 s, and the run from 16.7 s to 128 s. And 12,882 conformances of the whole gap were still zero
words, 3,199 of them with no reason anywhere: the conforming type had no stand-in, and
`conform_plan` passed over them in silence.

**Where the time went.** A sampling profiler linked into a build of mklayer (SIGPROF each
millisecond of CPU, the frame-pointer chain, written out at exit and symbolised with `atos` on the
Mac) on the whole gap: of the conformance phase's samples, 44% in `proto_written`, 18% in
`match_descriptor`, the rest dyld and the demangler. The profiler slowed the run fourfold, so its
proportions were checked by taking each cause out of a build that had all the fixes, on the
phone:

    the fixed build                                     conformances   0.79 s
      with proto_written's walk put back                conformances  85.0 s
      with dlsym(RTLD_DEFAULT) put back for os_sym()    conformances   3.6 s, demangle 6.7 s,
                                                        aliases + protos 4.4 s, opaque donors 5.3 s

`proto_written`, which a stand-in's conformance to a protocol this OS lacks calls once, walked all
400,000 symbols and demangled every `Mp` on the way: the growth was that walk. It looks the text
up in a table of the gap's protocol descriptors now, read again when `reindex_syms()` has moved the
symbols (`syms_epoch`). The rest was dyld: every unit asked dlsym(RTLD_DEFAULT) about the same few
thousand names tens of thousands of times, and about tens of thousands of types 17.0 lacks, each a
search of every loaded image. They ask `os_sym()`, which keeps every answer and, after 512 misses,
answers a name no loaded image exports from their exports' hashes; `match_descriptor`,
`match_os_lacks` and a requirement's text are kept as well. Each is dlsym's own answer or the
same function's, dropped when the loaded images change, so nothing the layer says changes:

- the whole SDK's layer and report from HEAD (f9605a8), from the fixed build and from both builds
  above are byte for byte the same (`079021f2...` for the layer); after merging main at e579edb,
  main's and this tree's again (131.9 s against 12.9 s);
- the four apps' layers and reports, written with and without `--zero` from their cached inputs,
  are the same from main and from main with this change alone, after each merge (e579edb and
  88f491d).

The whole SDK now (`reports/sdk-27.0-on-17.0.summary.txt`, tree e9a696f): 11.6 s in all, the
conformance phase 0.82 s, at most 530 MB -- over four runs of the final code 10.1 to 11.6 s and
0.73 to 0.82 s; main at 88f491d on the same pack, 132.7 s, 98.7 s and 546 MB. A built table had
room for 31 requirements whatever its protocol's count until the last of those runs, and the peak
was 605 MB.

**Why the rest were refused.** Every refusal is logged with a reason now. A conformance with no
stand-in says what its type is instead (`why_no_standin`); and the unit's log, 42,000 entries on the
whole gap, is collected and written once at the end of the step, because written an entry at a time
to a stderr ssh carries it took the phase from 0.75 s to 4.3. The 12,882 before, by reason:

    5,088  a protocol 17.0 lacks, which the layer writes with requirements the gap imports
    3,199  (none logged)
    1,791  an init with no answer: RawRepresentable.init(rawValue:) 1,214, ExpressibleByArrayLiteral
           235, _ExpressibleByBuiltinUnicodeScalarLiteral 125
      575  a method: IteratorProtocol.next 245, AsyncIteratorProtocol.next 88, _makeInputs 57
      484  more requirements than a table held (15): Collection's 24, SetAlgebra's 21
      478  no protocol on this OS or in the layer
      405  a getter: CustomLocalizedStringResourceConvertible 186, customMirror 53, unownedExecutor 49
      306  a base protocol with no name; 301 a static getter; 209 an associated type; 44 a body
           that is the type itself; 2 conformances five deep

and after, the 3,199 named: 1,855 a type 17.0 has, whose conformance alone is new; 662 Clang types;
368 with no prefix of the symbol its descriptor; 244 a type with no stand-in (generic, unmeasured);
47 the pack's. Of the window that matters most, public API introduced in 17.1 ... 18.x (the
worklist's `introduced` of the type and of the protocol, the later), 1,229 before:
RawRepresentable 79, Sequence 36, the Collection family 56, CustomReflectable 28,
ExpressibleByArrayLiteral 26, SetAlgebra 18, OptionSet 18, and Vision's request and observation
protocols, which the layer writes, 263.

**What is built now.** A requirement whose answer is a fact about the type -- what RawValue is,
whether a set's Element is itself -- is answered only where the gap says so, since generic code
constrained to `RawValue == String` (an AppStorage, Codable's defaults) reads the raw value as a
String whatever the table claims:

    RawRepresentable    RawValue the type the gap's own rawValue getter or init(rawValue:)
                        names, which are RawValue by definition -- String, the fixed-width
                        integers, Bool, Double, Float, CGFloat, each by a descriptor this OS has;
                        rawValue its zeros or "", init?(rawValue:) nil, the String it is handed
                        released
    OptionSet,          where the gap has the type's OptionSet conformance (204 of the SDK's 209
    SetAlgebra,         SetAlgebra types are option sets; the five that are not have elements of
    ExpressibleBy-      their own): Element and ArrayLiteralElement the type, and OptionSet's own
    ArrayLiteral        algebra on its bits -- init, contains, union, intersection, symmetric
                        difference and their in-place forms, insert, remove, update, an array
                        literal -- over the stand-in's bytes: none (its one value is the empty set,
                        raw value 0, which contains every member), or the single integer field
                        of its frozen layout, which is its raw value and is copied both ways
    CustomReflectable   Mirror(self, children: [:], displayStyle: nil, ancestorRepresentation:
                        .generated), the two resilient enums made by their own value witnesses

The witnesses read Self's size and value witnesses from the metadata they are handed, so one copy
of each serves every table. Their registers are swiftc's, read off its IR for a type conforming to
each protocol (insert's member result arrives in x0, not x8, beside its Bool), and the new encoders
were checked against the assembler instruction by instruction. A built table has room for 31
requirements, sized to its protocol's. And a table refused after an associated type was answered
with the type itself withdraws the conformances that answer needed (`withdraw`): main already wrote
ChatGPT two such untrue records each for `ConfidenceAttribute` and `LineHeightAttribute`
(Equatable and Hashable, made for AttributedStringKey's Value before that table was refused), and
with the larger room `RangeSet.Ranges` would have been made Comparable as its own Index.

**Checked on the phone.**

- trylayer (`tools/recordprobe`'s build, the shipped binder) on a layer of the 1,563 conformances
  the whole gap newly gets, with the gap's rawValue accessors: 1,544 records, 1,544 correct --
  RawRepresentable (the RawValue the runtime resolves; rawValue zeros, "" or a frozen option set's
  bytes, nothing written past it; init?(rawValue:)), OptionSet (init(rawValue:) and rawValue through
  its base table round-trip 0x5a bytes), SetAlgebra (from 0x05 and 0x03: union 0x07, intersection
  0x01, xor 0x06; insert, remove, update, formUnion, init() and the runtime's isEmpty),
  ExpressibleByArrayLiteral (an array of 0x01, 0x02, 0x08 is 0x0b) and the mirror's subjectType and
  displayStyle. HorizontalDirection.Set, VerticalDirection.Set, FrameResizeDirection.Set (one byte)
  and SquareAzimuth.Set (eight) are among them. One failed until MusicKit was inserted: its record
  names a MusicKit protocol, which trylayer's process had not opened.
- recordprobe's Swift probe, through generic code, `tools/recordprobe/run.py --dev`:

      optionset        7 1 6 true true 1 12 3 true      HorizontalDirection.Set, frozen Int8
      optionset-empty  0 0 0 false true nil 0 0 true    IntentModes, no storage
      rawvalue         "" true 0 40                     JointName: "" and nil, a 40-character
                                                        String released
      mirror           UIKit.UIShadowProperties 0 true true

  The first run crashed: the probe had not called HorizontalDirection.Set's initialiser, so its
  gap did not name the raw value, the layer refused the conformance as designed, and generic code
  read the zero word.
- the four apps (recordprobe and retprobe, `--dev`): every record and stub check passes (96, 24,
  206, 104 records; 877, 1,343, 549, 196 symbols), and against the accepted reports nothing is
  worse; what is better is the pack's and the C variables', which main's mklayer gives the same
  reports for. The reports are byte for byte main's, and so are the layers but ChatGPT's, which
  loses the four untrue records.
- the whole SDK: conformances 20,517 -> 22,082, null-witness-table hazards 12,882 -> 11,319, no
  answer lost; in the 17.1 ... 18.x window 1,229 -> 1,087: RawRepresentable 79 -> 12, OptionSet and
  SetAlgebra 18 -> 0, ExpressibleByArrayLiteral 26 -> 8, CustomReflectable 28 -> 5.
- `tools/oscheck.py`: the 48 names the built tables call or answer are on 15.0, 16.5 and 17.0;
  packcheck of the installed pack, untouched here, resolves on all three.

**Refused, with the reason in the log.**

- *The apps' own.* ChatGPT's `IntentModes : SetAlgebra` and Goodnotes'
  `UIView.ReservedRegion.QueryOptions : SetAlgebra` are option sets, but neither app imports the
  OptionSet conformance, rawValue or init(rawValue:), so nothing in their gaps says Element is the
  type. ChatGPT's two FormatStyle conformances import neither format(_:) nor anything naming
  FormatInput or FormatOutput; `Duration.UnitsFormatStyle` and `[A] : Generable` are types 17.0 has;
  BuilderTuple is the pack's; RangeSet.Ranges stops at IteratorProtocol.next.
- *A frozen option set an app uses.* Its raw value is a stored field the app reads directly, so the
  gap rarely has its getter, and frozen-layouts.txt says only `d:1:1`: the field's size, not
  whether it is Int8 or UInt8. Writing its type there (`t:s4Int8V`) would let the layer answer
  without the gap; that is the pack's table to change.
- *Sequence, the collections, AsyncSequence* (IteratorProtocol.next 529 SDK-wide). A stand-in
  without storage is an empty collection, which is a consistent answer, but its Element, Index and
  Iterator have to be the real types for generic code to lay out what it reads, and an app's gap
  names them no more than it names a RawValue.
- *A protocol 17.0 lacks with requirements the gap imports* (5,088, Vision's among them): what its
  associated types are, nothing says. In an app that imports none of the requirements the layer
  writes the protocol without them, and the conformance is built.

Not run: the apps launched on these layers, which is the main session's to install.

## Opaque results past View's extensions (2026-11-06)

The scoreboard's "modifier (some result)" row, functions whose demangled result is `some`, was 1,723
symbols SDK-wide and 1,354 of them `stub-report` with `indirect-result`: the caller's result buffer
left as it was, and wherever the result's descriptor was a zero word, a body naming it failing. The
four apps reach them with no availability check, their floor being iOS 18.

**Why each was refused**, read off the SDK report (`reports/sdk-27.0-on-17.0.coverage.json.gz`, main
at e579edb), `opaque-self.txt`, `opaque-protocols.txt` and `opaque-standins-left.txt`:

    1,354 members left a stub                                             what the cause was
      120  a protocol extension's, its own protocol per the table, and   its stand-in, the only
           the table had no place for Self's metadata, which              source of the place,
           abirewrite.c could not count either                           did not compile here:
                                                                          42 a protocol some
                                                                          supported OS lacks
                                                                          (TabContent 25,
                                                                          MatchedTransition...,
                                                                          ControlWidget...), 31
                                                                          compiled from a
                                                                          declaration not taken
                                                                          as the member (a
                                                                          generic count read
                                                                          short), 29 rejected by
                                                                          swiftc (`::` read as a
                                                                          dot, `Scene` ambiguous,
                                                                          visionOS's types), 10 a
                                                                          module some OS has no
                                                                          library of, 8 other
      127  a protocol extension's not in the table                        50 return their own
                                                                          protocol by the symbol
                                                                          graphs; 15 another
                                                                          protocol; 62 have no
                                                                          graph row
      526  a protocol extension's the public interfaces do not declare    SPI: neither its result
                                                                          nor its parameters said
        8  a protocol extension's whose declaration the mangling's        --
           text does not give
      161  a type's member the SDK declares                               74 a body or makeBody,
                                                                          66 a sequence, 18 a
                                                                          result builder's; 3
                                                                          others: Image.widget-
                                                                          AccentedRenderingMode,
                                                                          Text.textVariant, a
                                                                          getter
      402  a type's member the graphs do not declare                      SPI, 244 of them bodies
       10  a protocol requirement's dispatch thunk                        --

Neither fixed limit was reached: the self table names 26 protocols of the 64 opaque_protos holds,
and no member declares more than the 32 generic parameters a row may have.

**The table misread the interfaces in two ways.** An interface can qualify an extended name with
a module selector, `extension SwiftUICore::VisualEffect`, and opaquestandin's search for the owner's
own extension took dots only; every member of such an extension was read off the first declaration
of its name anywhere, so VisualEffect.blendMode(_:) got View.blendMode(_:)'s `some View`, and the
descriptors of 52 members returning their own protocol were not in the table -- DynamicProfile's
17, VectorizedChartContent's 16, StoreContent's 9, ControlWidgetTemplate's 3. The symbol graphs
say what each result conforms to, per declaration, and where opaque-protocols.txt has a row it now
decides. And labels were read off the demangled text up to the first colon, which a type spelled
`(extension in CoreText):Foundation.AttributedString.LineHeight?` has inside it.

**Every member's place is read off its own declaration** (`opaquestandin.member_locations`, run by
mkshim for every row). Each declaration with the member's labels is compiled in an extension of
its owner, as the SDK spells it -- module selectors kept, which this swiftc reads, where the old
rewrite made `SwiftUICore::Edge.SwiftUICore::Set` into `SwiftUI.Edge.SwiftUI.Set` -- against the SDK
as it is, availability checking off and nothing dropped for an OS that lacks a protocol, since the
lowering depends on the declaration and on no OS. Each compiled member is held to the symbol by its
demangled signature less module and member name; a requirement to Sendable, a closure's
`@MainActor` and `@Sendable` are left out of that comparison, being what this swiftc leaves out of a
mangling the SDK's has and moving no argument, and `@isolated(any)` is not, since it does. The
first declaration that is the symbol's gives the place, by the IR as before.

That check found ten places the shipped table had from another overload with the same labels:
the stand-in for `documentLaunchTitle(_: LocalizedStringResource)` was compiled from the
`(_: Text)` one under the first's symbol, and said Self's metadata arrives in x4 where it arrives in
x1. So were documentLaunchSubtitle, chartZAxisLabel, _alert and _confirmationDialog (two each),
photosPickerSearchText (String? read as PHPickerSearchText?) and musicPicker; five more are `-`
now, the symbol's own overload not being in the public interface (listSectionSpacing,
appEntityIdentifier, handlesExternalEvents, both task(name:...) with an @isolated(any) closure).
None of the ten is in the four apps. The other 235 places the table had agree.

    opaque-self.txt               main        this
    rows                          484         548 (546 a protocol's own, 2 a type's)
    with a place                  250         439
    left, opaque-self-left.txt    --          140: 47 a type unavailable on iOS (visionOS's or
                                                   macOS's),
                                                   45 no declaration with its labels (SPI), 12 no
                                                   overload with them is the symbol's, 26 types
                                                   that do not conform to what they return, 4 an
                                                   Objective-C class's, 3 whose `some Gesture<...>`
                                                   self is not, 1 Spatial::Rotation3D, 1 Text's
                                                   self in four registers, 1 SPI

mkshim run whole on the SDK writes a table byte for byte the one measured above.

**A type's own member answered with self.** A member of a type that is not generic, returning
`some P` of the one protocol its row names, whose `{ self }` compiles -- the type conforms to P --
is a row marked `concrete`: Image.widgetAccentedRenderingMode(_:) and Text.textVariant(_:). Of the
other 31 candidates the compiler refused 26 that return a sequence their type is not and 4 of an
Objective-C class; one is not in the interface. Its third column says where self arrives:
a type resilient to the app is passed by address in x20 (swiftself), a loadable one as its values
after the formal parameters, which a free function of the same parameters says the number of --
Image is one pointer, in x1 behind the Optional passed by address; Text is four values, and its
row says `-`. On the phone the descriptor is written as swiftc writes one for `extension Image {
func f() -> some View { self } }`: the module its parent, the opaque type's one parameter `x`, its
requirement `x: View`, the type's mangled name its underlying type, and an accessor that loads this
OS's `$s7SwiftUI5ImageVAA4ViewAAWP` from a bound slot, found among the type's exports by the
demangler's name for it. The member, 16 instructions, keeps x8 and self in a frame, calls the
type's access function for its metadata and copies with its initializeWithCopy -- from the frame
slot holding the value, or from the address. A type this OS lacks, a generic one, or a witness
table this OS does not export is refused in mklayer's log.

**A protocol this OS lacks.** opaque_proto_of took only a protocol the layer had already written
or this OS has, and the protocols are written for an app's gap only where it imports their
requirements, so MatchedTransitionSourceConfiguration (Sheets, ChatGPT) and ControlWidget-
Configuration (ChatGPT) left their descriptors zero words. It now takes the layer's own descriptor,
`proto_written`, the one the conformances of stand-ins to it name.

`coverage.json` says where a member finds what it copies (`metadata`, `value` or `address`, and a
type's `type`) and a descriptor its `params`, `protocol` and `type`; trylayer checks both kinds
with them (`docs/ondevice-layer.md`). tryopaquelayer's widgetAccentedRenderingMode case is a type's
own self now.

**On the phone.** `tools/opaqueprobe` (built at a 17.0 target, with the layer this tree's mklayer
writes from the probe's gap and the opaque tables beside this pack, as `tools/uiprobe.py` now takes
them), and the same probe through main's mklayer and the installed tables; this tree's column is
the same again with main merged and main's newest pack:

    check              main e579edb                                 this tree
    widget-accented    EmptyView 390x844 NOT as 22x68               Image 22x68 as 22x68
    glass-id           FAILED, after the stub reported itself       72x100.5 as 72x100.5
    glass-union        FAILED, the same                             72x100.5 as 72x100.5
    transition-source  FAILED: "a type this OS cannot form"         84x100.5 as 84x100.5
                       naming clipShape's zero descriptor
    configuration      FAILED: no type for clipShape's opaque       SwiftUI.EmptyMatched...
                       type over EmptyMatchedTransitionSource-      SwiftUI.EmptyMatched...,
                       Configuration                                the type called on
    control            Control Control, through stubs (Control      Control Control
                       holds nothing)

The first column is a view and the same view without the modifier, each hosted in a window, both
sizes; the configuration is the one SwiftUI hands matchedTransitionSource's closure, made from
nothing (`unsafeBitCast`), since a configuration of the probe's own would import the protocol's
requirement, which no app does, and the layer then builds no conformance of SwiftUI's empty one to
it: the first version of the probe did, and failed transition-source on exactly that.

tryopaquelayer, on a layer of its cases' descriptors: 7 of 7, widgetAccentedRenderingMode by name
`SwiftUI.Image`, its conformance the runtime's own. The four apps, each one's inputs as liftd last
built them copied aside, main's mklayer (0b679d1) with the installed tables against this tree's
(main merged) with the new table, both against main's newest pack (`coverage.py diff`, before to
after); at e579edb against the installed pack the same:

    Goodnotes   better 3: glassEffectID, glassEffectUnion, widgetAccentedRenderingMode's member
                (its descriptor opaque-donor, HelpLink.body's EmptyView, to opaque-self, Image)
    ChatGPT     better 10: ControlWidgetConfiguration.description and displayName, members and
                descriptors; MatchedTransitionSourceConfiguration.clipShape, both;
                glassEffectID, glassEffectUnion, widgetAccentedRenderingMode, lineHeight
    Sheets      better 2: MatchedTransitionSourceConfiguration.background, both
    Ice Cubes   unchanged

Against `reports/` the same, and what main has answered since; nothing worse in any. trylayer on
each layer written again without `--zero`, with the app's libraries and that pack: all correct, 9,
12, 4 and 1 opaque descriptors resolved and 14, 28, 12 and 6 members called. `oscheck.py` on
17.0, 16.5 and 15.0 finds the three names the new kind binds for those two types (`self of a
type`); the pack is not changed here, and packcheck says every binding of main's resolves on all
three. None of the apps was launched.

**The SDK's whole gap** (`tools/scoreboard.py`, now with `--tables` for a table built here):
main's summary in `reports/` (its tree 1739566, against its pack) and this tree with main merged,
against the same pack, with the new table. A run of main at e579edb against the installed pack and
this tree before the merge gave the same rows but the last, 49,304 and 49,172:

                                       main                     this tree
    modifier (some result), 1,723      stub-report 1,354        stub-report 1,222
                                       opaque-self 352          opaque-self 484
                                       hazards 1,357            hazards 1,225
    indirect-result hazards            2,883                    2,756
    opaque type descriptors            opaque-self 472          opaque-self 536 (56 zero words
                                                                and 8 donors before)
    all hazards                        42,867                   42,717, 18 of the 150 main's
                                                                04e9088, which its summary
                                                                predates

137 members became `opaque-self`, and 5 went the other way: the five whose place came from another
overload and whose own is not in the public interface -- appEntityIdentifier(_: String?), where
the table said x1 and a String? takes x0 and x1 (compiled: Self in x2), listSectionSpacing,
handlesExternalEvents and both task overloads with an @isolated(any) action. They are stubs now
because nothing says where their Self arrives; abirewrite.c does not count them either. Of the
1,222 left, 584 are protocol extension members with no row and no graph row (526 of them not in
the public interfaces), 571 members of types (bodies, sequences, builders, SPI) or requirement
thunks, 15 return another protocol by the graphs, and 52 have a row and no place: 25 no
declaration with their labels, 14 a type unavailable on iOS, 9 no overload that is the symbol's,
3 targetedToEntity, 1 Text.textVariant.

**Left as they were, and why.** `ToolbarContent.axisBehavior(_:)` and
`View.toolbarVerticalBehavior(_:)` (ChatGPT, Ice Cubes) are not in the 27.0 SDK, so nothing says
what they return or how their parameters pass; toolbarVerticalBehavior's descriptor keeps
View.frame()'s donor. MetricKit's metricReports and diagnosticReports, Speech's results: a type's
member whose `some AsyncSequence` self is not -- an empty sequence would need code in the pack.
`UIGestureRecognizerRepresentableContext.coordinator` returns an associated type, not `some`, of a
context 17.0 never makes. RealityKit's Gesture.targetedToEntity, three rows whose result is
`some Gesture<EntityTargetValue<Value>>`, which `{ self }` does not compile as, keep the
descriptor answered with Self they had; their member stays a stub. That Self's associated type is
not the one the result promises is a finding left open. AVAsynchronousKeyValueLoading.value(of:)
is main's fallback stand-in in the pack since e579edb. The table ships with the pack: the phone
answers these once mkshim's `opaque-self.txt` from this tree is installed.


## pushToStartTokenUpdates is the OS's own stream, waiting for a token (2026-11-06)

The Claude app died at launch right after "missing symbol used:
_$s11ActivityKit0A0C23pushToStartTokenUpdatesAC04PushfG0Vyx_GvgZ" -- the static
`Activity<A>.pushToStartTokenUpdates` iOS 17.2 added -- with swift_retain of 0xf in
SessionFoundation's `BufferedAsyncSequence.makeAsyncIterator()`, called from ActivityKit's
`PushTokenUpdates.makeAsyncIterator()`: the app's `for await` ran over the buffer the stub left as
it was. The type is generic and 17.0 exports no initialiser for it, so the layer could build nothing
(`default:metadata` takes no generic type), and Goodnotes has the same stub.

**How 17.0 lays it out and builds one**, read off the 17.0 cache (`ipsw swift-dump`, `ipsw dyld
disass`) and 16.5's alike:

    Activity<A>.PushTokenUpdates       let innerSequence: BufferedAsyncSequence<Data>, which is
                                       SessionFoundation's
    BufferedAsyncSequence<Element>     let publisher: AnyPublisher<Element, Never>
    BufferedAsyncSequence.Iterator     a class: a lock, the publisher, the subscription, a buffer
                                       and the continuations waiting on it

Neither property depends on A, so a PushTokenUpdates<A> is a BufferedAsyncSequence<Data> at offset 0
for every A, one reference wide. 17.0's instance getter `pushTokenUpdates` (the class's vtable entry
for its method descriptor, 0x21ff19bec in the cache) makes the publisher under the activity's lock
and ends in a tail call of `BufferedAsyncSequence<Data>(publisher:)` -- exported by
SessionFoundation on 16.5 and 17.0, a private framework -- with the publisher in x0,
`$s10Foundation4DataVN` in x1 and its own caller's result buffer in x8. 16.5's getter goes through a
local helper to the same end.

**Built** (`shim/forwards/push_to_start.S`, `push_to_start.swift`). The pack defines the static
getter: it takes a publisher that never sends and never finishes, an `Empty` of Data with
`completeImmediately: false`, erased, from a Swift helper (AnyPublisher is frozen, one
reference, so it comes back in x0, owned), and tail-calls SessionFoundation's initialiser the way
17.0's own getter does, into the caller's x8. Assembly, because the result is a type Swift cannot
name without A, and a generic Swift function would take A's metadata in a register this getter's
caller does not set; x20, the metatype, is not read. The initialiser is a flat lookup made weak
(`OSLIFT_UNDEFINED`, `OSLIFT_MAY_BE_ABSENT`), so the pack loads where SessionFoundation is not, and
where the import is null -- 15.x has no ActivityKit, so PushTokenUpdates is a stand-in of the
layer's with no storage -- the publisher is released and nothing is written. Iterating is then
ActivityKit's and SessionFoundation's own code, subscribed to a publisher with nothing to give: the
stream never yields, as it never would on an OS without push-to-start, and does not end, as the real
one does not.

**On the phone** (`tools/retprobe/run.py`, new check `push-to-start-updates`: two detached tasks
`for await` over `Activity<ProbeAttributes>.pushToStartTokenUpdates`, and two seconds' wait):

    this tree's layer and pack           PushTokenUpdates silent for 2 s   both tasks started, no
                                                                           token, no end, no fault
    this tree's layer, installed pack    the stub's "missing symbol used" line, then SIGBUS (exit
                                         138): the Claude app's crash, in a probe

trylayer on the probe's layer: 72 of 72; every earlier check prints what it did. The installed
layer's column read exit 255 throughout this run: that layer, written by the installed mklayer, is
killed at exec (SIGKILL) even run alone, which no layer of this tree's is; it is the comparison
column, and was not looked into further.

The five apps' cached inputs through this tree's mklayer with this pack (837,648 bytes) --
`retprobe --apps`, which now takes the Claude app too: pushToStartTokenUpdates goes from
`stub-report` (result-unknown) to `pack` in Goodnotes and the Claude app, nothing worse and no new
hazard in any of the five; trylayer 883 of 883, 1,363, 563, 196 and the Claude app's 1,195 of
1,195 -- and run again with main at de6dcc9 merged, its tables (`--tables build/oslift`) and this
pack rebuilt from it: the same two answers, nothing worse, trylayer 880, 1,356, 563, 195 and 1,191,
all of them, the probe's 72 of 72 and `push-to-start-updates` silent again. packcheck: every binding
resolves on 17.0, 16.5 and 15.0; the SessionFoundation initialiser is a weak flat-namespace import.

The merge left trylayer.c not compiling: main's checks added a `witnesses_of` giving the words, and
this branch had one of the same name giving a struct; the struct's is `built_witnesses` now.

Not run: the Claude app itself on this pack, which is the main session's to install and launch; 16.x
and 15.x devices. The 16.5 layout and initialiser are read off its cache, not run; 16.1 to 16.4 are
not read at all.

## The async sequence operators' next(isolation:), their Failure, and RangeSet whole (2026-11-06)

**Eight typed-throws forwards that swiftc had refused.** For an iOS 18 floor, `for await x in
seq.map { ... }` calls `AsyncMapSequence.Iterator.next(isolation:)`, `async throws(Base.Failure)`;
filter, prefix, flatMap, dropFirst, drop(while:), compactMap and prefix(while:) the same. All eight
were aborting async stubs SDK-wide, and the phone's oslift.log has a Goodnotes process stopping on
the AsyncMapSequence one. concurrency_isolation.swift said every spelling of the forward crashed
swiftc 6.4 in SILGen. The compiler's own warning on the one-line forward says why: "forced cast of
'Base.Failure' to same type has no effect". `next()` is `rethrows`, and SE-0421 types a rethrows
through an AsyncIteratorProtocol conformance as that conformance's Failure, so the catch is handed
`Base.Failure`, which SILGen then has to unwrap from the `any Error` the call really throws -- the
`createInitExistentialRef` it asserts in. An app hits it too: the probe's
`WideFailing().prefix(while:)` under `try!` crashes swiftc the same way, and `do throws(WideError)`
does not help. Delegating to the pack's own AsyncIteratorProtocol default compiles as well, but
then the cast is the default's, to the Failure it asks the iterator's 17.0 conformance for, a
witness table instantiated per call to get there (read off its code, not run). What is here: each
forward declares
this OS's `next()` by its symbol, as plain `throws` (all eight are on 15.0, 16.5 and 17.0), catches
`any Error` and casts it `as! Base.Failure`, which is a `swift_dynamicCast` straight into the
caller's error buffer.

**Base.Failure on this OS.** That type is the shim's answer, through self_interpose.c for the
pack's own calls. For the app's sequence it reads the app's conformance; for a sequence of this
OS's, whose conformance predates Failure, it said `any Error`. So `WideFailing().map { }.filter { }`
-- an operator over an operator over the app's typed sequence -- wrote an `any Error` box into the
24-byte WideError the caller had allotted, and the probe died after the shim's "missing associated
type answered with any Error (default)". assoc_recover.c now answers, for those types alone, what
iOS 18's `@_implements(..., Failure)` typealiases say: Base.Failure for the eight operators and
their iterators (the Base's own answer, so any depth of nesting), Never for AsyncStream and
TaskGroup, the Failure parameter for AsyncThrowingStream and ThrowingTaskGroup. Everything else is
as before.

**withDiscardingTaskGroup(returning:isolation:body:)**, which the Claude app aborted on, is
forwarded as the throwing one is (98eb40d, merged as e579edb; the entry above).

**Checked** (`tools/fwdprobe/run.py --pack`, which now works in a directory of its own -- it used to
remove /var/jb/var/mobile/fwd, which other probes share -- and takes a pack built here). The same
probe built for macOS 27 and run on the Mac gives iOS 18's own lines; the phone's, through this
pack, are the same, character for character, in both the `pack` and the `both` layer:

    asyncmap        values 10 20 30 40 then nil | typed 10 20 threw WideError WideError(code: 5,
                    note: "a note long enough to be stored out of line") | untyped 10 20 threw
                    Error ProbeError(code: 9) | cancelled 10 then nil; main true
    asyncfilter     values 2 4 then nil | typed 2 threw WideError ... | cancelled  then nil
    asyncprefix     values 1 2 3 then nil | ...      asyncflatmap  values 1 100 2 200 3 300 ...
    asyncdropfirst, asyncdropwhile, asynccompactmap, asyncprefixwhile: likewise
    asyncnested     filter(map) 10 20 threw WideError ... | map(dropFirst(prefix)) <1> <2> threw
                    WideError ... | flatMap(map) 1 100 2 200 threw WideError ...
    discardinggroup a result longer than fifteen bytes 42 children 6 body-on-main true; main true
    throwingdiscardinggroup  no child threw children 3 body-on-main true, then threw
                    ProbeError(code: 11) cancelled 1; main true

Each operator runs over a stream of 1...4 to its end and once past it (termination stays
terminated), the app's own sequence failing with a 24-byte typed error (which arrives as that type),
a throwing stream failing with `any Error`, and a stream nothing finishes whose task is cancelled
after its first element (cancellation ends the iteration with nil). With the installed pack the
families do not run: their symbols are `stub-abort`, and forced, the call stops at "missing symbol
used: _$ss16AsyncMapSequenceV8IteratorV4next9isolation...". Every other family prints what it did,
and every generated forwarder still matches the pack.

**RangeSet, RangeSet.Ranges and DiscontiguousSlice whole.** range_set.swift held what Goodnotes
needs. ChatGPT builds `RangeSet()`, inserts through the inlined `insert(contentsOf:)` -- `_ranges`'
modify accessor, then `Ranges._insert(contentsOf:)` -- iterates `ranges` as a Collection and
intersects two sets; its layer had a null metadata accessor and null Sequence and Collection
tables there. The file now has the three types with the standard library's storage (a set's ranges
sorted, non-empty and neither overlapping nor touching, in a ContiguousArray inside Ranges; a slice
its base and its ranges), every member the 27.0 SDK's standard library exports for them, and the
Collection, MutableCollection and RangeReplaceableCollection members that take a RangeSet; the
inlinable ones' bodies are the interface's own, and the file keeps the Swift project's Apache-2.0
header. None of the types is @frozen, so the app reaches their storage only through these members.
Each of the 148 symbols is published under the standard library's name as well, paired with ours by
what the two demangle to: @_originallyDefinedIn, which gave subviews.swift SwiftUI's names, mangles
module "Swift" as `5Swift`, not the `s` the standard library's own symbols use. Not here: the
witness tables (swiftc emits none for a conformance to a resilient protocol; the apps import the
descriptors) and the RangeSet extensions Foundation and SwiftUI add, which are those frameworks'
code. A RangeSet's type names itself OsliftRangeSet.

`tools/rangesetprobe` (run by uiprobe.py, which takes `optimize` and `expected` for it) is built -O,
so the SDK's inlinable members are inlined as an app's are, and calls their own entry points and
the @usableFromInline ones by symbol; macOS 27's lines are its expected lines. On the phone with
this pack, all 73 of its gap symbols are `pack` and all ten checks print the expected line; with
main's pack of 5 November, 9 of 73 are, 37 are hazards, and every check dies on a stub ("missing
symbol used: _$ss8RangeSetVAByxGycfC").

Measuring macOS 27 turned up what its own implementation does not do, which the backport does
correctly instead of copying, and which the probe's `beyond` check covers against answers worked
out another way:

- `DiscontiguousSlice.distance(from:to:)` traps ("Index out of bounds") when the end is endIndex
  or the start is in any subrange but the first, and ("Range requires lowerBound <= upperBound")
  when the end is before the start -- so `Array(slice.reversed())` traps there. Here all 49 pairs
  of a slice's seven positions agree with walking.
- `Ranges._gaps(boundedBy:)` traps on a range that starts before the bounds (its callers never
  pass one), and for empty bounds and no ranges answers the empty range itself:
  `[Int]().removingSubranges(RangeSet())` is a slice whose isEmpty is false.
- `Ranges._insert(contentsOf:)` stores an empty range and says true; its callers never pass one.
  It says false for a range already covered, which the backport does too.

**The apps**, each layer written again by this tree's mklayer (main at 10622de merged) from liftd's
inputs, with this pack and with the pack the main checkout built from main at 19:50 on 6 November,
on the same inputs (`tools/retprobe/run.py --apps --pack --dev`, options main gave it meanwhile).
Against the accepted reports nothing is worse for any of the five; against main's pack the only
differences are these. Hazards / `pack` outcomes:

    app          accepted   main's pack   this pack
    Goodnotes     52 / 136     51 / 137     49 / 139   AsyncMapSequence.Iterator.next(isolation:)
                                                       and its Tu
    ChatGPT       63 / 147     63 / 147     57 / 156   RangeSet(), ranges, intersection, `_ranges`'
                                                       modify, Ranges._insert, RangeSet's and
                                                       Ranges' Sequence and Collection
                                                       conformances, the metadata accessor,
                                                       Ranges' descriptor
    Ice Cubes     33 /  53     33 /  53     33 /  53   unchanged
    Sheets         3 /  45      3 /  45      3 /  45   unchanged
    Claude        61 / 118     61 / 118     61 / 118   unchanged (accepted as 86bf9d6 has it)

trylayer checks every layer whole (879, 1350, 563, 195 and 1191 records, all correct). One earlier
run lost ChatGPT halfway: liftd rebuilt its layer under a new key while the run read the old one's
inputs; run again, it went through. On the same merge fwdprobe's 24 lines for these families in the
`pack` and `both` layers are macOS 27's, every generated forwarder still matches the pack, and
rangesetprobe's ten checks pass.

packcheck: every binding of this pack resolves on 15.0, 16.5 and 17.0; oscheck finds every name on
16.5 and 17.0 (15.0 lacks only Charts, as before). The pack is 961,888 bytes, 124,240 more than
main's: range_set.swift's object went from 44 KB to 144 KB, generic code built for library
evolution. None of the apps was launched.

## Missing functions that throw, and EntityProperty's indexing keys (2026-11-06)

A function the SDK declares `throws` got the same stub as any other: it reported itself and
returned, x21 untouched, so the caller read "no error" and went on to read a result nobody wrote --
x0 as an object, x8's buffer as a struct -- and an async one aborted. On the whole gap 938
synchronous ones were `result-unknown` or `indirect-result` and 698 async entries `stub-abort`, with
865 async function pointers beside them; an app with an 18.6 floor reaches 313 of the 2,501. Every
one has an answer that is a value of its declared type whatever its result: an error, which the
app's own `catch` is written for.

**The convention, measured** (swiftc -emit-ir and -S, the 27.0 SDK, `-target arm64-apple-ios17.0`,
external functions declared with `@_silgen_name` so the caller's side is swiftc's own):

    sync      `mov x21, #0; bl f; cbz x21, ok`, then swift_getErrorValue on x21 and, done with it,
              swift_errorRelease: the error comes back owned in x21, and nothing else -- x0, the
              buffer in x8 -- is read when it is set. swiftc's own throwing function makes the box
              with swift_allocError, initialises its value, and returns it in x21
    async     the caller stores its context and a resume function in the callee's context and
              branches to the entry with x22 that context; the resume function is entered with x22
              still the callee's context, x0 the result and x20 the error, which it tests first
              (`str x20, [ctx, #120]; cbz x20`). The Tu record is any stub's: entry and size
    typed     `throws(E)` with a one-word E: the caller still tests x21, but reads the error's value
              out of x0, x21 being only a flag; `throws(any Error)` is plain throws, `throws(Never)`
              takes no x21 at all. What is thrown would have to be laid out as E: refused, and
              17.0's demangler cannot read the mangling (`YK`) anyway -- all 506 typed ones in the
              gap print empty on the phone
    rethrows  a call whose closure does not throw (`apply [nothrow]`): `mov x21, #0; bl f` and
              nothing after, so an error thrown there is never seen. The mangling is the same as
              throws', so a function with a throwing function among its parameters is left alone

**The error.** It has to be one 15.0, 16.5 and 17.0 can all make from names, since the layer binds
by name and the pack is optional. CancellationError: its metadata accessor `$sScEMa` and conformance
`$sScEs5ErrorsMc` in libswift_Concurrency, swift_getWitnessTable and swift_allocError in
libswiftCore, and its initialiser `$sS2cEycfC`, on all three by the baselines (`tools/oscheck.py`, a
new group). Its witness table is exported by none of them, so the table is asked for as swiftc's
lazy accessor asks. NSError would need Foundation's overlay and an Objective-C call, CocoaError the
same; Never's table is exported, but Never has no value. CancellationError is also the error that
says least -- the operation did not happen -- and a catch written to let a cancellation pass does.

**The kind** (`shim/ondevice/mklayer_throw.c`, a plan step after the opaque donors). A code stub
nothing before gave a typed value, whose function the phone's demangler reads as throwing: `) throws
->` or `) async throws ->` before the function's own arrow, not an accessor returning a throwing
closure, not typed, no `throws` among its parameters, and async exactly when its Tu record is in
the gap. Each is the plain three instructions to one of two shared tails of 46: keep x19 and the
name in a frame, take the five slots and fall back on the plain tail -- or the aborting one, for an
async entry -- if any is empty; report the name through oslift_missing as the plain tail does;
metadata, table, box, initialiser into the box's value; the box in x21 and return, or in x20 and
branch to the resume function in the context's second word; x0 zero either way. An orphaned Tu
record of such a function -- an async dispatch thunk the app reaches only through its record, as
the Claude app's AlarmKit and WidgetKit thunks, or an async class initialiser's `fc` -- has its
abort stub branch to the async tail. Outcome `default:error`; a record leading to one says
`"throws"` and loses its `async` hazard. The tails were read back with otool against the plan before
anything ran.

**trylayer** calls a throwing stub as swiftc does -- x21 zero, x0-x8 junk, x20 a marker, an async
context to resume (`trylayer_call` now passes and returns x21). Unarmed it is the stub it would have
been: its name back, x21 still zero; an async one traps. Armed, it reports its name through
oslift_missing and throws: swift_getErrorValue reads the box as CancellationError's metadata with
the table swift_getWitnessTable makes, and it is released with swift_errorRelease; x20 kept, x0
zero; an async one resumes its context with the box in x20. A record that says `"throws"` leads to
its entry, or as an orphan, called through, throws with its own name.

**On the phone**, `tools/throwprobe/run.py` (new): a Swift probe built at a 17.0 target calls API
17.0 lacks in a do/catch, its gap through osliftgap and its layer through this tree's mklayer with
liftd's arguments, beside the same gap through the installed mklayer:

    check            this tree                                installed
    sync-register    caught CancellationError true described  returned ObjectIdentifier(0x0)
    sync-indirect    caught CancellationError true described  exit 139 (SIGSEGV)
    try-optional     nil                                      exit 139
    async-register   caught CancellationError true described  exit 134 (SIGABRT, the async stub)
    async-indirect   caught CancellationError true described  exit 134
    orphan           caught CancellationError true described  exit 134

-- AudioFileGroupResource.load(named:from:in:), a class of 17.0's in x0;
PhotogrammetrySample(contentsOf:), a struct through x8 nothing builds, in a do/catch and with try?;
Transferable's exported(as:) on a String, Data in registers, and init(importing:contentType:), Self
through x0; WidgetCenter.currentConfigurations(), whose gap holds only the dispatch thunk's Tu.
"caught CancellationError true described" is `type(of: error)`, `error is CancellationError` and
the NSError bridge's localizedDescription. trylayer on the probe's layer: 10 of 10, 7 of them
throws. A first version called Activity.request(attributes:content:pushType:style:) and died
(SIGBUS) before reaching the stub, under both layers: making `ActivityStyle.standard` loads the
case's WC word (a zero word) and calls destructiveInjectEnumTag at offset 0x68 of the stand-in's
value witnesses, which are the empty tuple's and have no enum witnesses. That is a stand-in enum's
hazard the report does not count; the five apps import 133 zero-data WC words between them (not all
of them stand-ins' cases). Left for the main session.

**The five apps**, each one's inputs as liftd last built them through this tree's mklayer
(`tools/retprobe/run.py --apps --dev`), against the accepted reports (main at 10622de):

    app          hazards     from this kind
    ChatGPT      63 -> 59    Speech's SpeechAnalyzer.analyzeSequence(from:) and AssetInventory.
                             assetInstallationRequest(supporting:), entry and record each
    Ice Cubes    33 -> 30    FoundationModels' GeneratedContent.value(_:forProperty:) twice (one
                             through x8), TranslationSession.translations(from:)'s orphaned record
    Claude       68 -> 56    5: WebAuthenticationSession.authenticate(using:...), entry and record,
                             AlarmManager.requestAuthorization() and schedule(id:configuration:) and
                             WidgetCenter.currentConfigurations(), orphaned records; the other 7 are
                             main's since its report was accepted
    Goodnotes    52 -> 51    none (its two throwing hazards are typed throws); the one is the pack's
    Sheets        3 -> 3     none

nothing worse and no new hazard in any; trylayer on each layer written again without --zero: 880,
1,356 (4 throws), 562 (3), 195 and 1,194 (5) of as many. The pack was reinstalled by the main
session at 20:04 during this work; against it the same, the new pack answering six more of
ChatGPT's (RangeSet) and two more of Goodnotes' (AsyncMapSequence.Iterator.next) besides.

**The whole SDK** (`tools/scoreboard.py --dev`). Against main's report (3bcf2bb's tree, the same
installed pack, run before 20:04):

                              main      this tree
    hazards                   41,154    38,652
      result-unknown          24,757    23,947
      indirect-result          2,756     2,627
      async                    2,167       604
    default:error                  0     1,636   938 sync, 698 async entries; 865 records lose
                                                 their hazard
    stub-abort                   993       295
    reached by an 18.6 floor   3,890     3,576   313 of them this kind's: 51 + 8 sync, 117 entries,
                                                 137 records

`coverage.py diff`: nothing worse, no new hazard, 1,637 better (one the pack's). The step takes
0.09 s of the 11.6. What the phone's demangler still reads as throwing and is left: 220 sync
functions, 43 async entries and 44 records with a throwing function among their parameters -- of
the 47 the symbol graphs document, 36 declare `rethrows` and 11 `throws`, the other 260 are not in
the public interfaces; 5 getters whose value is a throwing closure; one async function whose record
is not in the gap. The 506 typed ones read as nothing. The SDK's interfaces declare 12 functions
`rethrows` by a conformance, with no throwing parameter to see (AsyncSequence's contains, min, max
and iterators' next), all of them older than 15.0 and so never in the gap.

Found on the way and left: a class's non-allocating initialiser (`...fc`) is answered with a zero
word -- `fc` is in neither of stub_classify's suffix lists, so it falls to data -- 6,099 of them
SDK-wide, three in ChatGPT's gap (ManagedAppConfigurationProvider, ASCredentialUpdater,
ASCredentialDataManager), none counted as a hazard. A call to one branches into __DATA. The 167
async ones' records are this kind's orphans now; the entries are the stub classifier's to fix.

**EntityProperty's indexing keys.** The main session's recount of the reachable AppIntents rows
asked for widening the drop forwarder before building values from generic arguments. From main's
report with tools/introduced.py (on 17.0, an 18.6 floor), the 471 AppIntents initialisers reached,
against 17.0's exports of the same context, read by the Mac's demangler:

    103  a 17.0 initialiser with one parameter fewer: indexingKey: PartialKeyPath<CSSearchable-
         ItemAttributeSet> 37, customIndexingKey: CSCustomAttributeKey 37, default: A.UnwrappedType?
         28, systemImageName: String 1
    196  a 17.0 initialiser with one parameter more: the title: LocalizedStringResource 17.0
         requires and iOS 18 made optional (IntentParameter 159, EntityProperty 37)
    121  other differences of labels (a title missing and a parameter added, mostly)
     49  no 17.0 initialiser in the extension's context (EntityProperty where ValueType: FileEntity)
      2  other

None of the five apps has one as a hazard (their four IntentParameter initialisers are `alias`, two
`pack`). The two Spotlight keys are what the forwarder can take: equivalents.txt names them in two
reviewed rows -- 17.0 indexes no entity (IndexedEntity is iOS 18's), so the key has nothing to fill
-- and mklayer_drop.c now counts the registers before them: a type the app's imports say it reaches
through its accessor and not its metadata is passed by address, as LocalizedStringResource is, and a
class reference is one register. An initialiser owns its arguments, so the dropped key is kept in the
forwarder's frame and released with swift_unknownObjectRelease once 17.0's EntityProperty(title:)
has returned, x0-x3 and d0-d3 kept around the release. The 28 `default: A.UnwrappedType?` are left:
a generic Optional the initialiser owns can only be destroyed through metadata nothing hands the
forwarder. The 196 would need a title made and put in front of the arguments -- a forwarder that
inserts rather than drops -- left as the next step.

`tools/dropprobe/run.py` (new, tools/throwprobe/run.py's steps with its own probe and the tree's
equivalents.txt through `--tables`):

    check                 this tree                                  installed
    indexing-key          EntityProperty<String> oslift              exit 255 (the stub's null)
    custom-indexing-key   EntityProperty<String> oslift released     exit 255

-- `EntityProperty<String>(title: "Name", indexingKey: \.displayName)`, its value set and read back;
the same with a `CSCustomAttributeKey` made in an autorelease pool, whose weak reference is nil once
the caller has let go: the forwarder gave the key back. trylayer: 2 of 2, defined (it checks no
forwarder's moves). Scoreboard, against this tree before the step and the same new pack: hazards
38,578 -> 38,503, drop-parameter 30 -> 104, all 74 reached by an 18.6 floor, and drop-optional 1 ->
2 -- WeatherKit's Forecast.init(_:metadata:marineLocation:) without its Coordinate?, a stand-in's
Optional, now that WeatherMetadata before it counts as an address; nothing worse. The five apps:
unchanged by it. Reached by an 18.6 floor, all of this work and main's new pack: 3,890 -> 3,428.

`tools/oscheck.py` on 17.0, 16.5 and 15.0: the throwing stubs' five names present on all three
(Charts' five absent on 15.0, as on main); packcheck of the pack these ran against resolves on all
three; relaxcheck finds every site as read on all three. swift_unknownObjectRelease, the drop
forwarder's new bind, is libswiftCore's on all three. Not run: any app launched on these layers,
which is the main session's to install.

Run again with main at e404531 merged: the five apps against the reports it accepted, Goodnotes 49
-> 49, ChatGPT 57 -> 53, Ice Cubes 33 -> 30, Sheets 3 -> 3 and the Claude app 61 -> 56, every hazard
that went this kind's, nothing worse; trylayer 879, 1,350, 562, 195 and 1,194 of as many; both
probes every line as above. The scoreboard (`reports/`, tree 5c8b46e, the installed pack and this
tree's equivalents.txt): 38,503 hazards, default:error 1,636, drop-parameter 104. Against the SDK
report main has, which predates its RangeSet pack, `coverage.py diff` says 1,815 better and two
worse -- RangeSet.Ranges' Equatable and CustomStringConvertible witness table patterns, conformance
to zero-data ("no neutral witness table"), now that the pack defines the type and its conformance
descriptors and not those two patterns. They went between two runs of this tree with no change of
it but the pack's install; the main session's to look at.

## Results by their layout, modify coroutines, and 17.0's own values (2026-11-07)

Of the hazards an app with an 18.6 floor reaches on 17.0 (`tools/introduced.py`, main's SDK report
at 88f2c75), 2,204 were `result-unknown`, 93 `async` and 236 `indirect-result`. Read with the Mac's
demangler the results behind them were led by types whose value is plain and well defined but which
no rule read: SIMD vectors, C aggregates and their Optionals (CMTimeRange? 27, CGRect? 10, CMTime
10, Spatial's 30), Data 32, ProposedViewSize 8, Duration? 10, Optional closures, tuples of scalars,
operators whose names hold a `<`, and 107 modify coroutines -- with 13,935 more `vM` beside them
that were zero words, which main has since made code (0809795).

**The conventions, measured** (swiftc -emit-ir and -S, the 27.0 SDK, `-target arm64-apple-ios17.0`,
a function returning each type's zero and its Optional's nil):

    SIMD<n><scalar>     vectors in v0-v3 up to 64 bytes (SIMD3<Float> <4 x float> in v0,
                        SIMD3<Double> two, SIMD8<Double> four), through x8 past that
                        (SIMD32<Float>, SIMD16<Double>); SIMD2<Float16> in h0 and h1,
                        SIMD4<UInt8> in w0
    C aggregates        by clang's lowering of the declaration: CMTime x0-x2, CGRect and
                        SphericalCoordinates3D d0-d3, audit_token_t x0-x3, simd_float3x4 v0-v2,
                        simd_float4x4 v0-v3; through x8 CMTimeRange, CGAffineTransform, MTLRegion,
                        simd_float3x3 (three vectors, yet), simd_float4x3, SPRect3D, SPScaledPose3D
    an Optional         its payload as integers whatever it holds: with no spare values, the
                        payload's zero bytes and a tag of 1 right after them, in x0-x3 where that
                        is under 32 bytes -- SIMD2<Float>? x0 = 0, w1 = 1; CGPoint? and Duration?
                        w2 = 1; CMTime? x3 = 1; (Float, Float, Float)? x1 = 1 << 32;
                        ProposedViewSize? w3 = 0x100 -- and through x8 from 32: CGRect? 32 zero
                        bytes and a 1, CMTimeRange? 48. With spare values, one of them:
                        (Int, Bool)? w1 = 2, Bool's
    references          Color?, Gradient?, CGColor?, OpaquePointer?, Unmanaged<C>? x0 = 0; an
                        Optional closure x0 = x1 = 0; Any? 32 zero bytes through x8, (any
                        ShapeStyle)? 40
    plain values        ProposedViewSize {i64, i8, i64, i8}, Duration {i64, i64}, Range<Int>
                        {i64, i64}, ClosedRange<Float> s0 s1, Angle d0; Data() x0 = 0,
                        x1 = 0xc000000000000000
    modify              the caller hands a buffer of 32 bytes in x0 (self in x20, a requirement's
                        Self and table after) and gets a continuation in x0 and the value's address
                        in x1, uses it, and calls the continuation with the buffer and w1 = 0, or 1
                        when its access unwinds
    read (vr, ir)       the value itself after the continuation: {ptr, i64} for an Int, {ptr, i64,
                        ptr} for a String
    static storage      a client of a library-evolution module reads `static let x` through its
                        getter (vgZ), a frozen type's too: nothing references the storage (vpZ)

Every hand-encoded instruction below was assembled by clang and compared: 46 words, the same.

**What a stub gives now** (`mklayer_stubs.c`; `enum ret`, `enum release` in `mklayer.h`):

- *A result's layout from its text* (`layout_of`, `layout_class`): the standard library's scalars,
  SIMD vectors, pointers, Range and ClosedRange of a scalar, tuples of these with their labels
  dropped, Duration, SwiftUI's Angle and ProposedViewSize, an Optional closure, and the table of C
  aggregates above, each with the way it was measured to come back. A value is lowered to its
  scalars, integers merged where they share eight bytes as clang's swiftcall rule merges them; four
  registers or fewer is `RET_ZERO_SCALARS` (x0-x3 and v0-v3 zero whole), more is
  `RET_ZERO_BYTES` through x8. An Optional of one with no spare values is nil by the rule above:
  `RET_WORDS` under 24 bytes, the new `RET_REGS` (x0-x3, the stub handing four words to a tail that
  keeps them across the reporter and zeroes v0-v3) under 32, `RET_ZERO_BYTES` with its tag from 32.
  A pointer's or a closure's Optional is zero. A non-optional pointer or closure has no value and
  stays a hazard.
- *Data()*: `RET_WORDS` 0, 0xc000000000000000 -- `default:empty`, the one new outcome word for a
  value of this kind.
- *Operators* no longer read as brackets (`operator_name`): the '.' before an operator's name is
  the first after which the context's brackets are closed, so `ValueState< where A:
  Swift.Equatable>.== infix(...) -> Swift.Bool` is a Bool again and `MLTensor..< infix` the operator
  `.<`. A struct's deinit (`fD`, whose text is a class's deinit's) returns nothing.
- *A type of 17.0's the app lays out* (`laid_out_ret`, in the built step): a non-generic struct or
  enum whose metadata (`N`) the app imports and whose accessor it does not, or a C type the
  runtime finds by its mangled name -- as a struct, a typedef, a class or a protocol -- with the
  libraries `--libs` names loaded. Its value witnesses, called in mklayer's process, say: nil of an
  Optional of a type with spare values is what its storeEnumTagSinglePayload writes into a zeroed
  word -- Edge? w0 = 4, an enum's case count; Color?, CGColor?, (any MTLTexture)? x0 = 0 -- one word
  of at most eight bytes; of one without, the rule above; and plain data of at most eight bytes
  whose zero is not a spare value is zero (Visibility's first case, MTLPixelFormat 0). Not an enum
  with payloads, whose zero bytes are its first payload case's.
- *A resilient type's own init()* (`init_ret`, `default:init`): a struct the app reaches through
  its accessor that the helper builds nothing for -- a field is a reference -- whose `init()` this
  OS exports, found as the accessor's stem and each substitution letter in turn until the
  demangler reads "T.init() -> T". The stub keeps x8 across the reporter in a frame and tail-calls
  the init through a bind slot, which writes T() into the caller's buffer: AttributedString(),
  IndexSet(), PKDrawing(), os.Logger(), OSSignposter(). An async entry is left.
- *Async built results*: an async entry's result the helper builds is built into the buffer it is
  handed in x0 (a class's instance comes back in x0), and the stub resumes its caller through x22's
  second word with x20 zero; without the pack it is the async tail of `RET_ZERO`, which resumes.
- *Modify coroutines* (`RET_MODIFY`, `is_modify`, `modify_plan`): `vM`, `iM`, `vMZ`, `iMZ`, `vMTj`,
  `iMTj`, where a getter of the property's type has a value the stubs give and it fits the 32-byte
  buffer: the value's memory image as four words, the first an empty collection's singleton loaded
  from its slot. The stub keeps the buffer in x13, the words in x9-x12, its name in x0, and ends on
  the tail of its continuation's kind, which reports, writes the words, and returns the
  continuation and the buffer. The continuation releases what the caller left there:
  `swift_bridgeObjectRelease` of the first word for a collection, of the second for a String,
  String?, Character? or an Optional closure's context, `swift_unknownObjectRelease` of the first
  for an Optional class, nothing for plain data -- through two bind slots, a plain `ret` without
  them. A laid-out type of plain data gets one too. Refused: a resilient value, whose size the
  caller takes from its metadata; Data and Data?, whose storage is not one word; anything over 32
  bytes (audit_token_t?, 33); a closure; a generic. The 35 modify accessors main answers with a
  getter's value -- 19 closures as `default:zero`, 8 `default:metadata` writing through whatever x8
  held, 6 `default:defaultValue`, 2 stand-ins -- are stubs with a hazard here: a coroutine's caller
  calls x0 as the continuation. Main's subscript `read` and addressor stubs whose text names a
  type with a value are stubs with a hazard too: they yield a value or return a pointer, not that
  type.

**Refused, and why.**

- *A value from a static member* (`Color.clear`, `UTType.item`, `URL`'s none): none of the result
  types behind the reached hazards has a `.zero` or `.default` the stubs could take whose meaning is
  "nothing" -- a getter answering `.clear` for a colour or `.item` for a content type claims
  something about the API it does not know. The types' own `init()` is taken instead, where this OS
  exports one.
- *Measurement<UnitType>* (19 of Goodnotes' hazards, MetricKit's): its unit is an object, and the
  only candidate, `UnitType.baseUnit()`, is an Objective-C message at call time the layer has no
  means for without a pack helper. *Mirror* (41 reached): a custom mirror needs self and Self's
  metadata, and the getters are on stand-ins.
- *A generic `A?`* (45 reached): A's metadata arrives only where the signature hands it over -- an
  `A.Type` first parameter in x0, six of them -- and was left for a rule that reads it.
- *Optionals of stand-ins in the scoreboard* (Vision.RequestDescriptor? 41, ModelExecutionPriority?
  32, ...): the scoreboard's gap holds every type's `N` as well as its `Ma`, so
  `app_compiled_frozen` takes every stand-in for frozen and its Optional stays unknown. An app
  that imports only the accessor gets the tag byte; the scoreboard cannot say which an app does.
- *Static stored properties* (`vpZ`, 54 reached): measured above, no client references them;
  `introduced.py` counts them reached and nothing does. Left as they are.
- *A closure as a value*: a closure that does nothing would be a `ret` and a null context, but
  whether arm64e code in the OS calls a function pointer the layer did not sign was not measured;
  only an Optional closure's nil is given.
- *Read coroutines*: they yield the value itself after the continuation, in registers by its
  lowering -- the next shape to write, with this unit's layouts.
- *An imported C type no loaded image has a descriptor of* (NSCalculationError, NSTextAlignment in
  mklayer's process): the runtime cannot find it by name, and its size is in no table here.

**trylayer** passes and returns v0-v3 whole now (`struct call`'s `q`), so a zero the report says is
in registers is checked over all 128 bits. It checks `regs` as x0-x3 and the vectors zero;
`modify` with a buffer of 0xaa in x0 -- x1 the buffer back holding the report's words, an empty
collection's singleton once the slots are filled, nothing past 32 bytes, x0 a continuation inside
the layer, which returns when called with the buffer and, armed, hands a spy put in its release
slot the word the report names; `default:init` -- a plain stub until its slot holds the init, then
a value of the type through x8 and nothing past its size, destroyed with the type's own witness;
and a built result of an async entry, through x0, resumed. It compiles again: `witnesses_of` was
defined twice after a merge.

**On the phone.** `tools/retprobe/run.py --probe`, new checks beside the old, each in a process of
its own against this tree's layer and the installed package's (main's, with stubs that throw):

    check                 this tree         installed               what it calls
    simd                  0.0 0.0 0.0 true  -nan -nan 9.9e-32 false SpinAction.localAxis
    c-optional-x8         nil               nil                     VisionObservation.timeRange
    optional-registers    nil               (0.0, 3.08e-313)        ScrollPosition.point
    laid-out-optional     nil               top                     ScrollPosition.edge
    laid-out-enum         automatic true    automatic true          labelsVisibility
    c-enum                0 true            0 true                  Descriptor.pixelFormat
    proposed-size         0.0 0.0 true      0.0 3.65e-319 false     proposedSize(for:context:)
    duration-nil          nil               990353297022.5 seconds  input(after:)
    c-reference-optional  nil nil           nil nil                 TextComponent.backgroundColor,
                                                                    tryReplace(using:)
    init                  true ok           exit 255                SpeechTranscriber.Result.text
    async-empty-data      0 true true       threw CancellationError IntentFile.data(contentType:)
    async-built           nil               exit 255                supportedLocale(equivalentTo:)
    modify-bool           false toggled     exit 255                EnvironmentValues.appearsActive
    modify-laid-out       automatic         exit 255                labelsVisibility
    modify-string         "" released       exit 255                StringSearchCriteria.term
    modify-array          [] released       exit 255                RecognizeTextRequest.customWords

-- each result used as an app uses it: the vector compared with .zero, the Optionals tested, the
size compared with .zero, the AttributedString compared with 17.0's own and appended to, the Data
appended to, the property read through an inout access and then mutated. `released`: the heap in
use (malloc_zone_statistics) grew by less than 4 MB over 200 appends of 100 kB each to the String or
the Array the coroutine yielded -- 20 MB had the continuation not released what the caller left.
The installed column's `nil`, `automatic` and `0` are what oslift_missing's zero happened to be;
its `async-empty-data` is the throwing stub's answer for the same function. trylayer on the probe's
layer: 139 of 139, 38 typed.

**The five apps** (`tools/retprobe/run.py --apps`, each app's current inputs through main's mklayer
at ae84094 and through this tree's, the installed pack and tables; main's reports equal the ones it
accepted):

    app          hazards     what went                                       trylayer
    Goodnotes    49 -> 49                                                    879 of 879
    ChatGPT      53 -> 49    SpeechTranscriber.supportedLocale (async built  1,362 of 1,362
                             nil), SpeechTranscriber.Result.text (init),
                             FormPresentationSizing.proposedSize (zero)
    Ice Cubes    30 -> 30                                                    562 of 562
    Sheets        3 -> 3                                                     195 of 195
    Claude       58 -> 52    DeviceHinge.status.modify (a stand-in),         1,204 of 1,204
                             ScrollPosition.point (CGPoint?),
                             EnvironmentValues.labelsVisibility (laid out),
                             three presentation sizings' proposedSize

`coverage.py diff` against the accepted reports: nothing worse and no new hazard in any. ChatGPT's
`SpeechAnalyzer.analyzeSequence(from:) async throws -> CMTime?` was `default:error` and is
`default:nil` (`regs`): the throwing unit takes only what nothing typed. Left in the apps and why:
Goodnotes' 19 Measurement getters (MetricKit), the iOS 26 types with no stand-in, Claude's
`DeviceHingeContext.hinge`, its getter and modify (an Optional of a frozen stand-in the table lays
out as a struct, whose spare values it does not say) and `ScrollPosition.edge` (the app does not
import Edge's metadata, so nothing says it lays the type out), ChatGPT's typed-throws iterators.

**The whole SDK** (`tools/scoreboard.py`, the installed pack and tables; main at de8c65d run the
same way gives its committed report byte for byte):

                                   main de8c65d      this tree
    hazards                        56,938            43,089
    reached by an 18.6 floor        4,838             3,458
      result-unknown                3,605             2,252
      async                            92                64
      indirect-result                 246               247
      null-witness-table, -metadata,  895               895
      requirements-unknown

`coverage.py diff`: 13,821 better; 35 worse and 35 new hazards, the 35 coroutines above. The
indirect-result one more is SwiftUI.ContainerValues.subscript.modify among them, which main gave the
key's defaultValue. Of the reached hazards that are answers now: modify coroutines 907 (zero 385,
a stand-in 227, float 112, an empty collection 107, nil 39, string 37), zeros in registers 203,
other zeros 109, nil through x8 49 and in registers 41, Data() 32, init() 10, stand-ins 8; and of
the async, 14 records whose entries are typed, 7 zero pairs, 5 built, 2 `regs`. SDK-wide 11,245 of
the 15,640 modify coroutines are answered (releases: none 7,126, a String's 2,293, a collection's
1,641, an object 185), 263 results are `default:init`, 329 `default:empty`, 19 `regs`.

Of the new answers, 314 are functions that throw which main answered with `default:error` --
145 built (120 instances of a class stand-in from an async throwing initialiser, which the built
step now takes), 94 Data(), 68 zeros, 5 init(), 2 nil -- and 12 more were stubs; 48 of the 314 are
reached by an 18.6 floor. The throwing unit claims only what nothing typed, so a typed default now
wins where both apply, as it already did for every result main typed.

mklayer on the whole gap took 12.65 s against main's 11.44 s, at most 568 MB: the built step asks
the runtime about each C type and this OS's descriptors about each laid-out one, kept by text.

`tools/oscheck.py` on 17.0, 16.5 and 15.0: the layer's 15 binds -- swift_bridgeObjectRelease and
swift_unknownObjectRelease for the continuations, swift_getTypeByMangledNameInContext for the C
types, new rows -- present on all three (Charts' five absent on 15.0, as on main). The pack is not
changed here; packcheck of the one these ran against resolves on all three, and relaxcheck finds
every site as read on all three. Not run: any app launched on these layers, which is the main
session's to install.

## Associated types read off a stand-in's members, and results built through x8 (2026-11-07)

The Claude app died at launch on 17.0 because `Date.AnchoredRelativeFormatStyle : FormatStyle`, a
stand-in's conformance, stayed a zero word:

    no neutral witness table for _$s10Foundation4DateV27AnchoredRelativeFormatStyleVAA0eF0AAMc
       a requirement of kind 1 with no neutral answer: method descriptor for
       Foundation.FormatStyle.format(A.FormatInput) -> A.FormatOutput

so the runtime could not form the app's `LaterOnlyFormatStyle<Date.AnchoredRelativeFormatStyle>`,
and the app read a bad pointer. The gap had the type's own `format(Foundation.Date) ->
Swift.String`. SDK-wide (main at de8c65d) 1,874 conformances were refused for a method or static
getter with no answer -- IteratorProtocol.next 535, AdditiveArithmetic.zero 74, EnvironmentKey's,
PreferenceKey's and _ViewTraitKey's defaultValue 57, 47 and 22, FormatStyle.format 30 -- and an
associated type nothing named was answered with the conforming type itself, which no generic code
constrained to the real type agrees with.

**Associated types, as swiftc infers them.** Where a requirement mentions `A.<name>` and the gap has
the stand-in's own member of the requirement's name -- a function, a static one, a getter, a static
one or an allocating init below the descriptor's mangled name, whose demangled text is `<type>.<name>`
-- the two texts are read side by side: the same characters, but where the requirement has `A` the
member has the type's own name, and where it has `A.<name>` the member has one type, which is the
answer (`read_members`). Every member that matches has to say the same; the text is renamed to
this OS's names (`match_transform`). Only a stand-in that is not generic is read, since a generic
one's members print its parameters as `A`, `B`, which the requirement's `A` is not. The answer is
preferred to the protocol's default, as swiftc prefers an inferred witness. It becomes the table's
word as a mangling: the standard library's substitutions (SS, Si, Su, Sb, Sd, Sf, SJ, Ss, Sc, SO,
SV, Sv, SW, Sw; Sa, SD, Sh, Sq, Sn, SN, SP, Sp, SR, Sr before arguments), `T?` as T + Sg, `[T]` and
`[K : V]`, a dotted path whose kind letter at each level is the one this OS's descriptor (or the
pack's) has, and a stand-in, found by the name its descriptor carries, as a symbolic reference --
0x01 and the offset to its descriptor -- since the layer registers no types for the runtime to find
by name; each checked by demangling `$s<mangling>D`, the stand-ins spelled out, back to the text.
A type this OS has is resolved there with swift_getTypeByMangledNameInContext, as the word will be,
and asked swift_conformsToProtocol for each protocol the associated type is constrained to; a
stand-in's conformance is planned as the conforming type's own always was; a stand-in that is a
Set's element or a Dictionary's key is made Hashable; a type with a stand-in among its other
arguments is taken only where nothing is asked of it. Otherwise the associated type has today's
answer, and a whole table refused with the members' answers is planned again without them -- the
first version lost 17 Identifiable conformances whose ID was an enum stand-in.

**Same-type requirements.** Sequence's requirement signature, read off its descriptor, says
`7ElementSTQz == 8IteratorST_7ElementStQZ`: Element is its Iterator's Element. Generic code takes
that for granted -- `for x in s` makes room for an `S.Element?` and has the Iterator's table write
its own Element's Optional there -- so once Iterator is read off `makeIterator()` and the
Iterator's Element off its `next()`, an Element answered with the conforming type for want of
anything else takes the Iterator's. Two answers that are something and differ refuse the table; a
requirement this cannot read refuses one with answers read off the members. 17.0 spells the
protocol in these names as a symbolic reference (`2ID<ref>Qz`), whose offset can hold a zero byte:
taken for the end, it made `NetworkClock.Instant`'s `Duration: DurationProtocol` look like a
constraint on a member, and Duration became NetworkDuration, which is no DurationProtocol here. The
names are read past their references now; trylayer's new associated-conformance check found it.

**Conventions, measured** with swiftc -emit-ir and -S against the 27.0 SDK at an iOS 17.0 target
(a type conforming to each shape, its witness thunk `TW` read):

    FormatStyle.format, FormatOutput String   void(sret %TSS x8, x0 the input's address, x20 self,
                                              x1 Self, x2 the table): stp x9, x10, [x8]
      FormatOutput Int                        sret %TSi: str x9, [x8] -- through x8 all the same
    IteratorProtocol.next, Element Int        sret %TSiSg: str x9, [x8]; strb wzr, [x8, #8]
      Element Date                            Date() into x8, then Date's storeEnumTagSinglePayload
      Element itself                          sret %T6shapes6ItSelfVSg
    EnvironmentKey.defaultValue (static)      sret x8, x20 the metatype, x0 Self, x1 the table:
                                              strb w9, [x8] for Bool
    AdditiveArithmetic.zero, +                sret x8; + has its operands' addresses in x0, x1
    ParseStrategy.parse (throws)              sret x8, x0, x20, x21 swifterror, x1, x2; its
                                              caller does mov x21, #0 before and cbz x21 after
    CustomStringConvertible.description       { i64, ptr }: x0, x1 -- a protocol's own concrete
                                              result is direct, an abstract one never is
    take(_: __owned String)                   the String in x0, x1, which the witness releases
    __consuming func eat() -> Out             self owned: the witness releases its String field,
                                              and the requirement's text does not say so

**The witnesses.** A requirement with no default whose result is Self, one of its associated
types or the Optional of either -- a method or a getter, instance or static, not async and without
a typed throw -- gets a value of the type the table answers it with, written through x8:

    String                                    "" (W_RAW_STRING)
    an integer, Bool, Double, Float           zeros (W_RAW_ZERO)
    an Array, a Set, a Dictionary             the runtime's empty one; nil of its Optional the null
                                              word
    a stand-in without a frozen table, a      nothing written (W_NOTHING); nil of its Optional the
      generic one too; EmptyView; ()          tag byte 1 (W_NIL_TAG), as the stubs give them
    any other type of this OS's, a frozen     the pack's oslift_default_value(plan, x8, label)
      plain stand-in, a frozen enum stand-in  (W_BUILT), tail-called as a built result's stub calls
                                              it, the plan's descriptor this OS's by name or the
                                              stand-in's own, oslift_default_check asked here first

Parameters are guaranteed and left alone; one the text marks `__owned` or `consuming` refuses the
witness, and an instance requirement's self, which `__consuming` takes owned unsaid, has to be
plain data. The helper is C: x19-x28, x20 and x21 among them, come back as they went, so a throwing
requirement throws nothing. Nothing changed in `shim/layer_helpers.c`.

**Checked on the phone** (iPhone 11, 17.0, main at 50cd1c8 merged, `/var/jb/var/mobile/agent-witness`):

- `tools/recordprobe/run.py`, the probe's three new checks through generic code:

      formatstyle  LaterOnly<Foundation.Date.AnchoredRelativeFormatStyle> "" "later: " ""
      iterator     true 0 0 true
      key          0 true 0 Set<WidgetKit.ActivityFamily>

  -- a Mirror resolves `Holder`'s field `LaterOnly<Date.AnchoredRelativeFormatStyle>`, whose
  generic signature asks `FormatInput == Date, FormatOutput == String`, and formats through the
  table and through LaterOnly's; RealityKit's IKRig.JointCollection.Iterator, which 17.0 lacks,
  is nil through IteratorProtocol, and the collection empty through Sequence and through code
  constrained to `S.Element == IKRig.Joint` (Iterator read off makeIterator, Element off next and
  given to Sequence by its same-type requirement); WidgetKit's
  SupportedActivityFamiliesEnvironmentKey's defaultValue is the empty Set<ActivityFamily>, its
  Value resolved by the runtime through the symbolic reference, ActivityFamily made Hashable for
  it. The first iterator, SpatialEventCollection, turned out to be 17.0's own.
- trylayer calls each built result as swiftc calls a witness (junk in x0-x7, a buffer of 0xaa in
  x8, x20 a marker it has to keep, x21 zero it has to leave) and holds the value to the type the
  table itself resolves; and for every conformance it checks it now asks the runtime for each
  associated type and each associated conformance (swift_getAssociatedTypeWitness,
  swift_getAssociatedConformanceWitness). The probe's layer: 33 of 33, 4 results; a report that
  misstates three of them fails all three.
- The whole SDK's layer, written by the scoreboard and left on the phone: all 21,987 conformance
  descriptors, 699 built results called, every one correct; before the symbolic-reference fix the
  same check failed three. The built witness disassembles as written (cbz x16 to its ret, plan and
  label by adrp and add, br x16).
- The five apps' cached inputs, against the reports main accepts: the Claude app 52 -> 50 and
  ChatGPT 49 -> 47, both by Date.AnchoredRelativeFormatStyle : FormatStyle and
  Date.FormatStyle.Attributed : FormatStyle; Goodnotes 49, Sheets 3 and Ice Cubes 30 unchanged;
  nothing worse; trylayer 217, 96, 24, 207 and 104 of as many.
- The scoreboard (`reports/`, tree 8f9d993), against main's report, which a run of main reproduces
  exactly: 382 conformances better, none worse, no new hazard -- Sequence 184, IteratorProtocol 48,
  EnvironmentKey 30, FormatStyle 24, AdditiveArithmetic 22, _ViewTraitKey 22, TimelineSchedule
  12, Strideable 6, ParseStrategy 4, then SwiftUI's styles. Hazards 43,089 -> 42,729, reached by
  an 18.6 floor 3,458 -> 3,402; null-witness-table 11,304 -> 10,944, reached 866 -> 810. 935
  results built, 502 associated types read off members. Refusals for a requirement with no answer
  1,874 -> 1,434: IteratorProtocol.next 535 -> 15, FormatStyle.format, AdditiveArithmetic.zero and
  the three keys' defaultValue to none. The conformance phase 0.73 -> 0.90 s, the run 12.95 ->
  13.02 s, its peak 567 -> 569 MB. The same on main at de8c65d, before its wider typed defaults:
  56,938 -> 56,578 hazards, the same 382.
- `tools/oscheck.py`: the four names added (the empty Set's and Dictionary's singletons,
  swift_getTypeByMangledNameInContext, Hashable) on 17.0, 16.5 and 15.0, Charts absent on 15.0 as
  on main; packcheck of the installed pack, untouched here, resolves on all three; relaxcheck every
  site as read on all three.

**Refused, with the reason in the log:** async requirements (114 tables, AsyncIteratorProtocol.next
92 of them), typed throws, an owned parameter, an instance requirement of a stand-in that is not
plain data (36, IteratorProtocol.next 15), a result of a class or of a frozen generic stand-in, a type
the helper builds nothing of, and every result that is neither Self nor an associated type --
AttributedStringKey.name, CodingKey.stringValue, CustomLocalizedStringResourceConvertible's
localizedStringResource, TypeDisplayRepresentable's typeDisplayRepresentation, PreferenceKey's
reduce -- which this does not answer. PreferenceKey's defaultValue is built now, and its tables
still stop at reduce.

**What an answer for want of any other now means.** A result whose associated type nothing names
is a value of the conforming type, as the getters' `self` already was. Generic code that reads it
through the table agrees with it; code constrained to the real type does not, if the real type's
layout differs: Date.FormatStyle.Attributed formats as itself, not as an AttributedString, and an
iterator whose real Element is a type of this OS that the gap does not name writes an Optional of
an empty stand-in, one byte, where its caller made room for the real Optional. Before, the same
call found a null witness table. The members the app calls itself are the gap's, so where the app
uses a type directly its associated types are read; what is left is a type reached only through
generic code.

Not run: any app launched on these layers, which is the main session's to install.

## A stand-in enum has an enum's value witnesses (2026-11-07)

The throwing-stub probe's first version died making `ActivityStyle.standard`, under either layer.
Every enum stand-in was the same: its metadata says it is an enum (kind 0x201) and its witness word
was the empty tuple's, `$sytWV`, eleven words with no enum witnesses. An app makes a case of a
resilient enum by loading the case's tag from its WC symbol -- a zero word of the layer's -- and
calling destructiveInjectEnumTag, and switches over one with getEnumTag; tools/enumprobe's own code
for `.standard` is

    ldr  w20, [x0]            ; the tag, from _$s11ActivityKit0A5StyleO8standardyA2CmFWC
    bl   _$s11ActivityKit0A5StyleOMa
    ldur x8, [x0, #-0x8]      ; the value witnesses
    ldr  x3, [x8, #0x68]      ; destructiveInjectEnumTag
    br   x3                   ; (buffer, tag, metadata)

and a switch `ldr x8, [x8, #0x58]; blr x8`. On 17.0 the words past the empty tuple's table are the
addresses of the next tables in libswiftCore (read on the phone): +0x58 `$sBi1_WV`, +0x68
`$sBi7_WV`. Under the installed mklayer and pack each of the probe's seven checks exits 138, and the
pack's fault report (OSLIFT_FAULT_REPORT) has pc `$sBi7_WV`, x8 `$sytWV`, x1 0 and x2 the stand-in's
metadata: the branch into another table's data is the SIGBUS.

**Which cases.** The five apps import 138 WC words: 5 the pack's (AppDistributor), and 133 zero
words, 123 of them cases of a stand-in enum -- its descriptor or its accessor a `standin` in the
report: Goodnotes 42, ChatGPT 35, the Claude app 24, Sheets 18, Ice Cubes 4 -- and 10 new cases of
enums 17.0 has (StoreKitError.unsupported in three apps and .invalidPresentationContext,
RefundRequestError.ineligible, PurchaseError.paymentMethodBindingConfigurationRequired twice,
ActivityState.pending, WidgetFamily.systemExtraLargePortrait, FinanceStore.DataType.financialData),
whose zero tag is a case of 17.0's own enum; those are not stand-ins and are left. The stand-in enums
are 41: Goodnotes 4, ChatGPT 15, Ice Cubes 2, Sheets 7, Claude 13, 23 of them reached only through
their accessor, with a descriptor the layer adds. The whole SDK's gap has 3,178.

**The table.** swiftc writes the one a stand-in enum wants for `public enum E { case only }`
(-emit-ir, -O, the 27.0 SDK, `-target arm64-apple-ios15.0`), beside what 17.0's `$sytWV` holds:

    word        witness                        E's (%swift.enum_vwtable)     $sytWV on 17.0
    0-5         buffer copy, destroy, copies   __swift_memcpy0_1, noop       its own
    6, 7        get/storeEnumTagSinglePayload  Owet, Owst: the tag bytes     its own
                                               after no bytes
    8, 9        size, stride                   0, 1                          0, 1
    10          flags, extra inhabitants       0x200000, 0                   0, 0
    11          getEnumTag                     Owug: 0                       ($sBi1_WV)
    12          destructiveProjectEnumData     Owup: nothing                 (0x300)
    13          destructiveInjectEnumTag       Owui: nothing                 ($sBi7_WV)

The layout is the empty tuple's -- no bytes, stride 1, aligned to 1, plain, inline, no extra
inhabitants, so an Optional of either is its own tag byte -- and 0x200000 is HasEnumWitnesses. Every
case an app makes is then the one case, and getEnumTag reads it whatever WC word was injected; each
WC word is zero, so every case's tag matches and a switch takes whichever branch's test wins.

**Published from the pack** (`shim/forwards/standin_enum.swift` and `.c`). The table is internal to
its object (`$s14osliftforwards17OsliftStandInEnumOWV`, a local symbol) and the metadata `ON` is
exported, so the C half copies `metadata[-1]`'s fourteen words into an exported array,
`oslift_standin_enum_witnesses`, in a constructor, after checking the enum witnesses bit. The
constructors run in link order (`dyld_info -inits` on the pack): `oslift_fill_layer_binds` third of
18, this one thirteenth. The filler writes the array's address into the layer, not its contents,
and nothing reads through it before a stand-in is used, but one: a frozen stand-in's layout over a
field of a stand-in enum type, done by the filler, reads that field's size, alignment, flags and
extra inhabitants (`shape_of_type`) -- zeros before the copy, which are the copy's but for the enum
bit it does not read. The pack grows from 961,888 to 964,224 bytes (the enum, the Equatable and
Hashable swiftc derives for it, the array and the constructor): ten exports more, all
`osliftforwards`' but the array.

**Bound by mklayer** (`mklayer_standin.c`). A plain enum stand-in's witness word gets two binds,
`$sytWV` and then `oslift_standin_enum_witnesses`; the filler skips a name it cannot resolve, so a
pack without the table leaves the empty tuple's, as before. Measured with this tree's layer and the
installed pack: `layer bind unresolved: oslift_standin_enum_witnesses`, filled 6 of 7, and the probe
dies as it did (138). A generic enum's pattern loads its witnesses out of a slot (the pattern's low
bit), which every generic stand-in shared; the enums have one of their own now, bound the same two
ways. A struct keeps the empty tuple's. A frozen enum is left: its table is laid out by the pack's
frozen_witnesses.c with enum witnesses of its own (enum_witnesses), and of the 15 enum rows in
frozen-layouts.txt each says 1:1:1:(256 - cases), which is what that computes, so none is refused at
load; a row mklayer refuses leaves a plain stand-in, which now has the table (none SDK-wide: "0 rows
that did not fit"). A frozen generic enum whose completion refuses keeps its pattern's, now the enum
table.

**trylayer** has a kind for it, `enum`: a stand-in enum's descriptor, or the descriptor the layer
added for one reached only through its accessor, which the report leaves out. Armed, its witness
word -- a generic one's pattern's -- must be bound to `$sytWV` and then to the pack's table and hold
the pack's, opened by its handle (the pack is open local, where an app finds it by name); then the
metadata, a generic one's made with Int for each argument where it has no requirements, must have
that table: kind 0x201, no bytes, stride 1, the enum witnesses; getEnumTag 0 over 0xaa bytes,
destructiveInjectEnumTag of 0, 3 and 6 and destructiveProjectEnumData writing nothing; a copy
writing nothing; an Optional of it one byte, nil and a value stored and read back by the stand-in's
single-payload witnesses and read alike by the Optional's getEnumTag. A frozen one is only seen to
be laid out, and without the pack's table only the empty tuple's fallback is checked. Run on the
installed mklayer's layer for the probe: `enum 1 checked, 0 correct` -- "its witness word is not
bound to the empty tuple's and then the pack's enum table". trylayer's own filler no longer writes
null over a slot whose name neither it nor the pack has, as the shipped one does not.

**On the phone**, `tools/enumprobe/run.py --pack` (new; throwprobe's steps, ActivityKit's
ActivityStyle, which 17.0's ActivityKit does not have -- no export of it in the 17.0 baseline):

    check      this tree                    installed   what
    make       made ActivityStyle           138         ActivityStyle.standard: its WC tag injected
    compare    true true true true          138         == through Equatable's table, both cases;
                                                        `if case .standard` of both
    switch     standard standard            138         a switch over each case
    optional   true true standard           138         ActivityStyle?: a value, nil, unwrapped
    array      3 3 0 1                      138         three in an array, each .standard; size 0,
                                                        stride 1
    describe   ActivityKit.ActivityStyle    138         printed: no field records, its type's name
    tag        0 0                          138         getEnumTag read out of the metadata

(138 is SIGBUS, read by running each check under the installed layer in a shell; the runner's ssh
says 255.) A copy of the switch listing `.transient` first was the same function -- swiftc merged
the two -- testing `.transient`'s tag and then `.standard`'s, the later winning. trylayer on the
probe's layer: 5 of 5, its one enum among them.

`--apps`, each app's inputs through this tree's mklayer, with main at 50cd1c8 merged and again at
3798959, against the reports each accepted: every report unchanged; trylayer on each layer written
again without --zero, Goodnotes 836, ChatGPT 1,312, Ice Cubes 543, Sheets 199 and the Claude app
1,155 of as many both times, of them `enum` 4, 15, 2, 7 and 13. The probe's table is the same at
3798959.

The whole SDK (`tools/scoreboard.py --pack`, this tree's mklayer, then trylayer on its layer given
only the enum stand-ins' descriptors and accessors): 3,178 of 3,178 enums -- 3,087 plain and 68
generic made with Int called, 12 generic patterns read (a requirement, or a completion), 11 frozen.
A bind changes no outcome: the run's report, gzipped, is byte for byte the one main accepted at
50cd1c8.

packcheck of this pack resolves on 17.0, 16.5 and 15.0. oscheck on the three: `$sytWV` present on
all (Charts' five absent on 15.0, as on main); the pack's table is the pack's own and no OS's.

Found and left: ActivityStyle's own `==`, which swiftc calls by its symbol, is a stub of the
layer's, `default:zero`: `standard() == .standard` is false -- the probe's comparison goes through
Equatable's table instead, the conformance the layer builds. The apps have three such: ChatGPT 2,
the Claude app 1. The ten new cases of 17.0's own enums read as 17.0's case of tag 0. And an enum
stand-in whose cases carry payloads is no bytes as before; making such a case writes the payload
into the buffer its size gives, which this does not change and was not measured. Not run: any app
launched on these layers, which is the main session's to install.

## A title put in: IntentParameter's and EntityProperty's initialisers without one (2026-11-07)

AppIntents' initialisers are the largest cluster of hazards an app with an 18.6 floor reaches on
17.0. From main's SDK report (tree e36e99d, on 17.0) with tools/introduced.py, 396 AppIntents
initialisers (`fC`) are `result-unknown` and reached. Read by the Mac's demangler against every
initialiser 17.0's AppIntents exports in the same context, `_const` set aside (it is `Yt` in the
mangling and nothing in the convention, mklayer_alias.c):

    208  17.0's has a `title: LocalizedStringResource` first that iOS 18 made optional
         (IntentParameter 171, EntityProperty 37); 12 of them differ by `_const` as well --
         `default: _const A.UnwrappedType?` in 17.0's, without in the SDK's
     74  the same, and an indexing key added: indexingKey 37, customIndexingKey 37
     28  the same, and `default: A.UnwrappedType?` added (AppEntity, IntentPerson,
         IntentPaymentMethod, IntentCurrencyAmount)
     28  `default: A.UnwrappedType?` added, the title there
      7  `supportedContentTypes: [UTType]` where 17.0's takes `supportedTypeIdentifiers: [String]`
         (four with a title or a default besides)
      2  IntentDialog's `systemImageName: String` added
      1  CSSearchableItem(appEntity:priority:), `priority: Int` added
     48  no 17.0 initialiser in the context: FileEntity's (28), Calendar.RecurrenceRule's (14),
         StringSearchCriteria's (2), and four types 17.0 lacks (LimitedAvailabilityAppShortcuts,
         VideoCategory, StringSearchScope, FileEntityIdentifier)

The previous count's "121 other label differences" are the 74, the 28 with a default, the 7 and the
12 that differ by `_const`: none is a reordering or a renaming of parameters of the same types, so
no label mapping is proven by them. A title alone, or a title and an indexing key the rows of
2026-11-06 already leave out, makes 282 of them 17.0's own initialisers.

**What iOS 18 gives a title-less one.** No iOS 18 or later shared cache is on this Mac, so macOS
27's AppIntents (the 27.0 SDK's release) was disassembled: EntityProperty<AppEnum>.init() and
IntentParameter<String>.init(description:default:inputOptions:requestValueDialog:
inputConnectionBehavior:) both call the same outlined function, `mov x0, #0; mov x1,
#0xe000000000000000; b LocalizedStringResource.init(stringLiteral:)` with x8 a buffer sized from
LocalizedStringResource's metadata, and go on to the initialiser that takes a title. So the title
the newer OS stores when the app gives none is `""`, and that is the value put in: 17.0's
initialiser stores what iOS 18's would. 17.0's EntityProperty<AppEnum>.init(title:) copies the title
it is handed (initializeWithCopy) and destroys the argument: it owns it. What the system shows of a
parameter from the app's own Metadata.appintents, written by the 27.0 toolchain, is not checked
here.

**The convention, measured** (swiftc -emit-ir and -S, the 27.0 SDK, `-target arm64-apple-ios17.0`):

    title: ""           LocalizedStringResource is resilient to the app: the accessor (x0 = 0),
                        its size from the value witnesses (+64), rounded to 16 and taken off sp
                        (swiftc also calls ___chkstk_darwin), x8 the buffer, x0 = 0,
                        x1 = 0xe000000000000000, init(stringLiteral:); its address is the
                        initialiser's first argument, x0. 88 bytes on 17.0
    the initialiser     allocating `fC`: its arguments in order, then each generic parameter's
                        metadata and each conformance's table -- the extension's own
                        (A.ValueType: AppEnum) among them -- and the class's metadata in x20;
                        the object back in x0
    parameters          Bool i1; Bool? i8; Int?, UInt?, Double? i64 and an i8 tag; (lowerBound:
                        Int, upperBound: Int)? and of Doubles i64, i64, i8; LocalizedString-
                        Resource?, IntentDialog?, InputConnectionBehavior, String.IntentInput-
                        Options?, IntentParameter<A>.IntControlStyle by address; A.UnwrappedType?
                        and a generic parameter by address; an Array one pointer; a closure two;
                        Double in d0

Every hand-encoded instruction was assembled by clang and compared: 35 words, the same.

**The kind** (`mklayer_drop.c`, outcome `insert-parameter`). An `insert` row of equivalents.txt:

    insert  <member path>  <label>  <type>  <its metadata accessor>  <its init(stringLiteral:)>

-- two rows, `AppIntents.IntentParameter.init` and `AppIntents.EntityProperty.init`, `title`,
`Foundation.LocalizedStringResource`, `$s10Foundation23LocalizedStringResourceVMa` and
`...V13stringLiteralACSS_tcfC`. The member path is the text's context and name without the
extension's module, generic arguments and where clauses. mklayer holds the two symbols to the type
by this OS's demangler before it uses a row ("type metadata accessor for <type>", "<type>.init(
stringLiteral: Swift.String) -> <type>"). The drop step's search now has two more candidates for a
member a row names that has no parameter of the row's label: the text with the row's parameter
first, and that without one droppable parameter -- compared with 17.0's exports `_const` aside;
exactly one match across all the candidates, as before. Its forwarder:

- the stub; the target's, the accessor's and the literal's slots, the stub while any is empty;
- x0-x7, x8, x20, the target and q0-q7 kept above its frame record; the metadata, the size (the stub
  past a page, which would want the stack probed), the value built in a frame of that size;
- the caller's stack words copied below it: with nothing dropped, every register from the
  inserted one moves up one, x7 onto the first stack word and the caller's words up a word; with a
  parameter dropped after it, the registers between move up one, the dropped one is closed over,
  and the stack stays as it was;
- the call, with the value's address where the title goes; a dropped reference an initialiser owns
  released after it, x0-x3 and d0-d3 kept, as the drop forwarder releases it.

Moving x7 onto the stack is the convention only where each stack argument is a whole word: on
arm64 Darwin a byte on the stack takes a byte. So with nothing dropped every parameter has to be
counted and none narrower than a word may be in a register past x6 once moved -- the generic
arguments and tables after them are pointers. `pieces_of` counts the types above, besides the drop
forwarder's, and a type nested in a generic one or in an extension the app's imports say it reaches
through its accessor (the imports' text is `IntentParameter.DateKind`, the parameter's
`IntentParameter<A>.DateKind`). Where something is dropped too, only the parameters before it.

**trylayer** has a kind for it, `inserted`. Unarmed it is its stub, its own name back. Armed by the
shipped binder, its target slot must hold the function the report names; then, called with markers
in x0-x8, x20 and sixteen stack words and its target and the release swapped for spies, the spy must
be handed the registers and stack words the report's plan says ("at", "first"), x8 and x20 as they
were, and in x(at) the address of a value LocalizedStringResource's own `==` (Equatable's table, as
the runtime finds it) finds equal to one the report's literal makes -- which the spy destroys, as
the target would; the spy's result must come back, and a released key reach the release spy.

**On the phone**, tools/dropprobe/run.py with seven new checks, each a shape:

    check                      this tree                                    installed
    title-property             EntityProperty<String> oslift title ""        exit 255
    title-parameter            IntentParameter<String> title "" default oslift  exit 255
    title-parameter-stack      IntentParameter<Int> title "" 3 4             exit 255
    title-parameter-generic    IntentParameter<ProbeColour> title "" blue red  exit 255
    title-indexing-key         EntityProperty<String> oslift title ""        exit 255
    title-custom-indexing-key  EntityProperty<String> oslift title "" released  exit 255
    title-lifetimes            990 gone, 10 kept, all title ""               exit 255
    indexing-key               EntityProperty<String> oslift                 the same
    custom-indexing-key        EntityProperty<String> oslift released        the same

-- `EntityProperty<String>()`, its value set and read back and its title's key; `IntentParameter<
String>(description:default:)`, five registers up one; `IntentParameter<Int>(description:default:
controlStyle:inclusiveRange:)`, eight registers, the range's tag byte from x5 to x6 and the
connection behaviour's address from x7 onto the stack; an AppEnum's with an options provider,
whose metadata and two tables are on the stack and go a word down; `EntityProperty(indexingKey:)`
and `(customIndexingKey:)`, the title where the key was and the key released (its weak reference
nil once the caller has let go); a thousand parameters made and let go, 990 freed and the ten kept
read whole after (nothing given back twice). The installed column's 255 is the stub's null.
trylayer on the probe's layer: 8 of 8, 6 `inserted`.

**An initialiser's `fc` owns its arguments too.** The drop forwarder released a dropped reference
only for the allocating entry (`fC`); the non-allocating one (`fc`, which a subclass's super.init
calls with self in x20) takes its arguments owned as well, and its 74 indexing-key forwarders left
the key behind. Both are initialisers now: the 74 `fc` drop-parameter forwarders and the 74 `fc`
insert-parameter ones with a key say "released". None of the five apps has one; no app calls a
final class's `fc` from outside its module, so this is the record's, not a reached hazard's.

**The whole SDK** (`tools/scoreboard.py --dev`, the installed pack and tables but this tree's
equivalents.txt; before is main at 5101768 run the same way, whose report coverage.py finds
unchanged from the one main accepted):

                                   main 5101768      this tree
    hazards                        42,729            42,451
    insert-parameter                    0               556   278 `fC`; and their 278 `fc`,
                                                              which were default:self
    reached by an 18.6 floor        3,402             3,124
      result-unknown                2,252             1,974
      AppIntents initialisers         396               118

`coverage.py diff`: 278 better, nothing worse, no new hazard. mklayer took 13.32 s against 13.25 s,
at most 570 MB against 569. Of the 278, 204 put a title in alone and 74 in place of an indexing
key. The layer written again without --zero from the same inputs, and trylayer given its 704
initialiser forwarders alone: 556 `inserted` and 148 `defined` (the drop forwarders), 704 of 704.
That run found trylayer's own fault first: it swapped the first slot bound to
swift_unknownObjectRelease for its spy, which in a whole SDK's layer is a modify continuation's, so
the forwarder released the marker for real (SIGSEGV); every slot of that name is swapped now.

**The five apps** (`tools/retprobe/run.py --apps --dev`, main at 5101768 merged, against the reports
it accepted): every report unchanged -- none of them calls a title-less initialiser -- and trylayer
on each layer written again without --zero, Goodnotes 836, ChatGPT 1,312, Ice Cubes 543, Sheets
199 and the Claude app 1,155 of as many.

`tools/oscheck.py` on 17.0, 16.5 and 15.0: a new group, the insert rows' accessor and literal,
wanted where the row's module is: present on 17.0 and 16.5; 15.0 has no AppIntents, so none is
wanted there and mklayer writes no such forwarder (Charts' five absent on 15.0, as on main). The
pack is not changed here; packcheck of the installed one resolves on all three, and relaxcheck finds
every site as read on all three.

**Left, and why.**

- *The 56 that add `default: A.UnwrappedType?`* (28, and 28 with a title as well). The metadata is
  there to find: 17.0's own defaultValue getter reads Value's metadata at word 10 of the class's
  metadata (x20 in the allocating initialiser), its _IntentValue table at word 11 and the field's
  offset at word 12, and asks swift_getAssociatedTypeWitness for UnwrappedType -- so a forwarder
  could destroy the Optional it is handed. What it cannot do is keep a default that is not nil:
  17.0's initialisers for these value types (AppEntity, IntentPerson, IntentPaymentMethod,
  IntentCurrencyAmount) take none, and whether 17.0 does anything with one written into the field
  is not known without running an intent through the system. A row would have to say why losing it
  is acceptable; none is written, and mklayer logs each ("an Optional it would leave out").
- *The seven with `supportedContentTypes: [UTType]`*: 17.0's take `supportedTypeIdentifiers:
  [String]`, a different value, not a label -- a conversion, which no forwarder here makes.
- *IntentDialog's two with `systemImageName: String`*: a String is two registers the initialiser
  owns, and the image is lost; the forwarder drops one register of a scalar or a reference.
- *CSSearchableItem(appEntity:priority:)*: a `parameter` row is scoped by base name, label and type,
  and `init`/`priority`/`Swift.Int` would reach further than this one.
- *The 48 with no 17.0 initialiser in their context* (FileEntity, RecurrenceRule, StringSearch-
  Criteria and four types 17.0 lacks).
- *Four IntentParameter<String> initialisers with `inputOptions:`* stay hazards in the scoreboard
  only: its imports name String.IntentInputOptions' metadata as well as its accessor, so the type
  reads as laid out and the parameter as uncountable. An app imports the accessor alone, and
  dropprobe's title-parameter is one of them, forwarded.

On the phone, in /var/jb/var/mobile/agent-intents: dropprobe's dp-* and retprobe's rh-* files
(--keep), the scoreboard's kept inputs and the layer written without --zero under sb-after/, two
one-off binaries (lsrsize, which printed LocalizedStringResource's 88 bytes, and a trylayer under
sb-after/dbg). Nothing installed, launched or killed.

## Every conformance the SDK declares for a stand-in, imported or not (2026-11-07)

With Date.AnchoredRelativeFormatStyle's FormatStyle conformance built (associated types read off a
stand-in's members, above), the Claude app still died at launch on 17.0, the last crash known:

    [oslift] no type for {LaterOnlyFormatStyle}y{Foundation.Date.AnchoredRelativeFormatStyle}G

The app imports DiscreteFormatStyle's descriptor, its base (`...PAA0cD0Tb`) and its four method
requirements -- 17.0 lacks the protocol, so the layer writes it -- and not
`AnchoredRelativeFormatStyle : DiscreteFormatStyle`. The runtime checks a generic type's
requirements when it forms it, each `A: P` by looking the conformance up in `__swift5_proto`, and
the layer listed a record only for a conformance it planned, which was one the app imports.

**Reading the requirement in-process.** The binary is FairPlay-encrypted on disk, so the shim says
it: `oslift_report_failed_lookup` (shim/mangled_rewrite.c), for a name that is a type referred to
symbolically and its arguments, reads the name into mangled_tree.h's tree, writes each argument out
alone (every back-reference spelled, every reference through a slot) and resolves it in the
lookup's context, then puts each requirement of the descriptor's signature to the runtime as
_checkGenericRequirements does -- a protocol by swift_conformsToProtocol, a same type by resolving
both sides, a base class by the superclass chain, a layout by the metadata's kind -- the key
arguments built up in the descriptor's order. Both callers pass the lookup's context and arguments
down (swift_assoc_witness.c, the "2" forward); a lookup made inside the report is not reported
again. The record probe's new check, run with this tree's pack on a layer written without the
SDK's table:

    [oslift] no type for {DiscreteOnly}y{Foundation.Date.AnchoredRelativeFormatStyle}G [name at
       recordprobe+0x1209a ...]
    [oslift]    recordprobe.DiscreteOnly has 3 requirement(s); with x =
       osliftlayer.Foundation.Date.AnchoredRelativeFormatStyle:
    [oslift]    1. x (osliftlayer.Foundation.Date.AnchoredRelativeFormatStyle) :
       $s10Foundation19DiscreteFormatStyleMp -- does not hold: no conformance is on record
    [oslift]    2. 11FormatInput{FormatStyle}Qz (Foundation.Date) == {Date} (Foundation.Date) -- holds
    [oslift]    3. 12FormatOutput{FormatStyle}Qz (Swift.String) == SS (Swift.String) -- holds

and then exit 139, reading the null metadata, as the app does. (A protocol the layer writes is
named by its own symbol: that is its descriptor's name.) DiscreteOnly is declared as the app's
LaterOnlyFormatStyle is taken to be -- `<F: DiscreteFormatStyle> where F.FormatInput == Date,
F.FormatOutput == String`, conforming to DiscreteFormatStyle -- and imports the protocol's
descriptor, base and four requirements as the app does. The Claude app's own lines are not read
yet: that needs the app launched on a package with this shim, which is the main session's.

**The table.** tools/mkshim.py writes `sdk-conformances.txt.gz` beside the other tables, staged by
tweaks/OSLift/Makefile and handed to mklayer by liftd (`--sdk-conformances`,
OSLIFT_SDK_CONFORMANCES, one of the layer key's inputs):

    <type>                                  its mangling: _$s<type>Mn is its descriptor
    \t<conformance>\t<protocol descriptor>  _$s<type><conformance>Mc, to the protocol _<...>

    10Foundation4DateV27AnchoredRelativeFormatStyleV
    	7SwiftUI024UpdateFrequencyDependenteF0AF	$s7SwiftUI35UpdateFrequencyDependentFormatStyleMp
    	AA08DiscreteeF0AA	$s10Foundation19DiscreteFormatStyleMp
    	SEAA	$sSEMp
    	...

Every conformance descriptor of the worklist a baseline lacks (35,985: 33,000 no supported OS has,
2,985 only 17.0 has), as for the frozen layouts: a device answers whatever its own OS lacks. The
type's mangling is the prefix of the conformance's name up to a kind letter whose `Mn` the Mac's
demangler reads as "nominal type descriptor for" the type the conformance's text names --
mklayer_conform.c's conform_type_text, ported -- and the protocol's descriptor is the one a
baseline or the SDK exports under the protocol's name. Left out: 1,217 whose type is imported from
C (no stand-in is written for one), 414 whose type is declared in a constrained extension (no
prefix is its descriptor; the phone's conform_type_descriptor finds none either), 38 whose
protocol no baseline or the SDK exports (LinkServices, ODIE, ...). 34,316 conformances under 11,342
types: 1,629,267 bytes of text, 166,166 gzipped, where a plain list of the names gzips to 216,729.
Written with mtime 0, so the same SDK gives the same bytes. mklayer links zlib now, as every probe
that builds it does; gzopen, gzgets, gzbuffer, gzeof and gzclose are exported on 15.0, 16.5 and
17.0.

**The plan step** (`conform_plan_sdk`, before conform_plan): a type line's `_$s<type>Mn` is looked
up among the gap's symbols; for one that is a stand-in and not another type of this OS's (an
equivalent, whose conformances are that type's), each conformance whose Mc and WP the gap does not
have, and whose protocol this OS (os_sym) or the gap has, is added as a gap symbol, `synthetic` and
`sdk_added`. Nothing is demangled until conform_plan reads the ones added, as it reads one
imported; one it refuses is made K_SKIP and hidden -- no zero word for a promise nobody was made.
A protocol neither has is not added: nothing could ask for it, and conform_plan would write the
layer a descriptor of it to conform to. The report lists the built ones after the symbols, as
`"sdk-conformances"`, one to a line as a symbol is, and counts them in the summary; they are not
the app's gap, so coverage.py's diff does not see them. One added that says the type is an
OptionSet counts as the gap saying so (`option_set`), the SDK's word for it: ChatGPT's
IntentModes : SetAlgebra is built now.

**A protocol the layer writes, with requirements.** DiscreteFormatStyle is one -- the app imports
its requirements -- and a conformance to one was refused ("has requirements"). written_conformance
builds its table now: a base protocol's word (Tb) the stand-in's own conformance to the base, this
OS's (match_descriptor of the name "base conformance descriptor for M.P: M.Q" gives) or another the
layer writes (its slot written with that descriptor's address, BIND_IMAGE_RELATIVE), which the
runtime realises when it instantiates the table, as for a protocol of this OS's; a method's,
property's or initialiser's word left empty. The app reaches those only through the protocol's
dispatch thunks, which are stubs here, and nothing of 17.0's knows the protocol. One with an
associated type -- a Tl or Tn among its requirements, or one proto_plan counted as naming the
protocol after the type and left out (`nmissed`, new) -- is refused as before: what the type is,
nothing says. Two things wrong with every such protocol came out on the way, both in the Claude
app's layer as installed:

- *Its base was not first.* proto_plan laid the requirements out by name, and
  `P13discreteInput...Tq` and `P5input...Tq` sort before `PAA0cD0Tb`. A client reads a base's
  table at a fixed place, with no descriptor to index by -- DiscreteOnly.format's `ldr x8, [x1,
  #0x18]; ldr x2, [x8, #0x8]`, word 1 of F's DiscreteFormatStyle table taken as its FormatStyle
  table -- so generic code constrained to DiscreteFormatStyle read discreteInput(after:)'s empty
  word and died calling format through it (exit 139). The bases come first now, the rest in their
  order. tools/protogen.py, the Mac's writer of the same descriptors for a pack that is not
  forwards-only, has the same order and is not changed: the package does not use it.
- *Its class constraint was not read.* The bind that copies the base's class-constraint bit named
  `$s` + the base requirement's substitution + `Mp`, `$sPAA0cD0Mp`, which nothing exports ("layer
  bind unresolved", 276 of 277 filled). The bit stayed clear -- class-bound -- so
  `any DiscreteFormatStyle` was one word to the runtime and five to the app, and `(style as Any) is
  any DiscreteFormatStyle` was false with the conformance on record. The bind names the base's
  descriptor as this OS has it (proto_base_descriptor), the substitution only where that finds
  none (the standard library's, SH); the probe's binds are 277 of 277.

**trylayer** holds a table of a protocol the layer writes to its base protocols' words -- each the
type's own table for that base, as swift_conformsToProtocol finds it -- and lets its other words be
empty, which "a requirement left empty" failed before.

**On the phone** (iPhone 11, 17.0, `/var/jb/var/mobile/agent-sdkconform`, main at 79a6697 merged;
the installed package's pack, and for the probe this tree's pack):

- `tools/recordprobe/run.py --pack build/oslift/liboslift.dylib --table sdk-conformances=...`:
  the new check, `discrete`, gives `DiscreteOnly<Foundation.Date.AnchoredRelativeFormatStyle> 0
  true "discrete: "` -- formed by a Mirror of DiscreteHolder's field and by its own mangled name
  (its size, through swift_getTypeByMangledNameInContext2, the app's path), of no storage; the
  stand-in `is any DiscreteFormatStyle` from an Any; and formatted through the table `as? any
  DiscreteFormatStyle<Date, String>` hands back, its FormatStyle the base's word. The probe imports
  no part of that conformance (nm: no `...DiscreteeF0AAMc`, no `WP`); the layer added it and 25
  more of the SDK's for the probe's stand-ins. The twelve other checks as before; trylayer 66 of
  66. Without the table, the lines above and exit 139.
- `tools/retprobe/run.py --apps --tables build/oslift`, the five apps' current inputs against the
  accepted reports: nothing worse, no new hazard; ChatGPT 47 -> 46 (IntentModes : SetAlgebra), the
  others unchanged. trylayer, handed each gap and the SDK's conformances written: Goodnotes 998,
  ChatGPT 1,421, Ice Cubes 587, Sheets 213, Claude 1,264, every one correct; recordprobe's check of
  the records 261, 324, 150, 43 and 332 of as many.

      app         stand-ins  SDK's rows  added  built  refused  imported  no protocol
      Goodnotes          52        169    165    162        3         1            3
      ChatGPT            66        180    127    109       18        34           19
      Ice Cubes          36         76     58     44       14        15            3
      Sheets             11         21     14     14        0         4            3
      Claude             59        161    120    109       11        24           17

  **The Claude app's layer has `Date.AnchoredRelativeFormatStyle : DiscreteFormatStyle`**
  (`_$s10Foundation4DateV27AnchoredRelativeFormatStyleVAA08DiscreteeF0AAMc`, a conformance): a
  table of five words, FormatStyle's first; Date.FormatStyle.Attributed's the same; and the type's
  Equatable, Hashable, Encodable and Decodable. Its refusals: UICornerRadius's literal protocols
  and FinanceKit's LosslessStringConvertible (an initialiser with no neutral answer), Observations'
  AsyncSequence and its iterator (async), ToolbarSpacer's and ToolbarOverflowMenu's
  CustomizableToolbarContent (a base with no name), _ControlWidgetAdaptor's (Body),
  TextInputFormattingControlPlacement.Set's and ActivityFamily's RawRepresentable (no rawValue in
  the gap). The other apps' are of the same kinds, with Symbols' effects (configuration's result),
  FoundationModels' Generable (an associated type) and ForEachSectionCollection (a read
  coroutine).
- The cost, mklayer on each app's inputs five times with the table and five without (the median;
  the phase timer is in hundredths): the new phase 0.01 s and the conformance phase at most 0.01 s
  more; the whole run 0.39 -> 0.40 s (Goodnotes), 0.45 -> 0.47 (ChatGPT), 0.37 -> 0.38 (Ice Cubes),
  0.28 -> 0.28 (Sheets), 0.46 -> 0.47 (Claude) on a quiet phone before the second merge, and the
  difference within 0.02 s after it; peak memory +0.1 to +0.3 MB; the layer +62 KB (Goodnotes'
  162: 41 Equatable, 40 Hashable, 38 each Encodable and Decodable, mostly MetricKit's metrics -- a
  built table's record, pattern and 128-byte cache), +26 KB (ChatGPT, Claude), +3.9 KB (Ice Cubes),
  +1.2 KB (Sheets).
- `tools/scoreboard.py --tables build/oslift`, against main at 79a6697 run the same way (which
  gives main's committed report exactly): 3,338 conformances better, none worse, no new hazard,
  every one to a protocol 17.0 lacks and the layer writes -- FoundationModels'
  ConvertibleFromGeneratedContent 448, PromptRepresentable 237, InstructionsRepresentable 236,
  ConvertibleToGeneratedContent 231, SwiftUI's protobuf messages 194, USDKit's value types,
  Vision's request protocols -- 3,343 such tables in all. Hazards 42,451 -> 39,113,
  null-witness-table 10,944 -> 7,606; reached by an 18.6 floor 3,124 -> 2,835 (null-witness-table
  810 -> 521). The SDK's gap has every conformance already, so the table adds 36 there (15 built).
  Refused for a protocol the layer writes, by the log: 2,159 for requirements it leaves out, 692
  for an associated type among them, 1,807 for a base refused on its own account (SwiftUI's
  PropertyKey, GraphInput, ViewInput, ...). mklayer 13.37 -> 13.49 s, the conformance phase 0.88
  -> 0.92 s, peak 569 -> 577 MB.
- trylayer on that whole layer, left on the phone: all 25,340 conformance descriptors and 699 built
  results, correct. Handed the 43 MB report, which it reads from the top for every symbol, it had
  not finished after half an hour; a report cut down to the conformances' lines took minutes.
- `tools/oscheck.py`: no name added (zlib is linked; the class-constraint binds name the bases);
  everything present on 17.0 and 16.5, Charts' five absent on 15.0, as on main. packcheck of this
  tree's pack resolves on all three -- once baseline/ is in the worktree: without ios-15.0.json.gz
  there mkshim does not hold the fallbacks to 15.0 and writes StoreKit's SubscriptionPeriod ones,
  which call an initialiser 15.0 lacks. relaxcheck: every site as read on all three.
- The package, against the main session's latest, every other file of which is this tree's: the
  table +166,166 bytes (gzip, which the package's lzma does not shrink further), the pack +16,848
  (the report's code, over a page boundary), mklayer +352; the .deb 497,452 -> 669,430 bytes.

Not run: any app launched on this package -- the Claude app's own requirement lines, and whether
it now starts, are the main session's to see.

On the phone, in /var/jb/var/mobile/agent-sdkconform (182 MB): retprobe's rh-* files and tables
(--keep), recordprobe's records/ with the probe, its layers with and without the table and this
tree's pack, the scoreboard's kept inputs and layer under sb/ (with the cut-down report), an empty
sb-main/, discrete.log. Nothing installed, launched or killed.

## Protocols the layer writes with associated types, read coroutines, async witnesses (2026-11-07)

Of the conformances an app with an 18.6 floor reaches on 17.0 (`tools/introduced.py`), the layer
left 810 a zero word at b1820ec and 521 on main at 468a9af, whose tables of protocols the layer
writes took those without associated types. Main's mklayer, run again on the phone with the
installed tables, gives its committed report byte for byte; its log, by reason:

    a protocol the layer writes with associated types, or a      147   IntrospectableVisionRequest
      requirement it leaves out                                         31, JournalingSuggestions
                                                                        30, VectorizedChartContent
                                                                        13, EntityAction 9, ...
    Collection.subscript.read, a read coroutine (kind 5)           42
    AsyncIteratorProtocol.next() async throws                      29
    _ExpressibleByBuiltin*Literal.init (kind 2)                    30
    a base protocol with no name                                   10
    other                                                         263

**Measured** (swiftc -emit-ir and -S, the 27.0 SDK, `-target arm64-apple-ios17.0`; and on the
phone, 17.0's own descriptors read by a probe):

- *A base protocol's word.* Generic code loads a base's table at a fixed word, with no descriptor
  to import: `<R: VisionRequest>` reads CustomStringConvertible's table at word 1 and Hashable's at
  word 2, `<O: VisionObservation>` its CustomStringConvertible, Decodable, Encodable and Hashable at
  1 to 4, `<S: SearchCriteria>` AppIntents._IntentValue at 1 and Swift.Hashable at 2. That is
  swiftc's order of a requirement signature (TypeDecl::compare): the one nested less deeply, then
  by module, then by name, byte for byte. Main put the bases first in the order of their symbols'
  names, which for VisionRequest is PSHTb before Ps23...Tb, the other way round.
- *An associated type's name.* A mangled `A.Result` -- a generic type's field of type
  `[R.Result]`, which a Mirror or the type's own layout resolves -- is looked up by name in the
  protocol's descriptor, AssociatedTypeNames counted against its requirements of kind 7. The
  layer's descriptors had none, and no associated type requirements: those symbols spell the type
  first, and their spelling of the protocol is not the descriptor's
  (`_$s6Result6Vision0B7RequestPTl` for Vision.VisionRequest.Result, B counting the name before
  it).
- *An app's gap names no base.* Generic code imports a base protocol's requirement only where the
  app conforms a type of its own to the protocol, and the record probe's VisionRequest, imported for
  its Result, was written with no bases: its words 1 and 2 missing, and its class constraint, read
  off a base, left class-bound, so its `as? any VisionRequest` died. The SDK names every base.
- *A dispatch thunk is a witness.* A requirement's `Tj` loads the witness out of the table it is
  handed and branches with the same registers, so the layer's stub for it is called as the witness
  would be, an async one's `TjTu` a witness's async function pointer.
- *Read coroutine* (Collection.subscript.read's witness): `{ ptr, ptr } (ptr dereferenceable(32)
  %buffer, ptr %index, ptr swiftself %self, ptr %Self, ptr %table)`, an Int element stored into
  the buffer, `{ resume.0, buffer }` returned; String's two words, a type without storage nothing;
  the continuation `void (ptr, i1)` a ret.
- *Async witness* (AsyncIteratorProtocol.next()): `swifttailcc void (ptr %result, ptr swiftasync
  %ctx, ptr swiftself %self, ptr %Self, ptr %table)` -- nil written into %result (Int?: `store i64
  0; store i8 1` at 8; String?: 16 zero bytes; an empty type's: `store i8 1`), then `musttail call`
  of the context's second word with `swiftself null`: x22 kept, x20 zero. The table's word is the
  witness's async function pointer, `{ relative entry, 16 }`.
- *Collection on 17.0*: associated types Index (no default), SubSequence and Indices (defaults
  Slice<Self>, DefaultIndices<Self>); no default for startIndex, endIndex, subscript.read,
  subscript(bounds:), indices and index(after:), the last two's only in extensions constrained to
  the defaults; same-type requirements `Element == SubSequence.Element`, `Index ==
  Indices.Element`, `Indices == Indices.SubSequence`, `SubSequence == 11SubSequenceSl_AASlQZ`
  (SubSequence.SubSequence, the inner name the first substitution), `Indices.Element ==
  Indices.Index`, `Indices.Index == SubSequence.Index`.
- *AppIntents' StaticDisplayRepresentable* refines CaseDisplayRepresentable and
  TypeDisplayRepresentable, both exported, at addresses dladdr names neither of on 17.0.

**The descriptor** (mklayer_proto.c): the base protocols first, sorted as swiftc sorts them; then
the rest as their names run; then the associated types, found by the demangler's text and named in
AssociatedTypeNames. Where the gap lacks a base, `--sdk-conformances` has it: tools/mkshim.py adds
each protocol the SDK adds that has a base, as its requirements' prefix, `<protocol>P` (a type's
line ends in its kind letter, a protocol's in P, so conform_plan_sdk passes over it), and under it
each base requirement and the base's descriptor:

    6Vision0A7RequestP
    	SH	$sSHMp
    	s23CustomStringConvertible	$ss23CustomStringConvertibleMp

811 bases of 622 protocols, 176,981 bytes where the table was 166,166. Each one the gap lacks is
added to it as the app would have imported it, before the requirements are gathered; a protocol
the layer writes by its name spelled out (proto_written) finds its bases under its descriptor's
demangled text. The table is the installed package's only once it is built again.

**The table** (synthesise_layer in mklayer_conform.c), word for word with the descriptor:

    base protocol           the stand-in's own conformance to it, built as any other where this OS
                            declares it, or written here in turn
    associated type         read off the stand-in's members beside the requirements' texts, as for
                            this OS's protocols, where it meets what the associated conformances
                            ask; the texts of the protocols that refine this one too, since
                            VisionRequest's Result is named only by ImageProcessingRequest's
                            perform(on:orientation:) -> A.Result; EmptyView where one asks a View;
                            otherwise the conforming type
    associated conformance  the runtime's lookup, where the type is known here and conforms -- of
                            Self's own associated types, or of a base's as the stand-in's table of
                            that base answers it; refused where it is not
    anything else           the layer's dispatch thunk for it, bound in place, or by name where the
                            pack answers it; where the gap has none, nothing calls the requirement,
                            and the word is a stub the layer adds that reports (a sync one) or zero
                            (an async one, whose record would lead to a stub that aborts)

The record is planned before its words, so a cycle -- Assignables' Document and Page, each an
associated type of the other answered with the conforming type -- finds it rather than planning
it again until the depth runs out; refused, it is withdrawn with everything planned after it.
Main's version left method words zero; a dispatch thunk gives what the app's own call gets, and the
word can be called.

**Read coroutines and async requirements** (build_result): a read coroutine whose yield is Self or
an associated type -- of this table, or of a base's, Collection's Element being Sequence's --
yields the caller's buffer, zeroed, holding the value a built result would write through x8
(W_READ): "", zeros, an empty collection's singleton, nothing, a stand-in Optional's tag, or
what the pack's helper builds into it; refused over 32 bytes (read_fits). Nothing yielded owns
anything -- the singletons are immortal and the helper refuses a type with a reference -- so the
continuation is a ret. An async requirement's value is written by the same code, called from an
entry that moves x0 to x8 and resumes its caller through the context in x22 with x20 zero,
reached through an async function pointer of its own: AsyncIteratorProtocol.next() is nil.
IteratorProtocol's and AsyncIteratorProtocol's `mutating func next()` hand self inout, so a
stand-in that is not plain data no longer refuses them (INOUT_SELF).

**An empty collection.** For Collection the conforming type is its own SubSequence, as Substring
and ArraySlice are theirs, and its Indices are Range<Int> where its Index is Int: the empty range,
from the zero startIndex and endIndex are, whose Element and Index are Int and whose SubSequence is
itself (range_member), which is every same-type requirement on them. The same-type reader now reads
a term whose inner name is the outer one again (`AA`), and a member of the conforming type off the
table being built. 17.0's protocols name their bases by an address dladdr may not name: the
descriptor's own name and its module's are mangled and held to the address (protocol_name).

**Checked on the phone** (iPhone 11, 17.0, `/var/jb/var/mobile/agent-written`):

- `tools/recordprobe/run.py --table sdk-conformances=build/oslift/sdk-conformances.txt.gz`, every
  check as expected, the three new ones:

      written     true Vision.RecognizeTextRequest Vision.RecognizeTextRequest
                  Array<Vision.RecognizeTextRequest> "" true
      collection  0 0 0 0 SwiftUI.SectionConfiguration Range<Int> 0 0 true
      async       nil nil 0

  -- RecognizeTextRequest cast to `any VisionRequest`, handed to code constrained to it, its
  Result read through the table and by name as ResultBox's `[R.Result]`, which the runtime finds
  in AssociatedTypeNames, and its description and `==` read through the base words 1 and 2.
  Result is the conforming type: the probe imports no requirement that names it. SectionCollection
  iterated (nothing), indexed through its read coroutine, its indices the empty Range<Int>, a
  slice of it empty and its first nil; DockKit's TrackingStates' next() nil through
  AsyncIteratorProtocol and `for try await` over it done at once. With the installed table, which
  has no protocol lines, the written check dies (exit 255), VisionRequest written with Result alone
  and "refines nothing to read a class constraint from".
- trylayer on the probe's layer: 98 of 98; on four of its conformances by hand, 1 read coroutine,
  1 async requirement, 4 dispatch thunk words and 3 base words held to what they are; a report that
  misstates the read, the async value and a thunk's word fails all three.
- The whole SDK's layer, kept by the scoreboard: all 26,968 conformance records checked, in chunks
  of 2,000 of a cut-down report -- 1,278 results through x8, 104 read coroutines, 38 async
  requirements, 12,666 dispatch thunk words and 3,850 base and associated conformance words, every
  one correct.
- `tools/retprobe/run.py --apps --tables build/oslift`: against the accepted reports nothing worse
  in any app; ChatGPT 47 -> 46 hazards (IntentModes : SetAlgebra), Claude 50 -> 49
  (AttributedTextFormatting.EmptyDefinition<A> : AttributedTextFormattingDefinition, whose Body and
  Scope the layer's descriptor now has), Goodnotes 49, Ice Cubes 30 and Sheets 3 unchanged; the
  associated type requirements the apps import are protocol records now (15 in ChatGPT); trylayer
  998, 1,421, 590, 213 and 1,266 of as many.
- The scoreboard (`--tables build/oslift`), against main's report: 3,826 better, none worse, no new
  hazard. Hazards 39,113 -> 37,485, reached by an 18.6 floor 2,835 -> 2,641; null witness tables
  7,606 -> 5,978, reached 521 -> 327:

      reason at main                                  reached   answered   left
      a protocol the layer writes (associated types)     147       130      17
      Collection.subscript.read                           42        26      16
      AsyncIteratorProtocol.next()                        29        25       4
      _ExpressibleByBuiltin*Literal.init                  30         0      30
      a base protocol with no name                        10         0      10
      other                                              263        13     250

  Nine of the ten with no name now reach a reason further on -- the base is named, and another
  requirement has no answer; the tenth, OpenURLIntent : SystemIntent, whose base on 17.0 is
  AppIntents.AppIntent, still finds no name for it, which was not looked into further. 466
  associated type requirements are protocol records where they were left undefined. The
  conformance phase 0.93 -> 1.03 s, the run 14.15 -> 13.95 s, its peak 586 -> 584 MB.
  The report committed with this is of the tree merged with main again (18fc56a), main's empty Text
  answering 36 more: 37,449 hazards, the reached ones and the null witness tables as above.
- `tools/oscheck.py`: the four names the tables now ask for (both next() requirements, Collection,
  Range) on 17.0, 16.5 and 15.0, Charts absent on 15.0 as on main; packcheck of the pack built here
  resolves on all three; relaxcheck every site as read on all three.

**Left, and why.**

- *An app's associated types.* Read off members beside requirement texts, which for a protocol the
  layer writes are the gap's own: the scoreboard's gap has every requirement, an app's only the
  ones it imports. The record probe's Result is the conforming type for that reason. A table of
  each protocol's requirement texts is what would say more.
- *The builtin literal initialisers* (30): an `init(stringLiteral:)` takes its String owned and
  would have to release it, and ExpressibleByStringInterpolation brings a StringInterpolation's
  appendLiteral and appendInterpolation, which return nothing and have no default; an integer
  literal's value would be dropped for a zero. Not answered.
- *Collections whose Index is not Int* (13): DefaultIndices<Self> is the only Indices left, and its
  `indices` is built only in an extension constrained to it, which no table here reaches.
  MutableCollection's subscript setter (3) has no answer.
- *An async next() of a class's Optional* (4): built_answer refuses a class stand-in through x8.
- *Bases of protocols some supported OS has*: mkshim.py writes bases for the protocols no
  supported OS has (all_missing); one 16.x added and 15.0 lacks has none in the table.
- *Out-of-bounds reads.* An empty stand-in collection's subscript yields a value where the real
  one would trap; generic code reads only within startIndex..<endIndex, which is empty.

Not run: any app launched on these layers, and the package built with the new table, which are the
main session's.

On the phone, in /var/jb/var/mobile/agent-written (200 MB): the scoreboard's kept inputs and
layer under sb/, with the chunks trylayer read; rec/, the record probe and its layers; empty main/,
ret/ and sb2/; and the probe that read 17.0's descriptors (protosig, protosig2, protosig3).
Nothing installed, launched or killed.

## App extensions lifted: the launch path, a FIFO gate, and the daemon that hooks them (2026-11-08)

The gap this closes: app extensions were never lifted. An app built for a newer iOS carries
widgets, share and notification-service extensions, and the rest; each is its own Mach-O with the
app's iOS floor, linking the app's `Frameworks`, so each needs the same lift. liftd had never
logged one, and they died in dyld at launch -- the Claude and ChatGPT widgets, the Ice Cubes
widgets, the Goodnotes `WidgetExtension` (`WidgetKit`'s `TimelineProvider.relevance` missing;
`.ips` under `/var/mobile/Library/Logs/CrashReporter/`).

### How extensions launch on 15.0, 16.5, 17.0 (evidence)

Read from the three shared caches (`work/dsc-15.0`, `work/20F66__iPhone14,2`, `work/dsc-17.0`),
the device's `/sbin/launchd` and `/var/jb/basebin/gen/dyld`, and the live launchd state:

- An app goes FrontBoard -> `FBProcessExecutionContext` -> runningboardd's full job data, which
  reads the launch context's `executionOptions` (bit 0 -> `WaitForDebugger`) and
  `_additionalEnvironment` (-> the job's `EnvironmentVariables`). Those are oslift's two existing
  levers for apps.
- An extension goes through its host (chronod/ExtensionKit for widgets, pkd/PlugInKit for the
  rest). On all three OSes `-[RBLaunchdJobManager createAndLaunchWithIdentity:context:error:]`
  branches on `-[RBSProcessIdentity isExtension]` to `_createAndSubmitExtensionJob:UUID:error:`,
  which calls `+[OSLaunchdJob submitExtension:overlay:domain:error:]` and hands launchd
  `{type, handle, path(.appex), overlay}`. launchd builds the XPCService job from the **bundle's
  Info.plist** and spawns it via `xpcproxy`. It reads neither `executionOptions` nor
  `_additionalEnvironment` for this path -- which is exactly why the app's two levers never reached
  an extension.
- The overlay does carry environment: `instancePropertiesFromOverlay:` reads
  `overlay["XPCService"]["EnvironmentVariables"]` -> `setEnvironmentVariables:` -> `createInstance`
  `"envvars"`. Proof it reaches the process: `launchctl print
  pid/<chronod>/com.anthropic.claude.ClaudeWidgetExtension` already shows
  `EXTENSION_KIT_EXTENSION_TYPE` and `XPC_SERVICE_NAME` in `environment`, both overlay-supplied.
  launchd's env filter blocks `LD_LIBRARY_PATH` and eleven `DYLD_PRINT_*` names but not
  `DYLD_INSERT_LIBRARIES`, `DYLD_LIBRARY_PATH`, `DYLD_FRAMEWORK_PATH` or `DYLD_PRINT_TO_FILE`.

### The design

- `envhook.x` hooks `-[RBSLaunchContext extensionOverlay]` in runningboardd. For an extension that
  needs lifting and the user allows (keyed off the overlay's `XPCService.ProgramArguments[0]`, the
  `.appex` binary), it merges the app's lifted `DYLD_*` into the overlay's
  `XPCService.EnvironmentVariables` -- the same set an app of that bundle gets, keyed on the
  extension's own bundle id -- plus `DYLD_PRINT_TO_FILE` = the gate.
- The **gate** replaces the app's suspension. `DYLD_PRINT_TO_FILE` names a reader-less FIFO
  (`/var/jb/var/mobile/Library/oslift/launch-gate`). `dyld4::ProcessConfig::Logging` opens it
  `O_WRONLY|O_CREAT|O_APPEND` before mapping any library or binding any import, and the open blocks
  -- the same dyld window the app's `WaitForDebugger` gives. `getAMFI`=0xff makes the variable
  honoured; the FIFO is under `/var/jb/var/mobile`, which a checked-in process may write.
- `oslift_liftd` makes the FIFO at startup (`oslift_gate_prepare`), recognises a gated extension in
  its sweep (`.appex`, `oslift_extension_app`; the thread blocked on the gate,
  `oslift_gate_waiter`), builds/points the **containing app's** layer at the extension's links
  (`oslift_ensure_extension_layer`; `osliftgap` already walks `PlugIns`/`Extensions`, so the app's
  layer answers the extension's imports), hooks the extension's dyld exactly as an app's, and
  releases the gate (`oslift_gate_release` = `thread_abort`, which makes the blocked open return
  `EINTR`). An extension it cannot hook is released anyway -- worst case the ordinary unhooked
  crash, never a hang.

One predicate for both halves: `oslift_launch_needs_lift` (extension lifted when it or its app asks
for a newer OS), `oslift_extension_app` (the `.appex` -> its `.app`), in `dyldhook/oslift_needslift.c`.

### Verified

- Tweak builds, arm64 and arm64e: `make -C tweaks/OSLift package FINALPACKAGE=1`.
- The selectors the hooks add exist in all three caches: `-[RBSProcessIdentity isExtension]` /
  `xpcServiceIdentifier`, `-[RBSLaunchContext extensionOverlay]` / `_overrideExecutablePath` /
  `executablePath`.
- `tools/oscheck.py` against the 15.0/16.5/17.0 baselines: unchanged (the five `ABSENT` are the
  pre-existing Charts-on-15.0 protocol descriptors; this change adds no `dlsym` lookups).
- The gate, end to end on the iPhone 11 (17.0), without launching an app: `shim/ondevice/trygate.c`
  builds the real `oslift_gate.c`; a child blocks on the FIFO with the same `open` dyld makes,
  `oslift_gate_waiter` finds its thread, `oslift_gate_release` makes the open return `EINTR` (errno
  4), the child goes on. `PASS`, run trust-cached as root via `tools/runprobe.sh`.

Not run here: a real extension launch (the main session installs the build and opens Claude and Ice
Cubes, whose widgets iOS starts itself). After installing, the proof an extension was lifted and
kept running is in the logs:

- `/var/mobile/Library/Logs/oslift-liftd.log`: `extension of <app> ... waiting on the gate`, then
  `... hooked, released from the gate` for the widget's pid. (No gate line, or `could not release
  the gate`, is the failure to read.)
- `/var/mobile/Library/Logs/oslift.log` (the SpringBoard/runningboardd half): `lifting extension at
  <.appex path>`.
- The system log while the widget starts: the `xpcservice<...ClaudeWidgetExtension...>` process no
  longer aborts with signal 6 at once; no new `WidgetExtension`/`Widgets` `.ips` with a "Symbol not
  found ... built for iOS 18" / "Library not loaded ... MarketplaceKit" reason.

Left on the phone, in `/var/jb/var/mobile/agent-appex/` (my own dir): two stale probe FIFOs
(`probe-gate`, `probe-gate2`) and the `trygate` probe binary; `trygate` is also at
`/var/jb/usr/bin/trygate` with its `.entitlements`, trust-cached (`runprobe.sh`'s doing). Nothing
installed, launched or killed; the gate FIFO the daemon uses is made by the daemon, not by me.

## Every function stubbed, == of an empty stand-in, an empty Text, throwing first, a faster build (2026-11-07)

Changes made in the main session between the agents' merges, each checked on the iPhone 11 (17.0)
with trylayer on the five apps' layers (`tools/retprobe/run.py --apps`) and the apps launched.

**Functions written as data.** `stub_classify`'s code suffixes (and the copies in trylayer.c,
mkshim.py and resultcensus.py) lacked most kinds of function, so 26,000 of the 27.0 SDK's gap
against 17.0 were zero words in `__DATA`: 13,935 modify accessors (`vM`), 6,099 non-allocating
initialisers (`fc`), method lookup functions (`Mu`), initial-value expressions (`fi`), deinits
(`fd`), subscript setters and modifies (`is`, `iM`), read accessors (`vr`, `ir`), addressors (`au`,
`lu`), protocol witnesses (`TW`) and distributed thunks (`TE`). A call to one branched into data
with nothing logged, and no hazard was counted: the SDK's hazards went from 38,503 to 56,938 when
they were classified as code, before the typed defaults answered most of them. In the apps:
ChatGPT's three `fc` initialisers and `ContainerValues.subscript.setter`, the Claude app's two
DeviceHinge modifies and the same setter.

**`fc` returns self (`default:self`).** swiftc's IR for a class's non-allocating initialiser is
`ptr returned swiftself`: a subclass's `super.init` hands it self in x20 and gets the same object
back. The built-result path had given these a fresh instance of the stand-in's class, which is too
small for the subclass whose fields the caller goes on to set. The shared tail returns x20, which
is callee-saved across the reporter.

**`==` of a stand-in with no storage is true (`default:equal`).** Such a type has one value; its
Equatable table, comparing no bytes, already said equal, while its own `==` stub returned the Bool's
zero, so `ActivityStyle.standard == .standard` was false.

**An empty Text (`default:text`).** `Text(verbatim: "")` at a 17.0 target is
`{ i64 0, i64 0xe000000000000000, i8 0, ptr @_swiftEmptyArrayStorage }`: four registers. A stub that
set only x0 left x1-x3 as junk, and the Claude app's `Text(_:format:)` of a TimeDataSource came back
holding the stub's own name, which SwiftUI retained as the string's storage (SIGBUS in
`swift_bridgeObjectRetain`). ChatGPT imports the same initialiser.

**Throwing first.** `throw_plan` now takes a throwing function's stub even where a typed value was
possible (314 SDK-wide after the layout rules, ChatGPT's `SpeechAnalyzer.analyzeSequence(from:)`
among them): the error is the answer the function declares for not doing what it is asked, and a
made-up value says it succeeded. Four retprobe checks that used throwing functions to reach typed
tails now expect the error; trylayer holds those tails to their registers on other stubs.

**A faster build.** The pack's build went from 299 s to 151 s cold and 80 s warm, byte for byte the
same: `opaquestandin.declarations()` searched whole interfaces 26,000 times (75 s) and now looks
names up in an index; every swiftc answer is kept by the hash of its command line, its sources'
contents and the toolchain (`tools/swiftcache.py`, `build/cache/swiftc`); the forwards compile side by
side. The package went from 57 s to 40 s: under Apple's make 3.81 Theos turns its own cache off and
asked xcrun for each tool, and swiftc for its version, in each of 35 sub-makes; `theos-tools.mk` asks
once and hands the answers down. `gmake -j8` was no faster, and Apple's make loops under `-j`.

**The Claude app on screen.** With `OSLIFT_DUMP_UI=<seconds>` (`shim/ui_dump.m`) the pack logs the
app's scenes, windows, view controllers and views, and the layers SwiftUI drew in each hosting view.
On the build with the SDK's conformance table the Claude app stays up for the first time: its
logged-in drawer is built and the sidebar's hosting view drew, but the main pane's
(`Optional<DrawerPaneRoot<...>>`) has no layers at all. On the next build, with the written
protocols' tables, it faults after `QueryPackCursor<AnthropicTagged<Message, String>, ...>` does not
resolve: a generic over a parameter pack whose mangled name carries pack conformances (an agent is
on it). `ps` shows lifted apps in state T while they run and draw; it says nothing about them.

**Left.** `proto_base_descriptor` falls back on `"$s" + the base requirement's substitution + "Mp"`,
which is a symbol only for the standard library's short forms: the Claude app's layer binds
`$sP0D10Foundation03AppD0Mp` and `$sPAA0aD0Mp`, unresolved. A protocol the layer writes is
class-bound as written (bit 0x10000 clear) until that bind copies the base's bit, so one whose base
does not resolve, or that refines nothing, stays class-bound and a struct's cast to it fails. Not
changed without the phone to check it on.

## A pack's conformance in a type's name: HX, which 17.0's demangler stops at (2026-11-08)

On the build with the written protocols' tables the Claude app got into its logged-in UI and then
faulted (pc in libswiftCore, lr in Claude) right after

    [oslift] no type for {QueryPackCursor}y{AnthropicTagged}y{Message}SSG_{StoredStopPayload}SgQPAD
       {QueryRepresentable}12ClaudeModelsSS{QueryBindable}HpyHC_HC_AfGHpAeGHPyHC_HCHXg_G
       [name at Claude+0x573c650]

with no requirement lines after it. QueryPackCursor is sharing-grdb's `final class
QueryPackCursor<each QueryValue: QueryRepresentable>: QueryCursor<(repeat (each
QueryValue).QueryOutput)>`, and the name is QueryPackCursor<AnthropicTagged<Message, String>,
StoredStopPayload?>, read with docs/ABI/Mangling.rst and lib/Demangling/Demangler.cpp of
swift-6.4.0-RELEASE (the 27.0 SDK's swiftc is 6.4):

    {QueryPackCursor} y                       the bound generic's arguments start
      {AnthropicTagged}y{Message}SSG _        AnthropicTagged<Message, String>, the pack's first
      {StoredStopPayload}Sg QP                StoredStopPayload?, and the pack of the two
    AD {QueryRepresentable}12ClaudeModels     AnthropicTagged<Message, String> : QueryRepresentable,
      SS{QueryBindable}Hp y HC _ HC _         declared in ClaudeModels (retroactive), on the
                                              condition String : QueryBindable (Hp: the
                                              protocol's module)
    AfG Hp AeG HP y HC _ HC                   Optional<StoredStopPayload> : QueryRepresentable (Hp),
                                              on StoredStopPayload : QueryRepresentable (HP: the
                                              type's module)
    HX                                        the two as one pack conformance
    g_ G                                      a retroactive conformance, for requirement 0

A conformance its type's module and its protocol's module both do not declare is retroactive, and
swiftc spells it into the name of every generic type whose requirement it meets. Swift 5.9's
ASTMangler skipped a requirement whose conformance is not concrete, and a pack's is not; 6.0's
mangles it as `pack-protocol-conformance ::= any-protocol-conformance-list 'HX'`. The demangler has
had `HX` since release/6.0 and `HO` (an opaque type's dependent conformance) since 6.2; neither is
in swift-5.9-RELEASE or 5.10, whose `H` switch sends an unknown letter to demangleIdentifier, which
fails on the `H`. In 17.0's libswiftCore (work/dsc-17.0) there is no
demanglePackProtocolConformance, and popAnyProtocolConformanceList (0x18159c01c) takes four node
kinds, 0x18 and 0x2c-0x2e -- ConcreteProtocolConformance and the three dependent ones, 5.9's
numbering -- where 6.4's takes six; and on the phone the runtime itself says where it stopped (the
probe's `field`, below). The whole name fails. It is not a conformance the runtime cannot find: no
runtime reads retroactive conformances at all -- TypeDecoder builds a bound generic type from its
children 0 and 1, the nominal type and the arguments, in 5.9 and 6.4 alike, and
_checkGenericRequirements finds each conformance itself.

**The probe** (`tools/packprobe/`): three modules as the app has them -- PackLib for
swift-structured-queries and sharing-grdb (QueryRepresentable with its QueryOutput, QueryBindable,
String and Optional conforming, QueryCursor, QueryPackCursor and QueryValueCursor as classes,
QueryPack a struct over a pack), PackTypes for the app's types, and the probe itself declaring
`AnthropicTagged: @retroactive QueryRepresentable where Value: QueryBindable` -- built with the 27.0
SDK at a 17.0 target and for macOS from the same source. Its name is the app's byte for byte but
for the module, `9packprobe` for `12ClaudeModels`. A seventh check came of the survey below: a
QueryValueCursor over AnthropicTagged<Message, some QueryBindable>, PackTypes' opaque type, which
swiftc spells `x{QueryBindable}HD1_ADHO`. `tools/packprobe/run.py` runs each check in a process of
its own on the phone, 17.0 alone and with the pack inserted (the probe is linked -flat_namespace,
so the pack answers swift_getTypeByMangledNameInContext2 and its InMetadataState form, as for an
app), and holds each line to macOS 27's:

    check    macOS 27 (runtime 6.4)           17.0 alone        main's pack      this pack
    names    the 3 HX or HO names resolve     nil, nil, String  nil, nil, nil    as macOS 27
    pack     QueryPackCursor<...> hello ...   SIGSEGV           SIGSEGV          as macOS 27
    generic  QueryPackCursor<...> hello nil   the same          the same         the same
    value    QueryValueCursor<...> hello      the same          the same         the same
    field    pack QueryPack<...>              pack ()           pack ()          as macOS 27
    opaque   QueryValueCursor<...> opaque     SIGSEGV           SIGSEGV          as macOS 27
    unmet    nil nil                          the same          the same         the same

`generic` forms the type through its metadata accessor and no name, and `value` holds a retroactive
conformance 17.0 reads; both pass everywhere. 17.0 alone's `field` comes with the runtime's own
warning, `Node kind 24 "" - unexpected kind`: kind 24 is ConcreteProtocolConformance, which the
demangler had on its stack when it stopped at the HX. It answers the HO name with Swift.String, the
last type it read -- the reason swift_witness_scan.h's demangle fix exists. With main's pack the
probe's line for `pack` was the app's, `no type for {QueryPackCursor}y...HCHXg_G` and nothing
after it, and the fault (SIGSEGV, 139 run directly; run.py prints ssh's 255).

**The fix** (shim/mangled_tree.h, shim/mangled_rewrite.c). The reader now takes packs (`QP`),
expansions (`Qp`), every conformance operator (`HP`, `Hp`, a module after the protocol, `HC`, `HD`,
`HI`, `HA`, `HO`, `HX`) and retroactive conformances (`g` and an index), which the G or Qo after
them pops; none of these is a substitution. A retroactive conformance is never written, so every
name the writer writes is without them -- the neutral rewrite's too, which is the same type. The
runtime's override (`oslift_name_for_this_runtime`) sends a name to the reader where its one pass
finds a turned-down reference, as before, or HX or HO outside a reference: HX only after the end of
a conformance list (C, _, O, X) or an empty one (y), HO only after an HD, since `PHObject` holds HO
in PhotosUI's names. A name read and holding neither is remembered and left alone, unreported; one
holding them is answered with its rewrite, once each, and said:

    [oslift] a name this demangler cannot read -- a pack's conformance (HX) among its 1 retroactive
       conformance(s), which the runtime does not use -- is read without them [name at
       packprobe+0xf2da ...] {QueryPackCursor}y{AnthropicTagged}y{Message}SSG_...

A lookup costs what it did: 0.38 us for SaySiG and 0.56 us for a name with two references
through InMetadataState, with main's pack and this one alike, three runs each (tryunformable
`time`).

**Why a failed lookup gives up** (report_requirements). It said nothing where the name did not
read, or was not a generic type and its arguments; now it says which, and an argument that does not
resolve is named as written; a pack parameter's argument is resolved element by element, and a
pack requirement checked on each element (the key arguments of a signature with packs, shapes first,
are not built, so only a protocol requirement on a parameter is checked there). The probe's
`unmet` names, built at run time:

    [oslift] no type for {QueryPackCursor}ySi_QPG [name at a heap block ...]
    [oslift]    PackLib.QueryPackCursor has 1 requirement(s); with x = Pack{Swift.Int}:
    [oslift]    1. x : each PackLib.QueryRepresentable -- does not hold for element 1 (Swift.Int):
       no conformance is on record
    [oslift] no type for {QueryValueCursor}ySiycG [name at a heap block ...]
    [oslift]    its requirements are not read: the name could not be read past byte 10, in `c` at
       byte 9: an operator this does not read

and for a name that is one reference, `it is a type referred to alone, not a generic type and its
arguments`. Those heap names also crashed the report one run in three, with main's pack too:
addr_describe.c took a heap block whose second word led into an image for metadata, and
swift_getTypeName on it faulted in objc (OSLIFT_FAULT_REPORT: describe, then libswiftCore, then
libobjc). Metadata is now taken for metadata only where its first word agrees with the descriptor
-- 0x200 a struct's, 0x201 or 0x202 an enum's, 0x203 a foreign class's, a readable isa a class's;
30 runs of `unmet` with the pack, 10 crashes before and none after.

**The reader held to the runtime** (`tryunformable model`, which now writes names without their
retroactive conformances, counts what a read met, looks up a name whose generic parameters are
only in a retroactive conformance, and, for a name that resolves only rewritten, says so):

- 17.0's SwiftUI, 17.0 alone: 3,642 of 3,642 that resolve the same written back out (main's reader
  3,639: the three more are names with a pack or a retroactive conformance), 0 different.
- The probe as a dylib, 17.0 alone: its two HX names resolve only without their retroactive
  conformances, to the types macOS 27 gives, and its HO name is Swift.String as it stands and
  QueryValueCursor<AnthropicTagged<Message, String>> without (the model counts that apart, not as
  a different type: the original is no reference on a runtime that stops at the H); with this
  pack inserted all 22 the same; on macOS 27 all 22 the same, the HX and HO names among them.
- `tryunformable survey` built for macOS, over the 340 public frameworks in
  /System/Library/Frameworks (12 do not load in a plain process) and what they load: 737 images,
  640,152 names, 748 holding retroactive conformances (49 images), 724 of those that resolve the
  same without them, none different; four SwiftUI view types of ImagePlaygroundInternal are longer
  written out than a writer holds (16,384 references, every back-reference spelled), and are left
  as they are.

**How common.** Apple's frameworks, built with the same compiler: none of the 640,152 names holds HX
or HO. The Claude app's executable, from the decrypted dump at /var/mobile/Claude.decrypted (5
November, the size of the installed binary), by `tools/mangled.py <binary> --newer`: of 142,006
names in `__swift5_typeref` one holds either, the one at +0x573c650. The probe: 3 of 45. The other
apps and the Claude app's extensions are not dumped.

**Checked on the phone** (iPhone 11, 17.0, `/var/jb/var/mobile/agent-packnames`; main at 340e421
merged, the pack built from the merged tree):

- `tools/packprobe/run.py --pack build/oslift/liboslift.dylib`: every check as macOS 27, as above.
- `tools/retprobe/run.py --apps --pack build/oslift/liboslift.dylib --tables build/oslift`:
  ChatGPT, Ice Cubes and Sheets unchanged from the accepted reports; Goodnotes and Claude one each,
  `$s15Synchronization6AtomicVMn` pack -> zero-data, which f9d6724's pack built on the Mac gives
  too (its reports and this tree's, symbol for symbol the same); hazards 49, 45, 30, 3 and 49, as
  accepted; trylayer 1,008, 1,422, 590, 213 and 1,266 of as many.
- tryunformable `names` with main's pack and this one: the same answers in every case.
- `tools/oscheck.py`: no name added; everything present on 17.0 and 16.5, Charts' five absent on
  15.0, as on main. packcheck: every binding resolves on 17.0, 16.5 and 15.0. relaxcheck: every
  site as read on all three.

**For the main session.** The Claude app with this pack should log the line above for
`Claude+0x573c650` and no `no type for` for it, and get past the QueryPackCursor. For the other
apps: OSLIFT_DUMP_DECRYPTED=1 at a launch, then `tools/mangled.py <dump> --newer` on each image it
writes, the extensions' too.

**Left.** A name whose rewrite runs past 16,384 references is left as it is, with HX in it or not;
no shipped name with HX is near that. HO has been seen only in the probe. With any pack built on
the Mac, main's too, Goodnotes' and Claude's `$s15Synchronization6AtomicVMn` is zero-data where the
accepted reports have the pack.

On the phone, in /var/jb/var/mobile/agent-packnames (4.3 MB): the probe and its dylib,
tryunformable and main's, the packs it was run with (liboslift-main, -fixed, -fixed2, -fixed3),
the logs of the crash runs (u*.out, f.out, pack.out), and retprobe's emptied ret/, ret2/ and
retmain/. Nothing installed, launched or killed.

## iOS 16.5 on a device: Goodnotes 7.1.36 opens its documents (2026-11-17)

**The device.** iPad Pro (iPad14,3), iOS 16.5 (20F66), Dopamine 2.4.9. The tester's iPad of
2026-11-06, now driven directly. Its Goodnotes is 7.1.36, the iOS 26 variant (MinimumOSVersion
26.0). It ran the 2026-11-05 package, older than the Span fix, so its dyld failure was that one.
On 16.5, `jbctl proc_set_debugged`, the dyld patches (resolveSymbol `+0x14274`, makeSegmentsReadOnly
`+0x10b18` in the on-disk dyld) and the extension gate all work as on 17.0.

**What 16.5 needed, in the order Goodnotes reached it:**

- *The runtime relaxations never ran.* In a lifted launch on 16.5 the pack's initializer runs while
  dyld's image list ends at libSystem.B.dylib (874 images listed, libswiftCore not among them), so
  `swift_witness_patch.c` found no runtime and left it alone. A probe process with the same pack
  inserted finds it, so this is the lifted launch's order. The runtime is now also found
  through Int's metadata (`$sSiN`, a data symbol the shim does not interpose). With that, the
  witness, lookup, demangle and override patches are in, and the opaque type Goodnotes failed on
  (`flatMapLatest`'s result, whose requirements name `AsyncSequence.Failure` of every parameter)
  forms. `mangled_rewrite.c` now explains a failed opaque type: each argument alone, then the
  descriptor's requirements and underlying types.
- *Observation.* 16.5 has no libswiftObservation; the layer gave the `Observable` protocol
  descriptor zero bytes. `shim/oslift/Observation.swift` is a real implementation of the public ABI
  (the 20 public exports, mangled as 17.0's), re-exported by the pack. Verified on 16.5 by probe:
  tracking semantics, `is any Observable`, a generic type over an Observable built by name.
- *"17.0 has it, 16.5 does not."* The pack planned only what no supported OS exports, so every iOS
  17 API an app built for 18 calls unguarded was a stub on 16.5. That rule existed so that the pack
  would not replace 17.0's own implementations. But the layer already re-exports the OS's own for any
  import the OS has (mklayer_alias.c, "this OS before the pack"). So `mkshim.py` and `fallbacks.py`
  now plan what *any* supported OS lacks (`--only-absent-everywhere` restores the old rule): 299
  fallback symbols, up from 253. Hand-written, each a family rather than Goodnotes' calls alone:
  `AsyncStream`/`AsyncThrowingStream.makeStream`; the 14 `Array`/`ContiguousArray` AnyObject
  growth pre-specializations (`...FyXl_Ts5`); `ImageResource`/`ColorResource` and their UIKit and
  SwiftUI users (a CHOSEN_LAYOUTS row gives the stand-ins name+bundle storage); trait change
  registration on all four trait environments (16 overlay symbols over the Objective-C methods,
  built on `-traitCollectionDidChange:`); block-built trait collections; `LazyState` (installed as
  `State<Storage>`, the same layout); discarding task groups (emulated over ordinary groups, the
  OS's own used where it has them); `URL(string:encodingInvalidCharacters:)`.

**Checked.** Array growth and discarding task groups by iOS 18-target probes on 16.5 with the pack
inserted: right results, no leaks, errors propagated. packcheck: every binding resolves on 16.5 and
17.0. relaxcheck: every 16.5 site as read. Note that Homebrew ipsw 3.1.558 extracts a malformed
libswiftCore (cache-relative offsets), which makes relaxcheck report every site missing. Extract
with Xcode's `dsc_extractor.bundle` instead. Goodnotes' coverage on 16.5: 194 answered by the pack,
up from 143, and 77 hazards, down from 145. Accepted as `reports/com.goodnotesapp.x-16.5.coverage.json`.

**Left.** Reached and still stubbed, not yet fatal: SwiftUI's iOS 17 `CoordinateSpaceProtocol`
and `GeometryProxy.frame(in:)`, `Transition`/`AnyTransition(_:)`, `Text.foregroundStyle`, Core ML's
async `prediction(from:options:)`, and `GlobalActor.assertIsolated` (harmless as a stub). Some nib
images fail to load from the iOS 26 asset catalog. This build has not been run on the iPhone (17.0)
yet. The planner change and the new forwards are exactly the kind of thing to recheck there first.

## iOS 16.5: new notebooks and added pages in Goodnotes 7.1.36 (2026-11-17)

Both crashed; both now work on the iPad (verified through ios-mcp: the "Neues Notizbuch" sheet
creates and opens a notebook; "Seite hinzufügen" renders and adds a blank page).

- *New notebook: shape views with no layout.* `FillShapeView`, `StrokeShapeView` and
  `StrokeBorderShapeView` (iOS 17) were size-0 stand-ins. `frozenlayout.py` left them out because
  their interface spells field types through the struct's own typealiases and generic parameters
  the risky-name check could not match. It now expands a struct's own typealiases and compares by
  demangled text (`demangles_as`), so these are described: 152 types described, 21 left out.
  `AnyTransition(_:)` over the iOS 17 `Transition` structs and `Text.foregroundStyle` are now
  forwards (`transitions.{S,swift}`, `text_style.swift`) instead of stubs.
- *Added page: SwiftUI.Section's iOS 17 layout.* The SDK's `Section` initialisers are inlined
  into the app. With `#available(iOS 17)` folded to true they build
  `(header, content, footer, Binding<Bool>?)` (`isExpanded`, added in 17) and `unsafeBitCast` it
  to `Section`. 16.5's Section has three fields: 1016 bytes against 1033, and the cast's size
  check is a `brk #1`. Patching the instantiation's value witness size when the app looked the
  type up got past the cast. But types already laid out around the old size (a tuple of two
  Sections, 2032 bytes) then tripped AttributeGraph: "invalid size for indirect attribute: 1033
  vs 2032". So the size must be right when the metadata is laid out. `shim/layout_fixups.c`
  hooks `swift_initStructMetadata` and appends a table row's added fields to each instantiation
  of the row's type that has the older field count. The fields the OS reads keep their offsets;
  the trailing room is never read, nor copied or destroyed by the OS's witnesses. The hook goes
  through ellekit's `MSHookFunction`: SwiftUI's call is bound directly inside the shared cache,
  so an `__interpose` entry never saw it. It is installed only below a row's `added_in` major
  version, so it is a no-op on 17+. A new row is one line: the library, the descriptor, the
  version, the old field count, and the added fields' mangled types.
- Diagnostics added along the way: `OSLIFT_FAULT_CODE_WORDS` (the fault report's code window;
  it ends at pc+4), `OSLIFT_FAULT_TYPENAMES`, `OSLIFT_TRACE_LAYOUT`, and `OSLIFT_DUMP_CODE`
  (`shim/code_dump.c`: instruction words of an image at a header offset, for a helper outside the
  fault window).

**Left.** `traitOverrides` (get/set) and `UIMutableTraits.horizontalSizeClass` are still stubs,
and the `UIMutableTraits` Swift forward probably takes the existential with the wrong ABI (a
Swift protocol's existential is 40 bytes, not one word). Also still stubs:
`ContentMarginPlacement.automatic`, `CoordinateSpaceProtocol.named`/`GeometryProxy.frame(in:)`,
and `assertIsolated`. The iPhone (17.0) regression run is still to do.

## iOS 16.5: Goodnotes 7.1.36 library menus, text documents, Home (2026-11-17, later)

- *Document options (the chevron beside a name) crashed.* The options form uses `.listSectionSpacing`,
  which is @inlinable and spells `_TraitWritingModifier<ListSectionSpacingTraitKey>` into the app.
  The key is a `@usableFromInline internal` struct, outside the public interface, so the layer's
  record for it was 12 zero words (context kind 0) and no type over it could be formed. Goodnotes
  instantiates `_TraitWritingModifier`'s own `ViewModifier` conformance, so an `EmptyModifier` swap
  would hand that conformance the wrong metadata. Instead `shim/forwards/section_spacing.swift`
  makes the key a real `_ViewTraitKey`, published under SwiftUI's names (Value = Optional of an
  empty struct = the empty `ListSectionSpacing` stand-in's 1-byte Optional). `section_spacing.S`
  answers the environment value (nil) and `.custom`. **General lesson:** any `@usableFromInline`
  internal SDK type an inlined modifier names gets a zero record; the fix shape is a pack type
  aliased onto its descriptor.
- *Text documents crashed* on `-[WKWebViewConfiguration setWritingToolsBehavior:]`. tools/selgap.py
  walked `System/Library/Frameworks` without following symlinks. From the iOS 26 SDKs on, WebKit,
  JavaScriptCore, SafariServices, AuthenticationServices and BrowserKit are symlinks into
  `System/Cryptexes`, so the method stand-in table had **no** WebKit rows. With `followlinks=True`
  it adds 52 methods; the editor opens and typing works.
- *The "freeze" after Home* was a crash turned into a hang. A fault on the main thread entered
  fault_report.c, which (with `OSLIFT_FAULT_TYPENAMES=1`) called swift_getTypeName and deadlocked
  on a lock the faulting thread held. The reporter now has a 2 s `alarm` deadline that re-raises the
  signal. `OSLIFT_HANG_REPORT=<s>` (hang_report.c) logs the main thread's backtrace when it stops
  answering; it is what showed the deadlock.
- *Home with an untitled notebook open* shows Goodnotes' own sheet (`action_format_save_as`,
  `action_combine_to_document`, `action_delete_document`, all from its Localizable.strings). Home
  from a named document goes straight to the library.
- *traitOverrides* (trait_overrides.{m,S}): `UITraitOverrides` is resilient, so the getter writes
  through x8 and the setter takes an address. clang has no `swift_self`: it warns, ignores it, and
  the parameter lands in x3. `swift_context` is the attribute that lowers to x20. The forwards build
  now has `-Werror=unknown-attributes`.
- *Long-press on a document* lifts the cover but shows no menu. Goodnotes' `FoldersCollectionView`
  implements `collectionView:contextMenuConfigurationForItemAtIndexPath:point:` and answers nil, at
  the item's centre too, with no stub or zero-answered method reached on the way (probe:
  `com.oslift.probe-menu`). Whether the native app on iPad shows a menu here is not verified. Statsig
  is not the cause: its cache holds 327 fetched gates, and the "does not exist" names are absent
  from the server's set, not lost on lookup.

# The Charts conformances, and why they are the last ones left

Status: all seventeen conformance descriptors in the first Goodnotes gap are answered with real
tables, and the three Charts records are Swift in the pack (`shim/forwards/line_plot.swift`,
`shim/forwards6/builder_tuple.swift`, `shim/forwards/chart_scales.S`; the last section). What is
still the pack's mechanism is `typegen.IMPLEMENTED` and `shim/forwards/witness_table_bind.c`; the
phone writes the conformances of the other stand-ins (`mklayer_conform.c`). The sections run in the
order the work was done, so an early section's "not possible" can be undone by a later one; each
says so where it is.

Four of the stubs the build calls not inert belong to one feature. The app's math assistant inserts
function graphs -- `CachedMathGraphFunction`, `appendMathGraph`, `canInsertGraph`,
`addToExistingGraphs` are all in its text -- and iOS 18's Swift Charts is what draws them:

| symbol | kind | what reads it |
| --- | --- | --- |
| `$s6Charts8LinePlotVyxGAA12ChartContentA2aERzlMc` | conformance descriptor | `LinePlot<FunctionLinePlotContent>` going into a `Chart` |
| `$s6Charts23FunctionLinePlotContentVAA05ChartE0AAWP` | witness table | the conditional requirement of the one above |
| `$s6Charts12BuilderTupleVyxxQp_QPGAA12ChartContentAARvzAaERzlMc` | conformance descriptor | a graph with two or more functions on it |
| `$s6Charts12BuilderTupleVyxxQp_QPGAA8AxisMarkAARvzAaERzlMc` | conformance descriptor | the same, for the axis |

None of the three types is on iOS 17 and neither is any of the four conformances.

## nothing stands in front of them

A one-function graph goes through `LinePlot.init(x:y:domain:function:)`, which is a code stub: it
puts its name in the log and returns without writing, so the diagnosis is there, but it returns --
the conformance descriptor is read straight after it.

`BuilderTuple` has nothing in front of it at all. Every builder that makes one is
`@_alwaysEmitIntoClient`, so the app carries its own copy of the body, and the `#available(iOS 18)`
inside `ViewBuilder.buildBlock` folded against the app's own deployment target of 18.6 rather than
against the OS it is running on. The iOS 16 branch beside it -- `buildPairs`, which folds the pack
into nested `BuilderPair`s -- was never emitted. `BuilderEmpty` and `BuilderPair` are both on this
OS; the app simply has no code that reaches them.

What a zero word does here was read off the device: the app loads the descriptor from its `__got`,
calls `swift_getWitnessTable` and caches the answer with a release store. A conformance descriptor
of all zeros has conformance kind "witness table" and a relative pointer of zero, which resolves to
null, so the table is null and the first protocol call through it branches to a small address with
nothing in the log.

## what would answer them

`shim/forwards/witness_table_bind.c` can now bind a witness table the runtime builds from a stand-in's own
conformance, which is how `UInt128 : Hashable` is answered. That covers the one witness table here,
but not the three conformance descriptors: the app passes those to `swift_getWitnessTable` itself,
so the slot has to hold a descriptor, not a table.

A descriptor is available, though -- swiftc emits one for every conformance it compiles, and the
stand-in types already have `Mc` symbols of their own. So the shape of the answer is a stand-in per
conformance rather than per type: a type of the same generic shape, conforming to the same protocol,
with the app's slot bound to the descriptor swiftc emitted for it. The conditional requirement lines
up with the witness table beside it, because the app passes that table as the instantiation argument
for exactly that requirement.

That leaves what the conformance should *do*, which is a recipe per protocol rather than anything
derivable:

- The least that is well-formed is `var body: some ChartContent { ChartContentBuilder.buildBlock() }`
  -- `BuilderEmpty`, `@_alwaysEmitIntoClient` from iOS 16, so it compiles here against this OS's
  Charts. The graph comes out blank instead of crashing.
- `BuilderTuple` can do better: its stored property is the pack, so a stand-in of the same layout
  can expand it and hand it to the SDK's own `buildBlock`, compiled at this target so the
  `#available` resolves to `buildPairs` and the elements end up in a `BuilderPair` chain. That is
  the fallback the app would have taken had it been built for this OS.
- `LinePlot` could do better still, but not by forwarding: plotting a function is what iOS 18 added,
  and the iOS 17 way is to sample it and emit `LineMark`s. That needs the function and the domain,
  which are in a value the stubbed initialiser never wrote, so the initialiser has to be implemented
  and the stand-in given real storage first.

Blank is not much better than broken, so the order that pays is `BuilderTuple` first (a real
fallback exists), then `LinePlot` with storage and sampling, and the blank body only as the thing
that keeps a conformance well-formed while the rest is written.

None of it can be confirmed from here: the graph has to be inserted on the device.

## all seventeen, measured

The four above are one feature; the gap holds seventeen conformance descriptors in all.
`tryconformances` reports what each slot actually holds with the pack and the layer loaded, and
exits non-zero when any of them is a zero word:

    12 zero      from the layer -- 6 SwiftUI, 5 MetricKit, 1 StoreKit
     5 absent    from the layer -- 3 Charts, 2 Swift stdlib

That split is not arbitrary. **The 12 the layer zeroes are exactly the 12 the app references
weakly**, and the 5 it leaves alone are the strong ones, which the pack stubs instead -- an image
with an undefined strong reference does not load at all.

| module | conformance | reference |
| --- | --- | --- |
| Charts | `BuilderTuple : ChartContent`, `: AxisMark`, `LinePlot : ChartContent` | strong |
| Swift | `DiscontiguousSlice : Collection`, `DiscontiguousSlice.Index : Equatable` | strong |
| SwiftUI | `_TaskModifier2`/`_TaskValueModifier2 : ViewModifier`, `GlassEffectContainer : View`, `GlassButtonStyle`/`GlassProminentButtonStyle : PrimitiveButtonStyle`, `_TagTraitWritingModifier : _ViewTraitKey` | weak |
| MetricKit | `MetricReport`/`DiagnosticReport : Encodable, Decodable`, `CallStackTree : Encodable` | weak |
| StoreKit | `Transaction.Offer.PaymentMode : Equatable` | weak |

**Zero and absent are both wrong here, which is what makes this different from an ObjC class.**
A weak class reference has a right answer -- nil, which the app's own availability check reads --
so inventing one is harmful. A conformance descriptor has no such answer: zero gives a non-null
descriptor whose table resolves to null, and absent gives a null descriptor pointer to
`swift_getWitnessTable`. Neither is a path the app can take. Only a working descriptor is.

So nothing here should be changed on the theory that one failure mode is tidier than the other.
What is true today, and worth stating plainly: **none of the seventeen is reached in an ordinary
run.** The app opens a notebook through `goodnotes6://x-callback-url/notebook/new` and survives
with all twelve zeros in place. They are faults waiting on a feature -- the math graph for the
Charts three, Liquid Glass styling for the SwiftUI six, diagnostics upload for MetricKit, an
offer for StoreKit, `RangeSet` subscripting for the stdlib two.

Writing one needs `swiftc`: a stand-in type of the same generic shape conforming to the same
protocol, so the slot can be bound to a descriptor the compiler emitted. That puts it in the pack,
not the layer, and is the one place "generated on the phone" does not hold. Each also needs a
device check that exercises its feature, and for the Charts three that means inserting a math
graph by hand -- which is why they are last rather than merely unfinished.

## one of them answered

`typegen.IMPLEMENTED` already had the whole mechanism, built for `Swift.UInt128 : Hashable`: it
writes the type out, conforms it, and publishes the compiler's `Mn` **and** `Mc` under the app's
names, so the descriptor's type reference and the app's metadata end up being the same symbol.
`SwiftUI.GlassButtonStyle : SwiftUI.PrimitiveButtonStyle` is now in it:

    public func makeBody(configuration: Configuration) -> some SwiftUI.View {
    	SwiftUI.Button(action: configuration.trigger) { configuration.label }
    }

A style's whole job is `makeBody`, so this is a real fallback and not a blank -- the button draws
and fires, without the glass -- and the type has no stored properties, so the size hazard typegen
warns about does not apply. `trywitness` asks the question that decides it:

    descriptor    [45273 2172 0 196608]   real, not zeros
    witness table 0x209790870             non-null
    witness[1]    0x1044a30b9             real code

Two things learned doing it, both of which shape the remaining sixteen:

- **`conformances()` keys generic types with their parameters** -- `Charts.LinePlot<A>` -- while
  `plan_types` looks them up as `Charts.LinePlot`. So generic conformances have never matched, and
  `UInt128` worked only because it is not generic. The Charts and SwiftUI generics need that key
  normalised before an entry for them does anything.
- **A conditional conformance has to be written as a constrained extension.** `struct S<A: P>: Q`
  emits an *unconditional* conformance; the app wants
  `<A where A: ChartContent> LinePlot<A> : ChartContent`, which comes from
  `extension S: Q where A: P`. Confirmed by compiling both and demangling. The difference matters
  because the app passes a witness table as the instantiation argument for exactly that
  requirement.

`GlassProminentButtonStyle` looks like the same one-line job and is not: the app imports its `Ma`
and `Mc` but no `Mn`, and a stand-in is planned off the nominal type descriptor. An entry for it
would never be reached, so typegen now reports any `IMPLEMENTED` name it could not plan rather
than letting configuration that reads as a fix behave as a comment.

## ten of seventeen

Fixing that generic key -- in `conformances()` *and* in `resolve_conformances`, which matched the
compiler's output the same way and so built generic conformances and then silently published none
of them -- took it from one to ten. Each verified with `trywitness` to instantiate a table with
real code in it:

| module | conformance | what the stand-in does |
| --- | --- | --- |
| SwiftUI | `_TaskModifier2`, `_TaskValueModifier2`, `_TagTraitWritingModifier : ViewModifier` | `body(content:)` hands the content back: the view renders, the modifier does nothing |
| SwiftUI | `GlassEffectContainer : View` | an empty body -- blank where the glass would be |
| SwiftUI | `GlassButtonStyle : PrimitiveButtonStyle` | a plain `Button`: draws and fires, without the glass |
| MetricKit | `MetricReport`, `DiagnosticReport : Encodable, Decodable` | synthesised over no stored properties |
| StoreKit | `Transaction.Offer.PaymentMode : Equatable` | synthesised; two zero-byte values really are alike |

**Why this is safe to ship where the ObjC alias was not.** A weak class reference had a working
answer already -- nil, which the app's own availability check reads -- so inventing a class
destroyed a fallback. A conformance has no such answer: a zero descriptor is a guaranteed null
table and a branch to a small address. A real table can only match or beat that, so the trade is
one-directional in a way the class case was not.

## why Charts is still zero, in the linker's words

The three Charts conformances cannot be built this way at all, and the attempt is worth keeping:

    "static (extension in Charts):Charts.ChartContent._collectChartContent(...)",
        referenced from: protocol witness for ... : Charts.ChartContent in osliftforwards
    ld: symbol(s) not found

`_collectChartContent` is a requirement the newer SDK's `ChartContent` has. The SDK does not hand
out its default implementation, and iOS 17.0 does not have the symbol at all -- `zgrep` over the
17.0 baseline finds nothing. **The protocol's requirement list changed between the SDK the pack is
compiled against and the OS it runs on**, and a witness table is laid out by that list, so there
is nothing to compile a conforming type against.

That is a different problem from everything else in this file, and it is what makes the Charts
three research rather than work. The options are a conformance built by hand at runtime against
the OS's own protocol descriptor -- the shape `shim/forwards/cgrect_hashable.c` gets closest to --
or nothing.

`DiscontiguousSlice` is blocked differently: `: Collection` is unconditional but the *type*
carries `Base: Collection`, which typegen cannot express, and a real `Collection` needs real
storage. Its `Index` is a nested type, so a flat stand-in's parent chain would be wrong.

## twelve, and the two that were only plumbing

`GlassProminentButtonStyle` and `CallStackTree` were refused above for a reason that turned out to
be a limitation rather than a fact. A stand-in is planned off the nominal type descriptor and the
app imports neither of theirs -- but **the descriptor is ours to emit and nothing imports it**, so
nothing was stopping the type being written and the two symbols that really are missing, the `Ma`
and the `Mc`, being published off it. `plan_types` now synthesises the descriptor symbol to hang
such a type on, and both use shapes already proven here.

    12 real, 5 zero, 0 absent

The five left are blocked on substance:

| | |
| --- | --- |
| `BuilderTuple : ChartContent`, `: AxisMark`, `LinePlot : ChartContent` | the protocol's requirement list differs between the SDK and the OS |
| `DiscontiguousSlice : Collection`, `.Index : Equatable` | a type-level `Base: Collection` constraint, real storage, and a nested type |

For the Charts three the only route left is building the conformance descriptor **at runtime**,
against the OS's own protocol descriptor, so the requirement count comes from the device instead
of the SDK. That is a different mechanism from everything in this file: the app reads the
descriptor out of its `__got`, so the slot has to be pointed at memory we construct, with the
protocol and type references as relative *indirect* pointers -- a plain relative pointer cannot
reach the shared cache from a heap allocation, which is the 2 GB problem: a 32-bit offset
cannot span the heap and the shared cache. The conditional requirement and the generic witness pattern are the hard parts, and
nothing about it can be confirmed without inserting a math graph.

## the runtime-built conformance works, and the OS fills in the rest

The paragraph above is wrong in one detail and too pessimistic in another. Both were found by
building the thing.

**The type reference is not an indirectable pointer.** A conformance descriptor's `Protocol` field
is a `RelativeIndirectablePointer`, so its low bit is what says the offset leads to a pointer.
`TypeRef` is a union of *direct* relative pointers, and an indirect type reference is a plain
offset to a pointer slot with `TypeReferenceKind` 1 in the flags doing the work instead. Setting
the low bit there, as the paragraph above suggests, shifts the runtime's load one byte and it
reads a pointer assembled from two halves:

    FAULT signal 11 reading 0xc400000001b1a0b9 at pc 0x1b188eea4
      pc is in /usr/lib/swift/libswiftCore.dylib +0x3bbea4

`0x1b1a0b95c` is `Swift.Int`'s descriptor and `0xc4` is the first byte of the next slot, so the
faulting address names the bug exactly. `cgrect_hashable.c` already had this right; the prose did
not.

**The requirement list does not have to be known at build time, and the OS answers most of it.**
`tryconfdesc` reads the trailing structures off conformances the compiler emitted, and the
constant that matters is in the generic witness table:

    generic witness table: 0 words, private 0 words, instantiation required, instantiator 0x0

`WitnessTableSizeInWords` is **zero** in a compiled resilient conformance -- the runtime sizes the
table from the protocol descriptor it finds on the device. Nothing in the descriptor encodes how
many requirements the protocol has, which is exactly the property that makes a hand-built one
OS-independent rather than per-OS.

`tryprotoreqs` now also reports which requirements carry a default implementation, and
`tryruntimeconf` assembles a descriptor from nothing against `SwiftUI.View` -- 6 requirements on
iOS 17.0, 3 of them defaulted -- supplying witnesses for only the three that have none:

    3 have a default; witnessing 3 of 6: 0 1 5
    witness table 0x20978f150
      requirement 0 -> 0x102a2c848  ours, as given
      requirement 1 -> 0x102a2c850  ours, as given
      requirement 2 -> 0x1bd6475e8  the OS's default, filled in for us
      requirement 3 -> 0x1bd6475ec  the OS's default, filled in for us
      requirement 4 -> 0x1bd6475f0  the OS's default, filled in for us
      requirement 5 -> 0x102a2c858  ours, as given

The three filled slots hold addresses inside SwiftUI's image in the shared cache, and they match
the defaults read independently out of the protocol's own requirement array. So this is not a
"the table instantiated" check: the OS's code is in the slots that were deliberately left empty,
verified against addresses obtained a different way. A control run that witnesses all six passes
too, which is what separated this from a layout mistake when the first attempt crashed.

What that buys for `ChartContent` on iOS 17.0: of its 5 requirements, `_layoutChartContent` and
`_renderChartContent` are defaulted and come free. Three must be supplied -- the `Body`
associated type, its `ChartContent` conformance, and the `body` getter. The three iOS 26
requirements never arise, because 17.0's list does not contain them, which is the whole reason a
descriptor built from the device works where a compiled one cannot.

The mechanism is generic C with no SDK and no `swiftc`, so it belongs in the shim on the
compiled-once side of the architecture line.

**What is still not done, and is not mechanism.** `LinePlot`, `BuilderTuple` and
`FunctionLinePlotContent` do not exist on iOS 17.0 at all -- descriptors, the function-plot
initializer and a `FunctionLinePlotContent : ChartContent` witness table are all in the gap. That
is the iOS 18 math-graph feature, not a conformance to patch, and a `body` that draws anything
has to sample the function and emit marks that 17.0 does have. `BuilderTuple`'s two conformances
are also conditional *and* parameter-pack, so their descriptors need conditional requirement
descriptors and pack shape descriptors, neither of which `tryruntimeconf` exercises yet. The
honest position is that the blocker recorded above is lifted and the remaining work is a feature
port whose verification ceiling is still a math graph on the screen.

### the conditional requirements turn out not to be needed

`tryruntimeconf --generic` conforms `Swift.Array<Int>` -- a generic instantiation -- through a
descriptor that declares **no** conditional requirements, and the table builds with the OS's
defaults filled in exactly as for the non-generic case. So the conditional requirement
descriptors and the pack shape descriptors called the hard parts above do not have to be
synthesised at all on the path the app uses.

They exist for dynamic conformance *queries*: `swift_conformsToProtocol` checks them before
answering. The app does neither -- it loads the descriptor from its `__got` and calls
`swift_getWitnessTable` itself, which is why `oslift_bind_conformances` cannot reach these and why
the conditional list is never consulted. Declaring none is also fail-safe rather than fail-unsafe:
a registered conformance with no conditions answers a query more permissively, not with a crash.

That removes the parameter-pack conformance work for `BuilderTuple` entirely, which was the
largest unknown left in the mechanism.

### what iOS 17.0 gives a body witness to work with

| | |
| --- | --- |
| `Charts.AnyChartContent` | present, 12 exports -- a valid `Body`, and its own `ChartContent` conformance answers the associated conformance requirement |
| `Charts.LineMark` | present, 9 exports |
| `Charts.ChartContentBuilder` | present, 6 exports |
| `Charts.BuilderTuple`, `Charts.LinePlot` | absent |

So a `body` that samples the function and emits `LineMark`s is buildable out of types this OS has,
and `Body = AnyChartContent` needs nothing invented. The app only ever instantiates
`LinePlot<FunctionLinePlotContent>` -- the initializer in the gap is constrained to that one
element type -- so the witness does not need generic machinery either.

**The next unknown is the witness calling convention.** A protocol witness is
`@convention(witness_method)`, which passes `Self`'s metadata and the witness table alongside the
declared arguments, and Swift has no way to spell that convention for a function written by hand.
Whether a plain function can be installed directly, or needs a register-shuffling trampoline of
the kind `thunkgen.py` already records for the async forwards, is not yet measured -- and it is
the last thing that could invalidate this route.

### a hand-written witness needs no trampoline

Measured rather than assumed, because this was the last thing that could have invalidated the
route. `tryconvention` builds a `Swift.Int : Swift.Equatable` conformance -- Equatable because it
has exactly one requirement and no default, so the table is entirely ours -- installs a C function
as its witness, and has a Swift generic `a == b`, compiled alongside, call through it. The witness
is declared with six arguments although the requirement has three, so whatever the caller leaves
in `x0..x5` can be read:

    Swift's a == b answered false after 1 call(s) into the witness
      argument 0 = 0x16cf778a0      &a, the left operand
      argument 1 = 0x16cf77898      &b, the right operand
      argument 2 = 0x20b5a77f0      Swift.Int's metadata
      argument 3 = 0x20978f150      our witness table
      argument 4 = 0x20978f158      unrecognised
      argument 5 = 0x102e8c430      unrecognised

Both values are 7 and the witness returns false on purpose, so the answer can only have come from
the witness. `@convention(witness_method)` puts the declared arguments first, then `Self`'s
metadata, then the witness table; arguments 4 and 5 are leftovers of the dispatch -- the table's
second word and the witness's own address. A function written by hand can therefore be installed
directly and read its arguments positionally, and the register-shuffling problem `thunkgen.py`
records for the async forwards does not recur here.

### where the route stands

| | |
| --- | --- |
| a descriptor assembled at runtime against the OS's own protocol | works |
| requirements left unwitnessed, filled from the OS's defaults | works, verified against addresses read independently |
| a generic instantiation, with no conditional requirements declared | works |
| a plain C function as a witness, called by Swift, answer used | works |

That is the whole mechanism, and it is generic C with no SDK and no `swiftc`, so it sits on the
compiled-once side of the architecture line and costs nothing per OS version. It also means the
verification ceiling for this work is **not** "the table instantiates", which was the standard
that let the ObjC alias through: Swift's own dispatch calling into our code and using the result
is checkable without the feature being on screen.

What is left for the Charts three is a feature port, not mechanism: `LinePlot`,
`FunctionLinePlotContent` and `BuilderTuple` do not exist on iOS 17.0, so their layouts, the
function-plot initializer and a `body` that samples the function and emits `LineMark`s all have to
be written. That part does want `swiftc`, and the storage layout is ours to choose because the
initializer is ours to supply.

## all seventeen

    conformances: 0 zero (a null table on use), 17 real, 0 absent

The last two were the stdlib pair, and they needed none of the runtime machinery above. Measured
first, which is what decided it: `Collection` has 24 requirements on iOS 17.0, and swiftc compiled
against the iOS 27 SDK emits **24** resilient witnesses for a conformance to it. The lists agree,
so unlike `ChartContent` there is nothing to build on the device -- the conformance compiles.

What blocked them was never the ABI, it was two things typegen could not express:

- **A constraint on the type.** The app asks for an *unconditional* `DiscontiguousSlice<A> :
  Collection`, which only comes from `struct S<A: Collection>: Q`, never from a constrained
  extension -- the opposite of the Charts case recorded above. `IMPLEMENTED` entries can now
  spell their own generic clause.
- **A member type.** `DiscontiguousSlice.Index` is imported as a member, so a flat stand-in's
  parent chain would be wrong and the alias would name a symbol nothing imports. Nested specs are
  now emitted inside their parent and their symbols hang off its prefix, which produces exactly
  the shape the app spells: compiling `struct OsliftDS<Base: Collection> { struct Index }` gives
  `$s8osliftds8OsliftDSV5IndexVyx_GSQAAMc`, the same shape as
  `$ss18DiscontiguousSliceV5IndexVyx_GSQsMc`.

`Index` also needed an `inherits` override: `Collection` requires its `Index` to be `Comparable`,
while the conformance the app imports is the `Equatable` one, so the declaration names Comparable
and the Equatable descriptor swiftc builds alongside it is what gets published.

**What these conformances say, and why it is not a placeholder.** Neither `RangeSet` nor
`DiscontiguousSlice` exists on iOS 17.0, and neither does the `Collection` subscript that makes a
slice -- all in the gap, and publishing a type off its nominal descriptor does not publish its
members. So the app cannot build a non-empty slice whatever is written here. What it can be given
is a *valid* Collection rather than a null witness table, and over storage that cannot be filled
the only valid one is the empty collection: `startIndex == endIndex`, count 0, iteration yields
nothing. Subscripting an empty collection or advancing past its end are programmer errors on any
Collection, so trapping there is the correct implementation rather than a stub -- no index of this
type is ever valid. And the `Index` is zero-sized, measured on device, so it has exactly one
value: `==` always answering true is forced, not chosen.

    DiscontiguousSlice<Array<Int>> : Collection        24 of 24 witnesses, slot 0 ours
    DiscontiguousSlice<Array<Int>>.Index : Equatable    1 of 1 witnesses, slot 0 ours
    Index size 0 stride 1

One more thing had to give way: a conformance descriptor typegen publishes was *also* being
stubbed, and the alias and the stub are two definitions of one symbol. That had never come up
because every conformance published this way until now was weak, and a weak one never enters the
stub plan at all -- null is a valid answer for it. These two are strong. Only descriptors are
excluded from stubbing, not witness tables: swiftc emits no static table for a conformance to a
resilient protocol, so a `WP` target keeps its stub for the runtime bind to write over, which is
how `UInt128 : Hashable` is answered.

Regression, on device, over a cleared layer cache so the cold path is included:

    conformances      17 real, 0 zero, 0 absent
    app               alive through a deep-link document open, diagnose clean, 166 log lines
    layer binds       31 of 31
    Charts            4 of 4 built
    trystandins 14/0, trygenericlayer 5/0, tryclasslayer 4/0, tryprotocols 2/0,
    tryobjcclasses 5 nil 3 real 0 wrong, trychartslive and tryslice both green
    packcheck         resolves on both iOS 17.0 and iOS 16.5

What remains in the pack that a zero word makes live is three things, none of them a conformance:
the two async function pointers Phase 5 is about, and `UInt128 : Hashable`'s witness table, whose
stub the runtime bind overwrites at load -- the report counts the stub, not the outcome.

## real conformances, and a graph that draws (Phase 8)

"Real" above meant a well-formed table. For the Charts records that was BuilderEmpty's witnesses,
which draw nothing, and the reach of that turned out to be wider than the curves. Read off the
7.1.30 binary:

| record | reached from, with no availability check |
| --- | --- |
| `LinePlot.init(x:y:domain:function:)` | 0x100fa2680, 0x100fa30f8, 0x100fa32cc -- every one passes `domain: nil` |
| `BuilderTuple : ChartContent` | the chart's content (0x100f9f520), the block of plots (0x100fa02e0), each plot with its highlight (0x100fa2778) |
| `BuilderTuple : AxisMark` | the axis marks (0x100fa0df4) |

Everything in a graph sits in a BuilderTuple, so a graph drew none of its content whatever the plots
did. And the layer's BuilderTuple stand-in has no storage, while the app sizes the buffer it builds
one in from the metadata.

**The conformances compile after all.** The reason given above -- the SDK's `ChartContent` has 8
requirements and 17.0's has 5 -- does not stop a resilient conformance. Each witness names its
requirement descriptor and the runtime places it by finding that descriptor in the protocol on the
device. The three iOS 26 descriptors are weak imports that bind to null on 17.0, and 17.0's
instantiation skips a null requirement (the measurement behind mkshim's `NULL_SUFFIXES`). What the
linker refused was a symbol missing from the 16.5 SDK the pack links against, so `OSLIFT_UNDEFINED`
answers it. The linked descriptor, read back out of the pack:

    LinePlot : ChartContent, 8 resilient witnesses, 0 conditional requirements
      Body, Body : ChartContent, body, _layoutChartContent, _renderChartContent   bind to Charts
      _makeChartContent, _chartContentCount, _collectChartContent                 weak, flat lookup

So the three records are Swift now, and charts_conformances.c builds only FunctionLinePlotContent's
table, which nothing draws through:

- **`shim/forwards/line_plot.swift`** -- a LinePlot with storage. Its body samples the function
  into LineMarks, one series per plot (two unseried groups join into one line), breaking the line
  at NaN and at poles as iOS 18's plot does. 257 samples, from a comparison with macOS 27's own
  plot that the file records.
- **`shim/forwards/chart_scales.S`** -- `domain: nil` means the chart's x scale, which a
  ChartContent on 17.0 cannot read. These forward `chartXScale(domain:type:)` and
  `chartYScale(domain:type:)` to Charts after noting the domain. Like swift_runtime_v2.c's, they
  define symbols 17.0 has, so they stand in front of Charts' own for every Charts user in the
  process, with every argument register passed through. The limit: the domain is the most recent
  one set, not the chart's own.
- **`shim/forwards6/builder_tuple.swift`** -- the SDK's frozen layout, and both conformances fold
  the elements through `buildPartialBlock(accumulated:next:)`, the path an iOS 17 build takes.
  Unconditional with casts, so nothing depends on 17.0 processing a pack-shaped conditional
  requirement.

Checked on macOS 27, which has both natively: the stand-ins draw Goodnotes' chart shape (nil domain,
scales through the trampolines, foregroundStyle and lineStyle, a 10 pt highlight, a pole)
indistinguishably from Charts' own. BuilderTuple is pixel-identical to the native BuilderTuple and
BuilderPair paths for chart content and for axis marks. None of it has run on the phone yet.

`tools/reachable.py` had filed the LinePlot initialiser under "cannot be called at all on this OS:
its owner Charts.LinePlot is not on this OS". That holds for a member that needs a receiver, not for
an initialiser, which is how the app gets one.

The `DiscontiguousSlice` above, an empty collection while the members that fill one were stubs, is
`shim/forwards/range_set.swift` now, with RangeSet: neither type is `@frozen`, so a stand-in with
its own storage is sound once its signatures are lowered as a resilient type's.

# The layer: what mklayer writes, and how it is checked

This is the entry to the on-device generator. The pack (`liboslift.dylib`) is built once per SDK
on the Mac; the layer is built on the phone for each app, from the gap the phone computed for that
app, and inserted ahead of the pack. `docs/ondevice-records.md` is the dated log of how each piece
came to be; the other `ondevice-*.md` files describe one subsystem each:

- [ondevice-generation.md](ondevice-generation.md) -- writing a Mach-O with no compiler: stubs, the export trie
- [ondevice-gap.md](ondevice-gap.md) -- computing the gap on the phone
- [ondevice-aliases.md](ondevice-aliases.md) -- re-exports, and what is left to compile
- [ondevice-typedesc.md](ondevice-typedesc.md) -- type descriptors written by hand
- [ondevice-frozen.md](ondevice-frozen.md) -- stand-ins with the real size of a `@frozen` type
- [ondevice-launch.md](ondevice-launch.md) -- launching an app on a generated layer

A gap is not a list of functions. `mklayer` sorts each symbol into the kind of definition it needs
(the same classification as `tools/mkshim.py`'s `classify()`), and getting that wrong fails quietly
in both directions: a data word defined as code crashes when something calls it, and a function
defined as a zero word reads back fine and branches to nothing.

## The command

The daemon runs, in order, `osliftgap` (the gap), `mkstubdylib` (an empty or re-exporting dylib for
each library the app needs and this OS lacks), `osliftfamily` (rename families applied to the gap),
and then `mklayer` with these arguments (`dyldhook/oslift_build.c`):

    mklayer <layer> --zero --derive-standins --protocols --objc-classes
        --alias reexports.txt --alias renames.txt --opaque-self opaque-self.txt
        --opaque-protocols opaque-protocols.txt
        --requirements generic-requirements.txt --frozen-layouts frozen-layouts.txt
        --imports imports.txt --overrides pack-overrides.txt
        --families rename-families.txt --equivalents equivalents.txt
        --c-variables c-variables.txt
        --libs libs.txt --provided-by liboslift.dylib --cdhash <file> --report coverage.json
        [--family-alias family-aliases.txt] < gap.txt

`--provided-by` dlopens the pack and leaves any gap symbol it resolves, except a stub the pack
only logs from, which the layer answers better. The layer signs itself (`codesign.c`); a dylib under
`/var/jb` loads on its ad-hoc signature, so nothing goes into the trustcache.

## What a symbol can become

`mklayer.c` runs one plan step per unit, in a fixed order: a symbol keeps the first definition
that claims it, and each step only takes what the steps before it left as a fallback. The order is
aliases (the tables, then the names rewritten to this OS's), forwarders, equivalent types, protocols,
register forms of retain and release, C variables, async and typed stubs, stand-ins and their accessors, equivalent members, drop-optional forwards,
memberwise constructors, results built from their type's metadata, opaque results with `self`,
opaque donors, stubs that throw, conformances, and last the imports the layer must leave on this
OS's own definition.

A function that throws, whose result none of the steps before gives -- a sync one left returning
"no error" with nothing in x0 or x8, an async one left to abort -- throws instead
(`mklayer_throw.c`): a CancellationError in x21 for a sync caller, or in x20 with the caller resumed
for an async one, after the name is reported as a stub reports it. The error is built at the call
from five names every supported OS has (`tools/oscheck.py`'s "throwing stubs"); with any slot empty
the stub falls back on the one it would have been. Typed throws, which hand back the error's own
value, and a function with a throwing function among its parameters, which may rethrow -- whose
caller then tests no error -- are left as they were, with the reason in mklayer's log. An orphaned
async function pointer of a throwing function, which an app reaches a dispatch thunk through, leads
to the same tail and its report says `"throws"`.

A forwarder without a parameter (`mklayer_drop.c`) leaves out an Optional the newer SDK added, or a
parameter a reviewed row of equivalents.txt names. The registers before it are counted from the
signature, a type the app's imports say it passes by address (its accessor imported, its metadata
not) and a class reference included; an initialiser owns its arguments, so a dropped reference is
released once the target has returned. The same unit puts in a parameter this OS's function
requires and the newer SDK made optional, where an `insert` row of equivalents.txt names it with the
value the newer function gives it when the app leaves it out -- the type's empty string literal,
built in the forwarder's frame by the type's `init(stringLiteral:)`, its size from its metadata:
iOS 18's title-less IntentParameter and EntityProperty initialisers are 17.0's with `title: ""`
first. Every register from the inserted one moves up, x7 onto the stack, so every parameter is
counted and none narrower than a word may reach the stack; where a parameter is left out as well,
only the registers between move.

A result the app takes through x8 -- a struct or an enum it reaches through the type's metadata
accessor (`Ma` among its imports, its metadata `N` not), which swiftc does only for a type whose size
it does not know -- is built by the pack's `oslift_default_value` (`shim/layer_helpers.c`) from the
type's metadata: nil of an Optional of it, an enum's first case without a payload, a struct field
by field from the field records 17.0 carries, down to plain data that is zero where zero is a value
of it; and for a class stand-in, which comes back in x0, a fresh instance. mklayer asks the pack's
`oslift_default_check`, the same code, on the phone before it writes the stub, so a type nothing
can be built for (a field that is a reference, a function or an existential) stays a hazard and
the build log says which field and why. The stub hands the helper its plan (the type's descriptor,
bound by name), x8 and its name, and is a plain stub without the pack. An async entry's is built
into the buffer it is handed in x0, and resumes its caller. Where the helper refuses and this OS
exports the type's `init()`, the stub tail-calls that with the caller's x8 instead
(`default:init`): AttributedString(), IndexSet(), Logger().

A result whose layout its text says (`layout_of` in `mklayer_stubs.c`) gets its zero or its
Optional's nil by swiftc's native convention, measured on the 27.0 SDK: the standard library's
scalars, SIMD vectors, Range and ClosedRange of a scalar, tuples of them, Duration and
ProposedViewSize, and a measured table of C aggregates (CMTime, CGAffineTransform, Spatial's,
simd's matrices) that says which come back through x8. A zero in registers is x0-x3 and v0-v3
zero whole; an Optional of a type with no spare values is its zero bytes and a tag of 1 after
them, in x0-x3 under 32 bytes (`ret` "words", or "regs" for x3) and through x8 from 32. Data() is
x1 = 0xc000000000000000 (`default:empty`). A struct or an enum this OS has that the app lays out
-- its metadata `N` imported, or a C type the runtime finds by its mangled name -- is asked of
this OS's value witnesses in mklayer's own process: nil of its Optional is what its
storeEnumTagSinglePayload writes, an enum's case count, a reference's zero; plain data of up to
eight bytes whose zero is no spare value is zero.

A modify coroutine (`vM`, `iM`, and their `Z` and `Tj` forms) is answered where a getter of the
property's type would have a value that fits the caller's 32-byte buffer: it yields that buffer
holding the value (`ret` "modify", its four words) and returns a continuation that releases what
the caller left there -- a String's or a collection's bridge object, an Optional object, or
nothing for plain data (`"release"`). A plain `vM` or `iM` is otherwise a zero word, which the
caller branches into.

An opaque result answered with `self` is a row of `opaque-self.txt`, which `tools/mkshim.py`
writes from the SDK: a protocol extension member whose `some` is its own protocol, by what the
SDK's symbol graphs say the result conforms to, or a member of a type that is not generic whose
`{ self }` the compiler takes for the protocol it returns (`Image.widgetAccentedRenderingMode(_:)`,
a row marked `concrete`). Each row says where the member finds what it copies -- Self's metadata,
or self's one value or its address -- read off its own declaration in the SDK's interfaces compiled
on the Mac and held to the symbol by its demangled signature (`opaquestandin.member_locations`); a
row the Mac could not place keeps `-` and its reason in `opaque-self-left.txt`, and the descriptor
alone is written. Self's protocol may be one this OS lacks, which the layer then writes itself.
A type's member's descriptor names the type as its underlying type and this OS's exported witness
table as its conformance; its member copies self with the type's value witnesses, the metadata
from its access function.

An opaque donor is a descriptor this OS exports with the same generic signature, re-exported under
the app's name. Its own descriptor also has to say that its underlying type conforms to exactly
the protocols the SDK's `some` names (`opaque-protocols.txt`), and for a member of a generic type
its context has to take that type's parameters and no witness tables. A descriptor no donor
qualifies for stays a zero word, which the pack's type lookups fail a name on, or answer with
EmptyView where the argument has only to be a View (`shim/mangled_rewrite.c`), rather than forming
a type whose witness table is another protocol's.

`--report` writes `coverage.json`: one outcome per gap symbol, and a hazard where the outcome is a
promise that breaks on use. The outcomes are listed in `mklayer.c`'s header and
`tools/coverage.py`: `pack`, `os-moved`, `alias`, `equivalent`, `shuffle`, `rotate`,
`drop-optional`, `drop-parameter`, `insert-parameter`, `register-form`, `memberwise`, `standin`, `protocol`, `opaque-self`, `opaque-concrete`,
`opaque-donor` and `conformance` are answers; `default:<type>` -- `default:metadata` the value the
pack builds from the type's metadata, `"ret"` saying which of nil, zero, case, fields or instance and
`"type"` its descriptor; `default:init` this OS's init() tail-called, `"init"` its symbol;
`default:empty` Data(); a modify coroutine the word of the value it yields, `"ret"` "modify" with
its `"words"` and `"release"` -- `stub-report`, `stub-abort`, `asyncptr`, `zero-data`, `null` and
`objc-nil` are fallbacks that keep the image loading. A C or Objective-C global variable the SDK
adds is data, not a stub, where c-variables.txt (written by `tools/mkshim.py` from the symbol
graphs) names it: `default:own-name` for a string constant, a constant CFString of its own name,
and `default:zero` with `"variable"` its size for anything else. A function that throws is
`default:error`, and its `asyncptr` record `"throws"` and no hazard.
`coverage.py diff` fails when an answer became a fallback.

## The units

    mklayer.h            the symbol, struct kind, struct piece, the bind kinds
    mklayer.c            arguments, the gap, the order of the plan steps, the report
    mklayer_layout.c     the map of the file, place and emit with their checks, the bind table
    mklayer_macho.c      header and load commands, export trie, symtab, signature
    mklayer_arm64.h      the instruction encoders
    mklayer_stubs.c      code stubs, typed defaults, Tu records, zero words, the shared tails
    mklayer_alias.c      --alias tables, @Sendable and _const rewrites
    mklayer_forward.c    shuffles and rotations
    mklayer_standin.c    shapes, plain, class and generic stand-ins, accessors, frozen layouts
    mklayer_proto.c      protocol descriptors
    mklayer_opaque.c     opaque results answered with self -- a protocol extension's, or a
                         type's own -- or an older sibling's concrete result
    mklayer_donor.c      opaque results re-exported to a donor of the same signature, which
                         conforms to what the SDK says the result does
    mklayer_conform.c    stand-in conformances, donor-witnessed or built from requirements
    mklayer_match.c      a gap symbol in this OS's names: renames, equivalences, exports below
                         a context
    mklayer_equiv.c      aliases by meaning, equivalent types (a generic one too)
    mklayer_construct.c  memberwise initialisers, through the pack's oslift_construct
    mklayer_drop.c       forwarders without an added Optional or a reviewed parameter, or with a
                         reviewed one put in
    mklayer_regform.c    register forms of retain and release, onto their base functions
    mklayer_cvar.c       the C and Objective-C global variables the SDK adds, as data
    mklayer_throw.c      missing functions that throw: a stub to a tail that throws a
                         CancellationError, sync or async

A kind is a `struct kind` in its unit: how it is exported, which section its address is in, the
report's word for it. Its bytes are pieces, one per section it writes into, each a `place()` that
reserves every record with `reserve()` and an `emit()` that starts every record with `emit_at()`.
The map in `mklayer_layout.c` lists the pieces in file order -- which is not one unit after another,
since the stubs' tails sit between the forwarders and the generics in `__text`, and the forwarders'
units come before the stand-ins in `__data` -- and runs both passes over it. `emit_at()` checks that
the record before it came out exactly as long as it was placed and that this one is the next
placed; a `place()` that reserves binds with `bind_reserve()` is held to them when its `emit()` adds
them. The bind table's size is the sum of what the pieces reserved. Broken on purpose, each of these
stops the build and names the place:

    mklayer: stand-in access functions: the record at 0x1580 was placed 20 bytes long and emitted 16
    mklayer: generic stand-ins: 3 bind(s) and 60 string bytes added, 2 and 60 reserved

Adding a kind is a unit: its `struct kind`, a plan step `main()` calls where it should get first
claim on the symbols, a piece in the map for each section it writes into, and its report word in
`write_report()`'s order, which refuses an outcome it has no place for. A kind that writes nothing
-- a re-export, as `mklayer_donor.c`'s opaque descriptors are -- is a `struct kind` and a plan step
alone.

The layer has no imports and no fixups. The two pointers a stand-in's metadata needs that the
writer cannot know (the value witness table, which is in the OS -- or for an enum in the pack,
whose table has the enum witnesses, bound after the OS's empty tuple's so a pack without it leaves
that -- and the descriptor's own absolute address) and every call into the pack are described by
an exported bind table that `shim/layer_binds.c` fills at load. A layer loaded without the pack
keeps its own stubs.

## What the checks prove

`shim/ondevice/trylayer.c` tests each kind the way that kind can fail, against a layer written
without `--zero` and with its slots still empty:

  * **code** is called, and must hand back a pointer to its own name. A wrong page in the adrp/add
    pair returns a different string rather than failing later somewhere else.
  * **data** is read, and must be a zero word.
  * **Tu** is an async function pointer, which is a relative pointer to its entry point and a
    context size -- not a pointer-sized word. A zero relative pointer resolves to the record's own
    address, so the call would branch into data. The check is that the offset lands inside the
    image and the size reads 256.
  * **null** and **objc** must *not* resolve. Those kinds exist because defining them is worse than
    leaving them: 17.0's `instantiateWitnessTable` skips a NULL requirement descriptor but calls
    fatalError on a non-NULL one outside the protocol's array, and an ObjC class wants
    `objc_allocateClassPair` rather than a symbol.
  * with the report: a typed default must hand back its default, called from assembly as swiftc
    calls it -- junk in what it should not read, v0-v3 whole among them, a buffer where it writes
    through the result pointer, an async context to resume -- and a shuffle or rotate forwarder
    must move the registers the report says (whether that is the right convention is
    `tools/fwdprobe/run.py`'s to say). With a report it also runs on a whole app's layer, leaving
    the kinds it cannot call without the app's arguments -- generic access functions -- as defined.
  * with the report, a **modify coroutine**, handed a buffer of 0xaa in x0: x1 the buffer back
    holding the report's four words -- an empty collection's singleton once the slots are filled
    -- nothing past 32 bytes written, x0 a continuation in the layer that returns when called with
    the buffer, and armed, with a spy in its release slot, hands the spy the word the report's
    `"release"` names; and a **default:init** stub, a plain stub until its slot holds the init,
    then a value of the type written through x8 and nothing past its size, destroyed again.
  * with the report, the app's libraries and the pack: a **built result** is called as swiftc
    calls it, with junk in what it should not read and a buffer of 0xaa in x8. Until the helper is
    in its slot it is a plain stub, its name back and nothing written; with `shim/layer_helpers.c`
    compiled in, the value its report says, held to the type's own value witnesses -- nil by the
    payload's `getEnumTagSinglePayload`, the case by `getEnumTag`, a struct copied with
    `initializeWithCopy` and both destroyed, none an extra inhabitant, nothing written past its
    size -- or for an instance, an object whose class is the stand-in's metadata, released again.
  * with the report, a **C variable**: one of plain data reads as the zeros the report gives it,
    and a string constant's word is zero until the shipped binder arms it, then holds a CFString
    whose characters are its own name.
  * with the report, a **stub that throws**, called as swiftc calls a throwing function -- x21
    zero, junk in x0-x8, a marker in x20, an async entry a context to resume: before its slots are
    filled the stub it would have been (its name back and x21 still zero, an async one a trap);
    filled, it reports its name and throws an error the runtime's swift_getErrorValue reads as a
    CancellationError with the conformance swift_getWitnessTable makes, released as a catch
    releases it -- in x21, or in x20 with the context resumed. A record that says `"throws"` leads
    to its entry, or as an orphan, called through, throws the same. `tools/throwprobe/run.py`
    catches each shape from Swift; `tools/dropprobe/run.py` calls the initialisers a forwarder
    drops a parameter of or puts one into, and uses what they make.
  * with the report, armed: a forwarder that **puts a parameter in**, called with markers in x0-x8,
    x20 and sixteen stack words and its target swapped for a spy, must hand the spy the registers
    and stack words its report's plan says -- from "at" up one and x7 onto the stack, or closing
    over the register "first" leaves out -- and in x(at) a value its type's own `==` finds equal to
    the empty literal its "literal" makes, which the spy destroys as the target would; the spy's
    result comes back, and a released reference reaches the release slot.
  * with the report, armed: an **opaque** descriptor answered with self must resolve by name, as
    a body type names it, to the type it says -- a type's own to that type, a View extension
    member's with Text for Self to Text -- with the runtime's own witness table as its
    conformance; and a **member** answered with self, called with a different fake metadata in
    each of x0-x7 and eight stack words whose value witnesses are a spy, must copy into x8 with
    the metadata where the report says Self's arrives, or a type's member, its access function's
    slot swapped for one handing back a fake, the value or address the report names
    (`tools/opaqueprobe/run.py` holds the plan to a Swift caller's convention).
  * with the report, armed by the shipped binder: a **conformance** must give a witness table that
    `swift_getWitnessTable` returns and `swift_conformsToProtocol` finds again, whose requirements
    behave -- `==` of equal values true, Hashable's base the type's own Equatable table, a decoded
    value zeros, a raw value the runtime resolves and an option set's round-tripped through its
    base table, the set algebra on its bits, a mirror of the type's own, and each result it builds
    through x8 (the report's `"built"`), called with junk in x0-x7 and a buffer of 0xaa, a value of
    the associated type the table itself resolves, x20 kept and x21 zero; each read coroutine
    (`"read"`) called with a 32-byte buffer of 0xaa, yielding that buffer holding the value,
    nothing past it written, and a continuation in the layer that returns; each async requirement
    (`"async"`) entered through its async function pointer with a context to resume, resuming it
    with no error and the value in the buffer x0 held; and in a table of a protocol the layer
    writes, each method's word the layer's dispatch thunk for it (`"thunks"`), each base's word the
    type's own table of that base and each associated conformance its type's table
    (`"conformances"`) -- and a **class** accessor metadata the runtime names, allocates an
    instance of and casts to.
    `tools/recordprobe/run.py` runs this on each lifted app's layer written again, and a Swift
    probe that uses a frozen enum, two option sets, a raw value and a mirror, a class the SDK adds,
    a format style a generic type constrains, an iterator and an environment key through generic
    code, a stand-in cast to a protocol the layer writes and its associated type read through it,
    an empty stand-in collection indexed through its read coroutine, and an async sequence
    iterated with `for await`.
  * with the report and the pack: a **stand-in enum**'s witness word -- a generic one's pattern's
    -- must be bound to the empty tuple's and then to the pack's enum table, and hold the pack's;
    its value witnesses, a generic one's made with Int where it has no requirements, must have no
    bytes, stride 1 and the enum witnesses, getEnumTag must read the one case whatever was
    injected, injecting and projecting must write nothing, and an Optional of it must be its own
    tag byte. `tools/enumprobe/run.py` makes, compares, switches over and stores ActivityKit's
    ActivityStyle from Swift.

A conformance the builder refuses stays a zero word with its reason in mklayer's log -- a type
this OS has, a requirement with no answer, a fact about the type (its RawValue, whether its
Element is itself) the gap does not name -- so a refusal is never silent.

`tools/retprobe/run.py` runs the five apps' cached inputs through this tree's mklayer on the phone,
diffs their reports with `reports/` and checks each layer with trylayer; and it builds a Swift probe
that calls a missing API of each typed default's shape and uses what comes back, against this
tree's layer and the installed mklayer's.

Other `try*.c` programs in `shim/ondevice/` do the same for one subsystem each, with the pack's
shipped bind filler compiled in; each is built and run by hand on the phone.

## The whole SDK

An app's gap is a few hundred symbols; `tools/scoreboard.py` hands `mklayer` every symbol the SDK
exports that the OS lacks -- 393,987 for the 27.0 SDK on 17.0 -- so no step may ask every symbol
about every other. A unit that looks for a symbol by name asks `find_sym()`, a hash of the gap's
names; one that looks for a stand-in by its type asks `standin_named()`, a hash of the stand-ins
built once they are planned. A protocol's requirements are a run of the names in order
(`syms_by_name()`), and the stand-ins' shapes are measured from each use's identifiers rather than
by comparing every descriptor with every use (`measure()` in `mklayer_standin.c`). dlsym on the
pack's handle, 0.45 ms a call on the phone, is asked only about a name some loaded image exports
(`export_set_of()`). What this OS has by name is asked of `os_sym()`, never of
dlsym(RTLD_DEFAULT) directly: it keeps every answer, and once a run has missed 512 names it
answers a name no loaded image exports from their exports' hashes rather than by searching some
1,000 images. The answers that depend only on the loaded images -- `match_descriptor()`,
`match_os_lacks()`, a protocol requirement's text -- are kept too, and the layer's protocol
descriptors are found by their demangled names in a table `proto_written()` keeps in step with the
symbols (`syms_epoch`), not by demangling every `Mp` of the gap at each call. The tables the whole
SDK's gap outgrew grow now: the libraries `--libs`
opens, the export prefixes `mklayer_match.c` reads and the `_const` indices. Four fixed ones it did
not reach are as they were: 64 opaque-self protocols (the 27.0 SDK's rows name 26), 64 protocols in
generic requirements, 64 libraries re-exported from and 128 learned renames. Each change leaves an
app's layer and report byte for byte as they were; the phases `mklayer` prints, and the run's peak
memory, say where the time goes.

`scoreboard.py` derives the inputs an app would have from the SDK -- every library it has as
`--libs`, every export the worklist names as `--imports`, the family aliases from `osliftfamily` --
runs this tree's `mklayer` on the phone with liftd's arguments, and writes
`reports/sdk-<sdk>-on-<os>.summary.txt` (outcomes, hazards, shapes, modules, and the result types
behind the result hazards as the phone's demangler reads them) and the full report gzipped beside
it. It, `tools/retprobe/run.py`, `tools/recordprobe/run.py`, `tools/throwprobe/run.py`,
`tools/dropprobe/run.py` and `tools/enumprobe/run.py` take `--dev` for a device directory of their
own, so runs that share the phone do not overwrite or delete each other's files.

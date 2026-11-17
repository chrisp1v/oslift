# A type stand-in is bytes too

Status: this is how the first descriptors were proved. The layer writes them now
(`shim/ondevice/mklayer_standin.c`), with the arity read from the gap's own symbols (`--derive-standins`)
and the key requirements from `generic-requirements.txt`; a `@frozen` type gets real value
witnesses ([ondevice-frozen.md](ondevice-frozen.md)). Counts below are the first Goodnotes gap's.

`standin_types.swift`, which `tools/typegen.py` writes for the pack, looks like it needs swiftc,
because it is Swift:

    public struct oslifttype1 {}

It is not the source that the app's slot wants though, it is what swiftc emits for it, and for an
empty struct that is three small structures of fixed layout. Built by hand in an mmap'd page on the
phone, with no compiler anywhere, this OS's Swift runtime reads them back as the type they describe:

    empty-tuple VWT via dlsym: 0x20b5b04a8
    swift_getTypeName(qualified) -> "osliftgen.StandIn0" (len 18)
    swift_getTypeName(plain)     -> "StandIn0" (len 8)

## the shape, read off what swiftc emitted

A module descriptor is 12 bytes: flags (context kind 0), a relative parent of 0, a relative name.

A struct descriptor is 28: flags `0x51`, which is kind 17 and the unique bit; relative pointers to
parent, name, metadata accessor and field descriptor; then the field count and the field offset
vector offset. For an empty struct the last four can be 0 -- `swift_getTypeName` wants the name and
the parent chain and nothing else.

Metadata is 24 bytes, and the pointer the app holds is to the middle of it: a value witness table
pointer at -8, the kind word `0x200` for a struct, then the descriptor. An empty struct's value
witnesses are the empty tuple's, which the OS exports as `$sytWV`, so that pointer is a `dlsym`
rather than a link -- which is also why the page has to be writable, the way the binder already
writes the app's `__DATA_CONST`.

An enum's kind word is `0x201`, and its value witnesses run three words past the empty tuple's:
getEnumTag, destructiveProjectEnumData and destructiveInjectEnumTag, which an app calls to switch
over a case and to make one. They are swiftc's own for an enum of one case and no bytes, which the
pack publishes (`shim/forwards/standin_enum.c`) and the layer binds after the empty tuple's, so a
pack without them leaves the empty tuple's.

Every relative pointer is an int32 from the field's own address, so the whole thing is arithmetic
over one buffer.

## the generic half

18 of the 29 type stand-ins in the gap are plain empty structs of the shape above. The other 11 are
generic, which a static record cannot cover: the runtime instantiates one per set of type
arguments. Written by hand, it does that too.

    instantiated at Int    -> "osliftgen.Boxed<Swift.Int>"  (state 0)
    instantiated at String -> "osliftgen.Boxed<Swift.String>"  (state 0)
    distinct per argument: yes   cached: yes

`state 0` is complete, and the last line is the hand-written instantiation cache working: two
arguments give two records, the same argument twice gives one.

Read off `public struct oslifttype2<A0> {}`, the differences from the static case are small. Flags
are `0xd1` rather than `0x51` -- the same kind and unique bit plus `0x80` for generic. The field
offset vector offset is 3 rather than 2, because word 2 holds the generic argument. After the seven
words comes a relative pointer to an instantiation cache, one to the pattern, then `numParams` 1,
`numRequirements` 0, `numKeyArguments` 1, `numExtraArguments` 0, and one param descriptor byte of
`0x80` for a type parameter with a key argument. 48 bytes.

The pattern is 16: a relative pointer to an instantiation function, a null completion function,
flags `0x40000000`, and a relative pointer to the value witnesses with the low bit set, meaning the
runtime loads the pointer out of the slot rather than taking the slot's address. The cache is 128
zeroed bytes.

The instantiation function is the only code, and swiftc emits two instructions for it:

    mov w3, #0x8
    b   _swift_allocateGenericValueMetadata

Eight is one generic argument word of extra data. Everything else in x0-x2 passes straight through.

## written into a real layer

`mklayer` emitted them from a `--standins` table at first, and on the phone the runtime named every one:

    stand-ins written: 27 descriptor(s) + metadata, 54 bind slot(s); 11 generic left to the pack
    bind table: 54 slots, image base 0x104420000
    filled 54 of 54 (0 unresolved)
      osliftlayer.SwiftUI.GlassButtonStyle
      osliftlayer.MetricKit.DiagnosticReport
      osliftlayer.__C.UIView.ReservedRegion
    => named 27, wrong 0  ALL OK

Two things made it work. A descriptor's generic arity is not in its own mangled name, so a table
carried it -- a row per symbol with its parameter count (`shim/ondevice/standins.txt`, which the
test harness still reads through `--standins`). Of the 38 in the gap, 27 had no generic parameters
and were written here; 11 did and were left to the pack. Now `--derive-standins` measures the arity
on the phone from how the other gap symbols spell the type, and writes the generic ones too.

And the metadata has two pointer fields the writer cannot know: the value witness table, which is
in the OS, and the descriptor, which is an absolute address in the layer. Rather than teach the
writer chained fixups for two words, the layer exports `_oslift_layer_binds` -- a list of
(slot, kind, arg) -- and whatever loads it writes them. `shim/layer_binds.c` is that filler in the
pack; `shim/ondevice/trystandins.c` is the test harness's copy.

## two bugs this turned up

The module descriptor's name came out as `yer` rather than `osliftlayer`: a relative pointer in a
context descriptor is measured from its own field, not from the start of the record, and the field
is 8 bytes in. Off by exactly the length of "osliftla".

And `LC_DYSYMTAB` had `iundefsym` at 0 where dyld requires it to equal `iextdefsym + nextdefsym`.
That had been wrong since the first writer and never mattered, because `ncmds` said 9 where ten
load commands were emitted -- so dyld stopped reading before it. Fixing the count exposed it.

## what this leaves

Opaque result types, which this doc once left to a compiler, are answered on the phone too:
`self` as the underlying type needs only a descriptor and a two-instruction accessor
(`mklayer_opaque.c`, from `opaque-self.txt`), and the rest take a donor of the same generic
signature (`mklayer_donor.c`). Only a body that asks this OS for the nearest thing it has
-- `popoverCore`, which falls back to the one edge iOS 17 takes -- is still compiled into the
pack, from the SDK's own fallback branch (`tools/fallbacks.py`). Those are per-API rather than
per-app: the mangled name they answer to is SwiftUI's, so any app that reaches that modifier wants
the same stand-in.

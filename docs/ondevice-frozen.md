# A frozen stand-in has a size

A stand-in the layer writes has the empty tuple's value witnesses, `$sytWV` (an enum the pack's
table of one case, which has the enum witnesses as well): size 0. That is right
for a resilient type, which an app only ever handles through its metadata, and wrong for a
`@frozen` one, whose layout the app compiles in. ChatGPT's own code passes
`_ContainerValueWritingModifier<Bool>?` in two registers and tests nil as

    %.not = icmp eq i64 %0, 0          ; the key path is null

while SwiftUI's generic code copies the same value through the stand-in's metadata, 0 bytes of it,
and every struct of ChatGPT's own that holds one and is laid out at runtime puts the fields after
it at the wrong offsets. That is how ChatGPT dies 6 s in, in its own outlined copy, retaining 0x100
out of a field read at an offset `ldrsw x9, [x21, #0x20]` took from such a struct's metadata --
with `ScrollPhase`, a five-case enum, as the other zero-size stand-in beside it. swiftc's code for
`ScrollPhase?` compares one byte with 5.

## The SDK's half: frozen-layouts.txt

`tools/frozenlayout.py`, which `sdkmap.py` runs, finds every `@frozen` struct and enum the SDK adds
over the floor in the `.swiftinterface` files -- a frozen type has to print every stored property,
private ones included, in order -- and has the compiler say what each property is: a mirror struct
with the same generic signature and properties, and one per property, compiled with `swiftc
-emit-ir` against the SDK. The reflection field descriptor gives each property's type as the
runtime mangles it (rebuilt from the symbolic-reference global's name, which lists each
reference's textual mangling), and the mirror's value witness table gives its layout where it is
fixed. The worklist carries the result on the type's entry (`"frozen"`); `mkshim.py --sdk-plan`
writes it beside the pack:

    <descriptor>\t<size:stride:align:xi or ->\t<@_alignment or ->\t<fields>

    g:<i>                     generic argument i (the stand-in's flattened parameters)
    d:<size>:<align>          plain data without extra inhabitants: memcpy
    o / u                     a reference, native ($sBoN's witnesses) / maybe Objective-C ($sBON's)
    t:<name>[:<size>:<align>:<xi>]
                              swift_getTypeByMangledNameInContext(name, the stand-in's descriptor,
                              its arguments), and the SDK's fixed layout of it to check
    s:<n>[:<@_alignment>]     a frozen type this SDK adds, laid out in place: n fields follow
    e:<cases>                 alone: the type is an enum without payloads

Two rows, for the types behind ChatGPT's crash:

    _$s7SwiftUI30_ContainerValueWritingModifierVMn	-	-	o g:0
    _$s7SwiftUI11ScrollPhaseOMn	1:1:1:251	-	e:5

A property whose type some supported OS lacks is reduced where the shape allows, to what has its
layout everywhere: a class to `u` (or `o`, when IRGen gives the single-property mirror `$sBoWV`), an
Optional class to `Optional<AnyObject>`, a closure to `() -> ()`, `Builtin.RawPointer` to
`UnsafeRawPointer`. A name rebuilt from symbolic references is refused if a back-reference in it
could have moved (none in the 27.0 SDK).

For the 27.0 SDK against 16.5 there are 172 frozen nominal types:

                                   structs   enums
    written as rows                   108      15     (102 absent from every OS, 21 on 17.0)
    nothing to lay out                  9      16     (no properties; no cases or one)
    left out                           18       6

    left out: 5 raw layout (Atomic, _Cell, Mutex, _MutexHandle, AtomicLazyReference); 4 a
    property's type internal to its module (FillShapeView, StrokeShapeView, StrokeBorderShapeView
    and _ConditionalMapContent, all four on 17.0); 3 parameter packs; 2 unavailable on iOS
    (DepthAlignment, Alignment3D); 2 a property's type no OS has and nothing of its layout
    (TextInputBorderShape, CVImageSize); 1 Builtin.Borrow; 1 a value generic (InlineArray); 3
    single-payload and 3 multi-payload enums.

The rows' fields are 112 `d`, 40 `t`, 23 `g`, 15 `e`, 4 `u`, 2 `o` and 2 `s`; 92 rows carry the
SDK's whole layout. An enum with payloads would need its case witnesses: a single-payload one
switches on the payload's own extra inhabitants (`swift_initEnumMetadataSinglePayload` gives the
layout, but the copy and destroy witnesses have to test the case first), and a fixed
multi-payload one packs its tag into the payloads' spare bits, which only the compiler knows --
a table would have to carry the spare-bit masks.

## The shim's half: witnesses that walk the fields

`shim/frozen_witnesses.c` lays a table out as `swift_initStructMetadata` does -- each field at the
previous end rounded to its alignment, the struct as aligned as its most aligned field (or its
`@_alignment`), plain data and bitwise-takable if every field is, inline if bitwise-takable and
within three words at word alignment, stride the size rounded up and at least 1 -- and takes its
extra inhabitants from the first field with the most, as the runtime and IRGen both do. Each
witness applies each field's own witnesses at its offset (memcpy for plain data); the two
single-payload ones go through the runtime's `swift_get/storeEnumTagSinglePayloadGeneric` with the
providing field's witnesses as the callbacks, which is how IRGen writes a generic struct's. A nested
`s:` group is laid out first and moved to where it lands, so its padding is the struct's and not
the flattened fields'. An `e:` table is an enum's witnesses: the tag in a byte (two past 256 cases),
the values past the last case its extra inhabitants, the first first, and the three enum witnesses
the runtime calls on an enum's metadata.

Only entry points 15.0, 16.5 and 17.0 all export are used. `$sBoN` and `$sBON` are whole
`FullOpaqueMetadata` records, witness table first, a word before the metadata pointer: the first
run took the symbol as the pointer and faulted reading the witness table out of the word before it.

A generic stand-in is laid out when the runtime completes an instantiation:
`oslift_frozen_complete` (exported) is the pattern's completion function. It hands back a generic
argument that is not laid out yet as a dependency, as compiler-emitted completion functions do,
before allocating anything; writes the field offsets where the descriptor's field offset vector
offset says, if its NumFields agrees; and leaves the stand-in as it was, logging why, when a name
does not resolve or the sum disagrees with the SDK's. A plain stand-in's metadata is a static record
the app names directly -- swiftc references `$s...VN` for a frozen type rather than calling its
accessor -- so it is laid out when the binds are filled, by `BIND_FROZEN_LAYOUT` (kind 5) in
`shim/layer_binds.c`, before the app runs.

## The layer's half, in mklayer_standin.c

`shim/frozen_layout.h` is the record and the row encoder both sides share:
`frozen_encode_row(row, out, cap, descriptor, dcap)` (with `FROZEN_LAYOUT_ENCODER` defined) turns a
row into the table's bytes, position-independent, names after the records, 8-aligned: what the
layer copies in verbatim.

**Arguments and plan.** `--frozen-layouts <file>` beside `--requirements`, read by
`standin_read_frozen()` the way `standin_read_requirements()` reads its table (`#` lines are
comments; sorted, and bsearch on the descriptor). At the end of `standin_plan()`, after
`plan_requirements()`, `plan_frozen()` gives each `K_STANDIN` and `K_STANDIN_GENERIC` whose
descriptor has a row the encoded table on its `struct sym` (`frozen`, `frozen_len`,
`frozen_fields`, `frozen_cases`, `frozen_at`, `complete_addr`). A row that does not fit is left out
and counted in the summary: an `e:` row on a `'V'` stand-in or a fields row on an `'O'` one; a
generic with `req_hazard` set, since without its requirements its key arguments, and so where the
app looks for the field offsets, are not the real type's; a `g:` index not below `params`, or any
`g:` on a plain one. The report gives a laid-out stand-in `"frozen": "2 fields"` or `"enum of 5
cases"`. The daemon passes `OSLIFT_FROZEN_LAYOUTS` (`OSLIFT_LIB "/frozen-layouts.txt"` in
`dyldhook/oslift_layer.h`), the package stages the file beside `generic-requirements.txt`, and the
layer path is keyed on it as on the other tables.

**A plain stand-in** (`place_plain()`, `emit_plain()`):

    descriptor   28 bytes as now, but a struct's NumFields (word 5) is its field count, and an
                 enum's words 5 and 6 are NumPayloadCasesAndPayloadSizeOffset 0 and
                 NumEmptyCases the case count. Fields (word 4) stays 0: no field descriptor, so the
                 runtime's Mirror treats it as not reflectable rather than reading a made-up one.
    metadata     { witness word, kind, descriptor } then, for a struct, the field offset vector at
                 word 2: 4 bytes a field, rounded up to 8 -- the name moves past it
    table        the encoded bytes, 8-aligned, in the same piece after the name
    binds        BIND_IMAGE_RELATIVE for the descriptor word first (the layout reads it), then
                 BIND_FROZEN_LAYOUT on the witness word with arg the table's image offset, in
                 place of BIND_DLSYM $sytWV: still two binds, bind_reserve(2, 0) unchanged

**A generic stand-in** (`place_generic_code()`, `emit_generic_code()`, `place_generics()`,
`emit_generics()`):

    instantiation  movz w3, #(8 * key_args + ((4 * fields + 7) & ~7)): the extra data is the key
                   arguments and then the field offset vector
    completion     36 bytes of __text per type, after its access function:
                       adrp x2, table@PAGE ; add x2, x2, table@PAGEOFF   the table for the pattern
                       adrp x16, slot@PAGE ; ldr x16, [x16, slot@PAGEOFF]
                       cbz  x16, 1f          ; a shim without the witnesses: complete as empty
                       br   x16
                    1: movz x0, #0 ; movz x1, #0 ; ret
    slot           one per layer beside the three shared ones, BIND_DLSYM "oslift_frozen_complete":
                   bind_reserve(1, sizeof "oslift_frozen_complete") in place_generics()
    descriptor     word 5 the field count; word 6 stays 2 + key_args
    pattern        word 1, the completion function, relative to itself: complete_addr -
                   (pattern_addr + 4)
    table          8-aligned after the type's cache and name

An enum generic's words 5 and 6 are as for a plain enum, and its pattern flags now say enum,
`0x40200000` (kind 0x201 at bit 21): every generic stand-in used to be written `0x40000000`, so a
generic enum's instances were struct metadata under an enum descriptor. Neither Goodnotes' nor
ChatGPT's gap has one -- their layers came out byte-identical with the fix -- and the 27.0 table's
15 enum rows are all plain.

## Proved on the phone, without a layer

`shim/ondevice/tryfrozen.c` builds the records by hand as specified -- descriptors, patterns,
instantiation functions, the 36-byte completion trampoline, a bind table for the plain ones -- from
rows through `frozen_encode_row`, with `shim/frozen_witnesses.c` and `shim/layer_binds.c` compiled
in, and compares each stand-in with the runtime's own type of the same fields. On 17.0:

    Modifier<Bool>       { o g:0 }  9/16 bytes, xi 2147483647, flags 0x10007: the tuple's
    Modifier<String>                24/24, same; storage retained 2 -> 1 as the tuple does
    Modifier<AnyKeyPath>            16/16, same; retain counts after copy, assign, destroy, take,
                                    assign-take, buffer copy and destroy identical to the tuple's
    Pair<Bool|String>    { t:xSg t:Si:8:8:0 d:1:1 }  17/24 xi 253, 25/32 xi 2147483646: the tuple's
    Rigid<Bool>          { s:3 t:SpyxG:8:8:1 d:8:8 d:8:8 }  24/24 xi 1
    Adapter<IndexingIterator<[Int]>>  { g:0 t:7ElementStQzSg }, with a requirement record
                                      Iterator: IteratorProtocol: the dependent member resolves
    Plain                { o d:8:8 t:Sb:1:1:254 }  17/24 through BIND_FROZEN_LAYOUT; a row
                         expecting 18 bytes is refused and keeps $sytWV
    Nested               { d:1:1 s:2 d:1:1 d:8:8 }  24/24, the nested tuple's, not the flat 16
    ScrollPhase          e:5  1 byte, xi 251; ScrollPhase? nil = 5, ScrollPhase?? nil = 6,
                         .some(nil) = 5 -- swiftc's values
    e:2, e:6, e:10       against FloatingPointSign, FloatingPointRoundingRule,
                         FloatingPointClassification: layout, every case injected and read back,
                         and the bytes, identical
    Unfilled<Bool>       completion slot left empty: completes with the empty tuple's witnesses

and for every one: 49 single-payload stores and reads over empty-case counts up to 2^31-1, the
same bytes and tags as the runtime's own type; Optional of it through Optional's enum witnesses,
nil and a value, the same bytes; and Optional of that. Then every row of the 27.0 table, with Int
for each argument: 121 of 123 laid out, the 92 that carry the SDK's layout equal to it, and the two
left are the dependent members that need the stand-in's requirement, which Adapter covers.

The reductions hold on 17.0 as the Mac assumed: `yyc` 16 bytes with 2147483647 inhabitants,
`yXlSg` 8 with 2147483646, `SV` and `SpySiG` 8 with 1, `$sBoWV` and `$sBOWV` both 2147483647.

## Written by the layer, for Goodnotes and ChatGPT

On the phone, from the inputs the daemon cached for each app's last build -- its gap, imports,
libraries and family aliases -- with the daemon's own arguments and environment, three layers each:
main's mklayer, this one without the table and this one with it.

    Goodnotes 7.1.34   all three byte-identical to the cached layer, cdhash 04eae7d1...: no stand-in
                       in its gap has a frozen row
    ChatGPT            main's and this one without the table identical to the cached layer
                       (9f18452f...); with it, cdhash c5b65982..., the same 151392 bytes, and
                       "frozen stand-ins laid out from the SDK's table: 2, 1 of them enums" --
                       _ContainerValueWritingModifier (2 fields) and ScrollPhase (enum of 5 cases)

`shim/ondevice/tryfrozenlayer.c` loads such a layer, fills its binds with the shipped filler and
reaches the stand-ins as ChatGPT's code does, by mangled names whose type is an indirect symbolic
reference to the layer's descriptor:

                                  ChatGPT's cached layer       with the table
    _ContainerValueWritingModifier<Bool>
                                  0 bytes                      9, stride 16, 2147483647
                                                               inhabitants, fields at 0 and 8
    ScrollPhase                   0 bytes, no enum witnesses   1 byte, 251 inhabitants, enum
                                                               witnesses
    ScrollPhase? nil              1                            5, swiftc's
    ModifiedContent<Int, _ContainerValueWritingModifier<Bool>>, laid out by this OS's SwiftUI
                                  8 bytes, stride 8,           17, stride 24, modifier at 8:
                                  modifier at 8                what swiftc compiles into the app

The last pair is a mechanism for ChatGPT's crash: around a zero-size stand-in, SwiftUI's own
frozen ModifiedContent is 8 bytes where the app writes 17, so the app's inline store runs 9 bytes
past what the runtime laid out and over whatever it placed next -- by the reading of ChatGPT's
reflection metadata, a view's display struct, whose reference field held 0x100.

## What this does not prove

When this was written no app had run with these layers, and the records log has no run of ChatGPT
with them. ChatGPT's crash is evidence the records are needed and the ModifiedContent measurement is the
mechanism, not proof that nothing else stands between it and its conversation screen. The 15.0 and 16.5
runtimes are reached only through entry points they export; nothing here has run on them, and
`s11AnyKeyPathC` not resolving by name on 17.0 (the probe takes a bound key path class instead) is
a reminder that lookups by name are worth measuring per OS. A `t:` name is only as resolvable as
the OS is: on 16.5 the Symbols types and `ScrollTargetBehavior` do not exist, and those stand-ins
stay at size 0, said out loud. The `t:` names are looked up in the stand-in's own descriptor, so a
dependent member there resolves only where mklayer has written the type's requirements.

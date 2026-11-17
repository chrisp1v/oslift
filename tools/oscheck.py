#!/usr/bin/env python3
"""usage: oscheck.py <baseline.json.gz> [baseline.json.gz ...]

Whether the on-device pipeline can run on an OS, asked of that OS's export baseline.

packcheck.py answers whether the pack *loads* there -- its libraries and its imports. That is
necessary and not sufficient, and this is the rest of it: the symbols the shim and the generators
look up by name at runtime, which a missing one turns into a feature that silently does nothing
rather than an image dyld refuses.

Every row is a name the code asks dlsym for, gathered from the source rather than recalled, and a
reason that says what stops working without it. A name is reported absent only if no image in the
baseline exports it, since all of these are resolved against RTLD_DEFAULT and so do not care which
library answers.
"""
import argparse
import gzip
import json
import os
import sys

# shim/ondevice/mklayer.c and mkshapes: the arity of a generic stand-in is not in its own mangled
# name, so the writer recovers it by demangling every other symbol in the gap and reading the
# argument lists. Without this there is no shapes table and no generic stand-in.
DEMANGLER = [
    ("swift_demangle_getDemangledName", "mklayer --derive-standins: no shapes, no generics"),
]

# shim/swift_witness_patch.c and shim/forwards/*: the runtime entry points the layer and the pack
# drive directly.
RUNTIME = [
    ("swift_registerProtocolConformances", "runtime-built conformances cannot be published"),
    ("swift_getTypeByMangledNameInContext", "mangled-name recovery for stand-in metadata"),
    ("swift_getTypeName", "stand-in verification reports no names"),
    ("swift_conformsToProtocol", "dynamic conformance queries"),
    ("swift_getWitnessTable", "every conformance the app resolves itself"),
    ("swift_allocateGenericValueMetadata", "the layer's generic stand-ins"),
    ("swift_getAssociatedTypeWitness", "associated type witnesses"),
    ("swift_getAssociatedConformanceWitness", "associated conformance witnesses"),
]

# shim/forwards/charts_conformances.c builds its descriptors against the protocol it finds on the
# device and fills the slots from this OS's own BuilderEmpty. Both have to be there: the
# conformances are the four Charts answers, and nothing else can supply them.
CHARTS = [
    ("$s6Charts12ChartContentMp", "Charts.ChartContent protocol descriptor"),
    ("$s6Charts8AxisMarkMp", "Charts.AxisMark protocol descriptor"),
    ("$s6Charts12BuilderEmptyVAA12ChartContentAAWP",
     "BuilderEmpty : ChartContent -- the witnesses all four conformances borrow"),
    ("$s6Charts12BuilderEmptyVAA8AxisMarkAAWP", "BuilderEmpty : AxisMark"),
    ("$s6Charts12BuilderEmptyVMn", "BuilderEmpty's descriptor, for slot 0 of its tables"),
]

# The protocols the layer synthesises descriptors for and conforms types to, and the stdlib pair.
PROTOCOLS = [
    ("$sSlMp", "Swift.Collection -- DiscontiguousSlice's conformance"),
    ("$sSQMp", "Swift.Equatable"),
    ("$sSHMp", "Swift.Hashable -- UInt128 and CGRect"),
    ("$ss5ErrorMp", "Swift.Error"),
    ("$s7SwiftUI4ViewMp", "SwiftUI.View -- GlassEffectContainer"),
    ("$s7SwiftUI12ViewModifierMp", "SwiftUI.ViewModifier -- three task modifiers"),
    ("$s7SwiftUI20PrimitiveButtonStyleMp", "SwiftUI.PrimitiveButtonStyle -- glass button styles"),
    ("$sSEMp", "Swift.Encodable -- MetricKit reports"),
    ("$sSeMp", "Swift.Decodable -- MetricKit reports"),
]

# shim/ondevice/mklayer.c's bind slots, filled by shim/layer_binds.c. The two reporters and
# oslift_default_value, which a built result's stub calls (mklayer_stubs.c), are the shim's own
# (liboslift.dylib), so no OS baseline exports them; they are checked against the shim by packcheck
# instead, as is everything the helper links. A built result's plan also binds its type's
# descriptor, a name of the OS mklayer found there with dlsym before it wrote the plan. These are
# the OS's.
LAYER = [
    ("_swiftEmptyArrayStorage", "a typed stub returning an Array hands back a null pointer"),
    ("_swiftEmptyDictionarySingleton", "a typed stub returning a Dictionary hands back null"),
    ("_swiftEmptySetSingleton", "a typed stub returning a Set hands back null"),
    ("$sytWV", "every stand-in's value witness table: the empty tuple's, an enum's before the "
     "pack's (shim/forwards/standin_enum.c)"),
]
# What shim/layer_helpers.c's oslift_default_value builds a value of a field of from, linked rather
# than looked up: String's metadata, the collections' descriptors, the root of a class stand-in.
# Listed so a baseline that lacks one says which built results it breaks.
BUILT = [
    ("$sSSN", "a String field of a built result is not the empty string"),
    ("$sSaMn", "an Array field of a built result is not the empty array"),
    ("$ss15ContiguousArrayVMn", "a ContiguousArray field of a built result is not empty"),
    ("$sSDMn", "a Dictionary field of a built result is not the empty dictionary"),
    ("$sShMn", "a Set field of a built result is not the empty set"),
    ("OBJC_CLASS_$__TtCs12_SwiftObject", "no class stand-in's instance is a built result"),
    ("swift_getTypeName", "a built result's refusal names no type"),
    ("swift_allocObject", "a class stand-in's instance"),
]
# What a modify coroutine's continuation (shim/ondevice/mklayer_stubs.c) releases the value its
# caller left in the buffer with, through bind slots: without them a String, a collection or an
# Optional object the caller put there leaks. And what mklayer asks this OS's runtime for an
# imported C type's metadata by its mangled name, a result's layout among them.
LAYER += [
    ("swift_bridgeObjectRelease", "a modify coroutine's String or collection is not released"),
    ("swift_unknownObjectRelease", "a modify coroutine's Optional object is not released"),
    ("swift_getTypeByMangledNameInContext", "an imported C type's result is not given a value"),
]
# The class every constant string has, which shim/ondevice/mklayer_cvar.c's string constants bind:
# without it a new NSString constant is an object with no class.
LAYER += [("___CFConstantStringClassReference", "the class of the C string constants the layer "
           "defines")]
# The base functions shim/ondevice/mklayer_regform.c branches to from a register form of retain or
# release that the OS lacks: without one, that form stays on its stub and retains nothing.
LAYER += [(f"_{base}", "the base of the register forms of retain and release")
          for base in ("swift_retain", "swift_release", "swift_bridgeObjectRetain",
                       "swift_bridgeObjectRelease", "objc_retain", "objc_release")]
# shim/ondevice/mklayer_drop.c gives back a reference an initialiser it forwards without that
# parameter owns: without it the reference leaks.
LAYER += [("swift_unknownObjectRelease", "a dropped parameter's reference is given back")]


# shim/ondevice/equivalents.txt's insert rows: the value a forwarder puts into a call is made by
# its type's metadata accessor and init(stringLiteral:), bound by name -- absent, the forwarder stays
# on its stub. Wanted where the member's module is (the path's first word): an OS without AppIntents
# has no initialiser to forward to, and mklayer writes no such forwarder there.
def inserted_values(path):
    rows = {}
    for line in open(path):
        parts = line.rstrip("\n").split("\t")
        if len(parts) == 6 and parts[0] == "insert":
            for name in parts[4:6]:
                rows.setdefault(name, (name, parts[1].split(".")[0],
                                       f"the {parts[2]} put into {parts[1]}'s calls"))
    return list(rows.values())

# shim/ondevice/mklayer_conform.c: what a witness table it builds calls through its bind slots
# (RUNTIME there) -- absent, that witness branches to null -- and the requirements and protocols it
# answers by their descriptors (BYTEWISE, SPECIAL) -- absent, the table is not built and the
# conformance stays a zero word.
CONFORMANCES = [(name, "a witness of a table the layer builds calls it") for name in (
    "swift_conformsToProtocol", "memcmp", "memset", "memcpy", "swift_release",
    "swift_bridgeObjectRelease", "_swiftEmptyArrayStorage",
    "$ss6HasherV7combine5bytesySW_tF", "$ss10_hashValue3forSix_tSHRzlF",
    "$ss6MirrorV12DisplayStyleOMa", "$ss6MirrorV22AncestorRepresentationOMa",
    "$ss6MirrorV22AncestorRepresentationO9generatedyA2DmFWC",
    "$ss6MirrorV_8children12displayStyle22ancestorRepresentationABx_s13KeyValuePairsVySSypGAB07"
    "DisplayD0OSgAB08AncestorF0OtclufC")]
CONFORMANCES += [(name, "a protocol or requirement a built table answers") for name in (
    "$sSYMp", "$ss9OptionSetMp", "$ss10SetAlgebraMp", "$ss25ExpressibleByArrayLiteralMp",
    "$ss17CustomReflectableMp",
    "$sSY8rawValue03RawB0QzvgTq", "$sSY8rawValuexSg03RawB0Qz_tcfCTq",
    "$ss9OptionSetP8rawValuex03RawD0Qz_tcfCTq", "$ss10SetAlgebraPxycfCTq",
    "$ss10SetAlgebraP8containsySb7ElementQzFTq", "$ss10SetAlgebraP5unionyxxnFTq",
    "$ss10SetAlgebraP12intersectionyxxFTq", "$ss10SetAlgebraP19symmetricDifferenceyxxnFTq",
    "$ss10SetAlgebraP9formUnionyyxnFTq", "$ss10SetAlgebraP16formIntersectionyyxFTq",
    "$ss10SetAlgebraP23formSymmetricDifferenceyyxnFTq",
    "$ss10SetAlgebraP6insertySb8inserted_7ElementQz17memberAfterInserttAFnFTq",
    "$ss10SetAlgebraP6removey7ElementQzSgAEFTq",
    "$ss10SetAlgebraP6update4with7ElementQzSgAFn_tFTq",
    "$ss25ExpressibleByArrayLiteralP05arrayD0x0cD7ElementQzd_tcfCTq",
    "$ss17CustomReflectableP12customMirrors0D0VvgTq")]
# What a table whose results are built through x8 binds (the empty Set's and Dictionary's
# singletons a result of either is, besides the empty array's above), and what mklayer asks on the
# phone of an associated type read off a stand-in's members: whether this OS resolves the type the
# table's word names and the type conforms to what the protocol asks of it, and the Hashable a
# stand-in in a Set or a Dictionary is made. Absent, the type is not taken and the table is built
# as it was without it, or the result's witness branches to null.
CONFORMANCES += [(name, "a built result or an associated type read off a stand-in's members")
                 for name in ("_swiftEmptySetSingleton", "_swiftEmptyDictionarySingleton",
                              "swift_getTypeByMangledNameInContext", "$sSHMp")]
# What a table asks of the requirements it answers by name (mklayer_conform.c): the two `mutating
# func next()` whose self a witness is handed inout and need not be plain data, Collection, whose
# SubSequence and Indices an empty stand-in collection is given, and Range<Int>, its Indices,
# which the runtime has to resolve and find a Collection. Absent, those tables are refused as
# they were.
CONFORMANCES += [(name, "an iterator's next(), or an empty collection's associated types")
                 for name in ("$sSt4next7ElementQzSgyFTq", "$sScI4next7ElementQzSgyYaKFTq",
                              "$sSlMp", "$sSnMn")]
# The raw value types a rawValue witness gives the zeros of, by descriptor: the runtime resolves
# the RawValue word to one of them.
CONFORMANCES += [(f"$s{m}Mn", "a RawValue the layer has a value of") for m in (
    "SS", "Si", "Su", "s5Int64V", "s6UInt64V", "s5Int32V", "s6UInt32V", "s5Int16V", "s6UInt16V",
    "s4Int8V", "s5UInt8V", "Sb", "Sd", "Sf")]
# shim/ondevice/mklayer_throw.c: what a stub that throws makes its CancellationError with, bound by
# name. The type's metadata accessor and its conformance to Error, whose witness table no OS
# exports, so it is asked of swift_getWitnessTable; the box; and the initialiser, which writes into
# it. Absent, the stub falls back on the one it would have been: a sync one reports and returns
# zero, an async one aborts.
THROWS = [
    ("$sScEMa", "CancellationError's metadata, the error a throwing stub throws"),
    ("$sScEs5ErrorsMc", "CancellationError : Error, its conformance"),
    ("swift_getWitnessTable", "the witness table of that conformance"),
    ("swift_allocError", "the error's box"),
    ("$sS2cEycfC", "CancellationError(), written into the box"),
]

# shim/ondevice/mklayer_opaque.c's members of a type answered with self, whose rows in
# opaque-self.txt are the SDK's: the type's witness table for what the member returns, the opaque
# type's conformance, and its metadata access function, which the member copies self with. Found by
# name on the device, so absent the descriptor stays the donor or zero word it was and the member
# its stub.
SELF_OF_A_TYPE = [
    ("$s7SwiftUI5ImageVAA4ViewAAWP",
     "Image : View, Image.widgetAccentedRenderingMode(_:)'s result (Goodnotes, ChatGPT)"),
    ("$s7SwiftUI5ImageVMa", "Image's metadata, which that member copies self with"),
    ("$s7SwiftUI4TextVAA4ViewAAWP", "Text : View, Text.textVariant(_:)'s result"),
]

# shim/swift_assoc_witness.c answers an associated type the app's own witness table cannot with
# Never, and needs AsyncSequence's and AsyncIteratorProtocol's requirement bases to tell which
# requirement it was asked for; shim/forwards/static_array_storage.c copies the metadata of the class
# every statically laid out array derives from. Looked up by name, so absent they log and leave the
# fault the shim was there to stop.
FALLBACKS = [
    ("$ss5NeverON", "Never's metadata, the associated type of last resort"),
    ("$ss5NeverOs5ErrorsWP", "Never : Error, the conformance that goes with it"),
    ("$sSciTL", "AsyncSequence's requirement base"),
    ("$sScITL", "AsyncIteratorProtocol's requirement base"),
    ("$sSciMp", "AsyncSequence's protocol descriptor"),
    ("$sScIMp", "AsyncIteratorProtocol's protocol descriptor"),
    ("$ss28__ContiguousArrayStorageBaseCN",
     "the record __StaticArrayStorage's metadata is copied from; without it a static array's isa "
     "stays null"),
]

# shim/ondevice/mklayer.c's register shuffles: the older entry points an isolation: overload is
# forwarded to, which mklayer finds with dlsym and shim/layer_binds.c finds again at load through
# each one's Tu record (BIND_TU_SIZE). These are the families tools/fwdprobe checked against the
# hand-written pack on 17.0. On an OS without one the forwarder is not written, or stays on its
# abort stub, and the symbol has whatever it would have had without T2.
_SHUFFLE_TARGETS = [
    ("$sScG4nextxSgyYaF", "TaskGroup.next(isolation:)"),
    ("$sScG8IteratorV4nextxSgyYaF", "TaskGroup.Iterator.next(isolation:)"),
    ("$sScG22awaitAllRemainingTasksyyYaF", "TaskGroup.awaitAllRemainingTasks(isolation:)"),
    ("$sScg4nextxSgyYaKF", "ThrowingTaskGroup.next(isolation:)"),
    ("$sScS8IteratorV4nextxSgyYaF", "AsyncStream.Iterator.next(isolation:)"),
    ("$ss23withCheckedContinuation8function_xSS_yScCyxs5NeverOGXEtYalF",
     "withCheckedContinuation(isolation:function:_:)"),
    ("$ss31withCheckedThrowingContinuation8function_xSS_yScCyxs5Error_pGXEtYaKlF",
     "withCheckedThrowingContinuation(isolation:function:_:)"),
    ("$ss27withTaskCancellationHandler9operation8onCancelxxyYaKXE_yyYbXEtYaKlF",
     "withTaskCancellationHandler(operation:onCancel:isolation:)"),
    ("$sSo29AVAsynchronousKeyValueLoadingP12AVFoundationE4loadyqd__AC15AVAsyncPropertyCyxqd__GYaKlF",
     "AVAsynchronousKeyValueLoading.load(_:isolation:)"),
]
FORWARDERS = [row for name, what in _SHUFFLE_TARGETS
              for row in ((name, f"the shuffle target for {what}"),
                          (name + "Tu", "its async function pointer, read for the frame size"))]
# The descriptors mklayer reads to count the generic arguments a method's context passes after its
# formal parameters, and the protocol a rotation's dispatch thunk has to belong to.
FORWARDERS += [
    ("$sScGMn", "TaskGroup's key arguments, for its methods' shuffles"),
    ("$sScG8IteratorVMn", "TaskGroup.Iterator's key arguments"),
    ("$sScgMn", "ThrowingTaskGroup's key arguments"),
    ("$sScS8IteratorVMn", "AsyncStream.Iterator's key arguments"),
    ("$sScIMp", "AsyncIteratorProtocol, whose next(isolation:) thunk a rotation answers"),
]

GROUPS = [
    ("demangler", DEMANGLER),
    ("swift runtime", RUNTIME),
    ("Charts", CHARTS),
    ("protocols", PROTOCOLS),
    ("layer binds", LAYER),
    ("self of a type", SELF_OF_A_TYPE),
    ("built results", BUILT),
    ("built conformances", CONFORMANCES),
    ("throwing stubs", THROWS),
    ("shim fallbacks", FALLBACKS),
    ("forwarder targets", FORWARDERS),
]

# liftd reads these two out of dyld's own LC_SYMTAB by name, which is what keeps the offsets from
# being a per-OS table compiled in. They are not exports and dyld is not in the shared cache, so
# an export baseline cannot answer for them: --dyld takes the binary itself.
DYLD = [
    ("__ZNK5dyld46Loader13resolveSymbolER11DiagnosticsRNS_12RuntimeStateEiPKcbbU13block_"
     "pointerFvjjRKNS0_14ResolvedSymbolEEb", "the bind hook; without it no app is lifted"),
    ("__ZNK5dyld46Loader20makeSegmentsReadOnlyERNS_12RuntimeStateE",
     "leaving __DATA_CONST writable"),
]


# Every name in a Mach-O's symbol table, locals included, which is the set oslift_symbol_offset
# searches. Thin arm64/arm64e only; dyld on these systems is not fat.
def symtab_names(path):
    import struct

    data = open(path, "rb").read()
    magic, = struct.unpack_from("<I", data, 0)
    if magic != 0xFEEDFACF:
        raise SystemExit(f"{path}: not a thin 64-bit Mach-O (magic {magic:#x})")
    ncmds, = struct.unpack_from("<I", data, 16)
    off = 32
    for _ in range(ncmds):
        cmd, size = struct.unpack_from("<II", data, off)
        if cmd == 0x2:  # LC_SYMTAB
            symoff, nsyms, stroff, strsize = struct.unpack_from("<IIII", data, off + 8)
            out = set()
            for i in range(nsyms):
                strx, = struct.unpack_from("<I", data, symoff + i * 16)
                if 0 < strx < strsize:
                    end = data.index(b"\0", stroff + strx)
                    out.add(data[stroff + strx:end].decode("utf-8", "replace"))
            return out
        off += size
    return set()


def load(path):
    with gzip.open(path) as f:
        return json.load(f)


# Every exported name in the baseline, with one image that exports it, so an absence is an absence
# everywhere rather than in the library this happened to look in.
def index(base):
    where = {}
    for image, data in base["images"].items():
        for name in data.get("exports", ()):
            where.setdefault(name.lstrip("_"), image)
    return where


# shim/ondevice/reexports.txt: each row is a symbol the app imports and the symbol this OS has
# that does the same thing. The targets are all *older* API, so they should be present on every OS
# oslift supports and not only on the newest one -- but that is an assumption, and a target absent
# on an older system makes the layer publish a re-export dyld cannot resolve.
def alias_targets(path):
    rows = []
    for line in open(path):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        parts = line.split()
        if len(parts) >= 2:
            rows.append((parts[1], f"alias target for {parts[0]}"))
    return rows


# The libraries the app's images load, against what the OS has and what oslift ships a stand-in
# for. This is the check that found libswiftObservation: present on 17.0, absent on 16.5, and
# referenced by a strong LC_LOAD_DYLIB, which makes dyld refuse the whole image rather than leave a
# feature inert -- so the app would not have launched at all on 16.5 and nothing else in this file
# would have had the chance to be wrong.
#
# Only absence matters here; what the symbols do about it is the layer's business. A library absent
# from the OS resolves through DYLD_LIBRARY_PATH or DYLD_FRAMEWORK_PATH, so a shipped stand-in
# covers it, and a stand-in for a library the OS does have is inert -- the shared cache wins.
# The libraries the pack re-exports, which is what decides whether an empty stand-in is enough.
#
# A generated stand-in exports nothing: the symbols are the layer's, and the hook rewrites every
# two-level ordinal to a flat lookup so they are found there. Where the pack re-exports the
# library, its own exports include it and its constructors want them, and whether empty is enough
# then turns on whether those symbols exist anywhere else on that OS.
#
# Both halves are measured, on 17.0, by deleting a shipped stand-in so the library really is
# absent. libswift_errno re-exports the real libswiftDarwin, which 17.0 has, so the generated
# empty one worked and the app ran. ImagePlayground declares types that exist nowhere, so mklayer
# died inside the pack's constructor. This flags both, because it can see the re-export and not
# the second half, and says which question to ask.
LC_REEXPORT_DYLIB = 0x8000001F


def pack_reexports(path):
    import struct

    data = open(path, "rb").read()
    heads = []
    magic, = struct.unpack_from(">I", data, 0)
    if magic == 0xCAFEBABE:  # fat: every slice re-exports the same set
        n, = struct.unpack_from(">I", data, 4)
        for i in range(n):
            off, = struct.unpack_from(">I", data, 8 + i * 20 + 8)
            heads.append(off)
    else:
        heads.append(0)
    out = set()
    for base in heads:
        if struct.unpack_from("<I", data, base)[0] != 0xFEEDFACF:
            continue
        ncmds, = struct.unpack_from("<I", data, base + 16)
        off = base + 32
        for _ in range(ncmds):
            cmd, size = struct.unpack_from("<II", data, off)
            if cmd == LC_REEXPORT_DYLIB:
                noff, = struct.unpack_from("<I", data, off + 8)
                end = data.index(b"\0", off + noff)
                out.add(data[off + noff:end].decode("utf-8", "replace"))
            off += size
    return out


# tools/ldprevious.py's table, beside the pack as previous.txt: a library some OS lacks, the library
# that held its contents there, and the versions [from, until) that is so for. The device gives a
# library it lacks a stand-in re-exporting the older one -- the eight Darwin splits, which shipped
# as stand-ins built on a Mac until it did -- so on every OS a row covers and the library is missing
# from, the older one has to be there. Where it is not, the device writes an empty stand-in for a
# strong reference and nothing for a weak one, and the library's symbols bind only through the
# hook's flat lookup, if anything loaded has them.
def previous_rows(path):
    rows = []
    for line in open(path):
        if not line.strip() or line.startswith("#"):
            continue
        parts = line.rstrip("\n").split("\t")
        if len(parts) == 4:
            rows.append(parts)
    return rows


def version_key(text):
    return tuple(int(p) for p in text.split(".") if p.isdigit())


# The rows that apply on an OS of `version` with these images: {library: (older one, whether that
# OS has it)}, for each library it does not have.
def previous_homes(rows, version, present):
    out = {}
    for lib, before, start, until in rows:
        if lib in present or not version_key(start) <= version_key(version) < version_key(until):
            continue
        out[lib] = (before, before in present)
    return out


def library_report(libs_path, standin_dir, have, reexported=frozenset(), homes=None):
    libs = [l.strip() for l in open(libs_path) if l.strip()]
    shipped = set()
    if standin_dir:
        for sub in ("lib", "Frameworks"):
            d = os.path.join(standin_dir, sub)
            if not os.path.isdir(d):
                continue
            for name in os.listdir(d):
                shipped.add(name.replace(".framework", ""))
    rows, generated = [], []
    for lib in libs:
        if lib in have:
            continue
        base = lib.rsplit("/", 1)[-1]
        if base in shipped or base + ".dylib" in shipped:
            continue
        # The device generates an empty stand-in for anything absent, framework or dylib, and that
        # is enough wherever the symbols are the layer's. The exception is a library the pack
        # re-exports: then the pack's own exports include it, its constructors need them, and only
        # a stand-in with real declarations will do.
        if any(lib == r or lib.endswith(r.rsplit("/", 1)[-1]) for r in reexported):
            rows.append((lib, "absent, no stand-in ships, and the pack re-exports it. An empty "
                              "one is enough only where the symbols exist elsewhere on that OS, "
                              "as the Darwin splits' do in libswiftDarwin; where they exist "
                              "nowhere it needs declarations, in shim/oslift"))
        elif homes and homes.get(lib, (None, False))[1]:
            generated.append(f"{lib}, re-exporting {homes[lib][0]}")
        else:
            generated.append(lib)
    return len(libs), rows, generated


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("baselines", nargs="+")
    ap.add_argument("--aliases", help="shim/ondevice/reexports.txt, whose targets must all exist")
    ap.add_argument("--equivalents", default="shim/ondevice/equivalents.txt",
                    help="the table whose insert rows' accessors and literals must exist where "
                         "their member's module does")
    ap.add_argument("--previous", help="shim/oslift/build/previous.txt (tools/ldprevious.py), whose "
                                       "older libraries must exist wherever a row applies")
    ap.add_argument("--libs", help="the app's library list, as osliftgap --libs writes it")
    ap.add_argument("--standins", default="shim/oslift/build",
                    help="where the stand-in libraries are built")
    ap.add_argument("--pack", default="build/oslift/liboslift.dylib",
                    help="the pack, read for which libraries it re-exports")
    ap.add_argument("--dyld", action="append", default=[],
                    help="a dyld binary for that OS, checked for the hook's two symbols")
    ap.add_argument("--quiet", action="store_true")
    args = ap.parse_args()

    bad = 0
    for path in args.dyld:
        names = symtab_names(path)
        missing = [(n, why) for n, why in DYLD if n not in names]
        bad += len(missing)
        print(f"== dyld {path}  ({len(names)} symbols)")
        for n, why in missing:
            print(f"      ABSENT {n}\n             {why}")
        if not missing:
            print(f"   hook symbols: both present")
        print()

    for path in args.baselines:
        base = load(path)
        meta = base["meta"]
        where = index(base)
        # n_images only when the baseline recorded it: the older, partial baselines in this repo
        # have no such key, and a KeyError here would fail a run over a label.
        count = meta.get("n_images", len(base["images"]))
        print(f"== {meta.get('os', '?')} {meta.get('build', '?')}  ({count} images)")
        before = bad
        groups = list(GROUPS)
        if args.aliases:
            groups.append(("alias targets", alias_targets(args.aliases)))
        # Reexports count as present: a library whose name is only ever reached through another
        # image's LC_REEXPORT_DYLIB still resolves.
        present = set(base["images"])
        for data in base["images"].values():
            for r in data.get("reexports", ()) or ():
                present.add(r)
        if args.equivalents and os.path.exists(args.equivalents):
            modules = {p.rsplit("/", 1)[-1] for p in present}
            rows = inserted_values(args.equivalents)
            wanted = [(n, why) for n, module, why in rows if module in modules]
            if wanted:
                groups.append(("inserted values", wanted))
            if len(wanted) < len(rows) and not args.quiet:
                print(f"   inserted values: {len(rows) - len(wanted)} wanted only where "
                      f"{', '.join(sorted({m for _, m, _ in rows if m not in modules}))} is, "
                      f"which is not here")
        homes = None
        if args.previous:
            version = meta.get("os", "").split()[-1]
            homes = previous_homes(previous_rows(args.previous), version, present)
            homeless = sorted((lib, before) for lib, (before, ok) in homes.items() if not ok)
            bad += len(homeless)
            if homeless:
                print(f"   previous homes: {len(homes) - len(homeless)} of {len(homes)}")
                for lib, before in homeless:
                    print(f"      ABSENT {before}\n             what {lib} re-exports here; "
                          f"its stand-in would be empty")
            elif not args.quiet:
                print(f"   previous homes: all {len(homes)} present, for the libraries "
                      f"previous.txt moves that this OS lacks")
        for label, rows in groups:
            missing = [(n, why) for n, why in rows if n.lstrip("_") not in where]
            if missing:
                bad += len(missing)
                print(f"   {label}: {len(rows) - len(missing)} of {len(rows)}")
                for n, why in missing:
                    print(f"      ABSENT {n}\n             {why}")
            elif not args.quiet:
                print(f"   {label}: all {len(rows)} present")
        if args.libs:
            reexported = pack_reexports(args.pack) if os.path.exists(args.pack) else frozenset()
            total, rows, generated = library_report(args.libs, args.standins, present, reexported,
                                                    homes)
            if rows:
                bad += len(rows)
                print(f"   libraries: {total - len(rows)} of {total} resolve")
                for lib, why in rows:
                    print(f"      ABSENT {lib}\n             {why}")
            elif not args.quiet:
                print(f"   libraries: all {total} resolve, in the cache or as a stand-in")
            if generated and not args.quiet:
                print(f"      {len(generated)} of them from a stand-in this device would "
                      f"generate for itself:")
                for lib in generated:
                    print(f"         {lib}")
        # Said even when quiet. A check whose passing output is an empty line reads exactly like a
        # check that did not run, and this one is meant to be read from a loop's tail.
        if args.quiet and bad == before:
            counts = ", ".join(f"{len(rows)} {label}" for label, rows in groups)
            if homes is not None:
                counts += f", {len(homes)} previous homes"
            print(f"   all present: {counts}")
        print()
    if bad:
        print(f"{bad} name(s) the pipeline looks up are not on one of these systems")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

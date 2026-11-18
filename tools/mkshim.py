#!/usr/bin/env python3
"""mkshim.py -- build build/oslift/liboslift.dylib.

  mkshim.py <gap-report.json> [--app <extracted .app>] [--forwards-only]
  mkshim.py --sdk-plan build/sdk/<ver>/worklist.json [--forwards-only]

The first plans the pack from one app's gap, against the 17.0 baseline. The second plans it from
tools/sdkmap.py's worklist -- everything the SDK adds that no supported OS has -- so the pack
answers any app built against that SDK, and leaves what is per app to the device: no stubs, which
the on-device layer writes for the gap it computes there.

The package is built with the second form and --forwards-only: the pack then holds the
hand-written forwards in shim/forwards and shim/forwards6, the stand-ins whose body is what the
SDK's own inlinable code does on an older OS (tools/fallbacks.py), and the types in
typegen.IMPLEMENTED. The phone writes every other nominal type descriptor, protocol descriptor and
opaque type descriptor itself (shim/ondevice/mklayer*.c), from the tables this writes beside the
pack: opaque-self.txt, opaque-protocols.txt, generic-requirements.txt, frozen-layouts.txt,
frozen-types.txt, enum-tags.txt, pack-overrides.txt, c-variables.txt, sdk-conformances.txt.gz, objc-standins.txt
(selgap.py) and rename-families.txt. plan.json, symbols.txt, cdhashes.txt,
opaque-standins-left.txt, opaque-self-left.txt and fallbacks.txt are reports.
"""
import argparse, glob, gzip, json, os, re, subprocess, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import abi, fallbacks, frozenlayout, opaquegen, opaquestandin, protogen, sdkmap, thunkgen
import swiftcache, typegen, weakcheck
import reachable as reachable_mod
from collections import Counter, defaultdict
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
SHIM = os.path.join(ROOT, "shim")
FORWARDS = os.path.join(SHIM, "forwards")
# Compiled for the device's own OS and with availability checking off: these reproduce Swift 6
# signatures -- isolated parameters, typed throws -- that the deployment target predates.
FORWARDS6 = os.path.join(SHIM, "forwards6")
# Where the stand-ins for libraries this OS has no file for are built.
STANDINS = os.path.join(SHIM, "oslift", "build")
# Theos where $THEOS says, else /opt/theos: a checkout in the home directory works as well.
THEOS = os.environ.get("THEOS") or "/opt/theos"
SDK = os.path.join(THEOS, "sdks", "iPhoneOS16.5.sdk")
# Hooks are written as Logos; each .x names the internal generator itself, so what comes out
# needs nothing but the ObjC runtime.
LOGOS = os.path.join(THEOS, "vendor", "logos", "bin", "logos.pl")
# The oldest OS the pack has to load on, which is what the linker resolves each import against.
# Built for 16.5, the pack bound six symbols where 16.5 has them and 15.0 does not -- Foundation's
# Swift overlay and CGFloat's descriptor, which 15.0 keeps in libswiftFoundation and
# libswiftCoreGraphics, and two AppIntents and one StoreKit symbol from iOS 16 -- every one strongly,
# so neither mklayer's dlopen nor the app could load it there. For 15.0 the SDK's $ld$previous
# entries name the older libraries, which 16.5 and 17.0 still answer from, and the iOS 16 symbols
# are weak behind @available. Measured against the same packs built for 16.5: Goodnotes' per-app
# pack keeps its 705 exports and 399 imports with those six the only ones changed, the SDK-planned
# one its 2365 and 412 with three moved and nine iOS 16 references (AppIntents, Charts,
# CoreTransferable, StoreKit) made weak, and every Swift forward and generated stand-in source
# compiles to the same instructions but winback.swift, which no longer tail-calls the weak
# initializer.
TARGET_OS = "15.0"
DEVICE_OS = "17.0"
# Linked weak, being absent on an OS the pack has to load on: both arrived in iOS 16. AppIntents
# was weak without this while every reference to it was to an SDK declaration, which swiftc marks;
# intent_file_parameter.swift calls this OS's initialiser by symbol, which it cannot.
WEAK_FRAMEWORKS = ("AppIntents", "Charts")
# The table of self-returning opaque members, written beside the pack (see main_sdk).
OPAQUE_SELF = "opaque-self.txt"
# Its members whose arguments the SDK's declarations could not place, and why: a report.
OPAQUE_SELF_LEFT = "opaque-self-left.txt"
# The oldest supported OS's export baseline. The worklist is judged against 16.5 and 17.0; the
# fallback stand-ins call only what 15.0 exports as well, since the pack loads there too.
OLDEST_BASELINE = ("15.0", os.path.join(ROOT, "baseline", "ios-15.0.json.gz"))
# What tools/fallbacks.py made of each availability branch and body, one per line.
FALLBACK_REPORT = "fallbacks.txt"
GENERIC_REQUIREMENTS = "generic-requirements.txt"
FROZEN_LAYOUTS = "frozen-layouts.txt"
# The case tags of each resilient enum without payloads the SDK adds (see write_enum_tags).
ENUM_TAGS = "enum-tags.txt"
# Every @frozen type the SDK declares, which an app lays out itself (see write_frozen_types).
FROZEN_TYPES = "frozen-types.txt"
# What each opaque result conforms to, which a donor the device chooses has to as well.
OPAQUE_PROTOCOLS = "opaque-protocols.txt"
# The C and Objective-C global variables the SDK adds, and what each holds, for the device to
# define as data rather than as code (see write_c_variables).
C_VARIABLES = "c-variables.txt"
# The conformances the SDK adds, by conforming type, for the device to write a stand-in's whether
# or not the app imports them (see write_sdk_conformances).
SDK_CONFORMANCES = "sdk-conformances.txt.gz"
# The symbols a forward defines in front of a supported OS's own on purpose (OSLIFT_OVERRIDES). The
# layer keeps every other import this OS has on this OS's definition, ahead of the pack's.
PACK_OVERRIDES = "pack-overrides.txt"
# The reviewed identifier-rename families (tools/renamefamilies.py proposes them), shipped beside a
# pack planned from the SDK they were reviewed for; see copy_rename_families.
RENAME_FAMILIES = "rename-families.txt"
REVIEWED_FAMILIES = os.path.join(SHIM, "ondevice", RENAME_FAMILIES)
# The pack's one slice. What loads it is the lifted app, which runs arm64 -- both lifted apps on the
# 17.0 phone are thin arm64, and the layer mklayer writes for an app is thin arm64 too -- and
# mklayer, which dlopens it and is built arm64 for that reason (tweaks/OSLift/Makefile). The arm64e
# slice served only mklayer, and was half the pack.
ARCHS = ("arm64",)
SHIM_SOURCES = ("runtime.c", "swift_witness_patch.c", "layer_binds.c", "layer_helpers.c",
                "swift_assoc_witness.c", "assoc_recover.c",
                "witness_dump.c", "type_trace.c", "mangled_rewrite.c", "fault_report.c",
                "addr_describe.c", "standin_report.c", "decrypted_dump.c",
                "metal_language.x", "metal_probe.m", "ui_dump.m",
                "metal_drawable.x", "objc_standins.x", "frozen_witnesses.c",
                "layout_fixups.c", "code_dump.c", "hang_report.c", "observation_bridge.m",
                "pack_lookup.c")
SOURCE_EXTS = (".c", ".m", ".x", ".S", ".swift")

# Requirement descriptors are left undefined so they bind to absolute 0 through the resolveSymbol
# hook's weakImport. 17.0's instantiateWitnessTable skips a NULL requirement descriptor and calls
# fatalError on one that is merely outside the protocol's array, so a zero word at a real address
# is worse than nothing. Tn is here and Tb is not: Tb is consumed elsewhere, where leaving it NULL
# produced a read at metadata - 8.
NULL_SUFFIXES = ("Tq", "Tl", "Tn")

# Longest-first: FQOMQ must match MQ before F, vpMV before MV.
DATA_SUFFIXES = ("QOMQ", "vpMV", "MV", "MQ", "WC", "Mn", "Mp", "Mc", "MD", "ML",
                 "WP", "Wa", "Tu", "Tb", "Tn", "N")
CODE_SUFFIXES = ("Ts5", "Ma", "Tj", "fC", "fD", "FZ", "vg", "vs", "ig", "vM", "iM", "is", "vr", "ir",
                 "vw", "vW", "au", "lu", "fc", "fd", "fi", "fP", "fE", "fe", "Mu", "TW", "TE", "F", "Z")

DYLD_PROVIDED = {"dyld_stub_binder", "_dyld_stub_binder", "__tlv_bootstrap"}

# What an aborting async stub claims its context needs. The caller allocates this much from the
# task allocator and writes the standard header into it before jumping; the stub touches none of it.
ASYNC_CONTEXT_SIZE = 256


def classify(sym):
    """'objc' | 'code' | 'data' | 'null' -- what kind of definition the stub needs."""
    if sym.startswith(("_OBJC_CLASS_$_", "_OBJC_METACLASS_$_")):
        return "objc"
    if not sym.startswith(("_$s", "_$S")):
        return "code"
    for suf in NULL_SUFFIXES:
        if sym.endswith(suf):
            return "null"
    for suf in DATA_SUFFIXES:
        if sym.endswith(suf):
            return "data"
    for suf in CODE_SUFFIXES:
        if sym.endswith(suf):
            return "code"
    return "data"  # unknown mangling: zero data is inert, a bad branch target is not


def load_baseline(path):
    with gzip.open(path, "rt") as f:
        b = json.load(f)
    home = defaultdict(list)
    for img, v in b["images"].items():
        for s in v["exports"]:
            home[s].append(img)
    return b["meta"], home


def _demangle(syms, *flags):
    syms = list(syms)
    if not syms:
        return {}
    p = subprocess.run(["xcrun", "swift-demangle", *flags],
                       input="\n".join(syms), capture_output=True, text=True)
    out = p.stdout.splitlines()
    return dict(zip(syms, out)) if len(out) == len(syms) else {}


def demangle(syms):
    return _demangle(syms, "--simplified", "--compact")


def signatures(syms):
    """Demangled with the return type kept: --simplified drops it along with the module names."""
    return _demangle(syms, "--compact")


def _source_files(d):
    return sorted(os.listdir(d)) if os.path.isdir(d) else []


def _logos(src, out):
    """A .x file as the Objective-C Logos makes of it; any other source as it is. Perl's hash
    seed is pinned: Logos orders some of its output by walking a hash, and an unpinned seed gives
    a different .m, and so a different pack, for the same source."""
    if not src.endswith(".x"):
        return src
    dst = os.path.join(out, os.path.basename(src) + ".m")
    with open(dst, "w") as f:
        subprocess.run(["perl", LOGOS, src], stdout=f, check=True,
                       env=dict(os.environ, PERL_HASH_SEED="0"))
    return dst


def _markers(dirs, marker):
    pattern = re.compile(rf"OSLIFT_{marker}:\s*(\S+)")
    for d in dirs:
        for fn in _source_files(d):
            if not fn.endswith(SOURCE_EXTS):
                continue
            with open(os.path.join(d, fn)) as f:
                for line in f:
                    m = pattern.search(line)
                    if m:
                        yield fn, m.group(1)


def forwards_aliases(dirs):
    """[(source file, a symbol it compiles, the name to publish that symbol under as well)].

    For what @_silgen_name cannot rename: a type's own records -- its nominal type descriptor, a
    conformance descriptor -- are named after the type that declares them, and the declaration has
    to be ours. The linker publishes each under the app's name too, as it does typegen's.
    """
    pattern = re.compile(r"OSLIFT_ALIAS:\s*(\S+)\s+(\S+)")
    out = []
    for d in dirs:
        for fn in _source_files(d):
            if not fn.endswith(SOURCE_EXTS):
                continue
            with open(os.path.join(d, fn)) as f:
                out += [(fn, *m.groups()) for m in map(pattern.search, f) if m]
    return out


def swift_flags(path):
    """The extra swiftc flags one forward asks for with OSLIFT_SWIFTFLAGS.

    A stand-in for a resilient type has to be lowered as one: the app passes and returns such a
    value by address and hands a generic member its Self metadata, whereas swiftc lowers a module's
    own small struct by value unless the module is built for library evolution.

    {OLDEST_SDK} stands for the oldest SDK the pack builds against (the clang SDK): a forward
    that conforms an older type to a protocol the newer SDK has grown -- SerialExecutor -- compiles
    against the protocol as the oldest OS declares it, so its witness table names no requirement or
    default that OS does not have (dispatch_serial_queue.swift). {SHIM} stands for shim/, whose
    interfaces/ holds stand-in module interfaces a forward can compile against instead
    (animatable_scalars.swift).
    """
    with open(path) as f:
        return [flag.replace("{OLDEST_SDK}", SDK).replace("{SHIM}", SHIM) for line in f
                for m in [re.search(r"OSLIFT_SWIFTFLAGS:\s*(.*)$", line)] if m
                for flag in m.group(1).split()]


def forwards_provided(dirs):
    out = {sym: fn for fn, sym in _markers(dirs, "PROVIDES")}
    out.update({published: fn for fn, _built, published in forwards_aliases(dirs)})
    return out


def forwards_undefined(dirs):
    return {sym for _fn, sym in _markers(dirs, "UNDEFINED")}


def forwards_may_be_absent(dirs):
    """Imports to weaken, so an OS without them still loads the pack.

    A non-weak flat-namespace import makes dyld refuse the whole image when the symbol is missing,
    which on an older OS costs every app rather than the one API that is unavailable. Weak is the
    OS-neutral choice: where the symbol exists it still binds, so this is not per-OS knowledge.
    The forward that depends on one is unusable on such an OS either way -- the marker says the
    pack must survive that, not that the call will work.
    """
    return {sym for _fn, sym in _markers(dirs, "MAY_BE_ABSENT")}


def plan(gap, home, fwd, called=(), exclude=()):
    strong, weak = {}, {}
    for lib, v in gap["missing"].items():
        for s in v["strong"]:
            strong[s] = lib
        for s in v["weak"]:
            weak[s] = lib

    # A library this OS has no file for is fixed by placing a file at its install name, not by a
    # stub here: an inserted library is searched before a dependency, so the stub would shadow the
    # implementation it stands in for.
    absent = set(gap.get("missing_dylibs", {}))
    for s in [s for s, lib in strong.items() if lib in absent]:
        del strong[s]

    # A symbol the layer is to provide must be absent here entirely, not stubbed: mklayer's
    # --provided-by skips anything the pack resolves, so a stub would make the layer drop the
    # record it was supposed to write.
    out = []
    for syms, is_weak in ((strong, False), (weak, True)):
        for sym, lib in sorted(syms.items()):
            if sym in DYLD_PROVIDED or (is_weak and sym in strong) or sym in exclude:
                continue
            e = {"sym": sym, "want_from": lib}
            if sym in fwd:
                e.update(how="forward", src=fwd[sym])
            elif sym in home:
                e.update(how="reexport", home=home[sym][0])
            # A weak import binds to NULL without aborting the launch, so it gets a stub only
            # where weakcheck.py measured the compiler emitting one that tests nothing -- `adrp;
            # ldr; br` -- which makes null a branch to address zero. A logging stub is then a
            # wrong answer with the symbol's name attached. The null-tested ones stay null.
            elif not is_weak or sym in called:
                e.update(how="stub", kind=classify(sym))
            else:
                continue
            if is_weak:
                e["weak"] = True
                if e["how"] == "stub":
                    e["called"] = True
            out.append(e)
    return out


# Zero is a value of these, so a stub that leaves zero behind has answered.
ZERO_IS_A_VALUE = {"()", "Void", "Never", "Bool", "Int", "UInt", "Int8", "UInt8", "Int16",
                   "UInt16", "Int32", "UInt32", "Int64", "UInt64", "Float", "Double", "CGFloat"}


def returned_value(text):
    """The type a demangled signature answers with, or None where it answers with nothing."""
    if ".getter : " in text:
        return text.rsplit(".getter : ", 1)[1].strip()
    if "->" not in text:
        return None
    return text.rsplit("->", 1)[1].strip()


# A code stub logs its own name and returns, which is an answer only where the caller can use what
# comes back. Where the signature answers with a value, the caller reads one it was never given: a
# buffer the callee should have filled, or registers it should have set. The caller then holds
# whatever was already there. That is how UIListContentConfiguration.header() ended with UIKit
# sending -copy to four words of stack, which faulted in objc_msgSend with none of the app on the
# stack and nothing naming the symbol that was missing.
def uninitialised_stubs(entries):
    code = [e["sym"] for e in entries if e["how"] == "stub" and e.get("kind") == "code"]
    names = signatures(code)
    out = []
    for sym in code:
        text = names.get(sym)
        if not text or text == sym:
            continue
        ret = returned_value(text)
        if not ret or ret.endswith("?") or ret.split(".")[-1] in ZERO_IS_A_VALUE:
            continue
        out.append((ret, sym, text))
    return sorted(out)


def conformance_reach(sym, entries):
    """What else the gap holds about the conforming type, which is what decides the reach.

    A conformance descriptor is read when its witness table is instantiated, and that needs a
    value of the conforming type. The type is absent from this OS, so every way the app can make
    one is in the gap too, and a code stub among them is reached first and puts its own name in the
    log -- it returns zero rather than aborting, so the descriptor is still read after it, but the
    failure has a name in front of it. Nothing in the gap producing one means the app builds the
    value inline and the first thing that goes wrong is the null witness table.
    """
    try:
        nominals, descriptor = abi.conforming_type(sym)
    except abi.Unrecognized as e:
        return None, [(str(e), "")]
    siblings = [(e["sym"], e["how"] if e["how"] != "stub" else f"stub, {e['kind']}")
                for e in entries
                if e["sym"] != sym and e["sym"] != descriptor and nominals[0] in e["sym"]]
    return descriptor, siblings


# Most of them cannot be called: a member of a type this OS does not have has no receiver anything
# here could produce, and neither has one whose parameter is a type this OS cannot make. Separating
# those out is what turns the list into the few that need writing -- and it is the check that would
# have named header() before it crashed, rather than after.
def report_handed_back(handed_back, target, exports=()):
    print(f"  stubs that answer with a value they never wrote ({len(handed_back)}):")
    # The newest SDK, not the one the shim links against: these types are declared only there, and
    # the older target is what makes the compiler say which of them this OS is too old for.
    newest = subprocess.run(["xcrun", "--show-sdk-path", "--sdk", "iphoneos"],
                            capture_output=True, text=True).stdout.strip()
    try:
        reachable, unreachable, unaskable = reachable_mod.classify(
            {sym: text for _ret, sym, text in handed_back}, newest, target,
            device_types=reachable_mod.types_on_device(exports) if exports else None)
    except (ValueError, OSError) as e:
        print(f"    could not be sorted by reachability ({e}); all of them, by return type:")
        for ret, _sym, text in handed_back:
            print(f"    {ret}: {text}")
        return
    if unaskable:
        print(f"    {len(unaskable)} type spelling(s) this could not ask the compiler about, so "
              f"anything naming them is counted as reachable:")
        for t, why in sorted(unaskable.items()):
            print(f"      {t}: {why[:88]}")
    print(f"    {sum(len(v) for v in unreachable.values())} cannot be called at all on this OS:")
    for why, rows in sorted(unreachable.items(), key=lambda kv: -len(kv[1])):
        print(f"      {len(rows):3}  {why}")
    needed = [r for r in reachable if r[3] == reachable_mod.VERDICT_FORWARD]
    chosen = [r for r in reachable if r[3] == reachable_mod.VERDICT_DELIBERATE]
    unknown = [r for r in reachable if r[3] == reachable_mod.VERDICT_UNKNOWN_OWNER]
    rest = [r for r in reachable if r[3] not in (reachable_mod.VERDICT_FORWARD,
                                                 reachable_mod.VERDICT_DELIBERATE,
                                                 reachable_mod.VERDICT_UNKNOWN_OWNER)]
    print(f"    {len(needed)} are reachable and a forward could answer with a real value:")
    for _sym, sig, ret, _v in sorted(needed, key=lambda r: r[1]):
        print(f"      {sig}\n        -> {ret}")
    if chosen:
        print(f"    {len(chosen)} are reachable and left as stubs on purpose:")
        for sym, sig, _ret, _v in sorted(chosen, key=lambda r: r[1]):
            print(f"      {sig[:96]}\n        {reachable_mod.LEFT_AS_STUBS[sym.lstrip('_')]}")
    if unknown:
        print(f"    {len(unknown)} name an owner this SDK does not declare, so they could not be "
              f"judged -- analyse with the SDK the app was built against:")
        for _sym, sig, _ret, _v in sorted(unknown, key=lambda r: r[1]):
            print(f"      {sig[:96]}")
    if rest:
        print(f"    {len(rest)} are reachable and answer with something this cannot build:")
        for _sym, sig, _ret, verdict in sorted(rest, key=lambda r: r[1]):
            print(f"      {verdict}:\n        {sig}")


# What the build said it would answer, against what it actually exports. A stand-in that compiles
# but publishes nothing under the name the app imports is invisible: the import binds to null, and
# because these are the weak ones the app calls without testing, the call branches to address zero
# far from anything that names the symbol. An opaque stand-in did exactly that -- it published the
# descriptor and not the member it belongs to -- and only a crash at pc 0 said so.
def unpublished_claims(slices, entries):
    exported = set()
    for o in slices:
        out = subprocess.run(["nm", "-gU", o], capture_output=True, text=True).stdout
        exported |= {line.split()[-1] for line in out.splitlines() if line.strip()}
    claimed = [(e["sym"], e["how"]) for e in entries
               if e["how"] in ("stub", "forward") and e.get("kind") != "null"]
    return sorted((sym, how) for sym, how in claimed if sym not in exported)


# Where the pack's stubs go, by kind; shim/ondevice/mklayer.c's pack_stub() reads the same names.
STUB_SECTIONS = {"code": "__oslift_stubs", "async pointer": "__oslift_stubtu",
                 "data": "__oslift_stubs"}


def emit_stubs_asm(path, entries):
    """Code stubs tail-call the logger with their own name; data stubs are a zero word.

    An async entry point's async function pointer gets a real relative pointer to the stub rather
    than a zero word, because a zero relative pointer resolves to the record's own address and the
    call branches into data; and that stub aborts instead of returning, an async call leaving no
    return address behind.
    """
    code = [e for e in entries if e["how"] == "stub" and e["kind"] == "code"]
    data = [e for e in entries if e["how"] == "stub" and e["kind"] == "data"]
    stubbed = {e["sym"] for e in entries if e["how"] == "stub"}
    suffix = abi.SUFFIX_ASYNC_FUNCTION_POINTER
    pointers = [e for e in data if e["sym"].endswith(suffix)
                and e["sym"][:-len(suffix)] in stubbed]
    entry_of = {e["sym"][:-len(suffix)] for e in pointers}
    # Each kind of stub in a section of its own (STUB_SECTIONS), so the device's layer writer can
    # tell a symbol the pack only stubs from one it answers, and answer the first itself: it knows
    # the return type from the phone's demangler, and the layer is ahead of the pack in dyld's
    # flat search.
    L = [f".section __TEXT,{STUB_SECTIONS['code']},regular,pure_instructions", ".p2align 2"]
    for i, e in enumerate(code):
        L += [f'.globl "{e["sym"]}"', f'"{e["sym"]}":',
              f"\tadrp\tx0, Lnm{i}@PAGE", f"\tadd\tx0, x0, Lnm{i}@PAGEOFF",
              "\tb\t_oslift_missing_async" if e["sym"] in entry_of else "\tb\t_oslift_missing"]
    L += ["", ".section __TEXT,__cstring,cstring_literals"]
    for i, e in enumerate(code):
        L += [f"Lnm{i}:", f'\t.asciz\t"{e["sym"]}"']
    # In __TEXT so the relative pointer to the stub is a short hop within the segment, and 4-byte
    # aligned because the record is two 32-bit fields: the offset, then the context size.
    if pointers:
        L += ["", f".section __TEXT,{STUB_SECTIONS['async pointer']}", ".p2align 2"]
        for i, e in enumerate(pointers):
            L += [f'.globl "{e["sym"]}"', f'"{e["sym"]}":', f"Lafp{i}:",
                  f'\t.long\t"{e["sym"][:-len(suffix)]}" - Lafp{i}',
                  f"\t.long\t{ASYNC_CONTEXT_SIZE}"]
    L += ["", f".section __DATA,{STUB_SECTIONS['data']}", ".p2align 3"]
    for e in data:
        if e in pointers:
            continue
        L += [f'.globl "{e["sym"]}"', f'"{e["sym"]}":', "\t.quad\t0"]
    L.append("")
    with open(path, "w") as f:
        f.write("\n".join(L))
    return len(code), len(data), len(pointers)


def emit_stubs_objc(path, entries):
    names = [e["sym"].split("_OBJC_CLASS_$_")[-1] for e in entries
             if e["how"] == "stub" and e["kind"] == "objc"]
    L = ["#import <Foundation/Foundation.h>"]
    for n in names:
        L += [f"@interface {n} : NSObject @end", f"@implementation {n} @end"]
    L.append("")
    with open(path, "w") as f:
        f.write("\n".join(L))
    return len(names)


def resolve_reexports(entries, sdk):
    """{home image: its SDK .tbd}. A home with no .tbd can't be linked: demote it to a stub."""
    tbds, absent = {}, set()
    for e in entries:
        if e["how"] != "reexport":
            continue
        h = e["home"]
        if h not in tbds and h not in absent:
            p = re.sub(r"\.dylib$", ".tbd", os.path.join(sdk, h.lstrip("/")))
            (tbds.setdefault(h, p) if os.path.exists(p) else absent.add(h))
        if h in absent:
            e.update(how="stub", kind=classify(e["sym"]), unresolved_home=h)
            e.pop("home", None)
    return tbds


def standin_libraries(root):
    libs = sorted(glob.glob(os.path.join(root, "lib", "*.dylib")))
    for fw in sorted(glob.glob(os.path.join(root, "Frameworks", "*.framework"))):
        binary = os.path.join(fw, os.path.basename(fw)[: -len(".framework")])
        if os.path.exists(binary):
            libs.append(binary)
    return libs


def dynamically_looked_up(dylib):
    """Every undefined symbol `nm` says is looked up flat at load rather than bound to a library.

    The name is the word before the marker: a weak import reads `(undefined) weak external _x`.
    """
    text = subprocess.run(["nm", "-m", "-u", dylib], capture_output=True, text=True).stdout
    out = set()
    for line in text.splitlines():
        parts = line.split()
        if "(dynamically" in parts and parts.index("(dynamically") > 0:
            out.add(parts[parts.index("(dynamically") - 1])
    return out


def build(out, entries, standins, thunks, protocols, types,
          opaque_standins, opaque_functions, protocol_symbols, dynamic_lookup=None,
          fallback=None):
    """`fallback`, when given, is (stand-ins, the declarations they call by symbol) from
    tools/fallbacks.py.

    `dynamic_lookup`, when given, is the set of symbols the pack may leave to a flat lookup.

    The link then leaves every undefined symbol to one -- -undefined dynamic_lookup, which ld calls
    deprecated on iOS and still honours -- and each slice is checked afterwards: anything looked up
    that is not in the set is a symbol missing by mistake, and fails the build as the per-symbol
    -U list does at link time. A plan from an SDK needs this because the undefined symbols are
    whatever thousands of generated declarations happen to reference, which is not known until
    they are compiled.
    """
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, PACK_OVERRIDES), "w") as f:
        f.write("".join(f"{sym}\n" for sym in
                        sorted({s for _fn, s in _markers((FORWARDS, FORWARDS6), "OVERRIDES")})))
    tbds = resolve_reexports(entries, SDK)
    asm = os.path.join(out, "stubs.S")
    objc = os.path.join(out, "stubs_objc.m")
    ncode, ndata, nasync = emit_stubs_asm(asm, entries)
    nobjc = emit_stubs_objc(objc, entries)
    reexports = sorted(tbds)

    srcs = [asm, objc] + [_logos(os.path.join(SHIM, n), out) for n in SHIM_SOURCES]
    # The forwards written in C or assembly name symbols that their Swift partners define hidden --
    # CGRect's descriptor, the chart scales -- so they are linked with the Swift objects, into the
    # one object that self_interpose.c joins below.
    forward_srcs, swift_srcs, swift6_srcs = [], [], []
    for d, bucket in ((FORWARDS, swift_srcs), (FORWARDS6, swift6_srcs)):
        for fn in _source_files(d):
            if fn.endswith((".c", ".m", ".x", ".S")):
                forward_srcs.append(_logos(os.path.join(d, fn), out))
            elif fn.endswith(".swift"):
                bucket.append(os.path.join(d, fn))

    # Architecture-independent, so these join the shared source list rather than a per-slice one.
    proto_srcs, _proto_syms = protogen.emit(out, protocols)
    srcs += proto_srcs
    type_srcs, type_aliases, type_conformances = typegen.emit(out, types)
    opaque_srcs, opaque_members = opaquestandin.emit(out, opaque_standins, opaque_functions)
    fallback_srcs, fallback_members = [], {}
    if fallback and fallback[0]:
        path, fallback_members = fallbacks.emit(out, *fallback)
        fallback_srcs = [path]
    generated = list(type_srcs) + list(opaque_srcs) + fallback_srcs

    undefined = sorted({e["sym"] for e in entries if e.get("kind") == "null"} |
                       forwards_undefined((FORWARDS, FORWARDS6)))

    slices = []
    for arch in ARCHS:
        # A Swift forward carries the mangling the app asks for via @_silgen_name, so it has to be
        # compiled per slice and linked in as an object; swiftc cannot emit both at once.
        swift_objs = []
        objects = {}
        # Availability checking is off for the generated sources because a shape measured from the
        # app can need a language feature newer than the deployment target -- a parameter pack.
        jobs = ([(s, TARGET_OS, []) for s in swift_srcs] +
                [(s, TARGET_OS, ["-Xfrontend", "-disable-availability-checking"])
                 for s in generated] +
                [(s, DEVICE_OS, ["-Xfrontend", "-disable-availability-checking"])
                 for s in swift6_srcs])

        def compile_one(job):
            src, os_version, extra = job
            so = os.path.join(out, f"{os.path.basename(src)}.{arch}.o")
            return src, so, swiftcache.run(["xcrun", "-sdk", "iphoneos", "swiftc", "-emit-object",
                                            "-target", f"{arch}-apple-ios{os_version}",
                                            "-module-name", "osliftforwards", "-O",
                                            "-runtime-compatibility-version", "none",
                                            "-parse-as-library", *extra, *swift_flags(src), "-o",
                                            so, src])

        # Each file is its own swiftc, so they are compiled side by side, and taken back in the
        # order they were listed: the link takes the objects in that order, and the pack is the
        # same whichever finished first.
        swiftcache.identity()
        with ThreadPoolExecutor(max_workers=os.cpu_count() or 4) as pool:
            compiled = list(pool.map(compile_one, jobs))
        for src, so, sp in compiled:
            if sp.returncode != 0:
                sys.exit(sp.stderr[-4000:])
            swift_objs.append(so)
            objects[src] = so
        # A stand-in type's own symbol is computed from its declaration, and Swift's mangling
        # substitutes repeated words, so a name chosen badly would silently produce a symbol
        # typegen does not predict -- a link failure quoting a mangling. Checked here instead,
        # where the answer is a missing symbol by name.
        aliases = list(type_aliases)
        for src in type_srcs:
            missing_standins = typegen.check(objects[src], type_aliases)
            if missing_standins:
                sys.exit("the stand-in types did not build the symbols the aliases need:\n  " +
                         "\n  ".join(missing_standins))
            found, unmatched = typegen.resolve_conformances(objects[src], type_conformances)
            aliases += found
            # The linker cannot publish these -- see emit_conformance_binds -- so the table the
            # runtime builds is written into the app's slot at load instead. Not fatal either way:
            # without the bind the stub that was there before is still there.
            bind_srcs, why_not = typegen.emit_conformance_binds(out, arch, unmatched,
                                                               protocol_symbols)
            swift_objs += bind_srcs
            for what in why_not:
                print(f"  no witness table to publish or bind for {what}")
        for src in opaque_srcs:
            found, unmatched = opaquestandin.resolve(objects[src], opaque_members)
            if unmatched:
                sys.exit("the opaque stand-ins did not build a descriptor for:\n  " +
                         "\n  ".join(unmatched))
            aliases += found
        fallback_unmade = set()
        for src in fallback_srcs:
            found, unmade = fallbacks.resolve(objects[src], fallback_members, fallback[0])
            # Left to the layer rather than failing the pack: mklayer asks the pack itself what it
            # resolves (--provided-by), so a stand-in that did not build is the layer's stub, as it
            # was before the planner offered it.
            if unmade:
                print("  fallback stand-ins that did not build, left to the layer:\n    " +
                      "\n    ".join(unmade))
                fallback_unmade.update(unmade)
            aliases += found
        # Checked against the object that is meant to define each one, by name: a mangling
        # predicted wrongly in the marker is otherwise a link error quoting the alias list.
        for fn, built, published in forwards_aliases((FORWARDS, FORWARDS6)):
            obj = next((o for s, o in objects.items() if os.path.basename(s) == fn), None)
            if obj is None or built not in typegen._global_symbols(obj):
                sys.exit(f"{fn} says OSLIFT_ALIAS {built}, which no Swift object compiled from "
                         f"it defines")
            aliases.append((built, published))
        alias_list = typegen.emit_alias_list(out, aliases) if aliases else None

        # A requirement's dispatch thunk cannot be written in Swift -- it is called at a different
        # abstraction than the extension member that implements it -- so the adapter between them
        # is generated from the mangling, against the body just compiled.
        gen_asm, gen_c = thunkgen.emit(out, arch, list(swift_objs), thunks)
        if gen_asm:
            swift_objs += [gen_asm, gen_c]

        # Swift emits one __swift_FORCE_LOAD_$_<module> reference per module it autolinks. The SDK
        # this links against does not ship several of them, and nothing here needs force-loading:
        # every library the forwards call is on the link line already. Defining the markers
        # satisfies the references and emits no code.
        if swift_objs:
            u = subprocess.run(["nm", "-u", *swift_objs], capture_output=True, text=True).stdout
            markers = sorted({l.strip() for l in u.splitlines()
                              if "_swift_FORCE_LOAD_$_" in l})
            if markers:
                ms = os.path.join(out, f"forceload.{arch}.S")
                L = [".section __DATA,__data", ".p2align 3"]
                for m in markers:
                    L += [f'.globl "{m}"', f'"{m}":', "\t.quad\t0"]
                with open(ms, "w") as f:
                    f.write("\n".join(L) + "\n")
                swift_objs.append(ms)

        cflags = ["-arch", arch, "-isysroot", SDK, "-target", f"{arch}-apple-ios{TARGET_OS}", "-O2",
                  # A dropped attribute changes a calling convention without a word in the build
                  # (clang ignored swift_self, and a forward read its self from x3).
                  "-Werror=unknown-attributes",
                  # oslift_shim.h, for the .x files, whose Logos output is compiled from `out`.
                  "-I", SHIM,
                  # oslift_layer.h, for the paths the shim and the daemon have to agree on.
                  "-I", os.path.join(ROOT, "dyldhook")]

        # dyld redirects calls through an interpose in every image but the one carrying it, and the
        # forwards are linked into that one: their own associated-type and type-name lookups reached
        # the runtime unanswered, and AsyncIteratorProtocol's next(isolation:) died asking for
        # Failure on 17.0. Linked into one object with self_interpose.c first, they bind to its
        # hidden definitions, which this link makes local, so the shim's own calls still reach the
        # runtime.
        forwards = forward_srcs + swift_objs
        if forwards:
            merged = os.path.join(out, f"forwards.{arch}.o")
            p = subprocess.run(["xcrun", "clang", "-r", "-nostdlib", *cflags, "-o", merged,
                                os.path.join(SHIM, "self_interpose.c"), *forwards],
                               capture_output=True, text=True)
            if p.returncode != 0:
                sys.exit(p.stderr[-4000:])
            forwards = [merged]

        o = os.path.join(out, f"liboslift.{arch}.dylib")
        cmd = ["xcrun", "clang", "-dynamiclib", *cflags,
               "-install_name", "/var/jb/usr/lib/oslift/liboslift.dylib",
               "-o", o, *srcs, *forwards, "-L", os.path.join(SDK, "usr/lib/swift"),
               "-lswiftCore", "-lobjc", "-framework", "Foundation"]
        for r in reexports:
            cmd += [f"-Wl,-reexport_library,{tbds[r]}"]
        # Re-exported rather than copied in, so that the lifter's other answer to an absent
        # library -- pointing its load command at the shim -- reaches the stand-in's real symbols.
        for lib in standins:
            cmd += [f"-Wl,-reexport_library,{lib}"]
        # Left for the device to resolve, and named individually rather than opening the link with
        # dynamic_lookup, so a symbol that is missing by mistake is still a build error. A plan
        # from an SDK opens it instead and makes the same check after the link, below.
        if dynamic_lookup is None:
            for sym in undefined:
                cmd += [f"-Wl,-U,{sym}"]
        else:
            # Chained fixups asked for by name: with dynamic_lookup the linker otherwise writes the
            # arm64 slice's binds as LC_DYLD_INFO opcodes, which machoimports cannot rewrite, so
            # the weakening below silently skipped the slice an arm64 app loads and left
            # withThrowingDiscardingTaskGroup a strong flat import there, which 16.5 and 15.0
            # cannot bind. arm64e gets chained fixups either way.
            cmd += ["-Wl,-undefined,dynamic_lookup", "-Wl,-fixup_chains"]
        if alias_list:
            cmd += [f"-Wl,-alias_list,{alias_list}"]
        # Frameworks a supported OS does not have, which a forward's Swift autolinks as strong load
        # commands: with Charts strong the pack would not load on 15.0, and with it every lifted
        # app. Weak, the library is left unloaded there and every import from it binds to null,
        # which only a forward for that framework's own types could reach.
        for framework in WEAK_FRAMEWORKS:
            cmd += [f"-Wl,-weak_framework,{framework}"]
        cmd += ["-Wl,-no_warn_duplicate_libraries", "-Wl,-w"]
        p = subprocess.run(cmd, capture_output=True, text=True)
        if p.returncode != 0:
            print(" ".join(cmd), file=sys.stderr)
            sys.exit(p.stderr[-4000:])
        if dynamic_lookup is not None:
            looked_up = dynamically_looked_up(o)
            unexpected = sorted(looked_up - dynamic_lookup)
            if unexpected:
                print(f"  {arch}: {len(unexpected)} symbol(s) left to a flat lookup that the plan "
                      f"does not leave undefined on purpose:", file=sys.stderr)
                for sym in unexpected[:40]:
                    print(f"    {sym}", file=sys.stderr)
                sys.exit("a symbol missing by mistake binds to null on the device, far from here")
            print(f"  {arch}: nm -u: {len(looked_up)} symbol(s) looked up flat, all left "
                  f"undefined on purpose")
        slices.append(o)

    # A fallback that did not build was handed back to the layer above, not answered here.
    unpublished = [(sym, how) for sym, how in unpublished_claims(slices, entries)
                   if sym not in fallback_unmade]
    if unpublished:
        print(f"  {len(unpublished)} symbol(s) this build answers but does not export:",
              file=sys.stderr)
        for sym, how in unpublished[:20]:
            print(f"    {how}: {sym}", file=sys.stderr)
        sys.exit("a symbol answered but not exported binds to null in the app, and a weak import "
                 "the app calls without testing makes that a branch to zero")

    fat = os.path.join(out, "liboslift.dylib")
    # One slice is copied rather than wrapped: lipo gives even one a fat header, padded to 16 KB.
    if len(slices) == 1:
        subprocess.run(["cp", slices[0], fat], check=True)
    else:
        subprocess.run(["xcrun", "lipo", "-create", *slices, "-output", fat], check=True)

    # Before signing, since this rewrites the import table.
    absent = sorted(forwards_may_be_absent((FORWARDS, FORWARDS6)))
    if absent:
        p = subprocess.run([sys.executable, os.path.join(HERE, "machoimports.py"), "weaken", fat,
                            *absent], capture_output=True, text=True)
        if p.returncode != 0:
            sys.exit(f"could not weaken {len(absent)} import(s): {p.stderr[-2000:]}")
        # machoimports passes over a slice it cannot read and still exits 0, which is how an
        # opcode-bound arm64 slice went unweakened without a word.
        if "no LC_DYLD_CHAINED_FIXUPS" in p.stdout:
            sys.exit(f"could not weaken imports in every slice:\n{p.stdout.strip()}")
        print(f"  weakened {len(absent)} import(s) an older OS may not have")
    # Ad hoc, which is all a dylib under /var/jb needs to load: no trustcache entry (that is an
    # executable's). The cdhashes are a report, and none at all means the signing failed.
    subprocess.run(["ldid", "-S", fat], check=True)
    cdhashes = []
    for arch in ARCHS:
        p = subprocess.run(["codesign", "-dvvv", "--arch", arch, fat],
                           capture_output=True, text=True)
        for line in (p.stdout + p.stderr).splitlines():
            if line.startswith("CDHash="):
                cdhashes.append(line.split("=", 1)[1].strip())
    with open(os.path.join(out, "cdhashes.txt"), "w") as f:
        f.write("".join(h + "\n" for h in sorted(set(cdhashes))))
    if not cdhashes:
        sys.exit("no cdhashes after signing: the shim would be rejected at load")
    return fat, reexports, ncode, ndata, nasync, nobjc


def implemented_members(opaque_standins, missing):
    """The members whose opaque stand-in implements them as well as describing their result.

    Only a stand-in written from the member's own declaration does: it carries the member's symbol
    by @_silgen_name. One written from the generic shape alone publishes the descriptor and nothing
    else, so claiming its member would be claiming a symbol the pack does not export -- which
    unpublished_claims stops the build for, and an SDK's plan has dozens of.
    """
    suffix = len(opaquegen.SUFFIX)
    return {s[:-suffix] for s, spec in opaque_standins.items()
            if s[:-suffix] in missing and spec.get("verbatim")}


# ---------------------------------------------------------------------------------------------
# A pack planned from the SDK

def load_sdk_plan(path, everywhere=False):
    """What a pack planned from sdkmap's worklist needs out of it.

    (header, the symbols no supported OS exports, the symbols some supported OS does not export,
    {symbol: its library where the entry names one}, {nominal type descriptor: (generic
    parameters, is a pack)}, {generic nominal type descriptor: its key requirements, or None
    where their order is not certain}, {nominal type descriptor: its frozen layout, or {"left":
    why} where it has none}, {opaque type descriptor: (the generic parameters of its member's
    type, the protocols its result conforms to)}, {C variable's USR: its symbols}, the conformance
    descriptors some baseline lacks).

    "Missing" is what some supported OS lacks: a symbol the floor (16.5) lacks and 17.0 has is the
    pack's to answer as much as one no OS has, or the floor gets the layer's stub for every iOS 17
    API an app built for 18 calls unguarded -- AsyncStream.makeStream, the array growth
    pre-specializations, ImageResource. Defining such a symbol in the pack does not replace the
    newer OS's implementation there: the layer re-exports the OS's own for any import the OS has
    and the pack defines (mklayer_alias.c, "this OS before the pack"). `everywhere` restores the
    older rule, only what no supported OS has. Only a symbol every baseline has is the pack's to
    refer to, whichever rule; packcheck holds the pack to that on each OS.
    """
    header, entries = sdkmap.read_worklist(path)
    missing, somewhere, library_of, arity, requirements = set(), set(), {}, {}, {}
    frozen, opaque, cvars, conformances = {}, {}, {}, set()
    for e in entries:
        if e.get("kind") == "c-variable":
            cvars[e["id"]] = list(e.get("symbols") or {})
        if e.get("kind") == "conformance":
            conformances |= {sym for sym, present in (e.get("symbols") or {}).items()
                             if sym.endswith(abi.SUFFIX_CONFORMANCE) and
                             len(present) < len(header["baselines"])}
        if e.get("frozen"):
            for sym in e.get("symbols") or {}:
                if typegen.DESCRIPTOR.match(sym):
                    frozen[sym] = e["frozen"]
        if e.get("opaque_protocols"):
            for sym in e.get("symbols") or {}:
                if sym.endswith(opaquegen.SUFFIX):
                    opaque[sym] = (e.get("context_params", 0), e["opaque_protocols"])
        lib = e.get("library")
        for sym, present in (e.get("symbols") or {}).items():
            somewhere.add(sym)
            if (present if everywhere else len(present) >= len(header["baselines"])):
                continue
            missing.add(sym)
            # An entry whose symbols span libraries names a list; those are module splits such as
            # SwiftUI and SwiftUICore, both present, so only a single library is worth keeping.
            if isinstance(lib, str):
                library_of[sym] = lib
        if e.get("kind") == "type":
            for sym in e.get("symbols") or {}:
                if typegen.DESCRIPTOR.match(sym):
                    arity[sym] = (e.get("generic_params", 0), "pack" in e.get("flags", ()))
                    if e.get("generic_params"):
                        requirements[sym] = e.get("requirements")
    return (header, missing, somewhere, library_of, arity, requirements, frozen, opaque, cvars,
            conformances)


# Standard-library protocols are mangled as substitutions; the rest are spelled out.
STDLIB_PROTOCOLS = {
    "Equatable": "$sSQMp", "Hashable": "$sSHMp", "Comparable": "$sSLMp",
    "Sequence": "$sSTMp", "Collection": "$sSlMp", "BidirectionalCollection": "$sSKMp",
    "RandomAccessCollection": "$sSkMp", "MutableCollection": "$sSMMp",
    "RangeReplaceableCollection": "$sSmMp", "RawRepresentable": "$sSYMp",
    "BinaryInteger": "$sSzMp", "FixedWidthInteger": "$ss17FixedWidthIntegerMp",
    "BinaryFloatingPoint": "$sSBMp", "FloatingPoint": "$sSFMp", "Numeric": "$sSjMp",
    "SignedNumeric": "$sSgMp", "Strideable": "$sSxMp", "StringProtocol": "$sSyMp",
    "Error": "$ss5ErrorMp", "Identifiable": "$ss12IdentifiableMp",
    "CustomStringConvertible": "$ss23CustomStringConvertibleMp",
    "Encodable": "$sSEMp", "Decodable": "$sSeMp",
}
# Protocols with no witness table, which add no key argument.
MARKER_NAMES = {"Sendable", "Copyable", "Escapable", "BitwiseCopyable", "SendableMetatype"}
INTERFACE_TYPE = re.compile(
    r"\b(?:struct|enum|class)\s+(\w+)<([^>]*)>([^{]*)\{")


def interface_requirements(sdk, entries, wanted, exported):
    """{descriptor: key requirements} for generic types the symbol graphs leave out -- the
    underscored ones, which the worklist has only as symbols -- read from their declarations in
    the SDK's textual interfaces. An app passes the real type's key arguments, so a stand-in that
    declares none for `_ValueTransactionModifier<Value: Equatable>` put the field offset vector
    over the Equatable table, and the Claude app copied a closure from the wrong offset. The same
    certainty rule as sdkmap.key_requirements: one non-marker protocol per parameter at most, its
    descriptor one the SDK exports, else None (`?`, no stand-in rather than a wrong one)."""
    texts = {}

    def interface(module):
        if module not in texts:
            texts[module] = ""
            for base in (f"System/Library/Frameworks/{module}.framework/Modules",
                         "usr/lib/swift"):
                path = os.path.join(sdk, base, f"{module}.swiftmodule",
                                    "arm64e-apple-ios.swiftinterface")
                if os.path.exists(path):
                    with open(path, errors="replace") as f:
                        texts[module] = f.read()
                    break
        return texts[module]

    def descriptor(protocol):
        mod, _, name = protocol.rpartition("::")
        name = name.strip()
        if mod in ("", "Swift") and name in STDLIB_PROTOCOLS:
            return STDLIB_PROTOCOLS[name]
        mods = [mod] + (["SwiftUI"] if mod == "SwiftUICore" else [])
        for m in mods:
            sym = f"$s{len(m)}{m}{len(name)}{name}Mp"
            if "_" + sym in exported:
                return sym
        return None

    found = {}
    for e in entries:
        sym = e.get("id")
        if sym not in wanted or not e.get("module"):
            continue
        name = (e.get("name") or "").rsplit(".", 1)[-1]
        text = interface(e["module"])
        for m in INTERFACE_TYPE.finditer(text):
            if m.group(1) != name:
                continue
            params, constraints = [], []
            for p in m.group(2).split(","):
                p = p.strip()
                if not p:
                    continue
                head, _, inline = p.partition(":")
                params.append(head.strip())
                constraints += [(head.strip(), c) for c in inline.split("&") if c.strip()]
            where = m.group(3).partition(" where ")[2]
            for c in where.split(","):
                lhs, _, rhs = c.partition(":")
                if rhs:
                    constraints.append((lhs.strip(), rhs))
            per, certain = {}, True
            for lhs, rhs in constraints:
                rhs = rhs.strip()
                proto = rhs.rpartition("::")[2].strip()
                if rhs.startswith("~") or proto in MARKER_NAMES or proto == "AnyObject":
                    continue
                if lhs not in params or lhs in per:
                    certain = False
                    break
                d = descriptor(rhs)
                if not d:
                    certain = False
                    break
                per[lhs] = d
            found[sym] = (len(params),
                          [[params.index(p), d] for p, d in sorted(per.items(),
                                                                  key=lambda x: params.index(x[0]))]
                          if certain else None)
            break
    return found


def requirement_row(requirements):
    """A generic type's key requirements as generic-requirements.txt spells them: each
    `parameter index:protocol descriptor`, space-separated and in the signature's order, or `?`
    where the order is not certain and the device writes no stand-in rather than a wrong one."""
    if requirements is None:
        return "?"
    return " ".join(f"{index}:{protocol}" for index, protocol in requirements)


# Resilient types whose layout is ours to choose, and chosen: an app handles them only through
# their metadata, so the stand-in can be laid out as the pack's forwards that make and read them
# expect. The layer writes a stand-in only where the OS lacks the type, so a row never meets the
# real one. Each row is a frozen-layouts.txt row; the forwards named beside it depend on it.
CHOSEN_LAYOUTS = {
    # (name: String, bundle: Bundle) -- shim/forwards/developer_resources.{c,swift}: the iOS 17
    # asset-catalog resources, which 16.5 has no DeveloperToolsSupport for.
    "_$s21DeveloperToolsSupport13ImageResourceVMn": "-\t-\tt:SS u",
    "_$s21DeveloperToolsSupport13ColorResourceVMn": "-\t-\tt:SS u",
    # iOS 17's Transition values -- shim/forwards/transitions.{S,swift}: their initialisers write
    # these fields and AnyTransition(_:) reads them back into the older AnyTransition. Opacity,
    # Identity and Slide carry nothing, so their stand-ins keep size 0.
    "_$s7SwiftUI15ScaleTransitionVMn": "-\t-\td:8:8 d:8:8 d:8:8",   # scale, anchor.x, anchor.y
    "_$s7SwiftUI14MoveTransitionVMn": "-\t-\td:1:1",                # edge
    "_$s7SwiftUI14PushTransitionVMn": "-\t-\td:1:1",                # edge
    "_$s7SwiftUI16OffsetTransitionVMn": "-\t-\td:8:8 d:8:8",        # width, height
    # (traits: OsliftMutableTraits) -- shim/forwards/trait_overrides.m and trait_mutations.swift:
    # traitOverrides' value, and the conformer a mutations closure's existential holds.
    "_$s5UIKit16UITraitOverridesVMn": "-\t-\tu",
    # (space: CoordinateSpace) -- shim/forwards/coordinate_space.swift: `.named(_:)` and
    # `.scrollView` write it, frame(in:) reads it.
    "_$s7SwiftUI20NamedCoordinateSpaceVMn": "-\t-\tt:7SwiftUI15CoordinateSpaceO",
}


def write_frozen_layouts(path, header, frozen):
    """frozen-layouts.txt: each @frozen struct the SDK adds that has stored properties, as the
    properties tools/frozenlayout.py found, and each @frozen enum without payloads, as its case
    count, for mklayer to give that type's stand-in value witnesses of the type's real size
    (shim/frozen_layout.h has the record it becomes, and its encoder reads these rows). Every type
    newer than the floor, not only those no supported OS has: a device writes a stand-in for
    whatever its own OS lacks. Those left out are listed in comments at the end with the reason;
    their stand-ins keep the empty tuple's witnesses."""
    rows = {s: l for s, l in frozen.items() if l.get("fields")}
    left = {s: l["left"] for s, l in frozen.items() if "left" in l}
    with open(path, "w") as f:
        f.write(f"# Generated by tools/mkshim.py from {header['sdk']['name']} "
                f"({header['sdk']['build']}) via tools/frozenlayout.py -- do not edit.\n"
                f"#\n"
                f"#   <descriptor>\\t<size:stride:align:xi or ->\\t<@_alignment or ->\\t<fields>\n"
                f"#\n"
                f"# The fields in declaration order: g:<generic argument index>, d:<size>:<align> "
                f"for plain data,\n"
                f"# o and u for a native and a possibly-Objective-C reference, t:<mangled "
                f"name>[:<size>:<align>:<xi>]\n"
                f"# for a type looked up in the stand-in's own context, and s:<n>[:<@_alignment>] "
                f"for a frozen type\n"
                f"# laid out in place, whose n fields follow; e:<cases> alone for an enum without "
                f"payloads. The\n"
                f"# first column is the SDK's layout of the whole type where it is fixed, which "
                f"the device's sum\n"
                f"# is checked against.\n")
        f.write("".join(frozenlayout.row(s, l) + "\n" for s, l in sorted(rows.items())))
        chosen = {s: r for s, r in CHOSEN_LAYOUTS.items() if s not in rows}
        if chosen:
            f.write("\n# Chosen, not the SDK's: resilient types laid out as the pack's forwards "
                    "expect (CHOSEN_LAYOUTS):\n")
            f.write("".join(f"{s}\t{r}\n" for s, r in sorted(chosen.items())))
        if left:
            f.write("\n# Left out, with their stand-ins at size 0:\n")
            f.write("".join(f"#   {s}\t{why}\n" for s, why in sorted(left.items())))
    print(f"  frozen layouts: {len(rows)} written, {len(frozen) - len(rows) - len(left)} with "
          f"nothing to lay out, {len(left)} left out -> {path}")


# The Swift types a C variable is imported as that are an Objective-C string, and those that are
# one word of plain data. A typedef'd string -- NSNotificationName, HKQuantityTypeIdentifier -- is a
# struct whose init(rawValue:) takes one of these, which the graphs say per typedef.
STRING_TYPES = {"s:SS", "c:@T@CFStringRef", "c:objc(cs)NSString"}
WORD_TYPES = {"s:Si", "s:Su", "s:Sd", "s:Sf", "s:Sb", "s:s5Int64V", "s:s6UInt64V", "s:s5Int32V",
              "s:s6UInt32V", "s:s5Int16V", "s:s6UInt16V", "s:s4Int8V", "s:s5UInt8V",
              "s:14CoreFoundation7CGFloatV", "s:12CoreGraphics7CGFloatV", "c:@T@NSTimeInterval",
              "c:@T@CFTimeInterval", "c:@T@NSInteger", "c:@T@NSUInteger"}
# Zero bytes for a variable of any other type, enough for a struct as large as CGRect or a CMTime
# twice over. A struct read past its end reads the next variable's zeros.
C_VARIABLE_ZERO_BYTES = 64


def write_c_variables(path, header, graphs, cvars):
    """c-variables.txt: each C or Objective-C global variable the SDK adds, and what the device
    defines it as. Its name alone does not say it is a variable, so without this mklayer makes it a
    code stub, and an app that reads the variable reads the stub's instructions:
    `NSUserActivityTypeLockedCameraCapture` held 0x9114a400b0000020, an adrp and an add, which the
    Claude app bridged to a String as an NSString pointer and crashed on. A string -- what each
    typedef'd string type's init(rawValue:) says it wraps, recursively -- becomes a constant string
    of the variable's own name, the convention Apple's string constants follow
    (HKQuantityTypeIdentifierDistanceRowing is "HKQuantityTypeIdentifierDistanceRowing"); a word of
    plain data, zero; anything else C_VARIABLE_ZERO_BYTES of zeros. Every variable newer than the
    floor, not only those no supported OS has: a device answers whatever its own OS lacks."""
    by_symbol, raw_of = {}, {}
    for f in sorted(glob.glob(os.path.join(graphs, "*", "*.symbols.json"))):
        with open(f) as g:
            graph = json.load(g)
        inits = {}
        for s in graph.get("symbols", []):
            usr = s["identifier"]["precise"]
            types = [x.get("preciseIdentifier") for x in s.get("declarationFragments", [])
                     if x["kind"] == "typeIdentifier"]
            if usr in cvars and types:
                by_symbol[usr] = types[-1]
            elif s["kind"]["identifier"] == "swift.init" and \
                    s["names"]["title"] == "init(rawValue:)" and types:
                inits[usr] = types[0]
        for r in graph.get("relationships", []):
            if r["kind"] == "memberOf" and r["source"] in inits:
                raw_of.setdefault(r["target"], inits[r["source"]])

    def is_string(t, seen=()):
        return t in STRING_TYPES or (t in raw_of and t not in seen and
                                     is_string(raw_of[t], seen + (t,)))

    def is_word(t, seen=()):
        return t in WORD_TYPES or (t in raw_of and t not in seen and
                                   is_word(raw_of[t], seen + (t,)))

    rows, untyped = [], 0
    for usr, symbols in sorted(cvars.items()):
        t = by_symbol.get(usr)
        untyped += t is None
        what = "string" if is_string(t) else \
            str(8 if is_word(t) else C_VARIABLE_ZERO_BYTES)
        rows += [f"{sym}\t{what}\n" for sym in symbols]
    with open(path, "w") as f:
        f.write(f"# Generated by tools/mkshim.py from {header['sdk']['name']} "
                f"({header['sdk']['build']})'s symbol graphs -- do not edit.\n"
                f"#\n"
                f"#   <symbol>\\t<string, or how many zero bytes>\n")
        f.writelines(sorted(rows))
    strings = sum(r.endswith("\tstring\n") for r in rows)
    print(f"  C variables: {len(rows)}, {strings} of them strings, {untyped} with no type in the "
          f"graphs -> {path}")


def write_frozen_types(path, header):
    """frozen-types.txt: the name of each @frozen struct and enum the SDK declares, one to a line,
    as the phone's demangler prints it. mklayer lays a result of one of these that this OS has out
    as the SDK does -- in registers where it fits -- where it would otherwise do so only for a
    type the app imports directly: Claude compares ScrollPosition.edge, an Edge?, and never reads
    Edge's metadata, so the stub's result was unknown."""
    names = frozenlayout.frozen_types(header["sdk"]["path"])
    with open(path, "w") as f:
        f.write(f"# Generated by tools/mkshim.py from {header['sdk']['name']} "
                f"({header['sdk']['build']}) via tools/frozenlayout.py -- do not edit.\n"
                f"#\n"
                f"# Each @frozen struct and enum the SDK declares, by its ABI-qualified name.\n")
        f.write("".join(n + "\n" for n in names))
    print(f"  frozen types: {len(names)} -> {path}")


def write_enum_tags(path, header, symbols):
    """enum-tags.txt: the tag of each case of each resilient enum without payloads the SDK adds,
    for mklayer to write in the case's symbol where it writes the enum's stand-in. Without it
    every case symbol is a zero word, so every case is the same case, and a switch over a value
    takes the first branch that names one: Claude's over NWPath.LinkQuality. The stand-in's value
    witnesses answer tag 0, the first declared case, for every value, which is now what a value
    of it is. One row per enum: the prefix its descriptor and case symbols share, then each
    case's symbol between that prefix and `WC`, a colon and its tag. Every type newer than the
    floor, not only those no supported OS has: a device writes a stand-in for whatever its own
    OS lacks, and the rows of a type it has are not used."""
    rows, left = frozenlayout.enum_tags(header["sdk"]["path"], symbols)
    with open(path, "w") as f:
        f.write(f"# Generated by tools/mkshim.py from {header['sdk']['name']} "
                f"({header['sdk']['build']}) via tools/frozenlayout.py -- do not edit.\n"
                f"#\n"
                f"#   <type prefix>\\t<case suffix>:<tag> ...\n"
                f"#\n"
                f"# A case's symbol is the prefix, its suffix and `WC`; the type's descriptor is "
                f"the prefix and `Mn`.\n")
        f.write("".join(f"{prefix}\t{' '.join(f'{suffix}:{tag}' for suffix, tag in cases)}\n"
                        for prefix, cases in sorted(rows.items())))
    payload = sum(1 for why in left.values() if why == "a case has a payload")
    print(f"  enum tags: {len(rows)} enums, {sum(len(c) for c in rows.values())} cases; "
          f"{payload} with a payload and {len(left) - payload} not in the interfaces as exported "
          f"left out -> {path}")


def write_opaque_protocols(path, header, opaque):
    """opaque-protocols.txt: each opaque type descriptor the SDK adds whose result's `some` names
    protocols, as the generic parameters of its member's type and those protocols' descriptors
    (sdkmap.opaque_protocols), for mklayer to take a donor for it only where the donor's own
    descriptor says its underlying type conforms to exactly those, and its context takes the type's
    parameters (shim/ondevice/mklayer_donor.c). Every descriptor newer than the floor, like the
    frozen layouts: a device chooses donors for whatever its own OS lacks."""
    with open(path, "w") as f:
        f.write(f"# Generated by tools/mkshim.py from {header['sdk']['name']} "
                f"({header['sdk']['build']}) via tools/sdkmap.py -- do not edit.\n"
                f"#\n"
                f"#   <opaque type descriptor>\\t<generic parameters of its member's type>\\t"
                f"<protocol descriptors>\n")
        f.write("".join(f"{s}\t{context}\t{' '.join(protocols)}\n"
                        for s, (context, protocols) in sorted(opaque.items())))
    print(f"  opaque result protocols: {len(opaque)} descriptors -> {path}"
          + ("" if opaque else " (none: a worklist from before sdkmap recorded them?)"))


def conformance_parts(text):
    """(the conforming type, the protocol) of a conformance descriptor's demangled text: the type as
    its nominal type descriptor names it -- the extension it is declared in kept, its generic
    arguments at every level left out -- and the protocol's dotted name; None for any other text.
    mklayer_conform.c's conform_type_text and protocol_of read the device's text the same way."""
    prefix = "protocol conformance descriptor for "
    if not text.startswith(prefix):
        return None
    p, i = text[len(prefix):], 0
    # A conditional conformance's signature comes first: <A where A: P> Type : Protocol in M.
    if p.startswith("<"):
        depth = 0
        for i, c in enumerate(p):
            if c == "<":
                depth += 1
            elif c == ">" and p[i - 1] != "-":
                depth -= 1
                if not depth:
                    break
        if depth or p[i + 1:i + 2] != " ":
            return None
        p = p[i + 2:]
    out, depth, i = [], 0, 0
    while i < len(p) and (depth or not p.startswith(" : ", i)):
        if p[i] == "<":
            depth += 1
        elif p[i] == ">" and p[i - 1] != "-":
            depth -= 1
        elif not depth:
            out.append(p[i])
        i += 1
    rest = p[i + 3:]
    if i >= len(p) or not out or " in " not in rest:
        return None
    return "".join(out), rest.rsplit(" in ", 1)[0]


def class_bound_protocols(graphs):
    """{"_$s<protocol>Mp"} of every protocol the symbol graphs declare class-bound: AnyObject (or
    `class`) in its inheritance clause, or a protocol there that is class-bound in turn. The layer
    writes a protocol 17.0 lacks as one any type conforms to unless the table says this
    (mklayer_proto.c): `any P` is one word for a class-bound protocol and an opaque existential
    otherwise, and the runtime lays casts out by it. Of the 27.0 SDK's 329 public protocols that
    17.0 lacks, 20 are declared class-bound and 107 refine nothing."""
    declared, by_name = {}, defaultdict(set)
    for path in glob.glob(os.path.join(graphs, "*", "*.symbols.json")):
        with open(path) as f:
            g = json.load(f)
        for sym in g.get("symbols", ()):
            if sym.get("kind", {}).get("identifier") != "swift.protocol":
                continue
            precise = sym.get("identifier", {}).get("precise", "")
            if not precise.startswith("s:") or not precise.endswith("P"):
                continue
            mp = f"_$s{precise[2:-1]}Mp"
            text = "".join(f.get("spelling", "") for f in sym.get("declarationFragments", ()))
            head = re.sub(r"<[^<>]*>", "", text).split(" where ")[0]
            clause = head.split(":", 1)[1] if ":" in head else ""
            declared[mp] = [x.strip().split(".")[-1] for x in clause.split(",") if x.strip()]
            by_name[sym["names"]["title"]].add(mp)
    bound = {mp for mp, bases in declared.items() if {"AnyObject", "class"} & set(bases)}
    grew = True
    while grew:
        grew = False
        for mp, bases in declared.items():
            if mp not in bound and any(by_name[b] & bound for b in bases):
                bound.add(mp)
                grew = True
    return bound


def write_sdk_conformances(path, header, conformances, protocols, protocol_bases=None,
                           class_bound=frozenset()):
    """sdk-conformances.txt.gz: each conformance descriptor the SDK adds that some supported OS
    lacks, under its conforming type, for mklayer to write the record of each one whose type is a
    stand-in in an app's gap whether or not the app imports it (mklayer_conform.c's
    conform_plan_sdk). The runtime checks a generic type's requirements by looking each
    conformance up in __swift5_proto, and the layer lists a record only for what it plans: the
    Claude app forms its LaterOnlyFormatStyle<F: DiscreteFormatStyle> over
    Date.AnchoredRelativeFormatStyle and imports that type's FormatStyle conformance alone.

    A type is its mangling, whose descriptor is _$s<type>Mn: the prefix of each conformance's name
    up to a kind letter whose descriptor the demangler reads as the conforming type's, so the device
    matches a type to a stand-in by name with no demangler. Under it, each conformance is the rest of
    its name, _$s<type><rest>Mc, and the descriptor of the protocol -- the one a baseline or the SDK
    exports under the protocol's name -- which the device checks this OS or the app's gap has.
    Every conformance newer than the floor, not only those no supported OS has: a device writes a
    stand-in for whatever its own OS lacks. Gzipped, which the device reads with zlib: grouped by
    type the text is 1.7 MB and the file 170 KB, where a plain list of the names gzips to 210.

    And each protocol the SDK adds that has a base protocol, as the prefix of its requirements'
    names, _$s<protocol>P -- which ends in P where a type ends in its kind letter -- and under it
    each base conformance descriptor, _$s<protocol>P<base>Tb, with the base's descriptor: the
    layer writes such a protocol's descriptor from an app's gap (mklayer_proto.c), and a client
    reads a base protocol's witness table at its place in the table, with no descriptor to import,
    so the app's gap does not say which bases there are, and the descriptor needs every one."""
    conformances = sorted(conformances)
    texts = _demangle(conformances)
    candidates = {}
    for sym in conformances:
        body = sym[3:-len(abi.SUFFIX_CONFORMANCE)]
        candidates[sym] = [f"$s{body[:k + 1]}Mn" for k, c in enumerate(body) if c in "VOC"]
    nominal = _demangle(sorted({c for v in candidates.values() for c in v}))
    descriptor_of = {}
    for sym, text in _demangle(sorted(protocols)).items():
        if text.startswith("protocol descriptor for "):
            descriptor_of.setdefault(text[len("protocol descriptor for "):], sym.lstrip("_"))
    if not texts or not nominal or not descriptor_of:
        sys.exit("swift-demangle read none of the conformances, their types or their protocols")
    rows, left = defaultdict(list), Counter()
    for sym in conformances:
        parts = conformance_parts(texts.get(sym, ""))
        if not parts:
            left["no conforming type in its text"] += 1
            continue
        type_text, protocol = parts
        if "__C." in type_text:
            left["the type is imported from C or Objective-C, which no stand-in is written for"] += 1
            continue
        want = f"nominal type descriptor for {type_text}"
        mn = next((c for c in candidates[sym] if nominal.get(c) == want), None)
        if not mn:
            left["no prefix of its name is its type's descriptor (a constrained extension's type)"] \
                += 1
            continue
        if protocol not in descriptor_of:
            left["no baseline or the SDK exports its protocol's descriptor"] += 1
            continue
        typ = mn[2:-2]
        rows[typ].append((sym[3 + len(typ):-len(abi.SUFFIX_CONFORMANCE)], descriptor_of[protocol]))
    text = (f"# Generated by tools/mkshim.py from {header['sdk']['name']} ({header['sdk']['build']}) "
            f"via tools/sdkmap.py -- do not edit.\n"
            f"#\n"
            f"#   <type>\n"
            f"#   \\t<conformance>\\t<protocol descriptor>\n"
            f"#\n"
            f"# A type's descriptor is _$s<type>Mn, and each conformance under it _$s<type>"
            f"<conformance>Mc,\n"
            f"# conforming it to the protocol whose descriptor is _<protocol descriptor>.\n"
            f"#\n"
            f"#   <protocol>P\n"
            f"#   \\t<base>\\t<protocol descriptor>\n"
            f"#\n"
            f"# A protocol's requirements are _$s<protocol>P..., each base protocol's\n"
            f"# _$s<protocol>P<base>Tb, its descriptor _<protocol descriptor>, or - for none.\n"
            f"#\n"
            f"#   <protocol>P!\n"
            f"#\n"
            f"# A class-bound protocol: any other the layer writes is one any type conforms to.\n")
    text += "".join(f"{typ}\n" + "".join(f"\t{rest}\t{mp}\n" for rest, mp in sorted(rows[typ]))
                    for typ in sorted(rows))
    # The protocols' bases, each with its descriptor by the base conformance descriptor's text.
    base_texts = _demangle(sorted(b for v in (protocol_bases or {}).values() for b in v))
    n_bases = 0
    for proto, reqs in sorted((protocol_bases or {}).items()):
        prefix = proto[:-len(protogen.PROTOCOL_SUFFIX)] + "P"
        text += f"{prefix[3:]}\n"
        for tb in sorted(reqs):
            said = base_texts.get(tb, "")
            base = said.split(": ", 1)[1] if ": " in said else ""
            text += f"\t{tb[len(prefix):-2]}\t{descriptor_of.get(base, '-')}\n"
            n_bases += 1
    # Every class-bound protocol the graphs declare: the layer asks only about those it writes.
    lacking = sorted(class_bound)
    text += "".join(f"{mp[3:-2]}P!\n" for mp in lacking)
    with open(path, "wb") as raw, gzip.GzipFile(filename="", mode="wb", fileobj=raw, mtime=0,
                                                compresslevel=9) as f:
        f.write(text.encode())
    written = sum(len(v) for v in rows.values())
    print(f"  SDK conformances: {written} of {len(conformances)} under {len(rows)} types, and "
          f"{n_bases} base protocols of {len(protocol_bases or {})} protocols, {len(lacking)} "
          f"class-bound protocols, {len(text)} bytes "
          f"of text -> {path} ({os.path.getsize(path)} bytes)")
    for why, n in left.most_common():
        print(f"    {n:6}  left out: {why}")


def baseline_subset(path, suffixes, probe=frozenset()):
    """({symbol: [images]} for the exports of one baseline that end in one of `suffixes`, the
    symbols of `probe` that baseline exports).

    The generators read only protocol and opaque type descriptors out of what the OS has, and the
    full table of two OSes is several gigabytes of Python objects on a machine with eight.
    """
    with gzip.open(path, "rt") as f:
        b = json.load(f)
    home, found = defaultdict(list), set()
    for img, v in b["images"].items():
        for s in v["exports"]:
            if s.endswith(suffixes):
                home[s].append(img)
            if s in probe:
                found.add(s)
    return home, found


def copy_rename_families(sdk, out):
    """The reviewed rename families into `out` beside the pack, if they were reviewed for `sdk`.

    A family is a fact about one SDK's names: a row reviewed for another SDK can name a newer
    identifier that now means something else. So the file goes only where its first line, `#
    Reviewed for <sdk name> (<build>)`, names the SDK the pack is planned from, and otherwise a copy
    left from an earlier pack is removed, so the package ships none rather than a stale one."""
    dest = os.path.join(out, RENAME_FAMILIES)
    first = ""
    if os.path.exists(REVIEWED_FAMILIES):
        with open(REVIEWED_FAMILIES) as f:
            first = f.readline()
    m = re.match(r"# Reviewed for (\S+) \((\w+)\)", first)
    if m and m.group(1) == sdk["name"]:
        if m.group(2) != sdk["build"]:
            print(f"  rename families were reviewed for {m.group(1)} build {m.group(2)}, the pack's "
                  f"is {sdk['build']}: shipped, but worth reading again")
        with open(REVIEWED_FAMILIES) as f, open(dest, "w") as o:
            o.write(f.read())
        return True
    if os.path.exists(dest):
        os.unlink(dest)
    print(f"  no rename families reviewed for {sdk['name']} ({REVIEWED_FAMILIES} says "
          f"{first.strip() or 'nothing'}): none ship; tools/renamefamilies.py proposes them")
    return False


def fallback_standins(out, sdk, graphs, baselines, provided, absent_library, swiftc_args,
                      wanted=None, own_bodies=True):
    """({E's symbol: stand-in}, {symbol: declaration called by symbol}) from tools/fallbacks.py:
    for each entry point an SDK's inlinable code calls that no supported OS has, what that code
    does instead on an older OS, where everything it calls is on every OS in `baselines`. With
    `wanted`, only the stand-ins that answer one of those symbols; without `own_bodies`, none
    from a declaration's own body. Writes fallbacks.txt."""
    planner, outcomes = fallbacks.plan(fallbacks.SDK(sdk, graphs), fallbacks.Presence(baselines),
                                       provided, absent_library, own_bodies)
    if wanted is not None:
        for o in outcomes:
            if o.status == "yield" and not set(o.standin.exports) & wanted:
                o.status, o.standin = "unwanted", None
    chosen = fallbacks.check(out, outcomes, planner, swiftc_args, defined=set(provided))
    with open(os.path.join(out, FALLBACK_REPORT), "w") as f:
        f.write(f"# tools/fallbacks.py against {', '.join(sorted(baselines))}: one line per "
                f"availability branch, then per body of its own\n")
        f.writelines(f"{o.branch.where()}\t{o.status}\t{o.label or '-'}\t{o.entry or '-'}\t"
                     f"{o.reason}{': ' + o.detail if o.detail else ''}\n" for o in outcomes)
        fallbacks.report(outcomes, out=f)
    branches = Counter(o.status for o in outcomes if o.branch.chain is not None)
    bodies = Counter(o.status for o in outcomes if o.branch.chain is None)
    print(f"  fallback stand-ins: {len(chosen)} entry points answered as the SDK's own code does "
          f"on an older OS -- from {branches['yield']} availability branches "
          f"({branches['refused']} refused, {branches['forward']} a hand-written forward's) and "
          f"{bodies['yield']} bodies of their own ({bodies['refused']} refused) -> "
          f"{FALLBACK_REPORT}")
    return chosen, planner.calls


def module_library_absent(module, absent_libraries, shipped):
    """Whether importing `module` adds a load command some supported OS cannot satisfy."""
    for lib in (f"/System/Library/Frameworks/{module}.framework/{module}",
                f"/usr/lib/swift/libswift{module}.dylib"):
        if lib in absent_libraries and os.path.basename(lib) not in shipped:
            return lib
    return None


def main_sdk(a):
    (header, all_missing, not_everywhere, library_of, arity, requirements, frozen, opaque, cvars,
     conformances) = load_sdk_plan(a.sdk_plan, everywhere=a.only_absent_everywhere)
    if header.get("partial"):
        sys.exit(f"{a.sdk_plan} was extracted from some modules only (--module), so a pack from it "
                 f"would silently answer less than the SDK adds")
    versions = sorted(header["baselines"])
    # The worklist records each baseline's absolute path as it was when sdkmap ran, which is gone
    # once the checkout it ran in moves -- a worklist built in a worktree named one that was later
    # removed. The same file is looked for by name in this checkout's baseline/ then.
    paths = []
    for v in versions:
        path = header["baselines"][v]["path"]
        if not os.path.exists(path):
            path = os.path.join(ROOT, "baseline", os.path.basename(path))
        paths.append(path)
    sdk = header["sdk"]["path"]
    print(f"SDK {header['sdk']['name']} ({header['sdk']['build']}), newer than {header['floor']}, "
          f"against {', '.join(versions)}: {len(all_missing)} symbols no supported OS exports")

    fwd = forwards_provided((FORWARDS, FORWARDS6))

    # The libraries no supported OS has an image for and oslift ships a stand-in of. Their symbols
    # are answered by that stand-in, placed at the install name, so a type stand-in here would
    # shadow the real declaration it has -- the exclusion the per-app plan makes with `by_file`.
    # Only the shipped ones: SwiftUICore has no image on 16.5 or 17.0 either, but its declarations
    # lived in SwiftUI then, the device writes it an empty stand-in, and what it adds since is
    # this pack's to answer.
    shipped = {os.path.basename(p) for p in standin_libraries(STANDINS)}
    absent_everywhere = {lib for lib, have in header["libraries"].items() if not have}
    absent_somewhere = set(header["libraries"])
    by_file = {s for s, lib in library_of.items()
               if lib in absent_everywhere and os.path.basename(lib) in shipped}

    # Every supported OS has to have a protocol for a stand-in to be written against it, and a
    # donor for the device to be counted on to find one. The descriptors are read from each
    # baseline and only the ones all of them export are kept.
    #
    # A forward is compiled in whatever the plan says, so one for a symbol a supported OS already
    # exports replaces that OS's own implementation there. Asked of each baseline here, where it is
    # checkable, since an app's gap against 17.0 cannot say it about 16.5.
    home, on_some_os = None, {}
    # And every protocol any of them or the SDK has, which a conformance's protocol is named by.
    protocols_anywhere = {s for s in not_everywhere if s.endswith(protogen.PROTOCOL_SUFFIX)}
    for version, path in zip(versions, paths):
        subset, found = baseline_subset(path, (protogen.PROTOCOL_SUFFIX, opaquegen.SUFFIX),
                                        probe=frozenset(fwd))
        home = subset if home is None else {s: v for s, v in home.items() if s in subset}
        protocols_anywhere |= {s for s in subset if s.endswith(protogen.PROTOCOL_SUFFIX)}
        for s in found:
            on_some_os.setdefault(s, []).append(version)

    protocols = protogen.plan_protocols(all_missing)
    protocol_bases = {p: [r for r in reqs if r.endswith("Tb")] for p, reqs in protocols.items()}
    protocol_bases = {p: b for p, b in protocol_bases.items() if b}
    if a.forwards_only:
        # The layer writes these on device from the app's own gap.
        protocols = {}
    thunks = thunkgen.plan_thunks(all_missing, set(fwd))
    protocol_symbols = opaquestandin.available_protocols(home)
    self_returning, self_concrete = {}, {}
    opaque_standins, opaque_uncompilable = opaquestandin.plan_standins(
        all_missing, sdk=sdk, protocols=protocol_symbols, self_returning=self_returning,
        results=opaque, concrete=self_concrete)
    os.makedirs(a.out, exist_ok=True)
    # Each missing generic type's requirements that add a key argument, for mklayer to declare on
    # the stand-in it writes: an app passes the real type's key arguments, and a stand-in that
    # declares fewer reads a witness table, or the pointer to more than three, as metadata.
    # The underscored generic types the graphs leave out, from their declarations.
    _h, worklist_entries = sdkmap.read_worklist(a.sdk_plan)
    undeclared = {s for s in all_missing if typegen.DESCRIPTOR.match(s) and s not in requirements}
    for s, (params, reqs) in interface_requirements(sdk, worklist_entries, undeclared,
                                                    not_everywhere).items():
        if params:
            requirements[s] = reqs
            arity[s] = (params, False)
    with open(os.path.join(a.out, GENERIC_REQUIREMENTS), "w") as f:
        f.write("".join(f"{s}\t{arity[s][0]}\t{requirement_row(r)}\n"
                        for s, r in sorted(requirements.items()) if s in all_missing))
    write_frozen_layouts(os.path.join(a.out, FROZEN_LAYOUTS), header, frozen)
    write_enum_tags(os.path.join(a.out, ENUM_TAGS), header, not_everywhere)
    write_frozen_types(os.path.join(a.out, FROZEN_TYPES), header)
    write_opaque_protocols(os.path.join(a.out, OPAQUE_PROTOCOLS), header, opaque)
    write_c_variables(os.path.join(a.out, C_VARIABLES), header,
                      os.path.join(os.path.dirname(a.sdk_plan), "graphs"), cvars)
    write_sdk_conformances(os.path.join(a.out, SDK_CONFORMANCES), header, conformances,
                           protocols_anywhere, protocol_bases,
                           class_bound_protocols(os.path.join(os.path.dirname(a.sdk_plan),
                                                              "graphs")))
    copy_rename_families(header["sdk"], a.out)
    # Importing a module whose library a supported OS lacks would give the pack a load command
    # that OS refuses, for every app, over one modifier.
    for sym, spec in list(opaque_standins.items()):
        for module in spec.get("imports", ()):
            lib = module_library_absent(module, absent_somewhere, shipped)
            if lib:
                opaque_uncompilable[sym] = f"it needs {module}, and {lib} is not on every OS"
                del opaque_standins[sym]
                break
    opaque_functions = implemented_members(opaque_standins, all_missing)
    os.makedirs(a.out, exist_ok=True)
    swiftc_args =["-target", f"arm64-apple-ios{TARGET_OS}", "-module-name", typegen.MODULE,
                   "-parse-as-library", "-runtime-compatibility-version", "none",
                   "-Xfrontend", "-disable-availability-checking"]
    # What the SDK's own inlinable code does on an older OS, for each entry point it calls that no
    # supported OS has. A stand-in of these is the whole answer for its symbols, ahead of a
    # self-answered opaque one of the same name.
    baselines = dict(zip(versions, paths))
    if os.path.exists(OLDEST_BASELINE[1]):
        baselines.setdefault(*OLDEST_BASELINE)
    else:
        print(f"  {OLDEST_BASELINE[1]} is not there: the fallback stand-ins are not checked "
              f"against {OLDEST_BASELINE[0]}")
    fallback = fallback_standins(
        a.out, sdk, os.path.join(os.path.dirname(a.sdk_plan), "graphs"), baselines, set(fwd),
        lambda m: module_library_absent(m, absent_somewhere, shipped), swiftc_args,
        own_bodies=not a.no_own_bodies)
    fallback_exports = {e for spec in fallback[0].values() for e in spec.exports}
    opaque_standins = {s: spec for s, spec in opaque_standins.items()
                       if s not in fallback_exports}
    opaque_functions -= fallback_exports
    rejected = opaquestandin.drop_uncompilable(a.out, opaque_standins, opaque_functions,
                                               swiftc_args)
    for sym, why in rejected.items():
        opaque_uncompilable[sym] = f"swiftc rejected the declaration: {why}"
    for sym, what in opaquestandin.drop_unbindable(a.out, opaque_standins, opaque_functions,
                                                   swiftc_args, not_everywhere).items():
        opaque_uncompilable[sym] = f"its declaration refers to a record some supported OS lacks: " \
                                   f"{what}"
    # The members whose result the device can write as `self` without a compiler: how many generic
    # parameters each declares and where its Self metadata arrives -- or, for a member of a type,
    # where self itself does -- which is what an SDK and a compiler know and an app's mangling does
    # not say. Each is read off its own declaration compiled against the SDK as it is
    # (opaquestandin.member_locations), whether or not a stand-in of it compiles for every
    # supported OS. Shipped beside the pack for mklayer, which writes the descriptor and the member
    # where the pack has neither. A forwards-only pack leaves every one of them to it; what asks
    # this OS for something is the fallback stand-ins'.
    # The stand-ins said it before, and for ten members said it of another overload with the same
    # labels -- documentLaunchTitle(_:) of a LocalizedStringResource read as of a Text, Self in x4
    # where it arrives in x1 -- since nothing held the declaration a stand-in was compiled from to
    # the symbol it was published as.
    where, unlocated = opaquestandin.member_locations(
        a.out, {**self_returning, **self_concrete}, sdk, swiftc_args)
    if a.forwards_only:
        opaque_standins, opaque_functions = {}, set()
    with open(os.path.join(a.out, OPAQUE_SELF), "w") as f:
        f.write("".join(opaquestandin.self_table_rows(self_returning, where, self_concrete)))
    with open(os.path.join(a.out, OPAQUE_SELF_LEFT), "w") as f:
        f.write("".join(f"{s}\t{why}\n" for s, why in sorted(unlocated.items())))
    # Every other opaque type descriptor is the device's to answer with a donor of the same
    # signature from that OS's own exports (shim/ondevice/mklayer_donor.c). Planned here only to
    # say how many have one on every supported OS.
    donors, opaque_unmatched = opaquegen.plan_opaques(
        all_missing - set(opaque_standins) - set(self_returning) - set(self_concrete), home,
        loaded=set(library_of.values()))
    types, type_unmeasured = typegen.plan_types(
        all_missing, answered=by_file | set(fwd), arity=arity, requirements=requirements,
        only=set(typegen.IMPLEMENTED) if a.forwards_only else None)

    produced = set(thunks) | {s + abi.SUFFIX_ASYNC_FUNCTION_POINTER for s in thunks}
    produced |= set(protocols) | {r for reqs in protocols.values() for r in reqs}
    produced |= set(opaque_standins) | set(opaque_functions)
    produced |= set(types) | {o for spec in types.values() for o in spec["also"]}
    produced |= {t for spec in types.values() for _p, t in spec["conforms"]
                 if t.endswith(abi.SUFFIX_CONFORMANCE)}
    # A witness table cannot be published by the linker, so its symbol is a zero word the runtime
    # bind writes the real table into -- see typegen.emit_conformance_binds. The per-app plan has
    # that word because the gap stubs it; here nothing else would define it.
    anchors = sorted({t for spec in types.values() for _p, t in spec["conforms"]
                      if t.endswith(typegen.WITNESS_TABLE)})

    entries = [{"sym": s, "how": "forward", "src": src} for s, src in sorted(fwd.items())]
    entries += [{"sym": s, "how": "forward", "src": "generated"}
                for s in sorted(produced) if s not in fwd]
    entries += [{"sym": s, "how": "forward", "src": "fallback"}
                for s in sorted(fallback_exports) if s not in fwd and s not in produced]
    entries += [{"sym": s, "how": "stub", "kind": "data", "anchor": True} for s in anchors]
    # Left undefined on purpose, so that they bind to null: the requirement descriptors of a
    # protocol this OS lacks (see NULL_SUFFIXES), and whatever a forward marks.
    expected_undefined = ({s for s in all_missing if classify(s) == "null"} |
                          forwards_undefined((FORWARDS, FORWARDS6)))

    with open(os.path.join(a.out, "plan.json"), "w") as f:
        json.dump({"sdk": header["sdk"], "floor": header["floor"],
                   "baselines": header["baselines"], "worklist": os.path.abspath(a.sdk_plan),
                   "forwards_only": a.forwards_only, "entries": entries}, f, indent=1)

    standins = standin_libraries(STANDINS)
    fat, _reexports, _ncode, ndata, _nasync, _nobjc = build(
        a.out, entries, standins, thunks, protocols, types, opaque_standins,
        opaque_functions, protocol_symbols, dynamic_lookup=expected_undefined,
        fallback=fallback)

    # Everything the pack defines, one per line, for comparing packs and for the device's report.
    exported = set()
    for arch in ARCHS:
        text = subprocess.run(["nm", "-gU", "-arch", arch, fat], capture_output=True,
                              text=True).stdout
        exported |= {l.split()[-1] for l in text.splitlines() if l.strip()}
    with open(os.path.join(a.out, "symbols.txt"), "w") as f:
        f.write("".join(s + "\n" for s in sorted(exported)))

    # Whether this pack would load on each OS the worklist was judged against, which is the claim
    # a plan from the SDK makes and a plan from one app's gap against 17.0 does not.
    failed = []
    for version, path in zip(versions, paths):
        p = subprocess.run([sys.executable, os.path.join(HERE, "packcheck.py"), fat, path,
                            "--quiet"], capture_output=True, text=True)
        print(f"  packcheck {version}: {(p.stdout.strip().splitlines() or ['?'])[-1]}")
        if p.returncode != 0:
            failed.append((version, p.stdout + p.stderr))
    if failed:
        for version, text in failed:
            print(f"--- packcheck against {version}:\n{text[-3000:]}", file=sys.stderr)
        sys.exit(f"the pack does not load on {', '.join(v for v, _t in failed)}")

    n_fwd = sum(1 for e in entries if e["how"] == "forward" and
                e["src"] not in ("generated", "fallback"))
    n_fallback = sum(1 for e in entries if e.get("src") == "fallback")
    print(f"  {n_fwd} hand-written forward symbols, {len(produced)} generated, {n_fallback} "
          f"fallback, {ndata} witness table anchor(s); {len(exported)} symbols exported across "
          f"{len(ARCHS)} slices")
    print(f"  thunks {len(thunks)}, protocols {len(protocols)}, opaque stand-ins "
          f"{len(opaque_standins)} (implementing {len(opaque_functions)} members), fallback "
          f"stand-ins {len(fallback[0])}, types {len(types)}")
    typed = sum(1 for s in self_concrete if s in where)
    located = sum(1 for w in where.values() if w != "-")
    print(f"  opaque type descriptors left to the device: {len(self_returning)} answered with "
          f"self and {typed} of {len(self_concrete)} members of types with a type's own self "
          f"({located} with their member's Self or self located; {OPAQUE_SELF_LEFT} says why "
          f"not the rest), {len(donors)} with a donor of the same signature on every supported "
          f"OS")
    if on_some_os:
        print(f"  {len(on_some_os)} forward(s) define a symbol a supported OS exports, so they "
              f"replace that OS's own there:")
        for s, have in sorted(on_some_os.items()):
            print(f"    {fwd[s]}: {s} (on {', '.join(have)})")
    if opaque_uncompilable:
        reasons = Counter(why.split(": ")[0] for why in opaque_uncompilable.values())
        print(f"  opaque type descriptors with no stand-in here ({len(opaque_uncompilable)}), "
              f"by reason:")
        for why, n in reasons.most_common(12):
            print(f"    {n:5}  {why[:110]}")
        with open(os.path.join(a.out, "opaque-standins-left.txt"), "w") as f:
            f.write("".join(f"{s}\t{why}\n" for s, why in sorted(opaque_uncompilable.items())))
    if opaque_unmatched:
        print(f"  {len(opaque_unmatched)} opaque type descriptor(s) with no stand-in, no self and "
              f"no donor")
    if type_unmeasured:
        print(f"  {len(type_unmeasured)} nominal type descriptor(s) the worklist gives no shape for")
    print(f"  {len(all_missing) - len(exported & all_missing)} of the SDK's new symbols are left "
          f"to the layer the device writes for each app")
    print(f"  -> {fat} ({os.path.getsize(fat)} bytes)")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("gap", nargs="?", help="one app's gap report (tools/gapscan.py, or the "
                                           "device's osliftgap --json)")
    ap.add_argument("--sdk-plan", metavar="WORKLIST",
                    help="plan from tools/sdkmap.py's worklist.json instead of an app's gap")
    ap.add_argument("--baseline", default=os.path.join(ROOT, "baseline", "ios-17.0-full.json.gz"))
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "oslift"))
    ap.add_argument("--app", help="the extracted .app, so a weak import the app calls without "
                                  "testing is stubbed rather than left to bind to null")
    ap.add_argument("--only-absent-everywhere", action="store_true",
                    help="plan only what no supported OS has (the rule before 16.5 was a target): "
                         "a symbol 17.0 has and 16.5 lacks is then left to the layer's stub")
    ap.add_argument("--forwards-only", action="store_true",
                    help="leave the nominal type descriptors, protocol descriptors and (but for "
                         "those whose body asks this OS for something) opaque type descriptors "
                         "to the layer the phone writes; types in typegen.IMPLEMENTED stay")
    # Measured on the 27.0 SDK: 158 entry points, 98 KB of pack, 121 of them Spatial's, and none
    # that Goodnotes, ChatGPT or Ice Cubes imports. An app compiles most such bodies into itself.
    ap.add_argument("--no-own-bodies", action="store_true",
                    help="leave out the fallback stand-ins made from an entry point's own body, "
                         "keeping those from availability branches")
    a = ap.parse_args()
    if bool(a.gap) == bool(a.sdk_plan):
        ap.error("give one app's gap report, or --sdk-plan, but not both")
    # The pack patches libswiftCore where an instruction shape says to (swift_witness_scan.h), so
    # whether each shape still finds what was read on every supported OS is part of the build.
    if subprocess.run([sys.executable, os.path.join(HERE, "relaxcheck.py"), "--brief"]).returncode:
        sys.exit("the Swift runtime relaxations do not find their sites; see tools/relaxcheck.py")
    if a.sdk_plan:
        if a.app:
            ap.error("--app decides per-app stubs, and a pack planned from the SDK has none")
        return main_sdk(a)

    gap = json.load(open(a.gap))
    md = gap.get("missing_dylibs", {})
    meta, home = load_baseline(a.baseline)
    fwd = forwards_provided((FORWARDS, FORWARDS6))
    all_missing = {s for d in gap["missing"].values() for l in d.values() for s in l}

    # A protocol this OS lacks gets a synthesised descriptor rather than a zero word, so that a
    # conformance to it is sized and indexed from something real.
    protocols = protogen.plan_protocols(all_missing)
    # Same reasoning as the type stand-ins: mklayer --protocols writes these records on device, and
    # the pack defining them means the layer skips them.
    protocol_standins = set()
    if a.forwards_only:
        protocol_standins = set(protocols) | {r for reqs in protocols.values() for r in reqs}
        protocols = {}
    # Planned before the gap is, because the symbols these will define would otherwise be stubbed.
    thunks = thunkgen.plan_thunks(all_missing, set(fwd))
    # An opaque type descriptor is answered by compiling a declaration of the same generic
    # signature with self as its underlying type. One with no stand-in is the device's, which
    # answers it with a donor of the same signature from that OS's own exports
    # (shim/ondevice/mklayer_donor.c); planned here only to say which have one.
    protocol_symbols = opaquestandin.available_protocols(home)
    opaque_standins, opaque_uncompilable = opaquestandin.plan_standins(
        all_missing, protocols=protocol_symbols)
    # What the SDK's own code does on an older OS, for the entry points of this gap it answers.
    # The symbol graphs are the ones sdkmap extracted for the SDK.
    graphs = sorted(glob.glob(os.path.join(ROOT, "build", "sdk", "*", "graphs")))
    os.makedirs(a.out, exist_ok=True)
    fallback = fallback_standins(
        a.out, opaquestandin.DEFAULT_SDK, graphs[-1] if graphs else None,
        {meta["os"].split()[-1]: a.baseline}, set(fwd), None,
        ["-target", f"arm64-apple-ios{TARGET_OS}", "-module-name", typegen.MODULE,
         "-parse-as-library", "-runtime-compatibility-version", "none",
         "-Xfrontend", "-disable-availability-checking"], wanted=all_missing,
        own_bodies=not a.no_own_bodies)
    fallback_exports = {e for spec in fallback[0].values() for e in spec.exports}
    opaque_standins = {s: spec for s, spec in opaque_standins.items()
                       if s not in fallback_exports}
    donors, opaque_unmatched = opaquegen.plan_opaques(
        all_missing - set(opaque_standins), home, loaded=gap["missing"])
    # Symbols this OS does have somewhere, or that a stand-in dylib already defines, are left to
    # those: a stand-in here would be the worse answer, and an inserted library is searched first.
    by_file = {s for lib, d in gap["missing"].items() if lib in md
               for l in d.values() for s in l}
    # A type a hand-written forward declares and publishes -- OSLIFT_ALIAS -- is answered there,
    # with the storage its members need, so neither typegen nor the layer writes an empty one.
    types, type_unmeasured = typegen.plan_types(all_missing,
                                                answered=set(home) | by_file | set(fwd))
    # A forwards-only pack leaves the nominal type descriptors to the generated layer, which
    # writes the records itself. Two definitions of one descriptor is fatal, so the pack must not
    # define those at all -- not even as a stub, because mklayer's --provided-by skips whatever
    # the pack resolves.
    #
    # A type in typegen.IMPLEMENTED is the exception and stays here: the layer writes empty
    # structs, and these are the types whose real size and conformances the app depends on, so
    # handing Swift.UInt128 to the layer would give the app a 0-byte UInt128.
    type_standins = set()
    if a.forwards_only:
        keep = {s: spec for s, spec in types.items() if spec["name"] in typegen.IMPLEMENTED}
        type_standins = {s for s in types if s not in keep}
        type_standins |= {o for s, spec in types.items() if s not in keep for o in spec["also"]}
        types = keep
        type_unmeasured = []
    # A declaration that is the whole answer -- the descriptor and the member it belongs to --
    # claims both, so the member returns the view it was given rather than logging.
    opaque_functions = implemented_members(opaque_standins, all_missing) - fallback_exports

    produced = set(thunks) | {s + abi.SUFFIX_ASYNC_FUNCTION_POINTER for s in thunks}
    produced |= set(protocols) | {r for reqs in protocols.values() for r in reqs}
    produced |= set(opaque_standins) | set(opaque_functions)
    produced |= set(types) | {o for spec in types.values() for o in spec["also"]}
    # A conformance descriptor typegen publishes off a written-out type must not also be stubbed:
    # the alias and the stub are two definitions of one symbol and the link fails on it. Only the
    # descriptors -- a witness table target cannot be aliased, because swiftc emits no static
    # table for a conformance to a resilient protocol, so those keep their stub for the runtime
    # bind to write over. A descriptor that then fails to resolve is left undefined and the link
    # says so, which is the right way to find out.
    produced |= {t for spec in types.values() for _p, t in spec["conforms"]
                 if t.endswith(abi.SUFFIX_CONFORMANCE)}
    fwd.update(dict.fromkeys(produced, "generated"))
    fwd.update(dict.fromkeys(fallback_exports - set(fwd), "fallback"))

    # Whether null is safe is a property of the caller, so with the app to look at, the weak
    # imports it calls without testing are covered too.
    called = set()
    if a.app:
        called, _tested, _seen = weakcheck.survey(a.app, quiet=True)
    entries = plan(gap, home, fwd, called, exclude=type_standins | protocol_standins)
    standins = standin_libraries(STANDINS)

    os.makedirs(a.out, exist_ok=True)
    dm = demangle([e["sym"] for e in entries])
    for e in entries:
        if dm.get(e["sym"], e["sym"]) != e["sym"]:
            e["demangled"] = dm[e["sym"]]
    with open(os.path.join(a.out, "plan.json"), "w") as f:
        json.dump({"baseline": meta, "app": gap.get("info", {}),
                   "absent_dylibs": sorted(k for k, v in md.items() if v == "strong"),
                   "absent_dylibs_weak": sorted(k for k, v in md.items() if v != "strong"),
                   "entries": entries}, f, indent=1)

    fat, reexports, ncode, ndata, nasync, nobjc = build(
        a.out, entries, standins, thunks, protocols, types, opaque_standins,
        opaque_functions, protocol_symbols, fallback=fallback)

    # what the on-device lifter needs: which imports to repoint, which dylibs to redirect
    with open(os.path.join(a.out, "symbols.txt"), "w") as f:
        f.write("".join(e["sym"] + "\n" for e in entries))
    with open(os.path.join(a.out, "absent-dylibs.txt"), "w") as f:
        f.write("".join(d + "\n" for d, v in md.items() if v == "strong"))

    n = Counter(e["how"] for e in entries)
    print(f"baseline {meta['os']} ({meta['build']})  app {gap.get('info', {}).get('CFBundleIdentifier')}")
    print(f"  reexport {n['reexport']}  forward {n['forward']}  stub {n['stub']} "
          f"(code {ncode}, data {ndata}, objc {nobjc})")
    print(f"  re-exported images ({len(reexports)}):")
    for r in reexports:
        c = sum(1 for e in entries if e.get("home") == r)
        print(f"    {c:4}  {r}")
    if standins:
        print(f"  re-exported stand-ins ({len(standins)}), so an import redirected at the shim "
              f"still reaches them:")
        for lib in standins:
            print(f"    {os.path.basename(lib)}")
    weak_called = sum(1 for e in entries if e.get("called"))
    if weak_called:
        print(f"  {weak_called} weak import(s) stubbed because the app calls them without a null "
              f"test; {len(called) - weak_called} more it calls are answered another way")
    if n["stub"]:
        by = Counter(e["want_from"].split("/")[-1] for e in entries if e["how"] == "stub")
        print("  stubbed (feature will not work) by library:")
        for k, c in by.most_common():
            print(f"    {c:4}  {k}")
    if opaque_standins or opaque_uncompilable:
        print(f"  opaque type descriptors: {len(opaque_standins)} compiled from a declaration of "
              f"the same signature, returning self")
        for sym, why in sorted(opaque_uncompilable.items()):
            print(f"    {why}:")
            print(f"      {sym}")
        # The parameter stays, so the descriptor keeps its shape; only the requirement goes, and
        # the stand-in never reads the value it constrained.
        for sym, spec in sorted(opaque_standins.items()):
            if spec.get("dropped"):
                print(f"    constrained to {', '.join(spec['dropped'])}, which this OS has no "
                      f"protocol for, so the constraint was dropped:")
                print(f"      {sym}")
    if donors or opaque_unmatched:
        print(f"  opaque type descriptors left to the device's donors: {len(donors)} with one of "
              f"the same signature here, {len(opaque_unmatched)} with none")
        for sym, key in sorted(opaque_unmatched.items()):
            print(f"    no donor on this OS has the signature {key}")
            print(f"      {sym}")
    if types or type_unmeasured:
        print(f"  nominal type descriptors: {len(types)} given a stand-in of the shape the app "
              f"names them with, {len(type_unmeasured)} left null")
        for sym in type_unmeasured:
            print(f"    nothing in this app spells out the type of {sym}")

    # A stubbed async entry point's async function pointer becomes a zero record, and a caller
    # reads the entry point and context size out of that record, so the first call branches to the
    # record's own address. That is the one failure mode with no diagnosis at all.
    hazards = []
    for e in entries:
        sym = e["sym"]
        if e["how"] != "stub" or sym.endswith(abi.SUFFIX_ASYNC_FUNCTION_POINTER):
            continue
        if sym + abi.SUFFIX_ASYNC_FUNCTION_POINTER not in all_missing:
            continue
        try:
            older = abi.older_candidates(sym)
        except abi.Unrecognized:
            older = []
        hazards.append((sym, older))
    if hazards:
        print(f"  stubbed ASYNC entry points ({len(hazards)}) -- {nasync} given a real async "
              f"function pointer that aborts with its own name:")
        for sym, older in hazards:
            print(f"    {sym}")
            for c in older:
                print(f"      could forward to {c}")

    reached = []
    for e in entries:
        hazard = abi.zero_word_hazard(e["sym"]) if e["how"] == "stub" else None
        if hazard:
            reached.append((e["sym"], e.get("demangled", ""), hazard))
    if reached:
        print(f"  stubs that are not inert ({len(reached)}) -- a zero word here is a null the "
              f"first user follows:")
        for sym, demangled, (what, effect) in sorted(reached, key=lambda r: r[2][0]):
            print(f"    {what}: {demangled or sym}")
            print(f"      {effect}")
            if not sym.endswith(abi.SUFFIX_CONFORMANCE):
                continue
            descriptor, siblings = conformance_reach(sym, entries)
            if descriptor is None:
                print(f"      reach not worked out: {siblings[0][0]}")
            elif siblings:
                print("      a value of the type comes through these, which are logged first:")
                for s, how in sorted(siblings):
                    print(f"        {how:11}  {s}")
            else:
                print("      nothing in the gap makes one of these, so the app builds it inline "
                      "and this is the first thing that goes wrong")

    handed_back = uninitialised_stubs(entries)
    if handed_back:
        report_handed_back(handed_back, f"arm64-apple-ios{DEVICE_OS}", home.keys())
    print(f"  -> {fat}")
    subprocess.run(["lipo", "-info", fat])


if __name__ == "__main__":
    main()

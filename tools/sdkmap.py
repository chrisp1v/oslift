#!/usr/bin/env python3
"""sdkmap.py -- what a newer iOS SDK adds over the oldest OS oslift supports. Mac, once per SDK.

  sdkmap.py [--sdk <iPhoneOS.sdk>] [--floor 16.5]
            [--baseline 16.5=baseline/ios-16.5.json.gz --baseline 17.0=baseline/ios-17.0-full.json.gz]
            [--out build/sdk/<sdk version>] [--renames shim/ondevice/renames.txt] [--jobs N]
            [--module Name ...] [--refresh]

The pack used to be planned from one app's gap, so it answered that app. This is the same question
asked of the SDK instead: every declaration the SDK has that the oldest supported OS does not, so a
pack planned from it answers any app built against this SDK. Nothing here is per app or per
device; the device still works out its own gap and its own layer, and only reads what this wrote.

Two sources, because neither is enough alone. `xcrun swift-symbolgraph-extract`, run over every
Swift module in the SDK at a deployment target of the floor, says what each declaration is, where
it lives and when it was introduced. The SDK's .tbd files, read through `xcrun llvm-readtapi`, say
which symbols the SDK's libraries really export -- the only thing an app can import, and the thing
availability annotations get wrong: an @_alwaysEmitIntoClient member is annotated and exports
nothing, and a conformance exports a descriptor and carries no annotation at all. A declaration
is in the worklist when the SDK says it was introduced after the floor or when one of its exported
symbols is absent from the floor's export baseline; an exported symbol no declaration claims is
listed on its own.

Clang-only frameworks are not extracted. The Objective-C methods they add are tools/selgap.py's
input; their classes and C functions still appear here, from the export diff, as "symbol" entries
with no availability.

A "symbol" entry is also every export the graphs have no declaration for. Most are not in any
public interface -- SPI, internal declarations a framework exports anyway, members unavailable on
iOS -- and an app cannot name them. Two kinds an app can import are among them as well, because
the extractor leaves them out: declarations whose name begins with an underscore
(SwiftUI._TaskModifier2, PreferenceKey._preferenceValuesEqual), and the members of a Swift class
exposed to Objective-C, which carry Clang USRs. Neither changes what a pack is planned from, which
is every symbol here; it changes only what the entry can say about the symbol.

OUTPUT 1: <out>/worklist.json

  One JSON object, one entry per line inside "entries" so it can be grepped. In an entry, a key
  whose value would be null, false, zero or empty is left out: there are several hundred thousand
  entries, and the defaults were most of the file.

  {
   "format": 1,
   "generated_by": "tools/sdkmap.py",
   "sdk": {"path", "name": "iphoneos27.0", "version": "27.0", "build"},
   "floor": "16.5",                     every entry is newer than this
   "target": "arm64-apple-ios16.5",     the deployment target the graphs were extracted at
   "baselines": {"16.5": {"os", "build", "path"}, "17.0": {...}},   what "present" is judged on
   "partial": true when --module limited the extraction, which mkshim --sdk-plan refuses
   "modules": {"SwiftUI": "ok" | "failed: <first error line>"},
   "libraries": {"<install name>": ["17.0"]}   SDK libraries some supported OS has no image for,
                                               with the versions that do have one
   "entries": [
    {
     "id":         precise identifier: a Swift USR ("s:7SwiftUI5GlassV"), a Clang USR
                   ("c:objc(cs)MLComputePlan"), "conformance:<stem>", or for a symbol no
                   declaration claims, the symbol itself
     "mangled":    "$s7SwiftUI5GlassV" -- the Swift mangling the USR stands for -- or null
     "kind":       type | function | property | protocol | associatedtype | typealias | case |
                   macro | conformance | objc-class | objc-method | objc-property | c-function |
                   c-variable | clang | symbol
     "decl":       the symbol graph's kind ("swift.struct", "swift.method", ...) or null
     "module":     the declaring module (for "symbol", the exporting library's basename)
     "name":       the path in its module ("UIListContentConfiguration.header()"), or for
                   conformances and bare symbols the demangled name
     "access":     "public" | "open" | "internal" (@usableFromInline, which apps import through
                   inlined code) | null
     "introduced": "18.0" -- iOS, the declaration's own or the nearest enclosing one's -- or null
                   where the SDK does not say; "introduced_from": "self" | "parent" | "baseline"
     "deprecated", "obsoleted": "18.0" or null; "unavailable": true only when unavailable on iOS
     "renamed":    the SDK's own "renamed:" text, or null
     "flags":      any of async, throws, typed-throws, isolation, sendable-only, opaque-result,
                   generic, pack -- the shapes the generators and the on-device rewrites (abirewrite.c)
                   branch on
     "generic_params": generic parameters including those of enclosing types
     "requirements": [[parameter index, protocol descriptor symbol]] for each requirement that
                   adds a key argument, in the signature's order -- [] for a generic type none of
                   whose requirements adds one; left out where that order is not certain
                   (key_requirements)
     "opaque_protocols": for a declaration whose result is `some ...`, the descriptor symbol of
                   each protocol the `some` names that has a witness table, as written; left out
                   where it names none, or something a donor cannot be checked against
                   (opaque_protocols)
     "context_params": with opaque_protocols, the generic parameters of the type the declaration
                   is a member of, its enclosing types' included
     "type", "protocol": for a conformance, the demangled conforming type and protocol
     "selector":   for an Objective-C method or property, the selector
     "library":    the install name that exports the symbols, or null
     "symbols":    {exported symbol: [supported OS versions that export it]} for every symbol of
                   this declaration the SDK exports and the floor does not. An empty list means
                   no supported OS has it, so a pack may define it without shadowing anything:
                   the dyld hook resolves every import flat, and the inserted pack is searched
                   before the OS's own libraries.
     "older":      [[new symbol, the floor's spelling of the same entry point, why]] where the
                   two differ only by an `isolation:` parameter ("isolation") or only by Sendable
                   ("sendable"), each checked by demangling and present on every baseline
     "frozen":     on the entry holding the nominal type descriptor of a @frozen struct or enum
                   newer than the floor: {"fields": [field], "expect": [size, stride, alignment,
                   extra inhabitants] where the SDK fixes them, "alignment": its @_alignment} --
                   each field ["param", index], ["pod", size, alignment], ["native"],
                   ["unknown"], ["type", mangled name(, size, alignment, extra inhabitants)] or
                   ["struct", [field](, alignment)], or for an enum without payloads the one
                   field ["enum", cases] -- or {"left": why its layout is not one}
                   (tools/frozenlayout.py)
    }
   ]
  }

OUTPUT 2: shim/ondevice/renames.txt (--renames)

  `# comment` lines, then one row per symbol: `<symbol the app imports>\t<symbol the older OS has>`.
  A row exists only for a function or property the SDK marks `renamed:` from an older declaration
  to a newer one, where the edit is the identifier alone -- the same labels, the same context --
  and everything after the identifier in the mangled name is byte-identical, which is then
  confirmed by demangling both. The older symbol is present on every baseline, the newer one is
  absent from at least one. An async entry point and its async function pointer (Tu) are both
  listed or neither is. A new symbol named as the replacement of several older ones is listed in
  a comment at the end instead of as a row: the table cannot choose among them.
"""
import argparse
import concurrent.futures
import glob
import gzip
import json
import os
import re
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import abi  # noqa: E402
import frozenlayout  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
FORMAT = 1
SUFFIX_ASYNC_FUNCTION_POINTER = abi.SUFFIX_ASYNC_FUNCTION_POINTER

# The oldest OS the tweak supports, and every OS it is checked against. Each baseline is the
# export table of that OS's shared cache, from tools/build_baseline.py.
DEFAULT_FLOOR = "16.5"
DEFAULT_BASELINES = ("16.5=baseline/ios-16.5.json.gz", "17.0=baseline/ios-17.0-full.json.gz")

# One module takes from 5 s to several minutes; SwiftUI is the slow one. A module that has not
# finished in this long is recorded as failed rather than holding the run.
EXTRACT_TIMEOUT = 1800

# Symbols the linker reads as instructions, not exports: `$ld$previous$`, `$ld$hide$os17.0$`.
LINKER_DIRECTIVE = "$ld$"

# The trailing pieces of a mangled name that belong to a conformance rather than to the type it
# begins with: the descriptor, the table, its accessor, the instantiation function, the lazy cache
# and its accessor, the generic table cache, the resilient table, and associated type access.
CONFORMANCE_SUFFIXES = ("Mc", "WP", "Wa", "WI", "Wl", "WL", "WG", "Wr", "WT", "Wt")

# Symbol graph kinds, by what the generators care about.
KINDS = {
    "swift.struct": "type", "swift.enum": "type", "swift.class": "type", "swift.actor": "type",
    "swift.protocol": "protocol", "swift.associatedtype": "associatedtype",
    "swift.typealias": "typealias", "swift.enum.case": "case", "swift.macro": "macro",
    "swift.func": "function", "swift.func.op": "function", "swift.method": "function",
    "swift.type.method": "function", "swift.init": "function", "swift.deinit": "function",
    "swift.property": "property", "swift.type.property": "property", "swift.var": "property",
    "swift.subscript": "property", "swift.type.subscript": "property",
}

# A remainder after a declaration's own prefix that still belongs to it: an accessor letter, a
# descriptor or thunk suffix. A digit means another name follows, which is a member the graph
# does not list, and that symbol is better left unclaimed than given to its enclosing type.
OWN_REMAINDER_MAX = 8
OWN_REMAINDER = re.compile(rf"^[A-Za-z_]{{0,{OWN_REMAINDER_MAX}}}$")

# `@Sendable` and `: Sendable` as they demangle, removed when comparing a newer spelling with an
# older one. Sendable is a marker protocol: it has no witness table, so dropping it changes the
# name and nothing about the calling convention.
SENDABLE_TEXT = ((re.compile(r"@Sendable "), ""),
                 (re.compile(r"where [A-Za-z0-9_.]+: Swift\.Sendable, "), "where "),
                 (re.compile(r", [A-Za-z0-9_.]+: Swift\.Sendable\b"), ""),
                 (re.compile(r" where [A-Za-z0-9_.]+: Swift\.Sendable\b"), ""),
                 (re.compile(r" & Swift\.Sendable\b|\bSwift\.Sendable & "), ""))
# The same in mangled form. `Rz`, `R_`, `Rd__`, `R0_`... are the requirement's subject.
SENDABLE_MANGLED = (re.compile(r"s8SendableR(?:z|_|d__|d_\d+_|\d+_|d\d+_\d+_)"),
                    re.compile(r"Yb"))


def version_text(v):
    if not v:
        return None
    parts = [v.get("major", 0), v.get("minor", 0)]
    if v.get("patch"):
        parts.append(v["patch"])
    return ".".join(str(p) for p in parts)


def version_key(text):
    return tuple(int(p) for p in text.split(".")) if text else ()


# ---------------------------------------------------------------------------------------------
# The SDK's exports

def sdk_info(sdk):
    with open(os.path.join(sdk, "SDKSettings.json")) as f:
        settings = json.load(f)
    version = settings.get("Version") or settings.get("DefaultProperties", {}).get(
        "IPHONEOS_DEPLOYMENT_TARGET")
    build = subprocess.run(["xcrun", "--sdk", sdk, "--show-sdk-build-version"],
                           capture_output=True, text=True).stdout.strip()
    return {"path": os.path.realpath(sdk), "name": settings.get("CanonicalName"),
            "version": version, "build": build or None}


def _readtapi(args):
    tbd, cache = args
    if os.path.exists(cache) and os.path.getmtime(cache) >= os.path.getmtime(tbd):
        return tbd, cache, None
    os.makedirs(os.path.dirname(cache), exist_ok=True)
    p = subprocess.run(["xcrun", "llvm-readtapi", "--filetype=tbd-v5", tbd, "-o", cache],
                       capture_output=True, text=True)
    return tbd, cache, (p.stderr.strip().splitlines() or ["failed"])[0] if p.returncode else None


def _device_target(targets):
    # The device SDK names arm64e-ios and arm64e.x1-ios; a simulator or Catalyst target carries a
    # suffix after "-ios", and a list with no targets at all applies to every one.
    if not targets:
        return True
    return any(re.fullmatch(r"arm64[a-z0-9.]*-ios", t) for t in targets)


def _library_exports(lib):
    """(install name, {symbol}) for one library in a v5 tbd.

    A converted v4 file puts every symbol under "data" whatever it is, because v4 never said, so
    the section is not a code/data answer and is not kept. Names are as the linker sees them,
    leading underscore included; Objective-C classes are listed by bare class name.
    """
    syms = set()
    for block in lib.get("exported_symbols", ()):
        if not _device_target(block.get("targets")):
            continue
        for section in ("text", "data"):
            part = block.get(section) or {}
            for name in (part.get("global") or []) + (part.get("weak") or []) + (
                    part.get("thread_local") or []):
                if LINKER_DIRECTIVE not in name:
                    syms.add(name)
            for cls in part.get("objc_class", ()):
                syms.add("_OBJC_CLASS_$_" + cls)
                syms.add("_OBJC_METACLASS_$_" + cls)
            for cls in part.get("objc_eh_type", ()):
                syms.add("_OBJC_EHTYPE_$_" + cls)
            for ivar in part.get("objc_ivar", ()):
                syms.add("_OBJC_IVAR_$_" + ivar)
    names = [n.get("name") for n in lib.get("install_names", ()) if n.get("name")]
    return (names[0] if names else None), syms


def sdk_exports(sdk, cache_dir, jobs):
    """{install name: {symbol}} for every library the SDK has a .tbd for."""
    tbds = sorted(glob.glob(os.path.join(sdk, "**", "*.tbd"), recursive=True))
    work = [(t, os.path.join(cache_dir, os.path.relpath(t, sdk) + ".json")) for t in tbds]
    libs, failed = {}, []
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        for tbd, cache, err in pool.map(_readtapi, work):
            if err:
                failed.append((os.path.relpath(tbd, sdk), err))
                continue
            with open(cache) as f:
                doc = json.load(f)
            for lib in [doc.get("main_library", {})] + list(doc.get("libraries", ())):
                name, syms = _library_exports(lib)
                if name:
                    libs.setdefault(name, set()).update(syms)
    for path, err in failed:
        print(f"  could not read {path}: {err}", file=sys.stderr)
    return libs


# ---------------------------------------------------------------------------------------------
# The baselines

def load_baselines(specs):
    """{os version: (meta, path, every symbol it exports, every image it has)}, floor first."""
    out = {}
    for spec in specs:
        version, path = spec.split("=", 1)
        with gzip.open(path, "rt") as f:
            base = json.load(f)
        exports, images = set(), set(base["images"])
        for data in base["images"].values():
            exports.update(data.get("exports") or ())
            images.update(data.get("reexports") or ())
        out[version] = (base.get("meta", {}), path, exports, images)
    return out


# ---------------------------------------------------------------------------------------------
# The symbol graphs

def swift_modules(sdk):
    found = set()
    for pattern in ("System/Library/Frameworks/*.framework/Modules/*.swiftmodule",
                    "usr/lib/swift/*.swiftmodule"):
        for path in glob.glob(os.path.join(sdk, pattern)):
            found.add(os.path.basename(path)[: -len(".swiftmodule")])
    return sorted(found)


def _extract(args):
    module, sdk, target, graphs, cache, refresh = args
    out = os.path.join(graphs, module)
    status = os.path.join(out, "status.json")
    if not refresh and os.path.exists(status):
        with open(status) as f:
            return module, json.load(f)
    os.makedirs(out, exist_ok=True)
    for old in glob.glob(os.path.join(out, "*.symbols.json")):
        os.remove(old)
    start = time.time()
    # internal as well as public: an @usableFromInline internal declaration is printed in the
    # interface and inlined into the app, so the app imports it like any public one.
    cmd = ["xcrun", "swift-symbolgraph-extract", "-module-name", module, "-target", target,
           "-sdk", sdk, "-output-dir", out, "-minimum-access-level", "internal",
           "-skip-synthesized-members", "-module-cache-path", cache]
    try:
        p = subprocess.run(cmd, capture_output=True, text=True, timeout=EXTRACT_TIMEOUT)
        ok = p.returncode == 0 and glob.glob(os.path.join(out, "*.symbols.json"))
        errors = [l for l in p.stderr.splitlines() if "error:" in l]
        result = {"ok": bool(ok), "seconds": round(time.time() - start, 1),
                  "error": None if ok else (errors or p.stderr.strip().splitlines() or
                                            ["no output"])[0][:300]}
    except subprocess.TimeoutExpired:
        result = {"ok": False, "seconds": EXTRACT_TIMEOUT,
                  "error": f"timed out after {EXTRACT_TIMEOUT} s"}
    with open(status, "w") as f:
        json.dump(result, f)
    return module, result


def extract_graphs(sdk, target, out, modules, jobs, refresh):
    graphs = os.path.join(out, "graphs")
    cache = os.path.join(out, "modulecache")
    work = [(m, sdk, target, graphs, cache, refresh) for m in modules]
    status = {}
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        for i, (module, result) in enumerate(pool.map(_extract, work), 1):
            status[module] = result
            mark = "ok" if result["ok"] else f"FAILED: {result['error']}"
            print(f"  [{i}/{len(work)}] {module}: {mark} ({result['seconds']} s)", flush=True)
    return graphs, status


def availability(symbol):
    """(iOS entry, the '*' entry) out of a graph symbol's availability list."""
    ios, any_ = None, None
    for a in symbol.get("availability") or ():
        if a.get("domain") == "iOS":
            ios = a
        elif a.get("domain") in ("*", None):
            any_ = a
    return ios, any_


def fragments_text(fragments):
    return "".join(f.get("spelling", "") for f in fragments or ())


def top_level_keywords(fragments):
    """The keywords written outside any parentheses: a function's own async and throws, not its
    closure parameters'. Also whether a typed throws clause follows the throws."""
    depth, words, typed = 0, set(), False
    last = None
    for f in fragments or ():
        spelling = f.get("spelling", "")
        if f.get("kind") == "keyword" and depth == 0:
            words.add(spelling.strip())
            last = spelling.strip()
            continue
        if last == "throws" and depth == 0 and spelling.startswith("("):
            typed = True
        last = None
        depth += spelling.count("(") + spelling.count("[") - spelling.count(")") - spelling.count("]")
    return words, typed


# Protocols with no witness table, so a requirement to one adds no key argument.
MARKER_PROTOCOLS = {"s:s8SendableP", "s:s8CopyableP", "s:s9EscapableP", "s:s15BitwiseCopyableP"}


def key_requirements(generics):
    """[[parameter index, protocol descriptor symbol]] for each requirement that adds a key
    argument to a type's metadata, in the signature's order, or None where that order cannot be
    read off the symbol graph with certainty.

    The device writes a generic stand-in from this. Code compiled against the real type passes,
    and reads, one key argument per parameter and one per such requirement -- a metadata accessor
    takes more than three by pointer -- so a stand-in with fewer was handed a pointer where it
    expected metadata. Certain means: every parameter at one depth (not a nested type's), each
    requirement a conformance of a parameter itself (not a dependent member, and no same-type
    requirement folding parameters together), and at most one protocol per parameter, so the
    order is the parameters'. A protocol's USR is its mangled name, which is how the descriptor's
    symbol follows without a mangler -- the standard library's spelled as a substitution too,
    `s:SH` for Hashable. A layout or superclass requirement, or a conformance to a protocol with
    no witness table -- a marker, an Objective-C protocol -- adds no key argument, and leaves the
    order as it is.
    """
    params = generics.get("parameters") or ()
    if not params:
        return []
    if len({p.get("depth", 0) for p in params}) != 1:
        return None
    index = {p["name"]: p["index"] for p in params}
    found = {}
    for c in generics.get("constraints") or ():
        kind, usr = c.get("kind"), c.get("rhsPrecise") or ""
        if kind in ("layout", "superclass") or usr in MARKER_PROTOCOLS or usr.startswith("c:"):
            continue
        if kind != "conformance" or c.get("lhs") not in index or not usr.startswith("s:") or \
                index[c["lhs"]] in found:
            return None
        found[index[c["lhs"]]] = protocol_stem("$s" + usr[2:]) + "Mp"
    return [[i, found[i]] for i in sorted(found)]


def opaque_result(symbol):
    """The precise identifiers of what the one `some` in a declaration's result names -- `some
    Sendable & AsyncSequence<Report, Never>` names Sendable and AsyncSequence, its generic
    arguments being constraints on them -- or None where the result has no `some`, or more than
    one. A function's or subscript's result is its signature's, a property's the type after its
    name; a name qualified by its enclosing type is its last part."""
    if "returns" in (symbol.get("functionSignature") or {}):
        fragments = symbol["functionSignature"]["returns"]
    else:
        fragments = symbol.get("declarationFragments") or []
        names = [i for i, f in enumerate(fragments) if f.get("kind") == "identifier"]
        fragments = fragments[names[0] + 1:] if names else []
    somes, reading, at, depth, dotted = [], None, 0, 0, False
    for f in fragments:
        kind, spelling = f.get("kind"), f.get("spelling", "")
        if kind == "keyword" and spelling == "some":
            reading, at, dotted = [], depth, False
            somes.append(reading)
        elif kind == "typeIdentifier":
            if reading is not None and depth == at:
                if dotted and reading:
                    reading[-1] = f.get("preciseIdentifier")
                else:
                    reading.append(f.get("preciseIdentifier"))
                dotted = False
        else:
            # The names go on across `&`, a qualifying dot and a generic clause, and end at
            # anything else outside brackets: `{ get }`, `)?`, a closing bracket.
            for c in spelling.replace("->", "  "):
                if c in "(<[":
                    depth += 1
                elif c in ")>]":
                    depth -= 1
                    if depth < at:
                        reading = None
                elif reading is not None and depth == at:
                    if c == ".":
                        dotted = True
                    elif c not in " &":
                        reading = None
    return somes[0] if len(somes) == 1 else None


def protocol_stem(mangled):
    """A protocol's mangling without the `P` its descriptor and requirements base drop:
    `$s7SwiftUI4ViewP` is `$s7SwiftUI4View`, and a standard one, `$sSci`, has none to drop."""
    return mangled[:-1] if re.search(r"\d[A-Za-z_][A-Za-z0-9_]*P$", mangled) else mangled


def opaque_protocols(names, decls, mangled_of, exported, markers):
    """The descriptor symbols of the protocols an opaque result's `some` names (opaque_result),
    which the runtime records its underlying type conforming to: the device takes a donor for
    the result only if the donor's own descriptor says the same. None where a name is something
    that check cannot see -- a class bound, an Objective-C protocol, a generic parameter -- so the
    device keeps choosing by signature alone.

    A marker protocol has no witness table and is not recorded, here or in a descriptor. Besides
    the standard library's, a protocol the SDK exports no descriptor for is one: @_marker, as
    AssistantSchemas.BrowserIntent is, which the graphs do not say. Those go into `markers`."""
    out = []
    for usr in names or ():
        if usr in MARKER_PROTOCOLS:
            continue
        if not usr or not usr.startswith("s:") or \
                (decls.get(usr) or {}).get("decl") != "swift.protocol":
            return None
        descriptor = protocol_stem(mangled_of.get(usr) or "$s" + usr[2:]) + "Mp"
        if "_" + descriptor not in exported:
            markers.add(usr)
            continue
        out.append(descriptor)
    return out


def read_graphs(graphs, status):
    """{usr: declaration}, {child usr: parent usr}, [(type usr, protocol usr)]."""
    decls, parent = {}, {}
    for module in sorted(status):
        if not status[module]["ok"]:
            continue
        for path in sorted(glob.glob(os.path.join(graphs, module, "*.symbols.json"))):
            with open(path) as f:
                doc = json.load(f)
            declaring = os.path.basename(path).split(".symbols.json")[0].split("@")[0]
            for s in doc.get("symbols", ()):
                usr = s["identifier"]["precise"]
                if "::SYNTHESIZED::" in usr or usr in decls:
                    continue
                ios, any_ = availability(s)
                frags = s.get("declarationFragments")
                words, typed = top_level_keywords(frags)
                generics = (s.get("swiftGenerics") or {}).get("parameters") or ()
                requirements = key_requirements(s.get("swiftGenerics") or {})
                decls[usr] = {
                    "usr": usr, "decl": s["kind"]["identifier"], "module": declaring,
                    "path": s.get("pathComponents") or [],
                    "title": (s.get("names") or {}).get("title"),
                    "access": s.get("accessLevel"),
                    "introduced": version_text((ios or {}).get("introduced")),
                    "deprecated": version_text((ios or {}).get("deprecated") or
                                               (any_ or {}).get("deprecated")),
                    "obsoleted": version_text((ios or {}).get("obsoleted")),
                    "unavailable": bool((ios or {}).get("isUnconditionallyUnavailable") or
                                        (any_ or {}).get("isUnconditionallyUnavailable")),
                    "renamed": (ios or {}).get("renamed") or (any_ or {}).get("renamed"),
                    "words": words, "typed": typed, "text": fragments_text(frags),
                    "generic_params": len(generics),
                    "requirements": requirements,
                    "pack": "each " in fragments_text(frags),
                    "some": opaque_result(s),
                }
            for r in doc.get("relationships", ()):
                if r["kind"] in ("memberOf", "requirementOf", "optionalRequirementOf"):
                    if "::SYNTHESIZED::" not in r["source"]:
                        parent.setdefault(r["source"], r["target"])
    return decls, parent


def effective_introduced(usr, decls, parent, memo):
    """The later of a declaration's own introduction and its enclosing declaration's: a member of
    a type introduced in iOS 18 cannot be had before 18, whatever the member says."""
    if usr in memo:
        return memo[usr]
    memo[usr] = (None, None)  # a cycle in the relationships answers "unknown" rather than looping
    d = decls.get(usr)
    own = d["introduced"] if d else None
    up = parent.get(usr)
    inherited = effective_introduced(up, decls, parent, memo)[0] if up else None
    if own and (not inherited or version_key(own) >= version_key(inherited)):
        memo[usr] = (own, "self")
    elif inherited:
        memo[usr] = (inherited, "parent")
    return memo[usr]


# ---------------------------------------------------------------------------------------------
# From a declaration to the symbols it exports

ABI_SAMPLE = 300


def abi_names(sdk, decls, exported):
    """{module: the token its symbols are mangled with}, for modules that mangle as another.

    A symbol graph can spell a declaration's USR with the module's own name while the library
    exports it under another: _Concurrency's withCheckedContinuation is
    `s:12_Concurrency23withCheckedContinuation...` in the graph and `$ss23withCheckedContinuation...`
    in libswift_Concurrency, whose interface says nothing of it. So the spelling is measured
    rather than read: for each module, a sample of its functions is looked up as the USR spells
    them, as the standard library's one-letter `s`, and as any -module-abi-name its interface
    gives, and the spelling the SDK exports most of wins. SwiftUICore's USRs already say
    `7SwiftUI` and keep their own spelling.
    """
    sample = {}
    for usr, d in decls.items():
        if usr.startswith("s:") and KINDS.get(d["decl"]) == "function":
            token = f"{len(d['module'])}{d['module']}"
            if token in usr and len(sample.setdefault(d["module"], [])) < ABI_SAMPLE:
                sample[d["module"]].append(usr)
    out = {}
    for module, usrs in sorted(sample.items()):
        candidates = ["s"]
        for path in glob.glob(os.path.join(sdk, "System/Library/Frameworks/*.framework/Modules",
                                           f"{module}.swiftmodule", "*-apple-ios.swiftinterface")) + \
                glob.glob(os.path.join(sdk, "usr/lib/swift", f"{module}.swiftmodule",
                                       "*-apple-ios.swiftinterface")):
            with open(path, errors="replace") as f:
                m = re.search(r"-module-abi-name\s+([A-Za-z_][A-Za-z0-9_]*)", f.read(4000))
            if m and m.group(1) not in (module, "Swift"):
                candidates.append(f"{len(m.group(1))}{m.group(1)}")
            break

        def hits(token):
            spell = {module: token} if token else {}
            return sum(1 for u in usrs if "_" + (abi_spelling("$s" + u[2:], spell) or
                                                 "$s" + u[2:]) in exported)
        best = max(candidates, key=hits)
        if hits(best) > hits(None):
            out[module] = best
    return out


def abi_spelling(mangled, abi):
    """`mangled` with every module token that mangles as another replaced by that one, or None.

    Only a token standing on its own is replaced -- one preceded by a digit is the tail of a longer
    length prefix. Dropping a module to the standard library's `s` also drops it from the
    substitution table, so a name that refers back to an earlier substitution comes out wrong;
    that name then claims no symbol, because a key is only ever used to find symbols the SDK
    really exports.
    """
    out = mangled
    for module, token in abi.items():
        out = re.sub(rf"(?<!\d){len(module)}{re.escape(module)}", token, out)
    return out if out != mangled else None


def swift_keys(usr, decl_kind):
    """([prefix keys], [exact symbols]) a Swift declaration's exported symbols are found under.

    A prefix key is the mangling every symbol of the declaration begins with: the USR is the
    mangled entity without `$s`, and an accessor, a thunk or a descriptor is a suffix on it. A
    stored or computed property's USR ends in `p` (`pZ` when static) where its accessors end in
    `g`, `s`, `M`... (`gZ`), and an initializer's in `c` where the allocating one ends in `C`, so
    those lose the letter -- a static property's key is then a prefix of its symbols up to the
    accessor, and the `Z` is part of what remains.

    A protocol's descriptor and requirements base drop the protocol's `P` (`$s7SwiftUI4ViewMp`),
    and an associated type's descriptor puts its own name first (`$s4Body7SwiftUI4ViewPTl`), so
    those are listed exactly instead.
    """
    rest = usr[2:]
    mangled = "$s" + rest
    exact = []
    if decl_kind in ("swift.property", "swift.type.property", "swift.var", "swift.subscript",
                     "swift.type.subscript"):
        if mangled.endswith("pZ"):
            return [mangled[:-2]], exact
        if mangled.endswith("p"):
            return [mangled[:-1]], exact
    if decl_kind in ("swift.init", "swift.deinit") and mangled[-2:] in ("fc", "fd"):
        return [mangled[:-1]], exact
    if decl_kind == "swift.protocol":
        stem = protocol_stem(mangled)
        exact += [stem + "Mp", stem + "TL"]
    if decl_kind == "swift.associatedtype":
        m = re.search(r"(\d+)([A-Za-z_][A-Za-z0-9_]*)Qa$", rest)
        if m and len(m.group(2)) == int(m.group(1)):
            exact.append("$s" + m.group(1) + m.group(2) + rest[: m.start()] + "Tl")
        return [], exact
    return [mangled], exact


def clang_symbols(usr):
    """(kind, [exported symbols], selector) for a Clang declaration's USR.

    A Swift class exposed to Objective-C has a Clang-style USR too, `c:@M@MetricKit@objc(cs)
    SignalBars`, and is a Swift type to everything else: its symbols are found by name in main().
    """
    if re.fullmatch(r"c:@M@[A-Za-z0-9_]+@objc\(cs\)[A-Za-z_][A-Za-z0-9_]*", usr):
        return "type", [], None
    m = re.fullmatch(r"c:objc\(cs\)([A-Za-z_][A-Za-z0-9_]*)", usr)
    if m:
        return "objc-class", ["_OBJC_CLASS_$_" + m.group(1), "_OBJC_METACLASS_$_" + m.group(1)], None
    m = re.fullmatch(r"c:objc\(cs\)[A-Za-z0-9_]+\((im|cm)\)(.+)", usr)
    if m:
        return "objc-method", [], m.group(2)
    m = re.fullmatch(r"c:objc\(cs\)[A-Za-z0-9_]+\((py|cpy)\)(.+)", usr)
    if m:
        return "objc-property", [], m.group(2)
    m = re.fullmatch(r"c:@F@([A-Za-z_][A-Za-z0-9_]*)", usr)
    if m:
        return "c-function", ["_" + m.group(1)], None
    m = re.fullmatch(r"c:@([A-Za-z_][A-Za-z0-9_]*)", usr)
    if m:
        return "c-variable", ["_" + m.group(1)], None
    return "clang", [], None


def claim(keys, name):
    """(the declaration whose key is the longest prefix of `name`, the rest), or (None, None).

    Only the last OWN_REMAINDER_MAX characters are tried: a longer remainder could never belong to
    the declaration anyway, and trying every length made this the slowest step by far.
    """
    for n in range(len(name), max(len(name) - OWN_REMAINDER_MAX, 0) - 1, -1):
        hit = keys.get(name[:n])
        if hit is not None:
            rest = name[n:]
            return (hit, rest) if OWN_REMAINDER.match(rest) else (None, None)
    return None, None


# ---------------------------------------------------------------------------------------------
# Demangling

def demangle(symbols, simplified=False):
    symbols = list(symbols)
    out = {}
    for i in range(0, len(symbols), 20000):
        chunk = symbols[i:i + 20000]
        flags = ["--compact"] + (["--simplified"] if simplified else [])
        p = subprocess.run(["xcrun", "swift-demangle", *flags], input="\n".join(chunk),
                           capture_output=True, text=True)
        lines = p.stdout.splitlines()
        if len(lines) == len(chunk):
            out.update(zip(chunk, lines))
    return out


CONFORMANCE_TEXT = re.compile(r"\bfor (?:<.*?> )?(?P<type>.+?) : (?P<protocol>[\w.]+) in [\w.]+$")


# ---------------------------------------------------------------------------------------------
# Older spellings of the same entry point

def sendable_candidates(sym):
    out = set()
    for rx in SENDABLE_MANGLED:
        for m in rx.finditer(sym):
            out.add(sym[: m.start()] + sym[m.end():])
        stripped = rx.sub("", sym)
        if stripped != sym:
            out.add(stripped)
    both = sym
    for rx in SENDABLE_MANGLED:
        both = rx.sub("", both)
    if both != sym:
        out.add(both)
    return out


def without_sendable(text):
    for rx, by in SENDABLE_TEXT:
        text = rx.sub(by, text)
    return text


def older_spellings(new_syms, everywhere):
    """[(new, older, why)] for new code symbols whose older spelling every baseline has."""
    proposals = []
    for sym in new_syms:
        if not sym.startswith("_$s"):
            continue
        try:
            for c in abi.older_candidates(sym):
                if c != sym and c in everywhere:
                    proposals.append((sym, c, "isolation"))
        except abi.Unrecognized:
            pass
        if "Sendable" in sym or "Yb" in sym:
            for c in sendable_candidates(sym):
                if c != sym and c in everywhere:
                    proposals.append((sym, c, "sendable"))
    names = demangle({s for p in proposals for s in p[:2]})
    out = []
    for new, old, why in proposals:
        a, b = names.get(new), names.get(old)
        if not a or not b:
            continue
        if why == "sendable" and without_sendable(a) != without_sendable(b):
            continue
        out.append((new, old, why))
    return out


# ---------------------------------------------------------------------------------------------
# Renames

def identifier_edit(old_mangled, new_mangled, old_id, new_id):
    """True when the two manglings differ by exactly the one identifier, in the same place."""
    old_tok, new_tok = f"{len(old_id)}{old_id}", f"{len(new_id)}{new_id}"
    at = old_mangled.find(old_tok)
    while at >= 0:
        # A length prefix is digits, so the token must not be preceded by another digit that would
        # make it part of a longer number.
        if not (at and old_mangled[at - 1].isdigit()):
            if old_mangled[:at] + new_tok + old_mangled[at + len(old_tok):] == new_mangled:
                return at
        at = old_mangled.find(old_tok, at + 1)
    return None


def base_and_labels(title):
    m = re.fullmatch(r"([^()]+)(\(.*\))?", title or "")
    if not m:
        return None, None
    return m.group(1), m.group(2)


# Only these are renamed by name alone. The rest of a function's or a property's mangling is its
# whole signature, so byte-identical means the same parameters and result in the same registers.
# A type's mangling has nothing after its name but a suffix, so the same test says nothing about
# its layout: SwiftUI renamed RotationGesture to RotateGesture in iOS 17, and the two have
# different Value types, so aliasing the metadata would hand the app one for the other.
RENAMEABLE = {"function", "property"}


def find_renames(decls, parent, sdk_syms, baselines, abi_map):
    """([(new symbol, old symbol, demangled new)], {new symbol: [old symbols]}).

    The first are the pure identifier edits with exactly one older spelling. The second are the
    new symbols the SDK names as the replacement of more than one older declaration --
    UIListContentConfiguration.header() replaces plainHeader, groupedHeader and sidebarHeader --
    which no table can alias without choosing among them, so they are reported and not written.

    `sdk_syms` is {usr: every symbol the SDK exports for that declaration}.
    """
    by_parent = {}
    for usr, d in decls.items():
        if usr.startswith("s:"):
            by_parent.setdefault(parent.get(usr), []).append(d)
    everywhere = None
    for _meta, _path, exports, _images in baselines.values():
        everywhere = set(exports) if everywhere is None else everywhere & exports
    rows, proposals = [], []
    for usr, d in decls.items():
        target = d["renamed"]
        if not target or not usr.startswith("s:") or "." in target.split("(")[0]:
            continue
        if KINDS.get(d["decl"]) not in RENAMEABLE:
            continue
        old_base, old_labels = base_and_labels(d["title"])
        new_base, new_labels = base_and_labels(target)
        if not old_base or not new_base or old_base == new_base:
            continue
        # Only the identifier may change: a different label list is a different signature.
        if new_labels is not None and new_labels != old_labels:
            continue
        if not re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", old_base + new_base):
            continue
        for cand in by_parent.get(parent.get(usr), ()):
            if cand["decl"] != d["decl"] or base_and_labels(cand["title"]) != (new_base,
                                                                                 old_labels):
                continue
            old_keys, _ = swift_keys(usr, d["decl"])
            new_keys, _ = swift_keys(cand["usr"], cand["decl"])
            if not old_keys or not new_keys:
                continue
            old_key = abi_spelling(old_keys[0], abi_map) or old_keys[0]
            new_key = abi_spelling(new_keys[0], abi_map) or new_keys[0]
            if identifier_edit(old_key, new_key, old_base, new_base) is None:
                continue
            head_new = "_" + new_key
            for sym in sdk_syms.get(cand["usr"], ()):
                if not sym.startswith(head_new):
                    continue
                old_sym = "_" + old_key + sym[len(head_new):]
                if old_sym not in everywhere or sym in everywhere:
                    continue
                proposals.append((sym, old_sym, new_base, old_base))
    names = demangle({s for p in proposals for s in p[:2]})
    for new, old, new_id, old_id in proposals:
        a, b = names.get(new), names.get(old)
        if not a or not b or a == new or b == old:
            continue
        if re.sub(rf"\b{re.escape(new_id)}\b", old_id, a) != b:
            continue
        rows.append((new, old, a))
    olds = {}
    for new, old, _text in rows:
        olds.setdefault(new, set()).add(old)
    ambiguous = {new: sorted(o) for new, o in olds.items() if len(o) > 1}
    rows = [r for r in rows if r[0] not in ambiguous]
    # An async entry point and its async function pointer go together: aliasing one without the
    # other hands a caller an entry point whose context size it reads from somewhere else.
    have = {r[0] for r in rows}
    exported = {s for syms in sdk_syms.values() for s in syms}
    suffix = SUFFIX_ASYNC_FUNCTION_POINTER
    keep = []
    for r in rows:
        partner = r[0][: -len(suffix)] if r[0].endswith(suffix) else r[0] + suffix
        if partner in exported and partner not in have:
            continue
        keep.append(r)
    return sorted(set(keep)), ambiguous


# ---------------------------------------------------------------------------------------------
# Reading it back

ENTRIES_OPEN = ' "entries": ['


def read_worklist(path):
    """(the header, an iterator over the entries), reading one entry per line.

    The file is several hundred MB, and json.load of all of it costs gigabytes; every consumer
    wants one pass over the entries, so they are parsed one line at a time instead. The layout
    this relies on is the one main() writes, and the header's format number says which.
    """
    f = open(path)
    head = []
    for line in f:
        if line.rstrip("\n") == ENTRIES_OPEN:
            break
        head.append(line)
    else:
        f.close()
        raise ValueError(f"{path} has no entries list")
    header = json.loads("".join(head).rstrip().rstrip(",") + "\n}")
    if header.get("format") != FORMAT:
        f.close()
        raise ValueError(f"{path} is worklist format {header.get('format')}, this reads {FORMAT}")

    def entries():
        with f:
            for line in f:
                line = line.strip()
                if line in ("]", "}", ""):
                    continue
                yield json.loads(line.rstrip(","))
    return header, entries()


# ---------------------------------------------------------------------------------------------

def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--sdk", help="an iPhoneOS SDK; the selected Xcode's by default")
    ap.add_argument("--floor", default=DEFAULT_FLOOR,
                    help="the oldest OS oslift supports; entries are newer than it")
    ap.add_argument("--baseline", action="append",
                    help="<os version>=<baseline.json.gz>, repeatable; the floor's is required")
    ap.add_argument("--out", help="defaults to build/sdk/<SDK version>")
    ap.add_argument("--renames", default=os.path.join(ROOT, "shim", "ondevice", "renames.txt"))
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    ap.add_argument("--module", action="append",
                    help="extract only these modules (for a quick look; the worklist is then "
                         "partial and says so)")
    ap.add_argument("--refresh", action="store_true",
                    help="re-extract modules whose graphs are already in <out>/graphs")
    a = ap.parse_args()

    sdk = a.sdk or subprocess.run(["xcrun", "--show-sdk-path", "--sdk", "iphoneos"],
                                  capture_output=True, text=True).stdout.strip()
    if not sdk or not os.path.isdir(sdk):
        sys.exit("no iphoneos SDK found")
    info = sdk_info(sdk)
    out = a.out or os.path.join(ROOT, "build", "sdk", info["version"])
    os.makedirs(out, exist_ok=True)
    target = f"arm64-apple-ios{a.floor}"
    specs = [s if os.path.isabs(s.split("=", 1)[1]) else
             f"{s.split('=', 1)[0]}={os.path.join(ROOT, s.split('=', 1)[1])}"
             for s in (a.baseline or DEFAULT_BASELINES)]
    print(f"SDK {info['name']} ({info['build']}) at {info['path']}")

    baselines = load_baselines(specs)
    if a.floor not in baselines:
        sys.exit(f"no baseline for the floor {a.floor}: pass --baseline {a.floor}=<path>")
    floor_exports = baselines[a.floor][2]
    everywhere = None
    for _meta, _path, exports, _images in baselines.values():
        everywhere = set(exports) if everywhere is None else everywhere & exports
    for v, (meta, path, exports, images) in sorted(baselines.items()):
        print(f"  baseline {v}: {meta.get('os')} {meta.get('build')}, {len(exports)} exports, "
              f"{len(images)} images")

    t0 = time.time()
    libs = sdk_exports(sdk, os.path.join(out, "tbd"), a.jobs)
    library_of = {}
    for lib, syms in sorted(libs.items()):
        for s in syms:
            library_of.setdefault(s, lib)
    new = {s for s in library_of if s not in floor_exports}
    print(f"  {len(library_of)} symbols exported by {len(libs)} SDK libraries, {len(new)} of them "
          f"absent from {a.floor} ({time.time() - t0:.0f} s)")

    def present(sym):
        return sorted(v for v, (_m, _p, exports, _i) in baselines.items() if sym in exports)

    modules = a.module or swift_modules(sdk)
    print(f"  extracting {len(modules)} Swift module(s) at {target}, {a.jobs} at a time")
    graphs, status = extract_graphs(info["path"], target, out, modules, a.jobs, a.refresh)
    decls, parent = read_graphs(graphs, status)
    print(f"  {len(decls)} declarations in {sum(1 for s in status.values() if s['ok'])} graphs; "
          f"{sum(1 for s in status.values() if not s['ok'])} module(s) failed")

    # Every new symbol is claimed by the declaration it belongs to, where one does. A key is only
    # ever used to look up symbols the SDK exports, so a key that is wrong claims nothing.
    abi_map = abi_names(info["path"], decls, library_of)
    if abi_map:
        print("  mangled under another module's name: " +
              ", ".join(f"{m} as {t}" for m, t in sorted(abi_map.items())))
    prefixes, exact = {}, {}
    clang, mangled_of = {}, {}
    for usr, d in decls.items():
        if usr.startswith("s:"):
            keys, exacts = swift_keys(usr, d["decl"])
            for k in keys + [s for s in (abi_spelling(k, abi_map) for k in keys) if s]:
                prefixes.setdefault(k, usr)
            for e in exacts + [s for s in (abi_spelling(e, abi_map) for e in exacts) if s]:
                exact.setdefault(e, usr)
            mangled_of[usr] = abi_spelling("$s" + usr[2:], abi_map) or "$s" + usr[2:]
        elif usr.startswith("c:"):
            kind, syms, selector = clang_symbols(usr)
            clang[usr] = (kind, selector)
            for s in syms:
                exact.setdefault(s[1:], usr)
    # A Swift class exposed to Objective-C is found through its type descriptor's demangled name,
    # since its USR is Clang's and says nothing of its mangling. Its members keep Clang USRs too,
    # and stay unclaimed.
    objc_swift = {u for u, (kind, _sel) in clang.items() if kind == "type"}
    if objc_swift:
        by_name = {}
        for sym, text in demangle(s for s in new if s.startswith("_$s") and
                                  s.endswith("CMn")).items():
            if text.startswith("nominal type descriptor for "):
                by_name[text[len("nominal type descriptor for "):]] = sym[1:-2]
        abi_module = {m: ("Swift" if t == "s" else t.lstrip("0123456789"))
                      for m, t in abi_map.items()}
        for usr in objc_swift:
            d = decls[usr]
            path = ".".join(d["path"])
            for module in (d["module"], abi_module.get(d["module"])):
                key = by_name.get(f"{module}.{path}") if module else None
                if key:
                    prefixes.setdefault(key, usr)
                    mangled_of[usr] = key
                    break

    claimed, conformances, loose = {}, {}, []
    # Every SDK symbol by its declaration, new or not: renames pair an exported symbol of the newer
    # declaration with the same suffix on the older one.
    sdk_by_usr = {}
    for sym in sorted(library_of):
        bare = sym[1:]
        if sym in new and bare.startswith("$s") and bare[-2:] in CONFORMANCE_SUFFIXES:
            conformances.setdefault(bare[:-2], []).append(sym)
            continue
        usr = exact.get(bare)
        if usr is None and bare.startswith("$s"):
            usr, _rest = claim(prefixes, bare)
        if usr is not None and usr.startswith("s:"):
            sdk_by_usr.setdefault(usr, []).append(sym)
        if sym not in new:
            continue
        if usr is None:
            loose.append(sym)
        else:
            claimed.setdefault(usr, []).append(sym)

    memo = {}
    entries = []
    older = older_spellings(sorted(s for s in new if library_of[s] and s.startswith("_$s")),
                            everywhere)
    older_by_sym = {}
    for n, o, why in older:
        older_by_sym.setdefault(n, []).append([n, o, why])

    def flags_of(d, syms):
        f = set()
        if d:
            if "async" in d["words"]:
                f.add("async")
            if "throws" in d["words"] or "rethrows" in d["words"]:
                f.add("throws")
            if d["typed"]:
                f.add("typed-throws")
            if d["generic_params"]:
                f.add("generic")
            if d["pack"]:
                f.add("pack")
            if re.search(r"->\s*some\b|:\s*some\b", d["text"]):
                f.add("opaque-result")
        for s in syms:
            if abi.ISOLATION_TYPE in s:
                f.add("isolation")
            if abi.TYPED_THROWS.search(s):
                f.add("typed-throws")
            if s.endswith(abi.SUFFIX_ASYNC_FUNCTION_POINTER):
                f.add("async")
            if s.endswith("QOMQ"):
                f.add("opaque-result")
            if any(w == "sendable" for _n, _o, w in older_by_sym.get(s, ())):
                f.add("sendable-only")
        return sorted(f)

    def libraries(syms):
        found = sorted({library_of[s] for s in syms})
        return found[0] if len(found) == 1 else (found or None)

    markers = set()
    for usr in sorted(decls):
        d = decls[usr]
        syms = sorted(claimed.get(usr, ()))
        introduced, source = effective_introduced(usr, decls, parent, memo)
        is_new = introduced and version_key(introduced) > version_key(a.floor)
        if not is_new and not syms:
            continue
        if not is_new:
            introduced, source = None, "baseline"
        if usr.startswith("s:"):
            kind, selector = KINDS.get(d["decl"], d["decl"]), None
        else:
            kind, selector = clang.get(usr, ("clang", None))
        mangled = mangled_of.get(usr)
        # What a donor for an opaque result has to say of itself on the device: the protocols the
        # result conforms to, and the parameters of the type it is a member of, which the
        # demangler leaves out of a member's name.
        conforms = opaque_protocols(d["some"], decls, mangled_of, library_of, markers)
        owner = decls.get(parent.get(usr)) or {}
        context = owner.get("generic_params", 0) if KINDS.get(owner.get("decl")) == "type" else 0
        entries.append({
            "id": usr, "mangled": mangled, "kind": kind, "decl": d["decl"],
            "module": d["module"], "name": ".".join(d["path"]), "access": d["access"],
            "introduced": introduced, "introduced_from": source,
            "deprecated": d["deprecated"], "obsoleted": d["obsoleted"],
            "unavailable": d["unavailable"], "renamed": d["renamed"],
            "flags": flags_of(d, syms), "generic_params": d["generic_params"],
            "requirements": d["requirements"],
            "opaque_protocols": conforms, "context_params": context if conforms else 0,
            "selector": selector, "library": libraries(syms),
            "symbols": {s: present(s) for s in syms},
            "older": [r for s in syms for r in older_by_sym.get(s, ())],
        })

    conf_names = demangle([syms[0] for syms in (sorted(v, key=lambda s: s[-2:] != "Mc")
                                                for v in conformances.values())])
    for stem, syms in sorted(conformances.items()):
        syms = sorted(syms, key=lambda s: (s[-2:] != "Mc", s))
        text = conf_names.get(syms[0], "")
        m = CONFORMANCE_TEXT.search(text)
        lib = libraries(syms)
        entries.append({
            "id": "conformance:" + stem, "mangled": stem, "kind": "conformance", "decl": None,
            "module": os.path.basename(lib) if isinstance(lib, str) else None,
            "name": text or None, "access": None, "introduced": None,
            "introduced_from": "baseline", "deprecated": None, "obsoleted": None,
            "unavailable": False, "renamed": None, "flags": [], "generic_params": 0,
            "requirements": [],
            "type": m.group("type") if m else None, "protocol": m.group("protocol") if m else None,
            "selector": None, "library": lib, "symbols": {s: present(s) for s in syms},
            "older": [],
        })

    loose_names = demangle(s for s in loose if s.startswith("_$s"))
    for sym in sorted(loose):
        lib = library_of[sym]
        entries.append({
            "id": sym, "mangled": sym[1:] if sym.startswith("_$s") else None, "kind": "symbol",
            "decl": None, "module": os.path.basename(lib), "name": loose_names.get(sym),
            "access": None, "introduced": None, "introduced_from": "baseline",
            "deprecated": None, "obsoleted": None, "unavailable": False, "renamed": None,
            "flags": flags_of(None, [sym]), "generic_params": 0, "requirements": [],
            "selector": None, "library": lib, "symbols": {sym: present(sym)},
            "older": older_by_sym.get(sym, []),
        })

    # The stored layout of every @frozen type newer than the floor, which a stand-in of size 0
    # gets wrong: the app inlines it. Read from the interfaces and the compiler rather than the
    # graphs, which leave out the underscored types -- _ContainerValueWritingModifier among them.
    descriptors = demangle(s for s in new if s.startswith("_$s") and s.endswith("Mn"))
    layouts, left = frozenlayout.plan(info["path"], target, descriptors, present,
                                      os.path.join(out, "frozen"))
    frozenlayout.summarize(layouts, left)
    for e in entries:
        for sym in e["symbols"]:
            if sym in layouts:
                e["frozen"] = layouts[sym]
            elif sym in left:
                e["frozen"] = {"left": left[sym]}

    absent_libs = {}
    for lib in libs:
        have = [v for v, (_m, _p, _e, images) in baselines.items() if lib in images]
        if len(have) != len(baselines):
            absent_libs[lib] = sorted(have)

    path = os.path.join(out, "worklist.json")
    head = {
        "format": FORMAT, "generated_by": "tools/sdkmap.py", "sdk": info, "floor": a.floor,
        "target": target,
        "baselines": {v: {"os": m.get("os"), "build": m.get("build"), "path": p}
                      for v, (m, p, _e, _i) in sorted(baselines.items())},
        "partial": bool(a.module),
        "modules": {m: "ok" if s["ok"] else f"failed: {s['error']}"
                    for m, s in sorted(status.items())},
        "libraries": dict(sorted(absent_libs.items())),
    }
    # An empty or null field is left out, but a generic type's empty requirements are kept: they
    # are certain to add no key argument, where a missing list is one whose order is not certain.
    def kept(e, k, v):
        return v not in (None, False, 0, [], {}) or \
            (k == "requirements" and v == [] and e.get("generic_params"))

    with open(path + ".tmp", "w") as f:
        body = json.dumps(head, indent=1)
        f.write(body[:-2] + ',\n "entries": [\n')
        f.write(",\n".join(json.dumps({k: v for k, v in e.items() if kept(e, k, v)},
                                      separators=(",", ":")) for e in entries))
        f.write("\n ]\n}\n")
    os.replace(path + ".tmp", path)

    renames, ambiguous = find_renames(decls, parent, sdk_by_usr, baselines, abi_map)
    if a.module:
        print("  --module given, so renames.txt is left alone: a partial SDK would drop rows")
    else:
        with open(a.renames, "w") as f:
            f.write(f"# Generated by tools/sdkmap.py from {info['name']} ({info['build']}) -- do "
                    f"not edit; rerun it for\n"
                    f"# a new SDK.\n"
                    f"#\n"
                    f"# Functions and properties the SDK renamed where the rename is the identifier "
                    f"alone: the older\n"
                    f"# declaration is marked `renamed:` to the newer one, the labels and context "
                    f"are the same, and\n"
                    f"# everything after the identifier in the mangled name is byte-identical, which "
                    f"is then checked\n"
                    f"# by demangling both. Types are left out: their mangling ends at the name, so "
                    f"the same test says\n"
                    f"# nothing about their layout. The older symbol is exported by every baseline "
                    f"({', '.join(sorted(baselines))});\n"
                    f"# the newer one is missing from at least one. An async entry point and its "
                    f"async function pointer\n"
                    f"# (Tu) are both here or neither is. The device aliases a row only if dlsym "
                    f"finds the second\n"
                    f"# symbol there.\n"
                    f"#\n"
                    f"#   <symbol the app imports>\t<symbol the older OS has>\n")
            for new_sym, old_sym, text in renames:
                f.write(f"\n# {text}\n{new_sym}\t{old_sym}\n")
            if ambiguous:
                f.write("\n# Not aliased: the SDK names each of these the replacement of more than "
                        "one older\n# declaration, and choosing among them is not a rename. "
                        "shim/ondevice/reexports.txt is\n# where such a choice is made by hand.\n")
                for new_sym, olds in sorted(ambiguous.items()):
                    f.write(f"#   {new_sym}\n" + "".join(f"#     {o}\n" for o in olds))

    by_kind = {}
    for e in entries:
        by_kind[e["kind"]] = by_kind.get(e["kind"], 0) + 1
    undefinable = sum(1 for e in entries for v in e["symbols"].values() if not v)
    print(f"  {len(entries)} worklist entries: " +
          ", ".join(f"{n} {k}" for k, n in sorted(by_kind.items(), key=lambda kv: -kv[1])))
    print(f"  {sum(len(e['symbols']) for e in entries)} new symbols, {undefinable} of them absent "
          f"from every baseline ({', '.join(sorted(baselines))})")
    print(f"  {len(older)} new symbol(s) with an older spelling every baseline has "
          f"({sum(1 for r in older if r[2] == 'isolation')} isolation, "
          f"{sum(1 for r in older if r[2] == 'sendable')} Sendable)")
    print(f"  {len(renames)} rename row(s), {len(ambiguous)} ambiguous and left out"
          f"{'' if a.module else ' -> ' + a.renames}")
    print(f"  {sum(1 for e in entries if e.get('opaque_protocols'))} opaque result(s) naming the "
          f"protocols a donor has to conform to; left out of them as markers, having no "
          f"descriptor: {', '.join(sorted(decls[u]['title'] for u in markers)) or 'none'}")
    print(f"  -> {path}")


if __name__ == "__main__":
    main()

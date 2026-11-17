#!/usr/bin/env python3
"""What the layer answers for the whole SDK on one OS: every symbol the SDK exports that the OS
lacks, handed to this tree's mklayer on the phone as an app's gap would be, and counted.

    tools/scoreboard.py [--sdk 27.0] [--os 17.0] [--with-mangled] [--out DIR] [--keep]
                        [--dev DIR] [--pack DYLIB] [--tables DIR]
    tools/scoreboard.py --inputs-only ...
    tools/scoreboard.py --summarize <coverage.json> [--log <mklayer's log>]
                        [--phone-demangled <json>] ...

reports/ holds what four apps get. Any other app imports some other part of the SDK, so the measure
of the layer is the SDK's whole gap: the names the SDK's libraries export -- each worklist entry's
`symbols` (tools/sdkmap.py) -- less every export of the OS's shared cache (tools/build_baseline.py).
Outcomes depend on the OS mklayer runs on, so it runs on the phone, through tools/runprobe.sh as
tools/fwdprobe/run.py runs it, with liftd's argv (dyldhook/oslift_build.c) and these inputs:

  stdin           the gap, one symbol to a line, sorted
  --libs          every library the SDK has, its .tbd install names. mklayer opens each, so dlsym
                  answers for an alias target there, and a library on the list is one the app
                  links, where a rewritten name's target, a forwarder's and a donor have to be. No
                  app limits it here. One this OS has no file for does not open and is left out,
                  and one no process survives opening (UNLOADABLE) is not listed.
  --imports       every export the worklist names, in the gap or not: the layer keeps an import this
                  OS has on this OS's own where the pack defines it too. Those rows are not the
                  gap's and not in the report. A struct's or an enum's metadata symbols are the
                  ones an app imports instead (metadata_imports): its accessor where the SDK keeps
                  it resilient, its metadata where it freezes it, for every such type the SDK has,
                  since a result the app reaches through the accessor is one mklayer builds.

--dev puts the files on the device in that directory rather than /var/jb/var/mobile/fwd. --pack is
a pack built on the Mac (build/oslift/liboslift.dylib) to hand mklayer in place of the installed
one, put beside the rest; it loads the installed pack's libraries. --tables takes each of the tables
beside a pack (opaque-self.txt, opaque-protocols.txt, ...) that directory has in place of the
installed package's, put beside the rest as well.
  --family-alias  derived as liftd derives it, by osliftfamily over the gap written as osliftgap
                  --json writes an app's, each symbol under the library the worklist names.

The environment is liftd's without its generated stand-ins (/var/jb/var/cache/oslift/standins):
which of those exist depends on the apps installed so far, so only the shipped ones the pack loads
against are on the search path.

--with-mangled adds each entry's `mangled` name, the Swift mangling its USR stands for. Most of
those are no symbol -- a type's mangling with no suffix, a property's `vp`, an initialiser's `fc`
-- so they are left out unless asked for.

Written: the inputs, the tools built, mklayer's log and coverage.json under --out (default
build/scoreboard/sdk-<sdk>-on-<os>); reports/sdk-<sdk>-on-<os>.summary.txt and
reports/sdk-<sdk>-on-<os>.coverage.json.gz. The summary counts outcomes and hazards, then per shape
and per module, and for the hazards about a result -- result-unknown, indirect-result, async -- the
result types most often behind them. Those are read from the phone's own demangler
(tools/demangleprobe.c), the text mklayer read them from: the Mac's reads manglings 17.0's cannot,
and a symbol 17.0 cannot read is its own line. The shapes are read from the Mac's (xcrun
swift-demangle), which only sorts them.
"""
import argparse
import collections
import datetime
import glob
import gzip
import hashlib
import json
import os
import re
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from coverage import ANSWERS  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
RUNPROBE = os.path.join(ROOT, "tools", "runprobe.sh")
ONDEV = os.path.join(ROOT, "shim", "ondevice")
DEV = "/var/jb/var/mobile/fwd"
LIB = "/var/jb/usr/lib/oslift"
# liftd's layerenv without the generated stand-ins.
ENV = f"DYLD_LIBRARY_PATH={LIB}/lib DYLD_FRAMEWORK_PATH={LIB}/Frameworks"

HOST = os.environ.get("OSLIFT_HOST", "127.0.0.1")
PORT = os.environ.get("OSLIFT_PORT", "2222")
USER = os.environ.get("OSLIFT_USER", "mobile")
PASS = os.environ.get("OSLIFT_PASS", "alpine")
SSH_OPTS = ["-o", "StrictHostKeyChecking=no", "-o", "UserKnownHostsFile=/dev/null",
            "-o", "LogLevel=ERROR"]

RESULT_HAZARDS = ("result-unknown", "indirect-result", "async")

# Libraries of the SDK no app can have loaded: opening one kills the process, as it would the app.
# libglInterpose interposes OpenGL ES for the frame debugger; on 17.0 mklayer died in its dlopen
# with nothing on stderr.
UNLOADABLE = {"/usr/lib/libglInterpose.dylib"}


def sh(cmd, **kw):
    p = subprocess.run(cmd, capture_output=True, text=True, **kw)
    if p.returncode != 0:
        sys.exit(f"failed ({p.returncode}): {' '.join(cmd)}\n{p.stdout}{p.stderr}")
    return p.stdout


def ssh(cmd):
    return sh(["sshpass", "-p", PASS, "ssh", "-p", PORT, *SSH_OPTS, f"{USER}@{HOST}", cmd],
              stdin=subprocess.DEVNULL)


def put(local, remote):
    sh(["sshpass", "-p", PASS, "scp", "-P", PORT, *SSH_OPTS, local, f"{USER}@{HOST}:{remote}"])


def get(remote, local):
    sh(["sshpass", "-p", PASS, "scp", "-P", PORT, *SSH_OPTS, f"{USER}@{HOST}:{remote}", local])


def runprobe(binary, args, env="", stdin_path=None):
    """(exit status, stdout and stderr) of a binary run on the device in DEV."""
    e = dict(os.environ, OSLIFT_PROBE_DIR=DEV, OSLIFT_PROBE_ENV=env)
    with open(stdin_path or os.devnull) as f:
        p = subprocess.run([RUNPROBE, binary, *args], env=e, stdin=f, capture_output=True,
                           text=True)
    return p.returncode, p.stdout + p.stderr


# ---- the gap ----

def sdk_symbols(worklist, with_mangled):
    """{symbol: the first entry naming it}: what the SDK's libraries export, and with_mangled the
    entries' manglings as well."""
    out = {}
    for e in worklist["entries"]:
        for s in e.get("symbols") or ():
            out.setdefault(s, e)
        if with_mangled and e.get("mangled"):
            out.setdefault("_" + e["mangled"], e)
    return out


def os_exports(path):
    with gzip.open(path, "rt") as f:
        base = json.load(f)
    have = set()
    for image in base["images"].values():
        have.update(image.get("exports") or ())
    return base.get("meta", {}), have


def sdk_libraries(sdk_dir, worklist):
    """Every install name the SDK's .tbd files give, and every library an entry names."""
    names = {e["library"] for e in worklist["entries"] if e.get("library")}
    for path in glob.glob(os.path.join(sdk_dir, "tbd", "**", "*.tbd.json"), recursive=True):
        with open(path) as f:
            tbd = json.load(f)
        for lib in [tbd.get("main_library", {})] + tbd.get("libraries", []):
            names.update(n["name"] for n in lib.get("install_names", ()))
    return sorted(names - UNLOADABLE)


ORIGINALLY = re.compile(r'@_originallyDefinedIn\(module: "([^"]+)"')
METADATA = ("VMa", "OMa", "VN", "ON")


def metadata_imports(sdk_dir, sdk_path):
    """The metadata symbols an app built against the SDK imports for its structs and enums: the
    accessor (Ma) of each the SDK's interfaces keep resilient, which swiftc reaches only through
    it, and the metadata itself (N) of each they freeze. One the interfaces do not declare, or
    declare in an extension of an Objective-C class, gets neither. mklayer reads off an app's
    imports which types it returns through x8 (mklayer_stubs.c's read_accessors), so the SDK's
    gap is given the imports of an app that uses every type. A frozen type holding a resilient
    one is reached through its accessor as well, and returned through x8; it is given its N
    here, so what it would get is not counted."""
    import frozenlayout
    accessors = set()
    for path in glob.glob(os.path.join(sdk_dir, "tbd", "**", "*.tbd.json"), recursive=True):
        with open(path) as f:
            tbd = json.load(f)
        for lib in [tbd.get("main_library", {})] + tbd.get("libraries", []):
            for section in lib.get("exported_symbols", []):
                for kind in ("text", "data"):
                    accessors.update(s for s in section.get(kind, {}).get("global", ())
                                     if s.startswith("_$s") and s.endswith(("VMa", "OMa")))
    texts = demangle(sorted(accessors))
    reg = frozenlayout.Registry(sdk_path)
    frozen = {}
    for d in reg.decls:
        if d["kind"] not in ("struct", "enum"):
            continue
        module, names = reg.path_of(d)
        if names and names[0].startswith("<extension of"):
            continue
        moved = next((m.group(1) for a in d["attrs"] for m in [ORIGINALLY.match(a)] if m), None)
        key = ".".join([moved or module, *names])
        frozen.setdefault(key, any(a.startswith(("@frozen", "@_fixed_layout"))
                                   for a in d["attrs"]))
    out = set()
    prefix = "type metadata accessor for "
    for sym, text in texts.items():
        if not text.startswith(prefix):
            continue
        t = re.sub(r"^\(extension in [^)]*\):", "", text[len(prefix):])
        if t in frozen:
            out.add(sym[:-2] + "N" if frozen[t] else sym)
    return out


def write_inputs(args, out):
    with open(args.worklist) as f:
        worklist = json.load(f)
    meta, have = os_exports(args.baseline)
    exported = sdk_symbols(worklist, False)
    mangled = sdk_symbols(worklist, True)
    named = mangled if args.with_mangled else exported
    gap = sorted(s for s in named if s not in have)
    mangled_only = sum(1 for s in mangled if s not in exported and s not in have)
    by_lib = collections.defaultdict(list)
    for s in gap:
        lib = named[s].get("library")
        if lib:
            by_lib[lib].append(s)
    libs = sdk_libraries(os.path.dirname(args.worklist), worklist)
    # A struct's or an enum's metadata symbols as an app imports them, not as the SDK exports them.
    metadata = metadata_imports(os.path.dirname(args.worklist), worklist["sdk"]["path"])
    imports = {s for s in exported if not s.endswith(METADATA)} | metadata

    def lines(path, names):
        with open(os.path.join(out, path), "w") as f:
            f.write("".join(n + "\n" for n in names))

    lines("gap.txt", gap)
    lines("libs.txt", libs)
    lines("imports.txt", sorted(imports))
    with open(os.path.join(out, "gap.json"), "w") as f:
        json.dump({"info": {"sdk": worklist["sdk"]["name"], "os": meta},
                   "missing": {lib: {"strong": syms, "weak": []}
                               for lib, syms in sorted(by_lib.items())},
                   "missing_dylibs": {}}, f, indent=1)
    inputs = {"sdk": worklist["sdk"], "os": meta, "worklist": args.worklist,
              "baseline": args.baseline, "with_mangled": args.with_mangled,
              "gap": len(gap), "gap_libraries": len(by_lib), "libraries": len(libs),
              "imports": len(imports), "mangled_only": mangled_only}
    with open(os.path.join(out, "inputs.json"), "w") as f:
        json.dump(inputs, f, indent=1)
    print(f"gap: {len(gap)} symbols in {len(by_lib)} libraries; --libs {len(libs)}, "
          f"--imports {len(imports)}")
    return inputs


# ---- on the phone ----

def build(out):
    """mklayer and osliftfamily as the package builds them, and tools/demangleprobe.c, each named
    for its contents: the kernel keeps a file's signature with its vnode, so a binary rewritten
    under a name run before is killed at exec."""
    clang = ["xcrun", "--sdk", "iphoneos", "clang", "-arch", "arm64",
             "-miphoneos-version-min=15.0", "-O2", "-I", ONDEV]
    built = {}
    for tool, sources in (
            ("mklayer", sorted(glob.glob(os.path.join(ONDEV, "mklayer*.c"))) +
             [os.path.join(ONDEV, n) for n in ("codesign.c", "abirewrite.c", "exporttrie.c")]),
            ("osliftfamily", [os.path.join(ONDEV, n) for n in ("osliftfamily.c", "exporttrie.c")]),
            ("demangleprobe", [os.path.join(ROOT, "tools", "demangleprobe.c")])):
        tmp = os.path.join(out, f"{tool}.build")
        # mklayer reads sdk-conformances.txt.gz with zlib, as the package links it.
        sh(clang + sources + (["-lz"] if tool == "mklayer" else []) + ["-o", tmp])
        with open(tmp, "rb") as f:
            digest = hashlib.sha256(f.read()).hexdigest()[:12]
        path = os.path.join(out, f"sb-{tool}-{digest}")
        os.replace(tmp, path)
        built[tool] = path
    return built


# The tables beside the pack mklayer reads, which --tables can take from a pack built here rather
# than from the installed package.
TABLES = ("reexports.txt", "renames.txt", "opaque-self.txt", "opaque-protocols.txt",
          "generic-requirements.txt", "frozen-layouts.txt", "frozen-types.txt", "enum-tags.txt",
          "pack-overrides.txt",
          "rename-families.txt", "equivalents.txt", "c-variables.txt",
          "sdk-conformances.txt.gz")


def run_on_phone(out, tag, built, keep, pack, tables=None):
    ssh(f"mkdir -p {DEV}")
    remote = {name: f"{DEV}/sb-{tag}-{name}" for name in
              ("gap.json", "libs.txt", "imports.txt", "family-aliases.txt", "layer.dylib",
               "layer.cdhash", "coverage.json", "liboslift.dylib")}
    for name in ("gap.json", "libs.txt", "imports.txt"):
        put(os.path.join(out, name), remote[name])
    # Each table the --tables directory has goes beside the run's other inputs; the rest are the
    # installed package's.
    table = {name: f"{LIB}/{name}" for name in TABLES}
    for name in TABLES:
        if tables and os.path.exists(os.path.join(tables, name)):
            table[name] = remote[name] = f"{DEV}/sb-{tag}-{name}"
            put(os.path.join(tables, name), table[name])
            print(f"  {name} from {tables}")
    # A pack of this tree is signed where it lies and trusted, as runprobe.sh does a probe.
    provided_by = f"{LIB}/liboslift.dylib"
    if pack:
        provided_by = remote["liboslift.dylib"]
        put(pack, provided_by)
        ssh(f"echo '{PASS}' | sudo -S -p '' sh -c 'ldid -S {provided_by} && for h in "
            f"$(ldid -h {provided_by} | sed -n \"s/^CDHash=//p\"); do jbctl trustcache add $h "
            f">/dev/null 2>&1; done' 2>&1")

    status, text = runprobe(built["osliftfamily"],
                            [remote["family-aliases.txt"], "--families",
                             table["rename-families.txt"], "--gap", remote["gap.json"]], ENV)
    with open(os.path.join(out, "osliftfamily.log"), "w") as f:
        f.write(text)
    family = []
    if status == 0:
        get(remote["family-aliases.txt"], os.path.join(out, "family-aliases.txt"))
        family = ["--family-alias", remote["family-aliases.txt"]]
    else:
        print(f"osliftfamily failed ({status}), so no family aliases; osliftfamily.log says why")

    argv = [remote["layer.dylib"], "--zero", "--derive-standins", "--protocols", "--objc-classes",
            "--alias", table["reexports.txt"], "--alias", table["renames.txt"],
            "--opaque-self", table["opaque-self.txt"],
            "--opaque-protocols", table["opaque-protocols.txt"],
            "--requirements", table["generic-requirements.txt"],
            "--frozen-layouts", table["frozen-layouts.txt"],
            "--frozen-types", table["frozen-types.txt"],
            "--enum-tags", table["enum-tags.txt"],
            "--imports", remote["imports.txt"], "--overrides", table["pack-overrides.txt"],
            "--families", table["rename-families.txt"], "--equivalents", table["equivalents.txt"],
            "--c-variables", table["c-variables.txt"],
            "--sdk-conformances", table["sdk-conformances.txt.gz"],
            "--libs", remote["libs.txt"], "--provided-by", provided_by,
            "--cdhash", remote["layer.cdhash"], "--report", remote["coverage.json"], *family]
    t0 = time.monotonic()
    status, text = runprobe(built["mklayer"], argv, ENV, os.path.join(out, "gap.txt"))
    wall = time.monotonic() - t0
    with open(os.path.join(out, "mklayer.log"), "w") as f:
        f.write(text)
    if status:
        sys.exit(f"mklayer failed ({status}); {os.path.join(out, 'mklayer.log')} says why")
    coverage = os.path.join(out, "coverage.json")
    get(remote["coverage.json"], coverage)
    print(f"mklayer on the phone: {wall:.1f} s with the copy and signing")
    phone_demangle(out, built["demangleprobe"], coverage)
    if not keep:
        ssh("rm -f " + " ".join(remote.values()) + " " +
            " ".join(f"{DEV}/{os.path.basename(p)}" for p in built.values()))
    return coverage


def phone_demangle(out, probe, coverage):
    """The symbols whose hazard is about a result, as the phone's demangler prints them -- what
    mklayer read their result from -- into <out>/phone-demangled.json; "" where it cannot."""
    with open(coverage) as f:
        symbols = json.load(f)["symbols"]
    names = sorted(n for n, r in symbols.items() if r.get("hazard") in RESULT_HAZARDS)
    listed = os.path.join(out, "result-hazards.txt")
    with open(listed, "w") as f:
        f.write("".join(n + "\n" for n in names))
    e = dict(os.environ, OSLIFT_PROBE_DIR=DEV, OSLIFT_PROBE_ENV="")
    with open(listed) as f:
        p = subprocess.run([RUNPROBE, probe], env=e, stdin=f, capture_output=True, text=True)
    texts = p.stdout.split("\n")[:len(names)]
    if p.returncode or len(texts) != len(names):
        print(f"demangleprobe failed ({p.returncode}), so the result types are the Mac's:\n"
              f"{p.stderr}")
        return
    with open(os.path.join(out, "phone-demangled.json"), "w") as f:
        json.dump(dict(zip(names, texts)), f, indent=0)


# ---- what the names say ----

def demangle(names):
    """Each name as the Mac's demangler prints it, the name itself where it is not Swift."""
    p = subprocess.run(["xcrun", "swift-demangle", "--compact"], input="\n".join(names) + "\n",
                       capture_output=True, text=True, check=True)
    texts = p.stdout.split("\n")[:len(names)]
    if len(texts) != len(names):
        sys.exit("swift-demangle gave back a different number of lines")
    return dict(zip(names, texts))


# The suffixes mklayer_stubs.c's stub_classify reads a record off, longest first.
RECORD_SUFFIXES = ("QOMQ", "vpMV", "Tq", "Tl", "Tn", "MV", "MQ", "WC", "Mn", "Mp", "Mc", "MD",
                   "ML", "WP", "Wa", "Tb", "TL", "Ma", "N")
CODE_SUFFIXES = ("Ts5", "Tj", "fC", "fD", "FZ", "vg", "vs", "ig", "F", "Z")


def result_of(text):
    """The result type in a demangled function or getter: mklayer_stubs.c's result_of."""
    g = text.find(".getter : ")
    if g >= 0:
        return text[g + 10:]
    depth, last = 0, None
    for i, c in enumerate(text):
        if c in "([<":
            depth += 1
        elif c in ")]" or (c == ">" and (i == 0 or text[i - 1] != "-")):
            depth -= 1
        elif depth == 0 and text.startswith(" -> ", i):
            last = i + 4
    return text[last:] if last is not None else None


def is_async(text):
    """Whether the function itself is async: the effects before its own result arrow say so."""
    depth = 0
    for i, c in enumerate(text):
        if c in "([<":
            depth += 1
        elif c in ")]" or (c == ">" and (i == 0 or text[i - 1] != "-")):
            depth -= 1
        elif depth == 0 and text.startswith(" -> ", i):
            effects = text[:i]
            return bool(re.search(r"\) async( throws(\(.*\))?)?$", effects))
    return False


def shape(name, text):
    if not name.startswith(("_$s", "_$S")):
        return "C/ObjC"
    if name.endswith("Tu"):
        return "async"
    if name.endswith(RECORD_SUFFIXES) or not name.endswith(CODE_SUFFIXES):
        return "type/conformance record"
    if is_async(text):
        return "async"
    result = result_of(text) or ""
    if result.startswith("some"):
        return "modifier (some result)"
    if ".init(" in text or text.startswith("init("):
        return "initializer"
    if ".getter : " in text:
        return "static getter" if text.startswith("static ") else "property getter"
    if re.search(r"\.(setter|modify|read|unsafeMutableAddressor|unsafeAddressor) : ", text):
        return "other accessor"
    return "function"


SHAPES = ("property getter", "static getter", "initializer", "function", "other accessor",
          "modifier (some result)", "async", "type/conformance record", "C/ObjC")


def result_label(text):
    """The result type mklayer reads off a demangled text, or why there is none to read: a setter,
    say, whose text has no arrow."""
    text = text.removeprefix("async function pointer to ")
    result = result_of(text)
    if result is not None:
        return result
    accessor = re.search(r"\.(setter|modify|read|unsafeMutableAddressor|unsafeAddressor|didset|"
                         r"willset) : ", text)
    if accessor:
        return f"(none: a {accessor.group(1)})"
    if re.search(r"deinit$", text):
        return "(none: a deinit)"
    if " -> " in text:
        return "(none: an arrow inside brackets that do not balance, as in an operator's name)"
    if " : " in text:
        return "(none: a variable)"
    return "(none)"


# ---- the summary ----

def kind_of(outcome):
    if outcome in ANSWERS:
        return "answer"
    return "typed default" if outcome.startswith("default:") else "fallback"


def table(rows, header, widths):
    fmt = "  " + "  ".join(f"{{:{'<' if i == 0 else '>'}{w}}}" for i, w in enumerate(widths))
    lines = [fmt.format(*header)]
    lines += [fmt.format(*row) for row in rows]
    return lines


def pct(n, d):
    return f"{100 * n / d:.1f}%" if d else "-"


def summarize(coverage_path, inputs, worklist_path, log_path, with_mangled, phone, source):
    """The summary's text; `source` says which mklayer wrote the report."""
    with open(coverage_path) as f:
        report = json.load(f)
    symbols = report["symbols"]
    with open(worklist_path) as f:
        named = sdk_symbols(json.load(f), with_mangled)
    texts = demangle(sorted(symbols))
    total = len(symbols)
    hazards = collections.Counter(r["hazard"] for r in symbols.values() if r.get("hazard"))
    outcomes = collections.Counter(r["outcome"] for r in symbols.values())

    timing = []
    if log_path and os.path.exists(log_path):
        with open(log_path) as f:
            for line in f:
                if line.lstrip().startswith("phase ") or "peak memory" in line:
                    timing.append("  " + line.strip())

    out = [f"The {inputs['sdk']['name']} SDK's gap on {inputs['os'].get('os', '?')} "
           f"({inputs['os'].get('build', '?')}), as mklayer answers it on the phone",
           f"tools/scoreboard.py, {datetime.date.today().isoformat()}; " + source,
           f"worklist {os.path.relpath(inputs['worklist'], ROOT)} (SDK build "
           f"{inputs['sdk'].get('build', '?')}); baseline "
           f"{os.path.relpath(inputs['baseline'], ROOT)}",
           f"gap: {inputs['gap']:,} symbols the SDK exports and the OS lacks, from "
           f"{inputs['gap_libraries']} libraries"
           + (f" (with the entries' manglings: {inputs['mangled_only']:,} of them no export)"
              if inputs["with_mangled"] else
              f" (--with-mangled would add {inputs['mangled_only']:,} USR manglings that are no "
              f"export)"),
           f"--libs {inputs['libraries']} install names, --imports {inputs['imports']:,} exports",
           ""]
    if timing:
        out += ["== mklayer on the phone"] + timing + [""]

    out += [f"== outcomes: {total:,} symbols"]
    for kind in ("answer", "typed default", "fallback"):
        n = sum(c for o, c in outcomes.items() if kind_of(o) == kind)
        out.append(f"  {kind + 's':16} {n:>9,}  {pct(n, total):>6}")
        for o, c in sorted(((o, c) for o, c in outcomes.items() if kind_of(o) == kind),
                           key=lambda oc: -oc[1]):
            out.append(f"    {o:24} {c:>9,}  {pct(c, total):>6}")
    out += ["", f"== hazards: {sum(hazards.values()):,} symbols"]
    out += [f"  {h:28} {c:>9,}" for h, c in hazards.most_common()]

    per_shape = collections.defaultdict(collections.Counter)
    shape_outcomes = collections.defaultdict(collections.Counter)
    for name, r in symbols.items():
        s = shape(name, texts[name])
        per_shape[s][kind_of(r["outcome"])] += 1
        per_shape[s]["hazard"] += bool(r.get("hazard"))
        shape_outcomes[s][r["outcome"]] += 1
    out += ["", "== by shape: what each kind of symbol gets"]
    rows = []
    for s in SHAPES:
        c = per_shape.get(s)
        if not c:
            continue
        n = c["answer"] + c["typed default"] + c["fallback"]
        top = ", ".join(f"{o} {k:,}" for o, k in shape_outcomes[s].most_common(3))
        rows.append((s, f"{n:,}", pct(c["answer"], n), pct(c["typed default"], n),
                     pct(c["fallback"], n), f"{c['hazard']:,}", top))
    out += table(rows, ("shape", "symbols", "answer", "typed", "fallback", "hazards",
                        "most common outcomes"), (24, 9, 7, 7, 8, 8, 0))

    per_module = collections.defaultdict(collections.Counter)
    for name, r in symbols.items():
        e = named.get(name, {})
        m = e.get("module") or "?"
        per_module[m][kind_of(r["outcome"])] += 1
        per_module[m]["hazard"] += bool(r.get("hazard"))
        per_module[m][r["outcome"]] += 1
    out += ["", f"== by module: the 50 with the largest gap, of {len(per_module)}"]
    rows = []
    for m, c in sorted(per_module.items(),
                       key=lambda mc: -(mc[1]["answer"] + mc[1]["typed default"] +
                                        mc[1]["fallback"]))[:50]:
        n = c["answer"] + c["typed default"] + c["fallback"]
        fall = collections.Counter({o: k for o, k in c.items()
                                    if o not in ("answer", "typed default", "fallback", "hazard")
                                    and kind_of(o) == "fallback"})
        top = ", ".join(f"{o} {k:,}" for o, k in fall.most_common(2))
        rows.append((m, f"{n:,}", pct(c["answer"], n), pct(c["typed default"], n),
                     pct(c["fallback"], n), f"{c['hazard']:,}", top))
    out += table(rows, ("module", "symbols", "answer", "typed", "fallback", "hazards",
                        "most common fallbacks"), (32, 9, 7, 7, 8, 8, 0))

    where = "the phone's demangler, as mklayer read them" if phone else "the Mac's demangler"
    out += ["", f"== result types behind the hazards about a result ({where})"]
    unreadable = "(this OS's demangler cannot read it)"
    for hazard in RESULT_HAZARDS:
        types, mac = collections.Counter(), collections.Counter()
        for name, r in symbols.items():
            if r.get("hazard") != hazard:
                continue
            # An async function and its pointer record carry the same hazard; its type once.
            if name.endswith("Tu") and name[:-2] in symbols:
                continue
            text = phone.get(name, texts[name]) if phone else texts[name]
            if text == "":
                types[unreadable] += 1
                mac[result_label(texts[name])] += 1
            else:
                types[result_label(text)] += 1
        out += ["", f"  {hazard}: {sum(types.values()):,} symbols, {len(types):,} result types; "
                    f"the 40 most common"]
        out += [f"    {c:>7,}  {t}" for t, c in types.most_common(40)]
        if mac:
            out += [f"    of the {types[unreadable]:,} this OS cannot read, as the Mac reads them:"]
            out += [f"      {c:>7,}  {t}" for t, c in mac.most_common(15)]
    return "\n".join(out) + "\n"


def git_describe():
    head = sh(["git", "-C", ROOT, "rev-parse", "--short", "HEAD"]).strip()
    dirty = sh(["git", "-C", ROOT, "status", "--porcelain", "--", "shim/ondevice"]).strip()
    return head + (" with uncommitted changes to shim/ondevice" if dirty else "")


def main():
    global DEV
    ap = argparse.ArgumentParser()
    ap.add_argument("--sdk", default="27.0")
    ap.add_argument("--os", default="17.0")
    ap.add_argument("--worklist", help="default build/sdk/<sdk>/worklist.json")
    ap.add_argument("--baseline", help="default baseline/ios-<os>-full.json.gz")
    ap.add_argument("--with-mangled", action="store_true",
                    help="add each worklist entry's USR mangling, symbol or not")
    ap.add_argument("--out", help="default build/scoreboard/<sdk>-on-<os>")
    ap.add_argument("--reports", default=os.path.join(ROOT, "reports"))
    ap.add_argument("--keep", action="store_true", help="leave the files on the device")
    ap.add_argument("--dev", default=DEV,
                    help="the device directory its files go in: one of its own for a run that "
                         "shares the device with another (default %(default)s)")
    ap.add_argument("--inputs-only", action="store_true", help="write the inputs and stop")
    ap.add_argument("--summarize", metavar="COVERAGE",
                    help="summarise a coverage.json pulled back before; no device needed")
    ap.add_argument("--log", help="with --summarize, mklayer's log, for its timings")
    ap.add_argument("--phone-demangled", metavar="JSON",
                    help="with --summarize, the phone's demangled texts a run wrote")
    ap.add_argument("--source", help="with --summarize, which mklayer wrote the report")
    ap.add_argument("--pack", help="a pack built on the Mac to use in place of the installed one")
    ap.add_argument("--tables", metavar="DIR",
                    help="take each of the pack's tables DIR has (a pack built here, as "
                         "build/oslift) rather than the installed package's")
    args = ap.parse_args()
    DEV = args.dev.rstrip("/")
    args.worklist = os.path.abspath(args.worklist or
                                    os.path.join(ROOT, "build", "sdk", args.sdk, "worklist.json"))
    args.baseline = os.path.abspath(args.baseline or
                                    os.path.join(ROOT, "baseline", f"ios-{args.os}-full.json.gz"))
    tag = f"sdk-{args.sdk}-on-{args.os}" + ("-mangled" if args.with_mangled else "")
    out = os.path.abspath(args.out or os.path.join(ROOT, "build", "scoreboard", tag))
    os.makedirs(out, exist_ok=True)

    inputs = write_inputs(args, out)
    if args.inputs_only:
        return 0
    phone = None
    if args.summarize:
        coverage, log = os.path.abspath(args.summarize), args.log
        source = (args.source or
                  f"summarised from {coverage}, which an earlier run of mklayer wrote")
        if args.phone_demangled:
            with open(args.phone_demangled) as f:
                phone = json.load(f)
    else:
        version = re.search(r"ProductVersion:\s*(\S+)", ssh("sw_vers"))
        device_os = version.group(1) if version else "?"
        if device_os != args.os:
            sys.exit(f"the device runs {device_os}, not {args.os}")
        tables = os.path.abspath(args.tables) if args.tables else None
        source = f"mklayer of tree {git_describe()}, run on the phone"
        coverage = run_on_phone(out, tag, build(out), args.keep, args.pack, tables)
        if args.pack:
            source += f", against the pack {os.path.relpath(os.path.abspath(args.pack), ROOT)}"
        if tables:
            source += f", with each table {os.path.relpath(tables, ROOT)} has"
        log = os.path.join(out, "mklayer.log")
        if os.path.exists(os.path.join(out, "phone-demangled.json")):
            with open(os.path.join(out, "phone-demangled.json")) as f:
                phone = json.load(f)

    text = summarize(coverage, inputs, args.worklist, log, args.with_mangled, phone, source)
    os.makedirs(args.reports, exist_ok=True)
    summary = os.path.join(args.reports, f"{tag}.summary.txt")
    with open(summary, "w") as f:
        f.write(text)
    packed = os.path.join(args.reports, f"{tag}.coverage.json.gz")
    with open(coverage, "rb") as src, gzip.GzipFile(packed, "wb", mtime=0) as dst:
        dst.write(src.read())
    print(f"{summary}\n{packed}: {os.path.getsize(packed):,} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())

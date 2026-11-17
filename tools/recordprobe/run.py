#!/usr/bin/env python3
"""Checks the records the layer writes -- stand-ins, their conformances, class metadata -- on the
phone, for a probe of its own and for each lifted app.

    tools/recordprobe/run.py [--out DIR] [--keep] [--no-probe] [--table NAME=LOCAL ...]
                             [--pack DYLIB] [--dev DEVICE-DIR] [bundle ...]

The probe: tools/recordprobe/recordprobe.swift, built against the installed Xcode's iPhoneOS SDK
at a 17.0 deployment target, uses a frozen enum and a class the SDK adds through generic code, the
way an app does. On the device its gap is computed with this tree's osliftgap, a layer written for
it with this tree's mklayer and liftd's tables, and it runs with the layer and the installed pack
inserted; each line it prints is held to what the records should make of it. It is linked
-flat_namespace so the inserted images answer its imports, as liftd's dyld hook has them answer an
app's; osliftgap reads the two-level build of the same objects (tools/fwdprobe/run.py says why).

The apps (default: each bundle with an accepted report in reports/): this tree's mklayer runs on
the inputs liftd keeps for the layer the app's next launch loads -- <cache>/<bundle>/<key>/gap.txt,
libs.txt, imports.txt, family-aliases.txt -- with liftd's arguments (dyldhook/oslift_build.c) and
the installed tables under /var/jb/usr/lib/oslift, into /var/jb/var/mobile/fwd/records. Nothing
liftd owns is written. Then:

  - tools/coverage.py diff of the new coverage.json against the accepted reports/<bundle>-17.0
  - trylayer on the same layer written without --zero, handed the symbols that became records:
    a conformance must give a witness table swift_getWitnessTable returns, whose requirements
    behave, and a class accessor metadata the runtime takes (shim/ondevice/trylayer.c). The stubs
    are left out: they are the typed returns' to check, and trylayer stops on an app's today. The
    SDK's conformances the layer wrote that the app does not import (the report's
    "sdk-conformances") are handed to it too.

--table NAME=LOCAL puts a local file in place of one of the installed tables for this run -- a
generic-requirements.txt written by this tree's tools/mkshim.py, say -- uploaded beside the layers.
--pack is a pack built on the Mac (build/oslift/liboslift.dylib) to write the layers against and to
insert into the probe in place of the installed one -- its shim is what reports a failed lookup --
signed and trusted beside the rest; it loads the installed pack's libraries. The probe directory is
removed at the end unless --keep.
"""
import argparse
import glob
import json
import os
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
RUNPROBE = os.path.join(ROOT, "tools", "runprobe.sh")
COVERAGE = os.path.join(ROOT, "tools", "coverage.py")
DEV = "/var/jb/var/mobile/fwd/records"
CACHE = "/var/jb/var/cache/oslift"
LIB = "/var/jb/usr/lib/oslift"
PACK = f"{LIB}/liboslift.dylib"
# What liftd gives mklayer and envhook gives the app, so the pack's own dependencies load.
PACK_PATHS = (f"DYLD_LIBRARY_PATH={LIB}/lib:{CACHE}/standins "
              f"DYLD_FRAMEWORK_PATH={LIB}/Frameworks:{CACHE}/standins/Frameworks")
# The outcomes trylayer is handed: what the records units write.
RECORDS = {"standin", "protocol", "conformance", "equivalent"}
TABLES = {"reexports": "reexports.txt", "renames": "renames.txt", "opaque-self": "opaque-self.txt",
          "opaque-protocols": "opaque-protocols.txt",
          "requirements": "generic-requirements.txt", "frozen-layouts": "frozen-layouts.txt",
          "overrides": "pack-overrides.txt", "families": "rename-families.txt",
          "equivalents": "equivalents.txt", "c-variables": "c-variables.txt",
          "sdk-conformances": "sdk-conformances.txt.gz"}

# Each check the probe makes and the line the records should give it. WritingDirection's are its
# bytes: equal to itself, two distinct values in a Set, one hash for one value, no cases to list,
# encoded as nothing -- an empty object in JSONEncoder's array -- and decoded as zeros, its first
# case. MetricManager's metadata is a class with a name -- a stand-in's, its dotted name in the
# layer's own module -- an Optional's argument, which no object is, and one identity.
#
# An option set's algebra is OptionSet's own on its raw value: from 5, union with 3 is 7,
# intersection 1, symmetric difference 6; 8 is inserted, new, and then contained; removing 1 hands
# back 1 and leaves 12; [1, 2] is 3; T() is empty. HorizontalDirection.Set is its Int8 raw value,
# so it gives exactly that. IntentModes has no storage: its one value is the empty set, raw value
# 0, which contains every member and to which nothing is added. JointName's raw value is the
# empty String and no String makes one (the 40-character one handed over is released, not
# leaked or freed twice); UIShadowProperties' mirror is of UIShadowProperties, with no children
# and no display style. DiscreteOnly forms over Date.AnchoredRelativeFormatStyle by the conformance
# to DiscreteFormatStyle the layer writes from the SDK's table -- by a Mirror, and by its mangled
# name, of no storage -- the stand-in casts to the protocol, and formats through the cast's table
# as "" behind DiscreteOnly's own words.
EXPECT = {
    "equatable": "true false true",
    "hashable": "2 true true",
    "caseiterable": "0",
    "codable": "[{}] 2 true",
    "class": "osliftlayer.MetricKit.MetricManager Optional<MetricKit.MetricManager> false 0 true",
    "optionset": "7 1 6 true true 1 12 3 true",
    "optionset-empty": "0 0 0 false true nil 0 0 true",
    "rawvalue": "\"\" true 0 40",
    "mirror": "UIKit.UIShadowProperties 0 true true",
    "formatstyle": "LaterOnly<Foundation.Date.AnchoredRelativeFormatStyle> \"\" \"later: \" \"\"",
    "iterator": "true 0 0 true",
    "key": "0 true 0 Set<WidgetKit.ActivityFamily>",
    "discrete": "DiscreteOnly<Foundation.Date.AnchoredRelativeFormatStyle> 0 true \"discrete: \"",
    "written": "true Vision.RecognizeTextRequest Vision.RecognizeTextRequest "
               "Array<Vision.RecognizeTextRequest> "
               "\"\" true",
    "collection": "0 0 0 0 SwiftUI.SectionConfiguration Range<Int> 0 0 true",
    "async": "nil nil 0",
    "unbound": "true true 2 40",
}

HOST = os.environ.get("OSLIFT_HOST", "127.0.0.1")
PORT = os.environ.get("OSLIFT_PORT", "2222")
USER = os.environ.get("OSLIFT_USER", "mobile")
PASS = os.environ.get("OSLIFT_PASS", "alpine")
SSH_OPTS = ["-o", "StrictHostKeyChecking=no", "-o", "UserKnownHostsFile=/dev/null",
            "-o", "LogLevel=ERROR"]

INFO_PLIST = """<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>CFBundleExecutable</key><string>recordprobe</string>
	<key>CFBundleIdentifier</key><string>com.oslift.recordprobe</string>
	<key>MinimumOSVersion</key><string>17.0</string>
</dict>
</plist>
"""


def sh(cmd, **kw):
    p = subprocess.run(cmd, capture_output=True, text=True, **kw)
    if p.returncode != 0:
        sys.exit(f"failed ({p.returncode}): {' '.join(cmd)}\n{p.stdout}{p.stderr}")
    return p.stdout


def ssh(cmd):
    return sh(["sshpass", "-p", PASS, "ssh", "-p", PORT, *SSH_OPTS, f"{USER}@{HOST}", cmd],
              stdin=subprocess.DEVNULL)


def sudo(cmd):
    return ssh(f"echo '{PASS}' | sudo -S -p '' sh -c '{cmd}' 2>&1")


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


def build(out, probe):
    sdk = sh(["xcrun", "--sdk", "iphoneos", "--show-sdk-path"]).strip()
    clang = ["xcrun", "--sdk", "iphoneos", "clang"]
    ondev = os.path.join(ROOT, "shim", "ondevice")
    o = lambda name: os.path.join(out, name)
    # Built as the package builds them: mklayer arm64 alone, since it dlopens the pack, and
    # osliftgap fat, running its arm64e slice.
    sh(clang + ["-arch", "arm64", "-miphoneos-version-min=15.0", "-O2", "-Wall", "-Wextra",
                "-I", ondev, *sorted(glob.glob(os.path.join(ondev, "mklayer*.c"))),
                os.path.join(ondev, "codesign.c"), os.path.join(ondev, "abirewrite.c"),
                os.path.join(ondev, "exporttrie.c"), "-lz", "-o", o("rec-mklayer")])
    # trylayer with the binder, the helpers and the frozen layouts the pack ships, so a frozen
    # stand-in has the size it has in an app and a built result's stub has its helper.
    sh(clang + ["-arch", "arm64", "-miphoneos-version-min=15.0", "-O1", "-I",
                os.path.join(ROOT, "shim"), os.path.join(ondev, "trylayer.c"),
                os.path.join(ROOT, "shim", "layer_binds.c"),
                os.path.join(ROOT, "shim", "layer_helpers.c"),
                os.path.join(ROOT, "shim", "frozen_witnesses.c"),
                f"-L{sdk}/usr/lib/swift", "-lswiftCore", "-o", o("rec-trylayer")])
    if not probe:
        return
    sh(clang + ["-arch", "arm64", "-arch", "arm64e", "-miphoneos-version-min=15.0", "-O2",
                "-I", os.path.join(ROOT, "dyldhook"), os.path.join(ondev, "osliftgap.c"),
                os.path.join(ROOT, "dyldhook", "oslift_needslift.c"),
                "-framework", "CoreFoundation", "-o", o("rec-osliftgap")])
    swift = ["xcrun", "--sdk", "iphoneos", "swiftc", "-sdk", sdk, "-target", "arm64-apple-ios17.0",
             "-swift-version", "5", "-Onone", "-parse-as-library", "-module-name", "recordprobe",
             "-Xfrontend", "-disable-availability-checking"]
    src = os.path.join(ROOT, "tools", "recordprobe", "recordprobe.swift")
    sh(swift + ["-c", src, "-o", o("recordprobe.o")])
    sh(swift + [o("recordprobe.o"), "-o", o("recordprobe"), "-Xlinker", "-flat_namespace"])
    sh(swift + [o("recordprobe.o"), "-o", o("recordprobe-twolevel")])
    with open(o("Info.plist"), "w") as f:
        f.write(INFO_PLIST)


def layer_args(name, tables, zero):
    return [f"{DEV}/{name}.dylib", *(["--zero"] if zero else []), "--derive-standins",
            "--protocols", "--objc-classes",
            "--alias", tables["reexports"], "--alias", tables["renames"],
            "--opaque-self", tables["opaque-self"],
            "--opaque-protocols", tables["opaque-protocols"],
            "--requirements", tables["requirements"], "--frozen-layouts", tables["frozen-layouts"],
            "--overrides", tables["overrides"],
            "--families", tables["families"], "--equivalents", tables["equivalents"],
            "--c-variables", tables["c-variables"],
            "--sdk-conformances", tables["sdk-conformances"],
            "--provided-by", PACK, "--cdhash", f"{DEV}/{name}.cdhash",
            "--report", f"{DEV}/{name}.json"]


def mklayer(out, name, args, gap):
    status, text = runprobe(os.path.join(out, "rec-mklayer"), args, PACK_PATHS, gap)
    with open(os.path.join(out, f"mklayer-{name}.log"), "w") as f:
        f.write(text)
    if status:
        sys.exit(f"mklayer {name} failed ({status}):\n{text[-4000:]}")
    local = os.path.join(out, f"{name}.json")
    get(f"{DEV}/{name}.json", local)
    return local


def sdk_conformances(report):
    """The SDK's conformances the layer wrote that the app does not import."""
    return json.load(open(report)).get("sdk-conformances", {})


def trylayer(out, name, report, gap):
    """trylayer on a layer, handed the symbols of its gap that became records and the SDK's
    conformances it wrote besides."""
    symbols = json.load(open(report))["symbols"]
    added = sdk_conformances(report)
    records = os.path.join(out, f"{name}.records.txt")
    with open(records, "w") as f:
        f.write("".join(s + "\n" for s in sorted(symbols) if symbols[s]["outcome"] in RECORDS))
        f.write("".join(s + "\n" for s in sorted(added)))
    status, text = runprobe(os.path.join(out, "rec-trylayer"),
                            [f"{DEV}/{name}.dylib", f"{DEV}/{name}.json"], PACK_PATHS, records)
    tail = [l for l in text.splitlines() if l and not l.startswith("[oslift]")]
    print(f"   trylayer (exit {status})\n      " + "\n      ".join(tail[-24:]))
    return status


def probe(out, tables):
    """The probe's own layer, its records checked and the probe run on it; failures."""
    ssh(f"mkdir -p {DEV}/recordprobe.app")
    put(os.path.join(out, "Info.plist"), f"{DEV}/recordprobe.app/Info.plist")
    put(os.path.join(out, "recordprobe-twolevel"), f"{DEV}/recordprobe.app/recordprobe")
    status, text = runprobe(os.path.join(out, "rec-osliftgap"),
                            [f"{DEV}/recordprobe.app", "--gap", f"{DEV}/probe-gap.txt",
                             "--libs", f"{DEV}/probe-libs.txt"])
    if status:
        sys.exit(f"osliftgap failed ({status}):\n{text}")
    gap = os.path.join(out, "probe-gap.txt")
    get(f"{DEV}/probe-gap.txt", gap)
    print(f"\n== the probe: {sum(1 for l in open(gap) if l.strip())} gap symbols")
    args = layer_args("probe", tables, zero=True) + ["--libs", f"{DEV}/probe-libs.txt"]
    report = mklayer(out, "probe", args, gap)
    symbols = json.load(open(report))["symbols"]
    for name in sorted(symbols):
        r = symbols[name]
        if r["outcome"] in ("conformance", "standin") or r.get("hazard"):
            print(f"   {r['outcome']:12} {r.get('hazard', ''):18} {name}")
    for name in sorted(sdk_conformances(report)):
        print(f"   {'conformance':12} {'not imported':18} {name}")
    sudo(f"jbctl trustcache add $(cat {DEV}/probe.cdhash)")
    unzeroed = mklayer(out, "probe-unzeroed",
                       layer_args("probe-unzeroed", tables, zero=False) +
                       ["--libs", f"{DEV}/probe-libs.txt"], gap)
    bad = trylayer(out, "probe-unzeroed", unzeroed, gap) != 0
    env = f"DYLD_INSERT_LIBRARIES={DEV}/probe.dylib:{PACK} {PACK_PATHS}"
    # One process per check, so a crash is that check's result and not the rest's.
    for check, want in EXPECT.items():
        status, text = runprobe(os.path.join(out, "recordprobe"), [check], env)
        got = next((l[len(check) + 2:] for l in text.splitlines() if l.startswith(check + ": ")),
                   None)
        ok = status == 0 and got == want
        bad += not ok
        shown = got if got is not None else f"exit {status}"
        print(f"   {check:13} {'ok' if ok else 'WRONG'}  {shown}" +
              ("" if ok else f"  (want {want})"))
    return bad


def layer_dir(bundle):
    """The key directory of the layer liftd's next launch of `bundle` loads."""
    link = ssh(f"readlink {CACHE}/{bundle}/liblayer.dylib || true").strip()
    return os.path.dirname(link) if link else None


def app(out, bundle, tables):
    """An app's layer written again, its coverage against the accepted one and its records
    checked; failures."""
    inputs = layer_dir(bundle)
    if not inputs:
        print(f"\n== {bundle}: no layer on the device")
        return 0
    gap = os.path.join(out, f"{bundle}.gap.txt")
    get(f"{inputs}/gap.txt", gap)
    has_families = ssh(f"test -f {inputs}/family-aliases.txt && echo yes || true").strip()
    extra = ["--imports", f"{inputs}/imports.txt", "--libs", f"{inputs}/libs.txt"]
    if has_families:
        extra += ["--family-alias", f"{inputs}/family-aliases.txt"]
    report = mklayer(out, bundle, layer_args(bundle, tables, zero=True) + extra, gap)
    print(f"\n== {bundle} ({inputs})")
    accepted = os.path.join(ROOT, "reports", f"{bundle}-17.0.coverage.json")
    p = subprocess.run([sys.executable, COVERAGE, "diff", accepted, report], capture_output=True,
                       text=True)
    print(p.stdout.rstrip())
    before = json.load(open(accepted))["summary"]["hazards"]
    after = json.load(open(report))["summary"]["hazards"]
    added = sdk_conformances(report)
    print(f"   hazards {before} -> {after}; {len(added)} SDK conformance(s) the app does not "
          f"import written")
    for name in sorted(added):
        print(f"      {name}")
    # The same layer unzeroed, as trylayer's code check expects, with the report it wrote.
    name = f"{bundle}-unzeroed"
    unzeroed = mklayer(out, name, layer_args(name, tables, zero=False) + extra, gap)
    return (p.returncode != 0) + (trylayer(out, name, unzeroed, gap) != 0)


def put_pack(local):
    """The pack at `local` beside the layers, signed there and trusted as runprobe.sh signs a
    probe, and its path on the device."""
    remote = f"{DEV}/liboslift.dylib"
    put(local, remote)
    sudo(f"ldid -S {remote} && for h in $(ldid -h {remote} | sed -n \"s/^CDHash=//p\"); do "
         f"jbctl trustcache add $h >/dev/null 2>&1; done")
    return remote


def main():
    global DEV, PACK
    ap = argparse.ArgumentParser()
    ap.add_argument("bundles", nargs="*")
    ap.add_argument("--out", help="where to build; default a new temporary directory")
    ap.add_argument("--keep", action="store_true", help="leave the device directory in place")
    ap.add_argument("--no-probe", action="store_true", help="the apps alone")
    ap.add_argument("--table", action="append", default=[], metavar="NAME=LOCAL",
                    help=f"a local table in place of an installed one: {', '.join(TABLES)}")
    ap.add_argument("--pack", help="a pack built on the Mac to use in place of the installed one")
    ap.add_argument("--dev", default=DEV,
                    help="the device directory, emptied first: one of its own for each run that "
                         "shares the device (default %(default)s)")
    args = ap.parse_args()
    DEV = args.dev.rstrip("/")
    out = args.out or tempfile.mkdtemp(prefix="recordprobe.")
    os.makedirs(out, exist_ok=True)
    accepted = glob.glob(os.path.join(ROOT, "reports", "*-17.0.coverage.json"))
    bundles = args.bundles or sorted(os.path.basename(p)[:-len("-17.0.coverage.json")]
                                     for p in accepted)

    build(out, not args.no_probe)
    # A fresh directory every run: the kernel keeps a file's code signature with its vnode, so a
    # layer rewritten in place under a name loaded before is killed at load (tools/fwdprobe).
    ssh(f"rm -rf {DEV} && mkdir -p {DEV}")
    tables = {k: f"{LIB}/{v}" for k, v in TABLES.items()}
    for spec in args.table:
        name, _, local = spec.partition("=")
        if name not in TABLES or not os.path.isfile(local):
            sys.exit(f"--table {spec}: a table is one of {', '.join(TABLES)}, and a local file")
        put(local, f"{DEV}/{TABLES[name]}")
        tables[name] = f"{DEV}/{TABLES[name]}"
        print(f"table {name}: {local}")
    if args.pack:
        PACK = put_pack(args.pack)
        print(f"pack: {args.pack} as {PACK}")

    bad = 0 if args.no_probe else probe(out, tables)
    for bundle in bundles:
        bad += app(out, bundle, tables)
    if not args.keep:
        ssh(f"rm -rf {DEV}")
    print(f"\nbuilt in {out}; {'everything checked out' if not bad else f'{bad} did not'}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

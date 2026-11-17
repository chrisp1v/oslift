#!/usr/bin/env python3
"""Checks the layer's typed defaults on the phone: what a stub gives back where nothing answers the
symbol, called as swiftc calls it and used as an app uses it.

    tools/retprobe/run.py [--out DIR] [--keep] [--apps] [--probe] [--dev DEVICE-DIR] [--pack DYLIB]
                          [--tables DIR] [bundle ...]

Builds this tree's mklayer and trylayer (and, for --probe, tools/retprobe/retprobe.swift against
the installed Xcode's iPhoneOS SDK at a 17.0 deployment target, and osliftgap). On the device,
in /var/jb/var/mobile/fwd or --dev, every file it writes is named rh-*, so another probe's files
there are left alone. --pack is a pack built on the Mac (build/oslift/liboslift.dylib) to check
this tree's layer against in place of the installed one, which a layer of this tree may need -- a
built result's stub calls the pack's oslift_default_value; it is put beside the rest as
rh-liboslift.dylib and loads the installed pack's libraries. --tables takes each of the tables
beside a pack (opaque-self.txt, ...) that directory has in place of the installed package's:

  --apps   for each app liftd has built a layer for (or the bundles named), this tree's mklayer
           is run on the inputs liftd kept in /var/jb/var/cache/oslift/<bundle>/<key>/ -- gap.txt
           on stdin, libs.txt, imports.txt, family-aliases.txt -- with liftd's own arguments
           (dyldhook/oslift_build.c) and tables, and its report compared with the one accepted in
           reports/ (tools/coverage.py diff). The same layer written without --zero is checked
           with trylayer, its report and the app's libraries: every code stub must name itself,
           and every typed one give what the report says (trylayer.c's typed_ok); every SDK
           conformance the layer wrote that the app does not import is checked with the gap.
  --probe  retprobe's gap is computed with osliftgap, its layer written with liftd's arguments,
           trylayer run on it, and each check of the probe run in a process of its own with
           DYLD_INSERT_LIBRARIES=<layer>:<pack>: each check prints what the stub gave back once the
           caller used it, which must be the line CHECKS expects. The same checks run against a
           layer the installed mklayer writes from the same gap, for what an app gets today.

With neither, both. Nothing is installed and nothing liftd keeps is written: the tools and layers
are signed ad hoc and their cdhashes added to the jailbreak's trustcache, and the rh-* files are
removed at the end unless --keep.
"""
import argparse
import glob
import json
import os
import shlex
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
RUNPROBE = os.path.join(ROOT, "tools", "runprobe.sh")
COVERAGE = os.path.join(ROOT, "tools", "coverage.py")
DEV = "/var/jb/var/mobile/fwd"
LIB = "/var/jb/usr/lib/oslift"
CACHE = "/var/jb/var/cache/oslift"
INSTALLED_PACK = f"{LIB}/liboslift.dylib"
# The pack this tree's layers are written and run against: the installed one, or --pack's copy.
PACK = INSTALLED_PACK
INSTALLED_MKLAYER = "/var/jb/usr/libexec/oslift/mklayer"
# What liftd gives mklayer and envhook gives the app, so the pack's own dependencies load.
PACK_PATHS = (f"DYLD_LIBRARY_PATH={LIB}/lib:{CACHE}/standins "
              f"DYLD_FRAMEWORK_PATH={LIB}/Frameworks:{CACHE}/standins/Frameworks")
APPS = ["com.goodnotesapp.x", "com.openai.chat", "com.thomasricouard.IceCubesApp",
        "com.google.Sheets", "com.anthropic.claude"]

HOST = os.environ.get("OSLIFT_HOST", "127.0.0.1")
PORT = os.environ.get("OSLIFT_PORT", "2222")
USER = os.environ.get("OSLIFT_USER", "mobile")
PASS = os.environ.get("OSLIFT_PASS", "alpine")
SSH_OPTS = ["-o", "StrictHostKeyChecking=no", "-o", "UserKnownHostsFile=/dev/null",
            "-o", "LogLevel=ERROR"]

# Each check of the probe, the line it must print, and what it calls: the shape of default it
# reaches, as mklayer_stubs.c names them.
CHECKS = {
    "setter": ("returned", "a setter: nothing to give back"),
    "optional-class": ("nil", "UIColor? -- one pointer, nil 0"),
    "no-storage": ("returned", "a stand-in: nothing to write"),
    "optional-standin": ("nil", "an Optional of a stand-in through x8: its tag byte, 1"),
    "frozen-scalars": ("0", "Span<UInt8>, frozen plain data in registers: zero"),
    # These four call functions that throw, which throw rather than give the typed value their
    # result would get: the error is what such a function answers with (mklayer_throw.c). The
    # typed tails they used to reach are trylayer's to hold to their registers, for every stub.
    "nil-pair": ("threw CancellationError()", "Int128? of a throwing function: the error"),
    "nil-words": ("nil", "Data?: words the stub names, x1 = 0xf000000000000000"),
    "key-default": ("42", "SessionPropertyValues' lookup by key: the key's own defaultValue"),
    "push-to-start-updates": ("PushTokenUpdates silent for 2 s",
                              "the pack's PushTokenUpdates: iterated twice, no token, no end"),
    "async-optional-standin": ("threw CancellationError()",
                               "async throwing, an Optional of a stand-in: the error, resumed"),
    "async-no-storage": ("threw CancellationError()", "async throwing, a stand-in: the error, resumed"),
    "built-nil": ("nil", "Date? through x8: nil by Date's own witnesses"),
    "built-nil-storekit": ("nil", "PurchaseIntent.offer, Product.SubscriptionOffer? through x8"),
    "built-date": ("0.0 true 1", "a Date through x8, zero: equal to, and hashed as, 17.0's"),
    "built-uuid": ("00000000-0000-0000-0000-000000000000 true 1", "a UUID through x8, zero"),
    "built-case": ("global true true 1", "CoordinateSpace through x8: its first case without a "
                   "payload"),
    "built-fields": ("true 1 described", "PurchaseOption.winBackOffer through x8, field by field"),
    # The stand-in's descriptor is named for the whole dotted type in the layer's own module, so its
    # unqualified name is MetricKit.MetricManager.
    "built-instance": ("MetricKit.MetricManager true 1", "a class stand-in's fresh instance in x0"),
    "simd": ("0.0 0.0 0.0 true", "SIMD3<Float>: v0 zero"),
    "c-optional-x8": ("nil", "CMTimeRange?: 48 zero bytes and a tag of 1 through x8"),
    "optional-registers": ("nil", "CGPoint?: x0 = x1 = 0, w2 = 1"),
    "laid-out-optional": ("nil", "Edge?, a frozen enum of 17.0's: w0 = its case count, by its "
                          "witnesses"),
    "laid-out-enum": ("automatic true", "Visibility, a frozen enum of 17.0's: its first case"),
    "c-enum": ("0 true", "MTLPixelFormat, an imported C enum the runtime finds: 0"),
    "proposed-size": ("0.0 0.0 true", "ProposedViewSize: x0-x3 zero, .zero"),
    "duration-nil": ("nil", "Duration?: x0 = x1 = 0, w2 = 1"),
    "c-reference-optional": ("nil nil", "CGColor?, (any MTLTexture)?: x0 = 0, by the witnesses "
                             "the runtime finds for the C types"),
    "init": ("true ok", "AttributedString through x8: 17.0's own AttributedString()"),
    "async-empty-data": ("threw CancellationError()", "async throwing, Data(): the error, resumed"),
    "async-built": ("nil", "async: Locale? built nil through x0, resumed"),
    "modify-bool": ("false toggled", "a modify coroutine yielding a Bool"),
    "modify-laid-out": ("automatic", "a modify coroutine yielding Visibility's first case"),
    "modify-string": ('"" released', "a modify coroutine yielding \"\", the caller's String "
                      "released"),
    "modify-array": ("[] released", "a modify coroutine yielding [], the caller's Array "
                     "released"),
    "receiver": ("$1,234.50", "FloatingPointFormatStyle.Currency.notation(_:), iOS 18's: the "
                 "style it was called on, copied by its own witness"),
    "receiver-accessor": ("example.com", "AttributeContainer.filter(inheritedByAddedText:), iOS "
                          "26's: the container whole, its metadata from its accessor"),
    "drop-float": ("ModifiedContent<Color, AccessibilityAttachmentModifier> "
                   "ModifiedContent<Color, AccessibilityAttachmentModifier>",
                   "accessibilityDragPoint/DropPoint(_:description:isEnabled:), iOS 18's: 17.0's "
                   "without isEnabled, a UnitPoint before it in v registers"),
    "async-suspend": ("suspended, still running", "EnvironmentResource.defaultObjectFillOnly(), "
                      "an async stub with no result: its task suspended, the process alive"),
    "own-name": ("own name 0 fired", "Date.SystemClockDidChangeMessage.name, iOS 26's: a "
                 "notification name of its own, which another notification does not fire"),
    "modify-heap": ("0.0 0.0 freed", "Skeleton.Joint.restPoseTransform's modify coroutine: a "
                    "Transform, 48 bytes, built zero in memory of the stub's own, freed each time"),
    "modify-built": ("nil released", "URLDocumentConfiguration.fileURL's modify coroutine: URL? "
                     "built nil from URL's metadata in the caller's buffer, each URL put there "
                     "released"),
    # A stand-in enum has no storage, so every value of it is tag 0: with the case symbols' tags
    # from enum-tags.txt that is its first declared case and no other, where every case was 0.
    # iOS 18's time text, which the pack answers: the anchored relative style, Duration's style
    # through its DiscreteFormatStyle conformance (a zero word before), and the Text a time data
    # source makes -- its value when it is made.
    "anchored-relative": ("5 minutes ago", "Date.AnchoredRelativeFormatStyle.format: the anchor "
                          "relative to the date"),
    "discrete-duration": ("1 minute, 5 seconds", "Duration.UnitsFormatStyle as a "
                          "DiscreteFormatStyle"),
    "time-text": ('verbatim("2 minutes")', "Text(.durationOffset(to:), format:): the time since "
                  "the date, now"),
    "enum-tag-default": ("unknown not minimal", "NWPath.linkQuality's stub: its first declared "
                         "case, and not .minimal"),
    # A static String requirement's witness gives its own label as an immortal literal, so two
    # keys are two names, where both were "" and one key.
    "key-names": ("named distinct literal", "AttributedStringKey.name of two stand-in keys, "
                  "through their conformances"),
}

INFO_PLIST = """<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>CFBundleExecutable</key><string>retprobe</string>
	<key>CFBundleIdentifier</key><string>com.oslift.retprobe</string>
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
    clang = ["xcrun", "--sdk", "iphoneos", "clang"]
    ondev = os.path.join(ROOT, "shim", "ondevice")
    o = lambda name: os.path.join(out, name)
    # Built as the shipped generators are: mklayer arm64 alone, since it dlopens the pack.
    sh(clang + ["-arch", "arm64", "-miphoneos-version-min=15.0", "-O2",
                "-I", ondev, *sorted(glob.glob(os.path.join(ondev, "mklayer*.c"))),
                os.path.join(ondev, "codesign.c"), os.path.join(ondev, "abirewrite.c"),
                os.path.join(ondev, "exporttrie.c"), "-lz", "-o", o("rh-mklayer")])
    # trylayer with the pack's binder and helpers, which a built result's stub calls, and the frozen
    # layouts, which lay a frozen stand-in out as the pack does.
    sdk = sh(["xcrun", "--sdk", "iphoneos", "--show-sdk-path"]).strip()
    sh(clang + ["-arch", "arm64", "-miphoneos-version-min=15.0", "-O1", "-I", os.path.join(ROOT, "shim"),
                os.path.join(ondev, "trylayer.c"), os.path.join(ROOT, "shim", "layer_binds.c"),
                os.path.join(ROOT, "shim", "layer_helpers.c"),
                os.path.join(ROOT, "shim", "frozen_witnesses.c"), f"-L{sdk}/usr/lib/swift",
                "-lswiftCore", "-o", o("rh-trylayer")])
    if not probe:
        return
    sh(clang + ["-arch", "arm64", "-arch", "arm64e", "-miphoneos-version-min=15.0", "-O2",
                "-I", os.path.join(ROOT, "dyldhook"), os.path.join(ondev, "osliftgap.c"),
                os.path.join(ROOT, "dyldhook", "oslift_needslift.c"),
                "-framework", "CoreFoundation", "-o", o("rh-osliftgap")])
    swift = ["xcrun", "--sdk", "iphoneos", "swiftc", "-sdk", sdk, "-target", "arm64-apple-ios17.0",
             "-swift-version", "5", "-O", "-parse-as-library", "-module-name", "retprobe",
             "-Xfrontend", "-disable-availability-checking"]
    sh(swift + ["-c", os.path.join(ROOT, "tools", "retprobe", "retprobe.swift"),
                "-o", o("retprobe.o")])
    # The flat one runs: liftd's hook makes an app's imports flat, so the inserted layer answers
    # first. osliftgap names a symbol's library by its two-level ordinal, so the gap comes from
    # the same object linked normally.
    # DeclaredAgeRange and FoundationModels are frameworks 17.0 does not have, so they are linked
    # weakly, as an app's absent library is answered by an empty stand-in.
    weak = ["-Xlinker", "-weak_framework", "-Xlinker", "DeclaredAgeRange",
            "-Xlinker", "-weak_framework", "-Xlinker", "FoundationModels"]
    sh(swift + [o("retprobe.o"), "-o", o("rh-retprobe"), *weak, "-Xlinker", "-flat_namespace"])
    sh(swift + [o("retprobe.o"), "-o", o("rh-retprobe-twolevel"), *weak])
    with open(o("Info.plist"), "w") as f:
        f.write(INFO_PLIST)


# The tables beside the pack mklayer reads, the installed package's unless --tables puts a pack
# built here's beside the run's files (put_tables).
TABLES = ("reexports.txt", "renames.txt", "opaque-self.txt", "opaque-protocols.txt",
          "generic-requirements.txt", "frozen-layouts.txt", "frozen-types.txt", "enum-tags.txt",
          "pack-overrides.txt",
          "rename-families.txt", "equivalents.txt", "c-variables.txt",
          "sdk-conformances.txt.gz")
TABLE = {name: f"{LIB}/{name}" for name in TABLES}


def put_tables(local):
    for name in TABLES:
        if os.path.exists(os.path.join(local, name)):
            TABLE[name] = f"{DEV}/rh-table-{name}"
            put(os.path.join(local, name), TABLE[name])
            print(f"{name} from {local}")


def layer_args(name, inputs, zero, pack=None, installed=False):
    """liftd's mklayer arguments (dyldhook/oslift_build.c), writing rh-<name> in DEV, with this
    run's tables or the installed package's."""
    t = {n: f"{LIB}/{n}" for n in TABLES} if installed else TABLE
    args = [f"{DEV}/rh-{name}.dylib"] + (["--zero"] if zero else []) + [
        "--derive-standins", "--protocols", "--objc-classes",
        "--alias", t["reexports.txt"], "--alias", t["renames.txt"],
        "--opaque-self", t["opaque-self.txt"],
        "--opaque-protocols", t["opaque-protocols.txt"],
        "--requirements", t["generic-requirements.txt"],
        "--frozen-layouts", t["frozen-layouts.txt"],
        "--frozen-types", t["frozen-types.txt"],
        "--enum-tags", t["enum-tags.txt"],
        "--imports", inputs["imports"], "--overrides", t["pack-overrides.txt"],
        "--families", t["rename-families.txt"], "--equivalents", t["equivalents.txt"],
        "--c-variables", t["c-variables.txt"],
        "--sdk-conformances", t["sdk-conformances.txt.gz"],
        "--libs", inputs["libs"], "--provided-by", pack or PACK,
        "--cdhash", f"{DEV}/rh-{name}.cdhash", "--report", f"{DEV}/rh-{name}.json"]
    if inputs.get("families"):
        args += ["--family-alias", inputs["families"]]
    return args


def mklayer(out, name, inputs, gap, zero):
    status, text = runprobe(os.path.join(out, "rh-mklayer"), layer_args(name, inputs, zero),
                            PACK_PATHS, gap)
    with open(os.path.join(out, f"mklayer-{name}.log"), "w") as f:
        f.write(text)
    if status:
        sys.exit(f"mklayer {name} failed ({status}):\n{text}")
    local = os.path.join(out, f"report-{name}.json")
    get(f"{DEV}/rh-{name}.json", local)
    sudo(f"jbctl trustcache add $(cat {DEV}/rh-{name}.cdhash)")
    return local, text


def trylayer(out, name, gap, libs, report=None):
    # The SDK's conformances the layer wrote that the app does not import are checked too.
    added = json.load(open(report)).get("sdk-conformances", {}) if report else {}
    if added:
        both = os.path.join(out, f"gap-{name}-and-sdk-conformances.txt")
        with open(gap) as g, open(both, "w") as f:
            f.write(g.read() + "".join(s + "\n" for s in sorted(added)))
        gap = both
    status, text = runprobe(os.path.join(out, "rh-trylayer"),
                            [f"{DEV}/rh-{name}.dylib", f"{DEV}/rh-{name}.json", libs, PACK],
                            PACK_PATHS, gap)
    tail = [l for l in text.splitlines() if l and not l.startswith("[oslift]")]
    print(f"   trylayer (exit {status})\n      " + "\n      ".join(tail[-16:]))
    return status


def app_inputs(bundle, out):
    """The directory liftd built the bundle's current layer in, its inputs there, and the gap
    fetched to `out`; None for a bundle with no layer."""
    target = ssh(f"readlink {CACHE}/{bundle}/liblayer.dylib 2>/dev/null || true").strip()
    if not target:
        return None
    key = os.path.dirname(target)
    have = ssh(f"ls {shlex.quote(key)}").split()
    gap = os.path.join(out, f"gap-{bundle}.txt")
    get(f"{key}/gap.txt", gap)
    inputs = {"imports": f"{key}/imports.txt", "libs": f"{key}/libs.txt", "gap": gap,
              "key": key}
    if "family-aliases.txt" in have:
        inputs["families"] = f"{key}/family-aliases.txt"
    return inputs


def check_apps(out, bundles):
    worse = 0
    for bundle in bundles:
        inputs = app_inputs(bundle, out)
        if not inputs:
            print(f"\n== {bundle}: no layer on the device")
            continue
        print(f"\n== {bundle}  ({inputs['key']})")
        report, log = mklayer(out, bundle, inputs, inputs["gap"], zero=True)
        accepted = os.path.join(ROOT, "reports", f"{bundle}-17.0.coverage.json")
        p = subprocess.run([sys.executable, COVERAGE, "diff", accepted, report],
                           capture_output=True, text=True)
        print("   " + p.stdout.replace("\n", "\n   ").rstrip())
        worse += p.returncode != 0
        added = json.load(open(report)).get("sdk-conformances", {})
        print(f"   {len(added)} SDK conformance(s) the app does not import written" +
              "".join(f"\n      {s}" for s in sorted(added)))
        named, _ = mklayer(out, f"{bundle}-named", inputs, inputs["gap"], zero=False)
        worse += trylayer(out, f"{bundle}-named", inputs["gap"], inputs["libs"], named) != 0
    return worse


def check_probe(out):
    ssh(f"mkdir -p {DEV}/rh-retprobe.app")
    put(os.path.join(out, "Info.plist"), f"{DEV}/rh-retprobe.app/Info.plist")
    # osliftgap reads the bundle's executable by its Info.plist name.
    put(os.path.join(out, "rh-retprobe-twolevel"), f"{DEV}/rh-retprobe.app/retprobe")
    status, text = runprobe(os.path.join(out, "rh-osliftgap"),
                            [f"{DEV}/rh-retprobe.app", "--gap", f"{DEV}/rh-retprobe-gap.txt",
                             "--libs", f"{DEV}/rh-retprobe-libs.txt",
                             "--syms", f"{DEV}/rh-retprobe-imports.txt"])
    if status:
        sys.exit(f"osliftgap failed ({status}):\n{text}")
    gap = os.path.join(out, "gap-retprobe.txt")
    get(f"{DEV}/rh-retprobe-gap.txt", gap)
    print(f"\n== retprobe: {sum(1 for l in open(gap) if l.strip())} gap symbols")
    inputs = {"imports": f"{DEV}/rh-retprobe-imports.txt", "libs": f"{DEV}/rh-retprobe-libs.txt"}
    report, _ = mklayer(out, "retprobe", inputs, gap, zero=False)
    symbols = json.load(open(report))["symbols"]
    for sym, r in sorted(symbols.items()):
        if r["outcome"].startswith(("default:", "stub-")):
            extra = f"  ({r['ret']})" if r.get("ret") else ""
            print(f"   {r['outcome']:22}{extra:14} {sym}")
    bad = trylayer(out, "retprobe", gap, inputs["libs"]) != 0
    # The same gap through the installed mklayer and pack, for what an app gets today: the column
    # that shows a check can fail.
    ssh(f"{PACK_PATHS} {INSTALLED_MKLAYER} "
        + " ".join(shlex.quote(a) for a in layer_args("retprobe-installed", inputs, False,
                                                      INSTALLED_PACK, installed=True))
        + f" < {DEV}/rh-retprobe-gap.txt > /dev/null 2>&1")
    sudo(f"jbctl trustcache add $(cat {DEV}/rh-retprobe-installed.cdhash)")
    print("\n   check                     this tree  installed  want")
    for check, (want, what) in CHECKS.items():
        got = {}
        for name, pack in (("retprobe", PACK), ("retprobe-installed", INSTALLED_PACK)):
            env = f"DYLD_INSERT_LIBRARIES={DEV}/rh-{name}.dylib:{pack} {PACK_PATHS}"
            status, text = runprobe(os.path.join(out, "rh-retprobe"), [check], env)
            lines = [l for l in text.splitlines() if l.startswith(check + ": ")]
            got[name] = lines[0][len(check) + 2:] if lines and status == 0 else f"exit {status}"
        bad += got["retprobe"] != want
        print(f"   {check:25} {got['retprobe']:10} {got['retprobe-installed']:10} {want:8} {what}")
    return bad


def put_pack(local):
    """The pack at `local` beside the rh-* files, signed there and trusted as runprobe.sh signs a
    probe, and its path on the device."""
    remote = f"{DEV}/rh-liboslift.dylib"
    put(local, remote)
    sudo(f"ldid -S {remote} && for h in $(ldid -h {remote} | sed -n \"s/^CDHash=//p\"); do "
         f"jbctl trustcache add $h >/dev/null 2>&1; done")
    return remote


def main():
    global DEV, PACK
    ap = argparse.ArgumentParser()
    ap.add_argument("bundles", nargs="*", help="with --apps: default every app liftd built for")
    ap.add_argument("--out", help="where to build; default a new temporary directory")
    ap.add_argument("--keep", action="store_true", help="leave the rh-* files on the device")
    ap.add_argument("--apps", action="store_true")
    ap.add_argument("--probe", action="store_true")
    ap.add_argument("--dev", default=DEV,
                    help="the device directory the rh-* files go in: one of its own for a run that "
                         "shares the device with another (default %(default)s)")
    ap.add_argument("--pack", help="a pack built on the Mac to use in place of the installed one")
    ap.add_argument("--tables", metavar="DIR",
                    help="take each of the pack's tables DIR has (a pack built here, as "
                         "build/oslift) rather than the installed package's")
    args = ap.parse_args()
    DEV = args.dev.rstrip("/")
    ssh(f"mkdir -p {DEV}")
    apps, probe = args.apps or not args.probe, args.probe or not args.apps
    out = args.out or tempfile.mkdtemp(prefix="retprobe.")
    os.makedirs(out, exist_ok=True)
    build(out, probe)
    print(f"built in {out}")
    if args.pack:
        PACK = put_pack(args.pack)
        print(f"pack: {args.pack} as {PACK}")
    if args.tables:
        ssh(f"mkdir -p {DEV}")
        put_tables(os.path.abspath(args.tables))
    bad = 0
    if probe:
        bad += check_probe(out)
    if apps:
        bad += check_apps(out, args.bundles or APPS)
    if not args.keep:
        ssh(f"rm -rf {DEV}/rh-*")
    print(f"\n{'every check passed' if not bad else f'{bad} did not'}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

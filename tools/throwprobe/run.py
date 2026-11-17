#!/usr/bin/env python3
"""Checks the layer's throwing stubs on the phone: a missing function that throws, called from Swift
as an app calls it, and what the app's own catch sees.

    tools/throwprobe/run.py [--out DIR] [--keep] [--dev DEVICE-DIR] [--pack DYLIB] [--tables DIR]

Builds this tree's mklayer, trylayer and osliftgap, and tools/throwprobe/throwprobe.swift against
the installed Xcode's iPhoneOS SDK at a 17.0 deployment target. On the device, in --dev
(/var/jb/var/mobile/fwd unless given), every file it writes is named tp-*, so another probe's files
there are left alone. The probe's gap is computed with osliftgap, its layer written with liftd's
arguments (dyldhook/oslift_build.c) and checked with trylayer, and each check run in a process of
its own with DYLD_INSERT_LIBRARIES=<layer>:<pack>: each prints what its catch saw, which must be the
line CHECKS expects. The same checks run against a layer the installed mklayer writes from the same
gap, for what an app gets today. --pack and --tables are tools/retprobe/run.py's.

tools/dropprobe/run.py and tools/enumprobe/run.py run their own probes through the same steps:
main() takes the probe's name, its files' prefix and its checks.

Nothing is installed and nothing liftd keeps is written: the tools and layers are signed ad hoc
and their cdhashes added to the jailbreak's trustcache, and the tp-* files are removed at the end
unless --keep.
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
DEV = "/var/jb/var/mobile/fwd"
LIB = "/var/jb/usr/lib/oslift"
CACHE = "/var/jb/var/cache/oslift"
INSTALLED_PACK = f"{LIB}/liboslift.dylib"
PACK = INSTALLED_PACK
INSTALLED_MKLAYER = "/var/jb/usr/libexec/oslift/mklayer"
PACK_PATHS = (f"DYLD_LIBRARY_PATH={LIB}/lib:{CACHE}/standins "
              f"DYLD_FRAMEWORK_PATH={LIB}/Frameworks:{CACHE}/standins/Frameworks")
# The probe this run builds and its files' prefix on the device: main() sets them.
NAME, TAG = "throwprobe", "tp"

HOST = os.environ.get("OSLIFT_HOST", "127.0.0.1")
PORT = os.environ.get("OSLIFT_PORT", "2222")
USER = os.environ.get("OSLIFT_USER", "mobile")
PASS = os.environ.get("OSLIFT_PASS", "alpine")
SSH_OPTS = ["-o", "StrictHostKeyChecking=no", "-o", "UserKnownHostsFile=/dev/null",
            "-o", "LogLevel=ERROR"]

# What a catch sees of the layer's error: a CancellationError, bridged to an NSError with a
# description. Each check and the shape of stub it reaches (shim/ondevice/mklayer_throw.c).
CAUGHT = "caught CancellationError true described"
CHECKS = {
    "sync-register": (CAUGHT, "AudioFileGroupResource.load(named:from:in:), a class in x0: x21"),
    "sync-indirect": (CAUGHT, "PhotogrammetrySample(contentsOf:), a struct through x8: x21"),
    "try-optional": ("nil", "the same with try?: nil, the error released"),
    "async-register": (CAUGHT, "Transferable.exported(as:), async, Data: x20, resumed"),
    "async-indirect": (CAUGHT, "String(importing:contentType:), async, Self through x0"),
    "orphan": (CAUGHT, "WidgetCenter.currentConfigurations(), reached only through its Tu"),
}

INFO_PLIST = """<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>CFBundleExecutable</key><string>{name}</string>
	<key>CFBundleIdentifier</key><string>com.oslift.{name}</string>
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


def build(out):
    clang = ["xcrun", "--sdk", "iphoneos", "clang"]
    ondev = os.path.join(ROOT, "shim", "ondevice")
    o = lambda name: os.path.join(out, name)
    sdk = sh(["xcrun", "--sdk", "iphoneos", "--show-sdk-path"]).strip()
    # As the shipped generators are built: mklayer arm64 alone, since it dlopens the pack.
    sh(clang + ["-arch", "arm64", "-miphoneos-version-min=15.0", "-O2",
                "-I", ondev, *sorted(glob.glob(os.path.join(ondev, "mklayer*.c"))),
                os.path.join(ondev, "codesign.c"), os.path.join(ondev, "abirewrite.c"),
                os.path.join(ondev, "exporttrie.c"), "-lz", "-o", o(f"{TAG}-mklayer")])
    sh(clang + ["-arch", "arm64", "-miphoneos-version-min=15.0", "-O1",
                os.path.join(ondev, "trylayer.c"), os.path.join(ROOT, "shim", "layer_binds.c"),
                os.path.join(ROOT, "shim", "layer_helpers.c"), f"-L{sdk}/usr/lib/swift",
                "-lswiftCore", "-o", o(f"{TAG}-trylayer")])
    sh(clang + ["-arch", "arm64", "-arch", "arm64e", "-miphoneos-version-min=15.0", "-O2",
                "-I", os.path.join(ROOT, "dyldhook"), os.path.join(ondev, "osliftgap.c"),
                os.path.join(ROOT, "dyldhook", "oslift_needslift.c"),
                "-framework", "CoreFoundation", "-o", o(f"{TAG}-osliftgap")])
    swift = ["xcrun", "--sdk", "iphoneos", "swiftc", "-sdk", sdk, "-target", "arm64-apple-ios17.0",
             "-swift-version", "5", "-O", "-parse-as-library", "-module-name", NAME,
             "-Xfrontend", "-disable-availability-checking"]
    sh(swift + ["-c", os.path.join(ROOT, "tools", NAME, f"{NAME}.swift"), "-o", o(f"{NAME}.o")])
    # The flat one runs, as liftd's hook makes an app's imports flat so the inserted layer answers
    # first; osliftgap reads the two-level one, whose ordinals name each import's library.
    sh(swift + [o(f"{NAME}.o"), "-o", o(f"{TAG}-{NAME}"), "-Xlinker", "-flat_namespace"])
    sh(swift + [o(f"{NAME}.o"), "-o", o(f"{TAG}-{NAME}-twolevel")])
    with open(o("Info.plist"), "w") as f:
        f.write(INFO_PLIST.replace("{name}", NAME))


TABLES = ("reexports.txt", "renames.txt", "opaque-self.txt", "opaque-protocols.txt",
          "generic-requirements.txt", "frozen-layouts.txt", "pack-overrides.txt",
          "rename-families.txt", "equivalents.txt", "c-variables.txt",
          "sdk-conformances.txt.gz")
TABLE = {name: f"{LIB}/{name}" for name in TABLES}


def put_tables(local):
    for name in TABLES:
        if os.path.exists(os.path.join(local, name)):
            TABLE[name] = f"{DEV}/{TAG}-table-{name}"
            put(os.path.join(local, name), TABLE[name])
            print(f"{name} from {local}")


def layer_args(name, inputs, pack, installed=False):
    """liftd's mklayer arguments, writing <tag>-<name> in DEV without --zero, so a stub names
    itself until the pack's reporter is in its slot."""
    t = {n: f"{LIB}/{n}" for n in TABLES} if installed else TABLE
    return [f"{DEV}/{TAG}-{name}.dylib",
            "--derive-standins", "--protocols", "--objc-classes",
            "--alias", t["reexports.txt"], "--alias", t["renames.txt"],
            "--opaque-self", t["opaque-self.txt"], "--opaque-protocols", t["opaque-protocols.txt"],
            "--requirements", t["generic-requirements.txt"],
            "--frozen-layouts", t["frozen-layouts.txt"],
            "--imports", inputs["imports"], "--overrides", t["pack-overrides.txt"],
            "--families", t["rename-families.txt"], "--equivalents", t["equivalents.txt"],
            "--c-variables", t["c-variables.txt"],
            "--sdk-conformances", t["sdk-conformances.txt.gz"],
            "--libs", inputs["libs"], "--provided-by", pack,
            "--cdhash", f"{DEV}/{TAG}-{name}.cdhash", "--report", f"{DEV}/{TAG}-{name}.json"]


# The outcomes of the probe's gap that are listed: what the checks reach.
LISTED = ("default:error", "stub-report", "stub-abort", "drop-optional", "drop-parameter",
          "insert-parameter")


def check(out, checks):
    app = f"{DEV}/{TAG}-{NAME}.app"
    ssh(f"mkdir -p {app}")
    put(os.path.join(out, "Info.plist"), f"{app}/Info.plist")
    put(os.path.join(out, f"{TAG}-{NAME}-twolevel"), f"{app}/{NAME}")
    status, text = runprobe(os.path.join(out, f"{TAG}-osliftgap"),
                            [app, "--gap", f"{DEV}/{TAG}-gap.txt",
                             "--libs", f"{DEV}/{TAG}-libs.txt", "--syms", f"{DEV}/{TAG}-imports.txt"])
    if status:
        sys.exit(f"osliftgap failed ({status}):\n{text}")
    gap = os.path.join(out, f"gap-{NAME}.txt")
    get(f"{DEV}/{TAG}-gap.txt", gap)
    print(f"== {NAME}: {sum(1 for l in open(gap) if l.strip())} gap symbols")
    inputs = {"imports": f"{DEV}/{TAG}-imports.txt", "libs": f"{DEV}/{TAG}-libs.txt"}
    status, text = runprobe(os.path.join(out, f"{TAG}-mklayer"),
                            layer_args(NAME, inputs, PACK), PACK_PATHS, gap)
    with open(os.path.join(out, f"mklayer-{NAME}.log"), "w") as f:
        f.write(text)
    if status:
        sys.exit(f"mklayer failed ({status}):\n{text}")
    for line in text.splitlines():
        if "throw" in line or "forwarded" in line:
            print(f"   {line.strip()}")
    report = os.path.join(out, f"report-{NAME}.json")
    get(f"{DEV}/{TAG}-{NAME}.json", report)
    sudo(f"jbctl trustcache add $(cat {DEV}/{TAG}-{NAME}.cdhash)")
    symbols = json.load(open(report))["symbols"]
    for sym, r in sorted(symbols.items()):
        if r["outcome"] in LISTED or r.get("throws"):
            extra = " (throws)" if r.get("throws") else " (released)" if r.get("released") else ""
            print(f"   {r['outcome']:15} {r.get('hazard', ''):16} {sym}{extra}")
    status, text = runprobe(os.path.join(out, f"{TAG}-trylayer"),
                            [f"{DEV}/{TAG}-{NAME}.dylib", f"{DEV}/{TAG}-{NAME}.json",
                             inputs["libs"], PACK], PACK_PATHS, gap)
    tail = [l for l in text.splitlines() if l and not l.startswith("[oslift]")]
    print(f"   trylayer (exit {status})\n      " + "\n      ".join(tail[-12:]))
    bad = status != 0
    # The same gap through the installed mklayer and pack: what an app gets today.
    ssh(f"{PACK_PATHS} {INSTALLED_MKLAYER} "
        + " ".join(shlex.quote(a) for a in layer_args(f"{NAME}-installed", inputs,
                                                      INSTALLED_PACK, installed=True))
        + f" < {DEV}/{TAG}-gap.txt > /dev/null 2>&1")
    sudo(f"jbctl trustcache add $(cat {DEV}/{TAG}-{NAME}-installed.cdhash)")
    print(f"\n   {'check':16} {'this tree':40} {'installed':40}")
    for name, (want, what) in checks.items():
        got = {}
        for layer, pack in ((NAME, PACK), (f"{NAME}-installed", INSTALLED_PACK)):
            env = f"DYLD_INSERT_LIBRARIES={DEV}/{TAG}-{layer}.dylib:{pack} {PACK_PATHS}"
            status, text = runprobe(os.path.join(out, f"{TAG}-{NAME}"), [name], env)
            lines = [l for l in text.splitlines() if l.startswith(name + ": ")]
            got[layer] = lines[0][len(name) + 2:] if lines and status == 0 else f"exit {status}"
        bad += got[NAME] != want
        print(f"   {name:16} {got[NAME]:40} {got[f'{NAME}-installed']:40}\n"
              f"   {'':16} {what}")
    return bad


def main(name="throwprobe", tag="tp", checks=CHECKS):
    global DEV, PACK, NAME, TAG
    NAME, TAG = name, tag
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", help="where to build; default a new temporary directory")
    ap.add_argument("--keep", action="store_true", help=f"leave the {tag}-* files on the device")
    ap.add_argument("--dev", default=DEV,
                    help=f"the device directory the {tag}-* files go in: one of its own for a run "
                         "that shares the device with another (default %(default)s)")
    ap.add_argument("--pack", help="a pack built on the Mac to use in place of the installed one")
    ap.add_argument("--tables", metavar="DIR",
                    help="take each of the pack's tables DIR has rather than the installed "
                         "package's")
    args = ap.parse_args()
    DEV = args.dev.rstrip("/")
    ssh(f"mkdir -p {DEV}")
    out = args.out or tempfile.mkdtemp(prefix=f"{name}.")
    os.makedirs(out, exist_ok=True)
    build(out)
    print(f"built in {out}")
    if args.pack:
        PACK = f"{DEV}/{TAG}-liboslift.dylib"
        put(args.pack, PACK)
        sudo(f"ldid -S {PACK} && for h in $(ldid -h {PACK} | sed -n \"s/^CDHash=//p\"); do "
             f"jbctl trustcache add $h >/dev/null 2>&1; done")
        print(f"pack: {args.pack} as {PACK}")
    if args.tables:
        put_tables(os.path.abspath(args.tables))
    bad = check(out, checks)
    if not args.keep:
        ssh(f"rm -rf {DEV}/{TAG}-*")
    print(f"\n{'every check passed' if not bad else f'{bad} did not'}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

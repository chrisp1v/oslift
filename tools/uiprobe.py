"""Runs a SwiftUI probe on the phone as a lifted app runs: built against the installed SDK at a
17.0 deployment target, through a layer this tree's mklayer writes for it and the pack this tree
builds.

A probe is one Swift file, tools/<name>/<name>.swift, whose main takes a check's name and prints one
line, "<check>: ...". Its runner, tools/<name>/run.py, says which checks there are and which symbols
of the probe's gap to show the layer's outcome for, and calls main() here.

The pack is this tree's, not the installed one: it is copied into the probe's directory on the
device, mklayer is given it with --provided-by, and the probe runs with it inserted. In a fresh
/var/jb/var/mobile/agent-<name>/<name>, osliftgap computes the probe's gap, the installed
osliftfamily its family aliases, and this tree's mklayer writes its layer with liftd's arguments
(dyldhook/oslift_build.c); each check then runs in a process of its own with
DYLD_INSERT_LIBRARIES=<layer>:<pack>, the probe linked -flat_namespace and its gap computed from
the same objects linked two-level.

Nothing is installed: the probe, the tools, the pack and the layer are signed ad hoc and the
executables' cdhashes added to the jailbreak's trustcache, and the directory is removed at the end
unless --keep.
"""
import argparse
import dataclasses
import glob
import json
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
RUNPROBE = os.path.join(ROOT, "tools", "runprobe.sh")
LIB = "/var/jb/usr/lib/oslift"
PACK_PATHS = (f"DYLD_LIBRARY_PATH={LIB}/lib:/var/jb/var/cache/oslift/standins "
              f"DYLD_FRAMEWORK_PATH={LIB}/Frameworks:/var/jb/var/cache/oslift/standins/Frameworks")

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
	<key>CFBundleExecutable</key><string>{name}</string>
	<key>CFBundleIdentifier</key><string>com.oslift.{name}</string>
	<key>MinimumOSVersion</key><string>18.0</string>
</dict>
</plist>
"""


@dataclasses.dataclass
class Probe:
    name: str               # tools/<name>/<name>.swift, and the executable's name
    checks: list            # every check, in the order they run by default
    symbols: str            # a regex: the gap symbols whose layer outcome is printed
    notes: str = None       # a regex: lines of a check's output worth printing under its result
    # Built -O rather than -Onone: what an app's optimizer inlines of the SDK's @inlinable members
    # is then the probe's too, calling what those bodies call rather than the members themselves.
    optimize: bool = False
    # {check: the line it must print after "<check>: "}, for a probe whose answers are known
    # exactly; a check that prints anything else fails.
    expected: dict = None

    @property
    def dev(self):
        return f"/var/jb/var/mobile/agent-{self.name}/{self.name}"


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


def runprobe(dev, binary, args, env="", stdin_path=None):
    """(exit status, stdout and stderr) of a binary run on the device in `dev`. A probe that dies
    can leave bytes that are no UTF-8 in what it printed, which are replaced rather than raised."""
    e = dict(os.environ, OSLIFT_PROBE_DIR=dev, OSLIFT_PROBE_ENV=env)
    with open(stdin_path or os.devnull) as f:
        p = subprocess.run([RUNPROBE, binary, *args], env=e, stdin=f, capture_output=True,
                           text=True, errors="replace")
    return p.returncode, p.stdout + p.stderr


def build(probe, out):
    sdk = sh(["xcrun", "--sdk", "iphoneos", "--show-sdk-path"]).strip()
    clang = ["xcrun", "--sdk", "iphoneos", "clang"]
    ondev = os.path.join(ROOT, "shim", "ondevice")
    o = lambda name: os.path.join(out, name)
    swift = ["xcrun", "--sdk", "iphoneos", "swiftc", "-sdk", sdk, "-target", "arm64-apple-ios17.0",
             "-swift-version", "5", "-O" if probe.optimize else "-Onone", "-parse-as-library",
             "-module-name", probe.name,
             "-Xfrontend", "-disable-availability-checking"]
    sh(swift + ["-c", os.path.join(ROOT, "tools", probe.name, f"{probe.name}.swift"),
                "-o", o(f"{probe.name}.o")])
    # The __got outside __DATA_CONST: liftd's dyld patch keeps an app's __DATA_CONST writable,
    # which a probe launched without it does not get, and the pack writes the tables a probe may
    # import (subviews_conformances.c) into its __got slots.
    sh(swift + [o(f"{probe.name}.o"), "-o", o(probe.name), "-Xlinker", "-flat_namespace",
                "-Xlinker", "-no_data_const"])
    sh(swift + [o(f"{probe.name}.o"), "-o", o(f"{probe.name}-twolevel")])
    # As the package builds them: mklayer arm64 alone, osliftgap fat.
    sh(clang + ["-arch", "arm64", "-miphoneos-version-min=15.0", "-O2",
                "-I", ondev, *sorted(glob.glob(os.path.join(ondev, "mklayer*.c"))),
                os.path.join(ondev, "codesign.c"), os.path.join(ondev, "abirewrite.c"),
                os.path.join(ondev, "exporttrie.c"),
                "-lz", "-o", o("probe-mklayer")])
    sh(clang + ["-arch", "arm64", "-arch", "arm64e", "-miphoneos-version-min=15.0", "-O2",
                "-I", os.path.join(ROOT, "dyldhook"), os.path.join(ondev, "osliftgap.c"),
                os.path.join(ROOT, "dyldhook", "oslift_needslift.c"),
                "-framework", "CoreFoundation", "-o", o("probe-osliftgap")])
    with open(o("Info.plist"), "w") as f:
        f.write(INFO_PLIST.format(name=probe.name))


def main(probe):
    ap = argparse.ArgumentParser(description=f"tools/{probe.name}: " + ", ".join(probe.checks))
    ap.add_argument("checks", nargs="*", help="default: every check")
    ap.add_argument("--pack", default=os.path.join(ROOT, "build", "oslift", "liboslift.dylib"),
                    help="the pack to insert (default: this tree's build)")
    ap.add_argument("--out", help="where to build; default a new temporary directory")
    ap.add_argument("--keep", action="store_true", help="leave the device directory in place")
    args = ap.parse_args()
    if not os.path.exists(args.pack):
        sys.exit(f"no pack at {args.pack}: build it with tools/mkshim.py first")
    out = args.out or tempfile.mkdtemp(prefix=f"{probe.name}.")
    os.makedirs(out, exist_ok=True)
    build(probe, out)
    dev, pack = probe.dev, f"{probe.dev}/liboslift.dylib"

    # A fresh directory every run: a file rewritten in place under a name loaded before is killed
    # at load against the old signature.
    app = f"{dev}/{probe.name}.app"
    ssh(f"rm -rf {dev} && mkdir -p {app}")
    put(os.path.join(out, "Info.plist"), f"{app}/Info.plist")
    put(os.path.join(out, f"{probe.name}-twolevel"), f"{app}/{probe.name}")
    put(os.path.join(ROOT, "shim", "ondevice", "equivalents.txt"), f"{dev}/equivalents.txt")
    put(os.path.join(os.path.dirname(args.pack), "c-variables.txt"), f"{dev}/c-variables.txt")
    # The opaque results' tables and the enum tags too, which mkshim writes with the pack, where
    # it has them.
    opaque = {}
    for name in ("opaque-self.txt", "opaque-protocols.txt", "enum-tags.txt"):
        local = os.path.join(os.path.dirname(args.pack), name)
        opaque[name] = f"{dev}/{name}" if os.path.exists(local) else f"{LIB}/{name}"
        if os.path.exists(local):
            put(local, opaque[name])
    # A dylib under /var/jb loads on its ad hoc signature, which mkshim gave it.
    put(args.pack, pack)
    status, text = runprobe(dev, os.path.join(out, "probe-osliftgap"),
                            [app, "--gap", f"{dev}/gap.txt", "--libs", f"{dev}/libs.txt",
                             "--json", f"{dev}/gap.json", "--syms", f"{dev}/imports.txt"])
    if status:
        sys.exit(f"osliftgap failed ({status}):\n{text}")
    # The installed family tool, as liftd runs it, in mklayer's environment.
    ssh(f"{PACK_PATHS} /var/jb/usr/libexec/oslift/osliftfamily {dev}/family-aliases.txt "
        f"--families {LIB}/rename-families.txt --gap {dev}/gap.json")
    gap = os.path.join(out, "gap.txt")
    get(f"{dev}/gap.txt", gap)
    print(f"gap: {sum(1 for l in open(gap) if l.strip())} symbols")

    # liftd's arguments (dyldhook/oslift_build.c), but the probe's own libs, this tree's pack and
    # equivalents, and the C variables, opaque results' and enum tags tables built beside that
    # pack. The pack's other tables are the installed ones'.
    status, text = runprobe(dev, os.path.join(out, "probe-mklayer"),
                            [f"{dev}/layer.dylib", "--zero", "--derive-standins", "--protocols",
                             "--objc-classes", "--alias", f"{LIB}/reexports.txt",
                             "--alias", f"{LIB}/renames.txt",
                             "--opaque-self", opaque["opaque-self.txt"],
                             "--opaque-protocols", opaque["opaque-protocols.txt"],
                             "--requirements", f"{LIB}/generic-requirements.txt",
                             "--frozen-layouts", f"{LIB}/frozen-layouts.txt",
                             "--frozen-types", f"{LIB}/frozen-types.txt",
                             "--enum-tags", opaque["enum-tags.txt"],
                             "--imports", f"{dev}/imports.txt",
                             "--overrides", f"{LIB}/pack-overrides.txt",
                             "--families", f"{LIB}/rename-families.txt",
                             "--equivalents", f"{dev}/equivalents.txt",
                             "--c-variables", f"{dev}/c-variables.txt",
                             "--family-alias", f"{dev}/family-aliases.txt",
                             "--libs", f"{dev}/libs.txt", "--provided-by", pack,
                             "--cdhash", f"{dev}/layer.cdhash", "--report", f"{dev}/report.json"],
                            PACK_PATHS, gap)
    with open(os.path.join(out, "mklayer.log"), "w") as f:
        f.write(text)
    if status:
        sys.exit(f"mklayer failed ({status}):\n{text}")
    get(f"{dev}/report.json", os.path.join(out, "report.json"))
    with open(os.path.join(out, "report.json")) as f:
        report = json.load(f)
    print("layer:", json.dumps(report["summary"]))
    outcomes = {}
    for sym, row in sorted(report["symbols"].items()):
        if re.search(probe.symbols, sym):
            outcomes.setdefault(row["outcome"], []).append(sym)
    for outcome, syms in sorted(outcomes.items()):
        print(f"  {outcome}: {len(syms)}")
        if outcome != "pack":
            for sym in syms:
                print(f"    {sym}")

    env = f"DYLD_INSERT_LIBRARIES={dev}/layer.dylib:{pack} {PACK_PATHS}"
    results = {}
    for check in args.checks or probe.checks:
        status, text = runprobe(dev, os.path.join(out, probe.name), [check], env)
        line = [l for l in text.splitlines() if l.startswith(check + ": ")]
        results[check] = line[0] if line and status == 0 else f"{check}: FAILED (exit {status})"
        print(results[check])
        with open(os.path.join(out, f"{check}.log"), "w") as f:
            f.write(text)
        said = [l for l in text.splitlines() if probe.notes and re.search(probe.notes, l)]
        if said:
            print("   " + said[0])
        if status:
            print("   " + "\n   ".join(l for l in text.splitlines()[-12:]))
        elif probe.expected and check in probe.expected and \
                results[check] != f"{check}: {probe.expected[check]}":
            results[check] = f"{check}: FAILED, not the expected line"
            print(f"   FAILED: expected {probe.expected[check]}")
    if not args.keep:
        ssh(f"rm -rf {dev}")
    bad = sum("FAILED" in r for r in results.values())
    print(f"\n{'every check ran' if not bad else f'{bad} check(s) failed'}; built in {out}")
    return 1 if bad else 0

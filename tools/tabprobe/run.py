#!/usr/bin/env python3
"""Checks the layer's answers to iOS 18's Tab API on the phone: a probe built against the installed
SDK at a 17.0 deployment target, through a layer this tree's mklayer writes for it.

    tools/tabprobe/run.py [--out DIR] [--keep] [check ...]

Builds tools/tabprobe/tabprobe.swift with shim/layer_binds.c and shim/layer_helpers.c linked in --
the helpers the layer's memberwise initialisers, concrete opaque results and equivalent types call,
which an installed pack may predate -- and this tree's mklayer and osliftgap. On the device, in a
fresh /var/jb/var/mobile/agent-tabs/tabprobe, it computes the probe's gap with osliftgap, its
family aliases with the installed osliftfamily and rename-families.txt, and writes its layer with
liftd's arguments and environment (dyldhook/oslift_build.c), shim/ondevice/equivalents.txt in place
of the installed one. Then it runs each check in a process of its own with the layer and the
installed pack inserted, as liftd's hook and envhook give an app.

How the probe reaches the layer is tools/fwdprobe/run.py's: linked -flat_namespace and run with
DYLD_INSERT_LIBRARIES=<layer>:<pack>, the gap computed from the same objects linked two-level.

Nothing is installed: the probe, the tools and the layer are signed ad hoc and their cdhashes added
to the jailbreak's trustcache, and the directory is removed at the end unless --keep.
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
BASE = "/var/jb/var/mobile/agent-tabs"
DEV = f"{BASE}/tabprobe"
LIB = "/var/jb/usr/lib/oslift"
PACK = f"{LIB}/liboslift.dylib"
PACK_PATHS = (f"DYLD_LIBRARY_PATH={LIB}/lib:/var/jb/var/cache/oslift/standins "
              f"DYLD_FRAMEWORK_PATH={LIB}/Frameworks:/var/jb/var/cache/oslift/standins/Frameworks")
CHECKS = ["tab", "role", "badge", "placement", "label", "role-label", "section", "style",
          "render", "host", "host-signedout"]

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
	<key>CFBundleExecutable</key><string>tabprobe</string>
	<key>CFBundleIdentifier</key><string>com.oslift.tabprobe</string>
	<key>MinimumOSVersion</key><string>18.0</string>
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
    sdk = sh(["xcrun", "--sdk", "iphoneos", "--show-sdk-path"]).strip()
    clang = ["xcrun", "--sdk", "iphoneos", "clang"]
    ondev = os.path.join(ROOT, "shim", "ondevice")
    o = lambda name: os.path.join(out, name)
    swift = ["xcrun", "--sdk", "iphoneos", "swiftc", "-sdk", sdk, "-target", "arm64-apple-ios17.0",
             "-swift-version", "5", "-Onone", "-parse-as-library", "-module-name", "tabprobe",
             "-Xfrontend", "-disable-availability-checking"]
    sh(swift + ["-c", os.path.join(ROOT, "tools", "tabprobe", "tabprobe.swift"),
                "-o", o("tabprobe.o")])
    for src, obj in (("layer_binds.c", "binds.o"), ("layer_helpers.c", "helpers.o")):
        sh(clang + ["-arch", "arm64", "-miphoneos-version-min=17.0", "-O1", "-c",
                    os.path.join(ROOT, "shim", src), "-o", o(obj)])
    objs = [o("tabprobe.o"), o("binds.o"), o("helpers.o")]
    sh(swift + objs + ["-o", o("tabprobe"), "-Xlinker", "-flat_namespace"])
    sh(swift + objs + ["-o", o("tabprobe-twolevel")])
    # As the package builds them: mklayer arm64 alone, osliftgap fat.
    sh(clang + ["-arch", "arm64", "-miphoneos-version-min=15.0", "-O2",
                "-I", ondev, *sorted(glob.glob(os.path.join(ondev, "mklayer*.c"))),
                os.path.join(ondev, "codesign.c"), os.path.join(ondev, "abirewrite.c"),
                os.path.join(ondev, "exporttrie.c"),
                "-lz", "-o", o("tab-mklayer")])
    sh(clang + ["-arch", "arm64", "-arch", "arm64e", "-miphoneos-version-min=15.0", "-O2",
                "-I", os.path.join(ROOT, "dyldhook"), os.path.join(ondev, "osliftgap.c"),
                os.path.join(ROOT, "dyldhook", "oslift_needslift.c"),
                "-framework", "CoreFoundation", "-o", o("tab-osliftgap")])
    with open(o("Info.plist"), "w") as f:
        f.write(INFO_PLIST)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("checks", nargs="*", help="default: every check")
    ap.add_argument("--out", help="where to build; default a new temporary directory")
    ap.add_argument("--keep", action="store_true", help="leave the device directory in place")
    args = ap.parse_args()
    out = args.out or tempfile.mkdtemp(prefix="tabprobe.")
    os.makedirs(out, exist_ok=True)
    build(out)

    # A fresh directory every run: a file rewritten in place under a name loaded before is killed
    # at load against the old signature.
    ssh(f"rm -rf {DEV} && mkdir -p {DEV}/tabprobe.app")
    put(os.path.join(out, "Info.plist"), f"{DEV}/tabprobe.app/Info.plist")
    put(os.path.join(out, "tabprobe-twolevel"), f"{DEV}/tabprobe.app/tabprobe")
    put(os.path.join(ROOT, "shim", "ondevice", "equivalents.txt"), f"{DEV}/equivalents.txt")
    status, text = runprobe(os.path.join(out, "tab-osliftgap"),
                            [f"{DEV}/tabprobe.app", "--gap", f"{DEV}/gap.txt",
                             "--libs", f"{DEV}/libs.txt", "--json", f"{DEV}/gap.json",
                             "--syms", f"{DEV}/imports.txt"])
    if status:
        sys.exit(f"osliftgap failed ({status}):\n{text}")
    # The installed family tool, as liftd runs it, in mklayer's environment.
    ssh(f"{PACK_PATHS} /var/jb/usr/libexec/oslift/osliftfamily {DEV}/family-aliases.txt "
        f"--families {LIB}/rename-families.txt --gap {DEV}/gap.json")
    gap = os.path.join(out, "gap.txt")
    get(f"{DEV}/gap.txt", gap)
    print(f"gap: {sum(1 for l in open(gap) if l.strip())} symbols")

    # liftd's arguments (dyldhook/oslift_build.c), but the probe's own libs and these tables.
    status, text = runprobe(os.path.join(out, "tab-mklayer"),
                            [f"{DEV}/layer.dylib", "--zero", "--derive-standins", "--protocols",
                             "--objc-classes", "--alias", f"{LIB}/reexports.txt",
                             "--alias", f"{LIB}/renames.txt",
                             "--opaque-self", f"{LIB}/opaque-self.txt",
                             "--opaque-protocols", f"{LIB}/opaque-protocols.txt",
                             "--requirements", f"{LIB}/generic-requirements.txt",
                             "--frozen-layouts", f"{LIB}/frozen-layouts.txt",
                             "--imports", f"{DEV}/imports.txt",
                             "--overrides", f"{LIB}/pack-overrides.txt",
                             "--families", f"{LIB}/rename-families.txt",
                             "--equivalents", f"{DEV}/equivalents.txt",
                             "--family-alias", f"{DEV}/family-aliases.txt",
                             "--libs", f"{DEV}/libs.txt", "--provided-by", PACK,
                             "--cdhash", f"{DEV}/layer.cdhash", "--report", f"{DEV}/report.json"],
                            PACK_PATHS, gap)
    with open(os.path.join(out, "mklayer.log"), "w") as f:
        f.write(text)
    if status:
        sys.exit(f"mklayer failed ({status}):\n{text}")
    get(f"{DEV}/report.json", os.path.join(out, "report.json"))
    with open(os.path.join(out, "report.json")) as f:
        report = json.load(f)
    print("layer:", json.dumps(report["summary"]))
    for line in text.splitlines():
        if line.lstrip().startswith(("memberwise", "opaque result", "equivalent", "renamed",
                                     "forwarded without",
                                     "neutral witness", "no neutral", "not built", "rename from")):
            print("  " + line.strip())

    env = f"DYLD_INSERT_LIBRARIES={DEV}/layer.dylib:{PACK} {PACK_PATHS}"
    results = {}
    for check in args.checks or CHECKS:
        status, text = runprobe(os.path.join(out, "tabprobe"), [check], env)
        line = [l for l in text.splitlines() if l.startswith(check + ": ")]
        results[check] = line[0] if line and status == 0 else f"{check}: FAILED (exit {status})"
        print(results[check])
        if status:
            with open(os.path.join(out, f"{check}.log"), "w") as f:
                f.write(text)
            print("   " + "\n   ".join(l for l in text.splitlines()[-12:]))
    if not args.keep:
        ssh(f"rm -rf {DEV}")
    bad = sum("FAILED" in r for r in results.values())
    print(f"\n{'every check ran' if not bad else f'{bad} check(s) failed'}; built in {out}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""Checks types over a parameter pack whose names Swift 6 spells a pack conformance into, on the
phone, against macOS 27's runtime.

    tools/packprobe/run.py [--out DIR] [--keep] [--pack DYLIB] [--dev DEVICE-DIR] [check ...]

The probe (tools/packprobe/packprobe.swift, over packlib.swift and packtypes.swift, three modules
as the Claude app's sharing-grdb, its own types and its ClaudeModels are) is built against the
installed Xcode's iPhoneOS SDK at a 17.0 deployment target, and for macOS from the same source.
Each check runs on the Mac first: macOS 27's runtime reads every name, and its line is the one the
phone has to print. On the device, in a directory of its own, each check then runs in a process
of its own twice:

  os    the probe alone, this OS's runtime and nothing else: what an app gets with no pack
  pack  with the pack inserted -- the installed one, or with --pack a pack built here, signed and
        trusted beside the probe -- which must print macOS 27's line for every check

The probe is linked -flat_namespace, so the inserted pack answers its imports as liftd's dyld hook
has it answer an app's: swift_getTypeByMangledNameInContext2 and its InMetadataState form, through
which a name the pack cannot rewrite is reported. It imports nothing 17.0 lacks, so it needs no
layer. The device directory is removed at the end unless --keep.
"""
import argparse
import os
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
HERE = os.path.join(ROOT, "tools", "packprobe")
RUNPROBE = os.path.join(ROOT, "tools", "runprobe.sh")
DEV = "/var/jb/var/mobile/fwd/packprobe"
LIB = "/var/jb/usr/lib/oslift"
CACHE = "/var/jb/var/cache/oslift"
PACK = f"{LIB}/liboslift.dylib"
# What liftd gives mklayer and envhook gives the app, so the pack's own dependencies load.
PACK_PATHS = (f"DYLD_LIBRARY_PATH={LIB}/lib:{CACHE}/standins "
              f"DYLD_FRAMEWORK_PATH={LIB}/Frameworks:{CACHE}/standins/Frameworks")
CHECKS = ["names", "pack", "generic", "value", "field", "opaque", "unmet"]
# The three modules in the order each is compiled, each against the ones before it.
MODULES = [("PackLib", "packlib.swift"), ("PackTypes", "packtypes.swift"),
           ("packprobe", "packprobe.swift")]

HOST = os.environ.get("OSLIFT_HOST", "127.0.0.1")
PORT = os.environ.get("OSLIFT_PORT", "2222")
USER = os.environ.get("OSLIFT_USER", "mobile")
PASS = os.environ.get("OSLIFT_PASS", "alpine")
SSH_OPTS = ["-o", "StrictHostKeyChecking=no", "-o", "UserKnownHostsFile=/dev/null",
            "-o", "LogLevel=ERROR"]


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


def runprobe(binary, args, env=""):
    """(exit status, stdout and stderr) of a binary run on the device in DEV."""
    e = dict(os.environ, OSLIFT_PROBE_DIR=DEV, OSLIFT_PROBE_ENV=env)
    p = subprocess.run([RUNPROBE, binary, *args], env=e, stdin=subprocess.DEVNULL,
                       capture_output=True, text=True, errors="replace")
    return p.returncode, p.stdout + p.stderr


def build(out, sdk_name, target, extra):
    """The probe's three modules for one platform, linked into `out`/packprobe."""
    sdk = sh(["xcrun", "--sdk", sdk_name, "--show-sdk-path"]).strip()
    swift = ["xcrun", "--sdk", sdk_name, "swiftc", "-sdk", sdk, "-target", target,
             "-swift-version", "5", "-Onone", "-parse-as-library", "-I", out]
    objects = []
    for module, source in MODULES:
        obj = os.path.join(out, module + ".o")
        library = [] if module == "packprobe" else [
            "-emit-module", "-emit-module-path", os.path.join(out, module + ".swiftmodule")]
        sh(swift + ["-module-name", module, *library, "-c", os.path.join(HERE, source),
                    "-o", obj])
        objects.append(obj)
    sh(swift + objects + ["-o", os.path.join(out, "packprobe"), *extra])
    return os.path.join(out, "packprobe")


def line(text, check):
    return next((l[len(check) + 2:] for l in text.splitlines() if l.startswith(check + ": ")),
                None)


def main():
    global DEV, PACK
    ap = argparse.ArgumentParser()
    ap.add_argument("checks", nargs="*", help=f"default: {' '.join(CHECKS)}")
    ap.add_argument("--out", help="where to build; default a new temporary directory")
    ap.add_argument("--keep", action="store_true", help="leave the device directory in place")
    ap.add_argument("--pack", help="a pack built on the Mac to use in place of the installed one")
    ap.add_argument("--dev", default=DEV,
                    help="the device directory, emptied first (default %(default)s)")
    args = ap.parse_args()
    DEV = args.dev.rstrip("/")
    checks = args.checks or CHECKS
    out = args.out or tempfile.mkdtemp(prefix="packprobe.")
    ios = build(os.path.join(out, "ios"), "iphoneos", "arm64-apple-ios17.0",
                ["-Xlinker", "-flat_namespace"])
    mac = build(os.path.join(out, "mac"), "macosx", "arm64-apple-macos14.0", [])

    reference = {}
    for check in checks:
        p = subprocess.run([mac, check], capture_output=True, text=True, errors="replace")
        reference[check] = line(p.stdout, check) if p.returncode == 0 else None
        if reference[check] is None:
            sys.exit(f"{check}: macOS 27 printed no line (exit {p.returncode})\n{p.stderr}")

    # A fresh directory: the kernel keeps a file's code signature with its vnode (tools/fwdprobe).
    ssh(f"rm -rf {DEV} && mkdir -p {DEV}")
    if args.pack:
        PACK = f"{DEV}/liboslift.dylib"
        put(args.pack, PACK)
        sudo(f"ldid -S {PACK} && for h in $(ldid -h {PACK} | sed -n \"s/^CDHash=//p\"); do "
             f"jbctl trustcache add $h >/dev/null 2>&1; done")
        print(f"pack: {args.pack} as {PACK}")

    bad = 0
    for check in checks:
        print(f"{check}\n   macOS 27  {reference[check]}")
        for how, env in (("os", ""), ("pack", f"DYLD_INSERT_LIBRARIES={PACK} {PACK_PATHS}")):
            status, text = runprobe(ios, [check], env)
            got = line(text, check)
            same = status == 0 and got == reference[check]
            if how == "pack":
                bad += not same
            shown = got if got is not None else f"exit {status}"
            print(f"   {how:8}  {'same' if same else 'DIFFERENT'}  {shown}")
            # What the pack said about the names it rewrote or could not.
            for said in text.splitlines():
                if said.startswith("[oslift] no type for") or said.startswith("[oslift]    ") or \
                        "cannot read" in said or "cannot form" in said:
                    print(f"              {said[:240]}")
    if not args.keep:
        ssh(f"rm -rf {DEV}")
    verdict = "with the pack every check prints what macOS 27 does" if not bad else f"{bad} did not"
    print(f"\nbuilt in {out}; {verdict}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

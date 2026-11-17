#!/usr/bin/env python3
"""Checks the layer's generated forwarders against the hand-written pack, on the phone.

    tools/fwdprobe/run.py [--pack PACK] [--out DIR] [--keep] [family ...]

Builds tools/fwdprobe/fwdprobe.swift against the installed Xcode's iPhoneOS SDK at a 17.0
deployment target, and this tree's mklayer, osliftgap and trylayer. On the device, in a directory
of its own (DEV below, so another probe's files in /var/jb/var/mobile/fwd are left alone), it
computes the probe's own gap with osliftgap and writes four layers from it with mklayer, with
liftd's flags but --zero, which trylayer's code check does not expect:

  own     no pack: whatever the layer can answer itself, its forwarders included
  pack    --provided-by the pack: the hand-written forwards answer. The installed one, or with
          --pack a pack built here, copied into DEV and inserted from there
  both    the pack, with --suppress naming what `own` answered with a forwarder and every
          typed-throws dispatch thunk: the generated forwarders answer with the pack loaded
  rotate  --provided-by tools/fwdprobe/rotatespy.S, a recording stand-in for the protocol
          extension member a rotation reaches. The pack's own member dies on this OS before it
          reads an argument, so the rotation is checked against what a direct call hands the
          member instead: the two must arrive the same.

It checks each layer with trylayer, runs the probe against each, and compares each family's line
with the pack's. A family runs against a layer only when the layer's report says something
answers each of its symbols; calling a stub is a crash that proves nothing new.

How the probe reaches the layer. liftd's dyld hook turns an app's two-level imports into flat
lookups, so the layer, inserted ahead of everything, answers what the OS lacks. The probe has no
hook, so it is linked -flat_namespace and run with DYLD_INSERT_LIBRARIES=<layer>[:<pack>], which
gives the same search order: the probe, the inserted images in order, then its libraries.
osliftgap names a symbol's library by its two-level ordinal, which a flat image's imports do not
have, so the gap is computed from fwdprobe-twolevel: the same objects linked normally. Their
import lists are checked to name the same symbols before anything is run.

The probe also links shim/layer_binds.c, the bind filler that ships in the pack: without the pack
nothing else would arm the layer's forwarders. With the pack both run, which the filler allows.

Nothing is installed: the probe, the tools, the layers and the stand-in are signed ad hoc, their
cdhashes added to the jailbreak's trustcache, and the directory is removed at the end unless
--keep.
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
DEV = "/var/jb/var/mobile/agent-fwdprobe/fwdprobe"
INSTALLED_PACK = "/var/jb/usr/lib/oslift/liboslift.dylib"
# The pack mklayer is given and the probe inserts; main() points it into DEV for --pack.
PACK = INSTALLED_PACK
ROTATESPY = f"{DEV}/fwdprobe-rotatespy.dylib"
# What liftd gives mklayer and envhook gives the app, so the pack's own dependencies load.
PACK_PATHS = ("DYLD_LIBRARY_PATH=/var/jb/usr/lib/oslift/lib:/var/jb/var/cache/oslift/standins "
              "DYLD_FRAMEWORK_PATH=/var/jb/usr/lib/oslift/Frameworks:"
              "/var/jb/var/cache/oslift/standins/Frameworks")
REEXPORTS = "/var/jb/usr/lib/oslift/reexports.txt"

HOST = os.environ.get("OSLIFT_HOST", "127.0.0.1")
PORT = os.environ.get("OSLIFT_PORT", "2222")
USER = os.environ.get("OSLIFT_USER", "mobile")
PASS = os.environ.get("OSLIFT_PASS", "alpine")
SSH_OPTS = ["-o", "StrictHostKeyChecking=no", "-o", "UserKnownHostsFile=/dev/null",
            "-o", "LogLevel=ERROR"]

ISO_NEXT_DEFAULT = "_$sScIsE4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF"
ISO_NEXT_THUNK = "_$sScI4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKFTj"

# Each family and the gap symbols it calls, so a family is run only where all of them have an
# answer. iterator.requirement calls the dispatch thunk, which a rotation sends on to the protocol
# extension member, so that is listed too.
FAMILIES = {
    "spy": [],
    "taskgroup.next": ["_$sScG4next9isolationxSgScA_pSgYi_tYaF"],
    "taskgroup.iterator": ["_$sScG8IteratorV4next9isolationxSgScA_pSgYi_tYaF"],
    "taskgroup.awaitall": ["_$sScG22awaitAllRemainingTasks9isolationyScA_pSgYi_tYaF"],
    "throwinggroup.next": ["_$sScg4next9isolationxSgScA_pSgYi_tYaKF"],
    "throwinggroup.iterator": ["_$sScg8IteratorV4next9isolationxSgScA_pSgYi_tYaq_YKF"],
    "stream.iterator": ["_$sScS8IteratorV4next9isolationxSgScA_pSgYi_tYaF"],
    "throwingstream.iterator": ["_$sScs8IteratorV4next9isolationxSgScA_pSgYi_tYaq_YKF"],
    "continuation": [
        "_$ss23withCheckedContinuation9isolation8function_xScA_pSgYi_SSyScCyxs5NeverOGXEtYalF"],
    "throwingcontinuation": [
        "_$ss31withCheckedThrowingContinuation9isolation8function_xScA_pSgYi_SSyScCyxs5Error_pGXEtYaKlF"],
    "cancellation": [
        "_$ss27withTaskCancellationHandler9operation8onCancel9isolationxxyYaKXE_yyYbXEScA_pSgYitYaKlF"],
    "tasklocal": [
        "_$ss9TaskLocalC9withValue_9operation9isolation4file4lineqd__x_qd__yYaKXEScA_pSgYiSSSutYaKlF"],
    "discardinggroup": [
        "_$ss23withDiscardingTaskGroup9returning9isolation4bodyxxm_ScA_pSgYixs0bcD0VzYaXEtYalF"],
    "throwingdiscardinggroup": [
        "_$ss31withThrowingDiscardingTaskGroup9returning9isolation4bodyxxm_ScA_pSgYixs0bcdE0Vys5Error_pGzYaKXEtYaKlF"],
    "asyncmap": [
        "_$ss16AsyncMapSequenceV8IteratorV4next9isolationq_SgScA_pSgYi_tYa7FailureQzYKF"],
    "asyncfilter": [
        "_$ss19AsyncFilterSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF"],
    "asyncprefix": [
        "_$ss19AsyncPrefixSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF"],
    "asyncflatmap": [
        "_$ss20AsyncFlatMapSequenceV8IteratorV4next9isolation7ElementQy_SgScA_pSgYi_tYa7FailureQzYKF"],
    "asyncdropfirst": [
        "_$ss22AsyncDropFirstSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF"],
    "asyncdropwhile": [
        "_$ss22AsyncDropWhileSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF"],
    "asynccompactmap": [
        "_$ss23AsyncCompactMapSequenceV8IteratorV4next9isolationq_SgScA_pSgYi_tYa7FailureQzYKF"],
    "asyncprefixwhile": [
        "_$ss24AsyncPrefixWhileSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF"],
    "asyncnested": [
        "_$ss19AsyncFilterSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF",
        "_$ss16AsyncMapSequenceV8IteratorV4next9isolationq_SgScA_pSgYi_tYa7FailureQzYKF",
        "_$ss20AsyncFlatMapSequenceV8IteratorV4next9isolation7ElementQy_SgScA_pSgYi_tYa7FailureQzYKF"],
    "iterator.default": [ISO_NEXT_DEFAULT],
    "iterator.requirement": [ISO_NEXT_THUNK, ISO_NEXT_DEFAULT],
    "avload": [
        "_$sSo29AVAsynchronousKeyValueLoadingP12AVFoundationE4load_9isolationqd__AC15AVAsyncPropertyCyxqd__G_ScA_pSgYitYaKlF"],
    "rotate.spy": [ISO_NEXT_THUNK, ISO_NEXT_DEFAULT],
}
# The only families run against the rotate layer: its member stand-in answers every call with the
# same element, which would never end a loop.
ROTATE_ONLY = ["spy", "rotate.spy"]
ANSWERS = {"pack", "os-moved", "alias", "shuffle", "rotate"}
GENERATED = {"alias", "shuffle", "rotate"}

INFO_PLIST = """<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>CFBundleExecutable</key><string>fwdprobe</string>
	<key>CFBundleIdentifier</key><string>com.oslift.fwdprobe</string>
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
    sdk = sh(["xcrun", "--sdk", "iphoneos", "--show-sdk-path"]).strip()
    clang = ["xcrun", "--sdk", "iphoneos", "clang"]
    probe = os.path.join(ROOT, "tools", "fwdprobe")
    ondev = os.path.join(ROOT, "shim", "ondevice")
    o = lambda name: os.path.join(out, name)
    sh(clang + ["-arch", "arm64", "-miphoneos-version-min=17.0", "-c",
                os.path.join(probe, "spy.S"), "-o", o("spy.o")])
    sh(clang + ["-arch", "arm64", "-miphoneos-version-min=17.0", "-O1", "-c",
                os.path.join(ROOT, "shim", "layer_binds.c"), "-o", o("binds.o")])
    swift = ["xcrun", "--sdk", "iphoneos", "swiftc", "-sdk", sdk, "-target", "arm64-apple-ios17.0",
             "-swift-version", "5", "-Onone", "-parse-as-library", "-module-name", "fwdprobe",
             "-Xfrontend", "-disable-availability-checking"]
    sh(swift + ["-c", os.path.join(probe, "fwdprobe.swift"), "-o", o("fwdprobe.o")])
    objs = [o("fwdprobe.o"), o("spy.o"), o("binds.o")]
    sh(swift + objs + ["-o", o("fwdprobe"), "-Xlinker", "-flat_namespace"])
    sh(swift + objs + ["-o", o("fwdprobe-twolevel")])
    sh(clang + ["-arch", "arm64", "-miphoneos-version-min=15.0", "-dynamiclib",
                "-install_name", ROTATESPY, os.path.join(probe, "rotatespy.S"),
                "-o", o("fwdprobe-rotatespy.dylib")])
    # Built as the shipped generators are: mklayer arm64 alone, since it dlopens the pack, which
    # is arm64 alone (tweaks/OSLift/Makefile); osliftgap fat, running its arm64e slice.
    tools = ["-arch", "arm64", "-arch", "arm64e", "-miphoneos-version-min=15.0", "-O2"]
    # mklayer.c and its units, mklayer_*.c, as the package's Makefile takes them.
    sh(clang + ["-arch", "arm64", "-miphoneos-version-min=15.0", "-O2",
                "-I", ondev, *sorted(glob.glob(os.path.join(ondev, "mklayer*.c"))),
                os.path.join(ondev, "codesign.c"), os.path.join(ondev, "abirewrite.c"),
                os.path.join(ondev, "exporttrie.c"),
                "-lz", "-o", o("fwd-mklayer")])
    sh(clang + tools + ["-I", os.path.join(ROOT, "dyldhook"), os.path.join(ondev, "osliftgap.c"),
                        os.path.join(ROOT, "dyldhook", "oslift_needslift.c"),
                        "-framework", "CoreFoundation", "-o", o("fwd-osliftgap")])
    # trylayer with the pack's binder and helpers, which a built result's stub calls.
    sh(clang + ["-arch", "arm64", "-miphoneos-version-min=15.0", "-O1",
                os.path.join(ondev, "trylayer.c"), os.path.join(ROOT, "shim", "layer_binds.c"),
                os.path.join(ROOT, "shim", "layer_helpers.c"), f"-L{sdk}/usr/lib/swift",
                "-lswiftCore", "-o", o("fwd-trylayer")])
    with open(o("Info.plist"), "w") as f:
        f.write(INFO_PLIST)


def imports(path):
    names = set()
    for line in sh(["xcrun", "dyld_info", "-imports", path]).splitlines():
        parts = line.split()
        if len(parts) >= 2 and parts[0].startswith("0x"):
            names.add(parts[1])
    return names


def report(path):
    with open(path) as f:
        return json.load(f)["symbols"]


def runnable(rep, family):
    return all(rep.get(s, {}).get("outcome") in ANSWERS for s in FAMILIES[family])


def mklayer(out, name, gap, extra, env=""):
    status, text = runprobe(os.path.join(out, "fwd-mklayer"),
                            [f"{DEV}/layer-{name}.dylib", "--derive-standins",
                             "--protocols", "--objc-classes", "--alias", REEXPORTS,
                             "--libs", f"{DEV}/libs.txt", "--cdhash", f"{DEV}/layer-{name}.cdhash",
                             "--report", f"{DEV}/report-{name}.json", *extra], env, gap)
    with open(os.path.join(out, f"mklayer-{name}.log"), "w") as f:
        f.write(text)
    if status:
        sys.exit(f"mklayer {name} failed ({status}):\n{text}")
    local = os.path.join(out, f"report-{name}.json")
    get(f"{DEV}/report-{name}.json", local)
    sudo(f"jbctl trustcache add $(cat {DEV}/layer-{name}.cdhash)")
    return report(local), text


def outcome_line(text, family):
    got = [l for l in text.splitlines() if l.startswith(family + ": ")]
    return got[0][len(family) + 2:] if got else None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("families", nargs="*", help="default: every family")
    ap.add_argument("--out", help="where to build; default a new temporary directory")
    ap.add_argument("--keep", action="store_true", help="leave the device directory in place")
    ap.add_argument("--pack", help="a pack built here to use instead of the installed one")
    args = ap.parse_args()
    if args.pack and not os.path.exists(args.pack):
        sys.exit(f"no pack at {args.pack}")
    global PACK
    if args.pack:
        PACK = f"{DEV}/liboslift.dylib"
    families = args.families or list(FAMILIES)
    out = args.out or tempfile.mkdtemp(prefix="fwdprobe.")
    os.makedirs(out, exist_ok=True)

    build(out)
    flat = imports(os.path.join(out, "fwdprobe"))
    two = imports(os.path.join(out, "fwdprobe-twolevel"))
    if flat != two:
        sys.exit(f"the flat and two-level probes import different symbols: "
                 f"{sorted(flat ^ two)[:8]}")
    print(f"built in {out}: the flat and two-level probes import the same {len(flat)} symbols")

    # A fresh directory every run. The kernel keeps a file's code signature with its vnode, so a
    # layer rewritten in place under a name loaded before is killed at load against the old one --
    # which a second run here did to every process that inserted it.
    ssh(f"rm -rf {DEV} && mkdir -p {DEV}/fwdprobe.app")
    # A dylib under /var/jb loads on its ad hoc signature, which mkshim gave it.
    if args.pack:
        put(args.pack, PACK)
    put(os.path.join(out, "Info.plist"), f"{DEV}/fwdprobe.app/Info.plist")
    # osliftgap reads the bundle's executable by its Info.plist name, so the twolevel build goes
    # in under the name the plist gives it.
    put(os.path.join(out, "fwdprobe-twolevel"), f"{DEV}/fwdprobe.app/fwdprobe")
    status, text = runprobe(os.path.join(out, "fwd-osliftgap"),
                            [f"{DEV}/fwdprobe.app", "--gap", f"{DEV}/gap.txt",
                             "--libs", f"{DEV}/libs.txt"])
    if status:
        sys.exit(f"osliftgap failed ({status}):\n{text}")
    gap = os.path.join(out, "gap.txt")
    get(f"{DEV}/gap.txt", gap)
    print(f"gap: {sum(1 for l in open(gap) if l.strip())} symbols")

    put(os.path.join(out, "fwdprobe-rotatespy.dylib"), ROTATESPY)
    sudo(f"ldid -S {ROTATESPY} && for h in $(ldid -h {ROTATESPY} | sed -n s/^CDHash=//p); do "
         f"jbctl trustcache add $h; done")

    reports, logs = {}, {}
    reports["own"], logs["own"] = mklayer(out, "own", gap, [])
    reports["pack"], logs["pack"] = mklayer(out, "pack", gap, ["--provided-by", PACK], PACK_PATHS)
    suppress = sorted(s for s, r in reports["own"].items() if r["outcome"] in GENERATED)
    gap_syms = [l.strip() for l in open(gap) if l.strip()]
    suppress += [s for s in gap_syms if s.endswith(("YKFTj", "YKFTjTu"))]
    with open(os.path.join(out, "suppress.txt"), "w") as f:
        f.write("".join(s + "\n" for s in sorted(set(suppress))))
    put(os.path.join(out, "suppress.txt"), f"{DEV}/suppress.txt")
    reports["both"], logs["both"] = mklayer(out, "both", gap,
                                            ["--provided-by", PACK, "--suppress",
                                             f"{DEV}/suppress.txt"], PACK_PATHS)
    reports["rotate"], logs["rotate"] = mklayer(out, "rotate", gap, ["--provided-by", ROTATESPY])
    configs = ("own", "pack", "both", "rotate")
    for name in configs:
        # mklayer's forwarder lines, each with the indented line after it that says why or where.
        fwd, follow = [], False
        for line in logs[name].splitlines():
            if line.lstrip().startswith(("shuffle", "rotate", "alias, nothing", "not forwarded",
                                         "forwarders written", "answered here")):
                fwd.append(line)
                follow = True
            elif follow and line.startswith("      "):
                fwd.append(line)
            else:
                follow = False
        print(f"\n== mklayer {name}\n" + "\n".join(fwd))

    inserted = {"own": f"{DEV}/layer-own.dylib",
                "pack": f"{DEV}/layer-pack.dylib:{PACK}",
                "both": f"{DEV}/layer-both.dylib:{PACK}",
                # The pack too, for its answers to the Failure associated type the probe's own
                # generic caller asks for; the stand-in is ahead of it, so the member is the
                # stand-in's.
                "rotate": f"{DEV}/layer-rotate.dylib:{ROTATESPY}:{PACK}"}
    for name in configs:
        status, text = runprobe(os.path.join(out, "fwd-trylayer"),
                                [f"{DEV}/layer-{name}.dylib", f"{DEV}/report-{name}.json"],
                                "" if name == "own" else PACK_PATHS, gap)
        tail = [l for l in text.splitlines() if l and not l.startswith("[oslift]")]
        print(f"\n== trylayer {name} (exit {status})\n" + "\n".join(tail[-14:]))

    results = {}
    for name in configs:
        wanted = [f for f in families if f in ROTATE_ONLY] if name == "rotate" else \
                 [f for f in families if f != "rotate.spy"]
        run = [f for f in wanted if runnable(reports[name], f)]
        skipped = [f for f in wanted if f not in run]
        env = f"DYLD_INSERT_LIBRARIES={inserted[name]}" + ("" if name == "own" else " " + PACK_PATHS)
        lines = {}
        # One process per family, so a crash in one is that family's result and not the rest's.
        for fam in run:
            status, text = runprobe(os.path.join(out, "fwdprobe"), [fam], env)
            line = outcome_line(text, fam)
            lines[fam] = line if line is not None and status == 0 else f"FAILED (exit {status})"
        results[name] = lines
        print(f"\n== probe against layer {name}")
        for fam in run:
            print(f"   {fam:24} {lines[fam]}")
        if skipped:
            print(f"   not run, a symbol has no answer: {', '.join(skipped)}")

    print("\n== compared with the pack")
    bad = 0
    # The spy is the register layout every count in mklayer rests on, so a role it did not find
    # where expected fails the run whatever else matched.
    for name in configs:
        spy = results[name].get("spy")
        if spy is not None and ("NOT" in spy or spy.startswith("FAILED")):
            bad += 1
            print(f"   {name:6} {'spy':24} {'':8} the layout is not the one mklayer counts with")
    for name in ("own", "both"):
        for fam in families:
            if fam not in results[name] or fam not in results["pack"]:
                continue
            gen = {reports[name].get(s, {}).get("outcome") for s in FAMILIES[fam]} & GENERATED
            if not gen:
                continue
            mine, theirs = results[name][fam], results["pack"][fam]
            if mine == theirs and mine.startswith("FAILED"):
                verdict = "fails with the pack's own forward as well"
            elif mine == theirs:
                verdict = "same"
            else:
                verdict = "DIFFERENT"
                bad += 1
            print(f"   {name:6} {fam:24} {'/'.join(sorted(gen)):8} {verdict}")
    spied = results["rotate"].get("rotate.spy")
    if spied is not None:
        direct, _, through = spied.partition("; through the thunk: ")
        direct = direct.removeprefix("direct: ")
        through = through.split(";")[0]
        ok = direct == through and "NOT" not in spied
        bad += not ok
        print(f"   rotate {'rotate.spy':24} {'rotate':8} "
              f"{'the member is handed the same through the thunk as directly' if ok else 'DIFFERENT'}")
    if not args.keep:
        ssh(f"rm -rf {DEV}")
    print(f"\n{'every generated forwarder checked out' if not bad else f'{bad} did not'}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

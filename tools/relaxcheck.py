#!/usr/bin/env python3
"""usage: relaxcheck.py [--brief] [--cache VERSION=PATH ...] [--dylib VERSION=PATH ...]

Whether the pack's patches to the Swift runtime still find their sites, on every OS the package
supports, without a device.

shim/swift_witness_patch.c rewrites a few instructions of the running OS's libswiftCore at load,
found by instruction shape (shim/swift_witness_scan.h). The shapes were read off 17.0 and then
16.5, and are the most version-sensitive thing oslift ships: a shape that stops matching costs a
lifted app its launch with a fatalError and nothing in the build says so, and one that matches
the wrong code is worse. So this builds tools/tryrelax.c -- the scans exactly as the shim compiles
them, with the host's clang -- runs it over each OS's libswiftCore, and holds the answer to the
sites a person read in that OS's disassembly:

  - every site found exactly once, at the address recorded below for that build, leading where it
    was read to lead, writing what it was read to write;
  - a relaxation that recognises its site as one it must not patch says so, and that too is
    recorded per OS, so a change in either direction is a change this reports.

A libswiftCore whose UUID is not below is still checked for shape -- one bound check, a kind
check, three lookup sites, one demangler loop, one override slot -- and named as unread. Exits nonzero on any
difference. mkshim runs it
before it builds the pack. An OS whose cache is not on this machine is said to be unchecked; the
caches are extracted firmware and not in git.
"""
import argparse
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, ".."))
SHIM = os.path.join(ROOT, "shim")
OUT = os.path.join(ROOT, "build", "relaxcheck")
SWIFT_CORE = "/usr/lib/swift/libswiftCore.dylib"

# The shared caches, relative to a checkout: the device's own OS and the two older ones the package
# declares (control's `firmware (>= 15.0)`). libswiftCore is the same image in every device's cache
# for one build, which is why 16.5's can come from an iPhone14,2 restore image.
CACHES = [
    ("15.0", "19A346", "work/dsc-15.0/dyld_shared_cache_arm64e"),
    ("16.5", "20F66", "work/20F66__iPhone14,2/dyld_shared_cache_arm64e"),
    ("17.0", "21A329", "work/dsc-17.0/dyld_shared_cache_arm64e"),
]

# The rows of the report, in the order the shim's constructor patches them. Each is one scan's
# answer, or one site of it.
SITES = [
    ("witness", 0, "bound check", "instantiateWitnessTable: an unplaced requirement descriptor "
                                  "is skipped as a NULL one is"),
    ("anchor", 0, "kind check", "_checkGenericRequirements, which the three lookup sites are "
                                "found relative to"),
    ("lookup", 0, "subject", "a requirement's subject type that fails to resolve is null"),
    ("lookup", 1, "same-type", "the other side of a same-type requirement"),
    ("lookup", 2, "base class", "a base-class requirement's class"),
    ("demangle", 0, "operator loop", "Demangler::demangleType: a name read only partway fails "
                                     "as an unreadable one does, not as the last type read"),
    ("override", 0, "lookup slot", "swift_getTypeByMangledName's own override, which the shim "
                                   "fills so every lookup passes it first"),
    ("sametype", 0, "kind check", "OSLIFT_PATCH=sametype only: plain same-type requirements "
                                  "skipped"),
]

# Scans whose site the shim patches only when exactly one sequence matches.
UNIQUE = ("witness", "demangle")

# What a scan answers on an OS where the relaxation recognises its site and declines it.
INAPPLICABLE = "inapplicable"

# Each build's sites, as read in `ipsw dyld disass --vaddr` on that cache: (site, target, words
# written). The site is the word the shim's log names, the target where the rewritten branch now
# leads, and the anchor's second field how many kind checks the text has -- the first is used.
#
# witness   15.0: cbz x1 / subs x11,x1,x14 / ccmp x15,x1,#0,cs / b.ls, and 16.5 the same with x0,
#           x12 and x10; 17.0 has the operands the other way round and b.hs. Each target is the
#           loop's increment (`add x4, x4, #0x8` on 15.0), the one the NULL descriptor's cbz takes,
#           and the branch it replaces went to the fatalError "generic witness table at %p contains
#           out-of-bounds requirement descriptor".
# anchor    and w8,w8,#0x1f / cmp w8,#N / ccmp w8,#0x1f,#4,cs / b.ne "unknown kind": N is 4 on 15.0
#           and 16.5 and 5 on 17.0, which has SameShape. 17.0's second kind check, 0x181575228, is
#           the pack-requirement path 0x16c further into the same function; anchored on either, the
#           span holds the same three sites.
# lookup    ldrh/cbz/cmp #1 on the TypeLookupErrorOr tag after each lookup's blraa. The b.ne form
#           becomes nop / b <mov xN, #0>, the b.eq form (17.0's same-type arm) loses its b.eq and
#           falls into the mov. 17.0's span has a fourth tag test, 0x1815765d4, whose two outcomes
#           are neither the null path; it is left alone, as it always was.
# demangle  Demangler::demangleType, the same code on all three: `bl demangleOperator / cbz x0`
#           to the pop after the loop (`ldr w8, [x19, #0x60] / cbz w8 / sub w8, w8, #1`), whose
#           empty case is `ldp x2, x3, [x19, #0x38] / mov x0, x19 / mov w1, #Suffix / bl
#           createNode` -- Suffix 0xbe on 15.0, 0xc8 on 16.5, 0xd2 on 17.0. The cbz is retargeted
#           at that ldp, one word.
# override  The Override static of swift_getTypeByMangledName's compatibility-override wrapper, which
#           the shim writes rather than any text: `mov x2, #0 / bl swift_once / adrp x8 / ldr x26,
#           [x8, #lo]`, the site being that ldr, then `adrp x16 / add x16 / paciza x16 / mov x6,
#           x16` naming the implementation, the target, and `blraaz x26`. getTypeByMangledNode's
#           wrapper is the same code, so each OS has two candidates; the one whose implementation
#           calls demangleType is the one. The slots are the statics nm names
#           __ZZ26swift_getTypeByMangledNameE8Override on 16.5 and 17.0; on 15.0 the wrapper is a
#           C++ function and its static unnamed, read off its disassembly (adrp 0x1d9a8b000, #0xf48).
# sametype  17.0 only. On 15.0 and 16.5 the unknown-kind block stores its error and branches to
#           _checkGenericRequirements' epilogue (`ldp fp, lr` ... `retab`, 0x1851302a4 on 15.0,
#           0x18114f508 on 16.5): the loop and the check are one function there, and entering that
#           with the flag clear would return "satisfied" for every requirement still unchecked.
EXPECTED = {
    "15.0": {
        "uuid": "72FA4715-BAB9-3962-8897-857FE8953DDC",
        "witness": [(0x185115084, 0x185115024, "54fffd09")],
        "anchor": (0x18512f680, 1),
        "lookup": [(0x18512f858, 0x18512f8b4, "d503201f 14000014"),
                   (0x18512fd34, 0x18512fd98, "d503201f 14000016"),
                   (0x18512ff4c, 0x18512ffb4, "d503201f 14000017")],
        "demangle": [(0x18513f524, 0x18513f564, "b4000200")],
        "override": [(0x185120660, 0x185123b4c, "slot 0x1d9a8bf48")],
        "sametype": INAPPLICABLE,
    },
    "16.5": {
        "uuid": "A4BFC1B8-03AE-323B-A302-D8832F75642A",
        "witness": [(0x18112ebec, 0x18112eb8c, "54fffd09")],
        "anchor": (0x18114e8dc, 1),
        "lookup": [(0x18114eab4, 0x18114eb10, "d503201f 14000014"),
                   (0x18114ef90, 0x18114f06c, "d503201f 14000034"),
                   (0x18114f1b0, 0x18114f20c, "d503201f 14000014")],
        "demangle": [(0x181160264, 0x1811602a4, "b4000200")],
        "override": [(0x18113cacc, 0x181141498, "slot 0x1dd979158")],
        "sametype": INAPPLICABLE,
    },
    "17.0": {
        "uuid": "CB3695A9-084B-3283-AC6C-5BA8F46FF6C1",
        "witness": [(0x18154fa7c, 0x18154fa20, "54fffd22")],
        "anchor": (0x1815750bc, 2),
        "lookup": [(0x1815753cc, 0x181575440, "d503201f 1400001a"),
                   (0x181575ef0, 0x181575f00, "d503201f"),
                   (0x1815760dc, 0x181576140, "d503201f 14000016")],
        "demangle": [(0x18158ae20, 0x18158ae60, "b4000200")],
        "override": [(0x18155e288, 0x181562d6c, "slot 0x1d9453260")],
        "sametype": [(0x1815750bc, 0x1815758c8, "7100051f 54000061 390042bf 14000200")],
    },
}

# How many sites each scan has on any build, read or not. Anything else is a shape nobody has
# looked at.
SHAPE = {"witness": 1, "lookup": 3, "demangle": 1, "override": 1, "sametype": 1}


# The main checkout's root, when this is a git worktree of it: work/ is untracked and so exists
# only there.
def checkout_roots():
    roots = [ROOT]
    try:
        common = subprocess.run(["git", "-C", ROOT, "rev-parse", "--git-common-dir"],
                                capture_output=True, text=True).stdout.strip()
    except OSError:
        common = ""
    if common:
        main = os.path.normpath(os.path.join(ROOT, common, ".."))
        if main != ROOT:
            roots.append(main)
    return roots


def find_cache(rel):
    for root in checkout_roots():
        path = os.path.join(root, rel)
        if os.path.isfile(path):
            return path
    return None


# libswiftCore out of a cache, kept in build/ and taken again when the cache is newer or another
# one, which `source` beside it records.
def extract(version, cache):
    out = os.path.join(OUT, version)
    dylib = os.path.join(out, "libswiftCore.dylib")
    source = os.path.join(out, "source")
    try:
        same = open(source).read() == cache
    except OSError:
        same = False
    if same and os.path.isfile(dylib) and os.path.getmtime(dylib) >= os.path.getmtime(cache):
        return dylib, None
    os.makedirs(out, exist_ok=True)
    # --force, or ipsw keeps a file already there and says it succeeded.
    try:
        p = subprocess.run(["ipsw", "dyld", "extract", cache, SWIFT_CORE, "-o", out, "--force"],
                           capture_output=True, text=True)
    except OSError as e:
        return None, f"ipsw: {e}"
    if p.returncode != 0 or not os.path.isfile(dylib):
        return None, f"ipsw dyld extract failed: {(p.stderr or p.stdout).strip()[-300:]}"
    with open(source, "w") as f:
        f.write(cache)
    return dylib, None


def build_harness():
    exe = os.path.join(OUT, "tryrelax")
    os.makedirs(OUT, exist_ok=True)
    p = subprocess.run(["xcrun", "clang", "-O1", "-Wall", "-Wextra", "-I", SHIM, "-o", exe,
                        os.path.join(HERE, "tryrelax.c")], capture_output=True, text=True)
    if p.returncode != 0:
        sys.exit(f"tryrelax.c does not build:\n{p.stderr}")
    return exe


# tryrelax's report, one image: {"uuid":, scan: {"candidates":, "rewrites":, "anchors":,
# "anchor":, "inapplicable":, "why":, "sites": [(site, target, words)]}}.
def parse(text):
    image = {}
    for line in text.splitlines():
        parts = line.split()
        if not parts:
            continue
        if parts[0] == "uuid":
            image["uuid"] = parts[1]
        elif parts[0] in SHAPE and parts[1] == "site":
            # <scan> site A target B writes C w0 [w1 ...]
            image[parts[0]]["sites"].append((int(parts[2], 16), int(parts[4], 16),
                                             " ".join(parts[7:])))
        elif parts[0] in SHAPE:
            fields = line.split(" why ", 1)
            words = fields[0].split()
            scan = {"why": fields[1] if len(fields) > 1 else "", "sites": [],
                    "inapplicable": INAPPLICABLE in words, "anchors": 0, "anchor": None}
            for key in ("candidates", "rewrites", "anchors"):
                if key in words:
                    scan[key] = int(words[words.index(key) + 1])
            if "anchor" in words:
                scan["anchor"] = int(words[words.index("anchor") + 1], 16)
            image[parts[0]] = scan
    return image


def verdict(n, at):
    if n == 0:
        return "not found"
    if n == 1:
        return f"once {at:#x}"
    return f"ambiguous ({n})"


# One OS: a cell per row of SITES, and the differences from what was read there.
def judge(version, image):
    want = EXPECTED.get(version)
    pinned = want is not None and want["uuid"] == image.get("uuid")
    cells, bad = [], []
    for scan_name, index, label, _what in SITES:
        name = "lookup" if scan_name == "anchor" else scan_name
        scan = image.get(name)
        if scan is None:
            cells.append("no report")
            bad.append(f"{scan_name} {label}: tryrelax reported nothing")
            continue
        if scan_name == "anchor":
            n, at = scan["anchors"], scan["anchor"]
            cells.append("not found" if not n else
                         f"once {at:#x}" if n == 1 else f"{n}, first {at:#x}")
            if not n:
                bad.append(f"kind check not found: {scan['why']}")
            elif pinned and (at, n) != want["anchor"]:
                bad.append(f"kind check: {n} at {at:#x}, read as {want['anchor'][1]} at "
                           f"{want['anchor'][0]:#x}")
            continue
        sites = scan["sites"]
        if scan["inapplicable"]:
            cells.append("n/a, recognised")
            if pinned and want[name] != INAPPLICABLE:
                bad.append(f"{name}: declined ({scan['why']}), where it was read to patch")
            continue
        if name in UNIQUE and scan["candidates"] > 1:
            cells.append(f"ambiguous ({scan['candidates']})")
            bad.append(f"{name}: {scan['candidates']} candidates; the shim patches none")
            continue
        if index >= len(sites):
            cells.append("not found")
        elif name == "lookup":
            cells.append(f"once {sites[index][0]:#x}")
        else:
            cells.append(verdict(len(sites), sites[index][0]))
        if index != 0:
            continue
        got = ", ".join(f"{s:#x}->{t:#x} [{w}]" for s, t, w in sites) or f"none ({scan['why']})"
        if not pinned:
            if len(sites) != SHAPE[name]:
                bad.append(f"{name}: {len(sites)} site(s) where every OS read has "
                           f"{SHAPE[name]}: {got}")
        elif want[name] == INAPPLICABLE:
            bad.append(f"{name}: {got}, where it was read to recognise its site and decline")
        elif sites != want[name]:
            read = ", ".join(f"{s:#x}->{t:#x} [{w}]" for s, t, w in want[name])
            bad.append(f"{name}: {got}; read as {read}")
    return cells, bad, pinned


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cache", action="append", default=[], metavar="VERSION=PATH",
                    help="a shared cache to check, beside or instead of the ones in work/")
    ap.add_argument("--dylib", action="append", default=[], metavar="VERSION=PATH",
                    help="an already extracted libswiftCore")
    ap.add_argument("--brief", action="store_true", help="one line per OS, for mkshim")
    args = ap.parse_args()

    inputs = []
    overrides = {}
    for spec in args.cache + args.dylib:
        version, _, path = spec.partition("=")
        if not path:
            ap.error(f"{spec}: want VERSION=PATH")
        overrides[version] = (spec in args.dylib, os.path.abspath(path))
    builds = {v: b for v, b, _rel in CACHES}
    versions = [v for v, _b, _rel in CACHES] + [v for v in overrides if v not in builds]
    unchecked = []
    for version in versions:
        if version in overrides:
            is_dylib, path = overrides[version]
            if not os.path.isfile(path):
                sys.exit(f"{version}: no such file {path}")
            if is_dylib:
                inputs.append((version, path))
                continue
            cache = path
        else:
            cache = find_cache(dict((v, rel) for v, _b, rel in CACHES)[version])
            if not cache:
                unchecked.append((version, "no shared cache in work/"))
                continue
        dylib, why = extract(version, cache)
        if not dylib:
            unchecked.append((version, why))
            continue
        inputs.append((version, dylib))

    failed = 0
    if inputs:
        exe = build_harness()
        p = subprocess.run([exe] + [d for _v, d in inputs], capture_output=True, text=True)
        if p.returncode != 0:
            sys.exit(f"tryrelax failed:\n{p.stderr}")
        blocks = [b for b in p.stdout.split("\nimage ") if b.strip()]
        if len(blocks) != len(inputs):
            sys.exit(f"tryrelax reported {len(blocks)} image(s) for {len(inputs)}")
        table = []
        for (version, dylib), block in zip(inputs, blocks):
            image = parse(block)
            cells, bad, pinned = judge(version, image)
            table.append((version, cells, bad, pinned, image.get("uuid", "?")))
            failed += bool(bad)

        if args.brief:
            for version, cells, bad, pinned, uuid in table:
                state = ("every site as read" if pinned else
                         f"unread build {uuid}: shapes only") if not bad else "FAILED"
                name = f"{version} {builds.get(version, '')}".strip()
                print(f"  relaxcheck {name}: {state}")
                for line in bad:
                    print(f"      {line}")
        else:
            heads = [f"{v} {builds.get(v, '')}".strip() for v, *_rest in table]
            width = max(22, max(len(c) for _v, cells, *_r in table for c in cells) + 2)
            print(f"{'':24}" + "".join(f"{h:<{width}}" for h in heads))
            for row, (scan_name, _index, label, _what) in enumerate(SITES):
                print(f"{scan_name:9}{label:15}" +
                      "".join(f"{cells[row]:<{width}}" for _v, cells, *_r in table))
            print()
            for scan_name, _index, label, what in SITES:
                print(f"  {scan_name} {label}: {what}")
            print()
            for version, cells, bad, pinned, uuid in table:
                if not pinned:
                    print(f"{version}: libswiftCore {uuid} is not a build whose sites were read; "
                          f"checked for shape only. Read each site in its disassembly before "
                          f"adding it to EXPECTED.")
                for line in bad:
                    print(f"{version}: {line}")
    for version, why in unchecked:
        print(f"  relaxcheck {version}: not checked, {why}")
    if failed:
        print("the Swift runtime relaxations do not find what was read on every OS")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())

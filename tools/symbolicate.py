#!/usr/bin/env python3
"""symbolicate.py [log] [--cache <dyld_shared_cache_arm64e>] -- the last fault report, with names.

A cache file on disk, not the device's: only the `.symbols` subcache beside one can be walked
from an address back to a name, where the cache mapped on a phone has an export trie and cannot.
"""
import argparse
import bisect
import gzip
import json
import os
import re
import subprocess
import sys

# `SwiftUI+0x18fc444`, `libswiftCore.dylib+0x4c0fc`.
REFERENCE = re.compile(r"\b([A-Za-z_][A-Za-z0-9_.+-]*?)\+0x([0-9a-fA-F]+)\b")
# A frame line: the absolute address and the image offset for the same place, which give the slide.
ANCHOR = re.compile(r"(0x[0-9a-fA-F]{6,})\s+([A-Za-z_][A-Za-z0-9_.+-]*?)\+0x([0-9a-fA-F]+)\b")
BARE = re.compile(r"\b0x[0-9a-fA-F]{8,}\b")
FAULT = "fatal signal"
# How far before an address its symbol may start and still be its name. Without a limit, an
# address from the app or the shim takes the last symbol of the last cache image.
MAX_DELTA = 0x100000
DEFAULT_CACHE = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                              "..", "work", "dsc-17.0",
                                              "dyld_shared_cache_arm64e"))
DEFAULT_LOG = os.path.join(os.environ.get("TMPDIR", "/tmp"), "oslift-run.log")


def run(args):
    return subprocess.run(args, capture_output=True, text=True).stdout


class Cache:
    """One shared cache on disk, with each image's base and symbols read out of it once."""

    def __init__(self, path):
        self.path = path
        self.dir = os.path.join(os.path.dirname(path) or ".", ".symcache")
        os.makedirs(self.dir, exist_ok=True)
        self.images = self._image_paths()
        self.loaded = {}

    def _cached(self, name, build):
        at = os.path.join(self.dir, name.replace("/", "_") + ".json.gz")
        if os.path.exists(at) and os.path.getmtime(at) >= os.path.getmtime(self.path):
            with gzip.open(at, "rt") as f:
                return json.load(f)
        value = build()
        with gzip.open(at, "wt") as f:
            json.dump(value, f)
        return value

    def _image_paths(self):
        def build():
            paths = {}
            for line in run(["ipsw", "dyld", "info", "--dylibs", self.path]).splitlines():
                m = re.search(r"(/[\w./+-]+)\s*$", line)
                if m:
                    paths.setdefault(os.path.basename(m.group(1)), m.group(1))
            return paths

        return self._cached("@images", build)

    def image(self, leaf):
        """({addrs}, {names}, unslid base) for one image, or None."""
        if leaf in self.loaded:
            return self.loaded[leaf]
        path = self.images.get(leaf) or self.images.get(leaf + ".dylib")
        if not path:
            self.loaded[leaf] = None
            return None

        def build():
            base = 0
            for line in run(["ipsw", "dyld", "macho", self.path, path, "--loads"]).splitlines():
                m = re.search(r"addr=(0x[0-9a-f]+)-0x[0-9a-f]+.*__TEXT\s*$", line)
                if m:
                    base = int(m.group(1), 16)
                    break
            syms = []
            for line in run(["ipsw", "dyld", "symaddr", self.path, "--image", path]).splitlines():
                if not line.startswith("0x"):
                    continue
                addr, _, rest = line.partition(":")
                # `(kind) _name image`, tab-separated for a private symbol and space-separated
                # for a public one, so the kind is stripped by shape rather than by column.
                rest = re.sub(r"^\s*\([^)]*\)", "", rest).split()
                if rest:
                    syms.append((int(addr, 16), rest[0]))
            syms.sort()
            return {"base": base, "addrs": [a for a, _ in syms], "names": [n for _, n in syms]}

        value = self._cached(path, build)
        self.loaded[leaf] = value if value["base"] else None
        return self.loaded[leaf]


def demangle(names):
    """{mangled: demangled} in one call, because one process per name is most of the runtime."""
    want = sorted({n for n in names if n.lstrip("_").startswith("$s")})
    if not want:
        return {}
    out = subprocess.run(["xcrun", "swift-demangle", "--compact"],
                         input="\n".join(n.lstrip("_") for n in want),
                         capture_output=True, text=True).stdout.splitlines()
    return {n: d for n, d in zip(want, out) if d and d != n.lstrip("_")}


class Namer:
    def __init__(self, cache):
        self.cache = cache
        self.merged = []
        self.learned = set()
        self.slide = None

    def learn(self, leaf):
        img = self.cache.image(leaf)
        if img and leaf not in self.learned:
            self.learned.add(leaf)
            self.merged = sorted(self.merged + list(zip(img["addrs"], img["names"])))
        return img

    def nearest(self, unslid):
        i = bisect.bisect_right(self.merged, unslid, key=lambda pair: pair[0]) - 1
        if i < 0:
            return None
        addr, name = self.merged[i]
        delta = unslid - addr
        return None if delta > MAX_DELTA else (name, delta)

    def place(self, leaf, offset):
        """A name for an image-relative reference, which needs no slide."""
        img = self.learn(leaf)
        return self.nearest(img["base"] + offset) if img else None

    def absolute(self, addr):
        return None if self.slide is None else self.nearest(addr - self.slide)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("log", nargs="?", default=DEFAULT_LOG)
    ap.add_argument("--cache", default=DEFAULT_CACHE)
    args = ap.parse_args()
    if not os.path.exists(args.cache):
        sys.exit(f"no cache at {args.cache}: copy one off the device, or pass --cache")

    with open(args.log, "rb") as f:
        lines = f.read().decode("utf-8", "replace").splitlines()
    starts = [i for i, line in enumerate(lines) if FAULT in line]
    if not starts:
        sys.exit("no fault report in this log")

    namer = Namer(Cache(args.cache))
    start = starts[-1]
    end = next((i for i in range(start + 1, len(lines))
                if not lines[i].startswith("[oslift]")), len(lines))
    report = lines[start:end]

    for line in report:
        m = ANCHOR.search(line)
        if not m:
            continue
        img = namer.learn(m.group(2))
        if img:
            namer.slide = int(m.group(1), 16) - int(m.group(3), 16) - img["base"]
            break

    named = {}
    for line in report:
        for leaf, off in REFERENCE.findall(line):
            got = namer.place(leaf, int(off, 16))
            if got:
                named[(leaf, off)] = got
        if "frames:" in line or re.match(r"\[oslift\]\s+\d+ 0x", line):
            for hit in BARE.findall(line):
                got = namer.absolute(int(hit, 16) & 0xFFFFFFFFFF)
                if got:
                    named[("", hit)] = got

    text = demangle([n for n, _ in named.values()])
    if namer.slide is not None:
        print(f"(cache {args.cache}, slide {namer.slide:#x})")
    for line in report:
        print(line)
        shown = set()
        for (leaf, off), (name, delta) in named.items():
            token = f"{leaf}+0x{off}" if leaf else off
            if token not in line or token in shown:
                continue
            shown.add(token)
            print(f"      {token} = {text.get(name, name)}" + (f" +{delta:#x}" if delta else ""))


if __name__ == "__main__":
    main()

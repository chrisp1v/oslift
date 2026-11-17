#!/usr/bin/env python3
"""checklift.py <Foo.app | macho> [baseline.json.gz] [--flat] -- would dyld bind this bundle?"""
import argparse
import gzip
import json
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from machoimports import dylibs, import_table, is_macho, slices  # noqa: E402

MH_MAGIC_64 = 0xFEEDFACF
SYSTEM_PREFIXES = ("/System/", "/usr/lib/")
# dyld synthesises these rather than binding them to an image
DYLD_PROVIDED = {"dyld_stub_binder", "_dyld_stub_binder", "__tlv_bootstrap"}
DEFAULT_BASELINE = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                                 "..", "baseline", "ios-17.0-full.json.gz"))
SHOWN_PER_FILE = 12


class Resolver:
    def __init__(self, images, aliases):
        self.images, self.aliases, self._cache = images, aliases, {}
        self._all = None
        self._stems = {}
        for k in images:
            self._stems.setdefault(self._stem(k), k)

    @staticmethod
    def _stem(lib):
        return re.sub(r"^(.*/lib[^/.]+)(\.[^/]+)?\.dylib$", r"\1.dylib", lib)

    def canon(self, lib):
        if lib in self.images:
            return lib
        return self.aliases.get(lib) or self._stems.get(self._stem(lib), lib)

    def exports(self, lib, _seen=None):
        lib = self.canon(lib)
        if _seen is None and lib in self._cache:
            return self._cache[lib]
        seen = _seen if _seen is not None else set()
        if lib in seen or lib not in self.images:
            return set()
        seen.add(lib)
        v = self.images[lib]
        out = set(v["exports"])
        for r in v.get("reexports", []):
            out |= self.exports(r, seen)
        if _seen is None:
            self._cache[lib] = out
        return out

    def everything(self):
        """Every symbol any image exports -- what the dyld hook's flat lookup sees."""
        if self._all is None:
            self._all = set()
            for lib in self.images:
                self._all |= self.exports(lib)
        return self._all


def check(path, res, flat=False):
    """[(kind, ordinal_lib, symbol)] of imports that resolve nowhere."""
    buf = bytearray(open(path, "rb").read())
    bad = []
    for base, _ in slices(buf):
        if struct.unpack_from("<I", buf, base)[0] != MH_MAGIC_64:
            continue
        fmt, imps = import_table(buf, base)
        if fmt is None:
            continue
        libs = dylibs(buf, base)
        for _, _, ordinal, weak, sym in imps:
            if sym in DYLD_PROVIDED or ordinal < 0:
                continue
            lib = libs.get(ordinal)
            # A bundle-relative (@rpath) dependency is shipped with the app, so it is not a gap.
            if lib is None or not lib.startswith(SYSTEM_PREFIXES) and not lib.startswith("/var/jb/"):
                continue
            if sym not in (res.everything() if flat else res.exports(lib)):
                bad.append(("weak" if weak else "strong", lib, sym))
    return bad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("target")
    ap.add_argument("baseline", nargs="?", default=DEFAULT_BASELINE)
    ap.add_argument("--flat", action="store_true",
                    help="resolve against every image, as the dyld hook makes dyld do")
    a = ap.parse_args()

    with gzip.open(a.baseline, "rt") as f:
        b = json.load(f)
    res = Resolver(b["images"], b.get("aliases", {}))

    files = ([a.target] if os.path.isfile(a.target)
             else [os.path.join(d, f) for d, _, fs in os.walk(a.target) for f in fs])
    total_strong = total_weak = n = 0
    for p in sorted(files):
        if os.path.islink(p) or not is_macho(p):
            continue
        bad = check(p, res, a.flat)
        strong = [x for x in bad if x[0] == "strong"]
        weak = [x for x in bad if x[0] == "weak"]
        total_strong += len(strong)
        total_weak += len(weak)
        n += 1
        rel = os.path.relpath(p, a.target if os.path.isdir(a.target) else os.path.dirname(p))
        if strong:
            print(f"{rel}: {len(strong)} STRONG unresolved, {len(weak)} weak")
            for _kind, lib, sym in strong[:SHOWN_PER_FILE]:
                print(f"    {lib}  {sym}")
            if len(strong) > SHOWN_PER_FILE:
                print(f"    ... and {len(strong) - SHOWN_PER_FILE} more")
        else:
            print(f"{rel}: ok ({len(weak)} weak unresolved)")
    print(f"\n{n} Mach-Os: {total_strong} strong unresolved, {total_weak} weak unresolved")
    print("LAUNCH-BLOCKING" if total_strong else "no strong gap -- dyld can bind this")
    sys.exit(1 if total_strong else 0)


if __name__ == "__main__":
    main()

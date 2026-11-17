#!/usr/bin/env python3
"""weakcheck.py <bundle-or-macho> [--symbols FILE] -- which absent weak imports are a branch to zero.

A weak import that binds to null is safe only where the caller tests it: a call through a stub
(`adrp`/`ldr`/`br`) tests nothing, so an absent symbol reached that way is a hazard.
"""
import argparse
import json
import os
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from binreader import (Image, adrp_page, fixup_map, is_adrp, is_br, is_cbz,  # noqa: E402
                       is_ldr, ldr_offset, rd, rn)
from machoimports import bundle_machos  # noqa: E402

# How far after the load a null test may sit and still be testing it.
CHECK_WINDOW = 8


def scan(img, slots):
    """(symbols reached through a stub, symbols whose slot is null-tested)."""
    stubbed, checked = set(), set()
    for vmaddr, text in img.code_segments():
        n = len(text) // 4
        words = memoryview(text)[:n * 4].cast("I")
        # The register an adrp wrote, and the slot a later ldr off it names, each kept only until
        # the register is written again.
        page, pending = {}, {}
        for i in range(n):
            w = words[i]
            if is_adrp(w):
                page[rd(w)] = adrp_page(vmaddr + i * 4, w)
                pending.pop(rd(w), None)
                continue
            if is_ldr(w) and rn(w) in page:
                sym = slots.get(page[rn(w)] + ldr_offset(w))
                if sym:
                    pending[rd(w)] = (sym, i)
                else:
                    pending.pop(rd(w), None)
                continue
            if is_br(w) and rn(w) in pending:
                stubbed.add(pending[rn(w)][0])
                continue
            if is_cbz(w) and rd(w) in pending:
                sym, at = pending[rd(w)]
                if i - at <= CHECK_WINDOW:
                    checked.add(sym)
                # The test guards whatever call follows, so this site is done: left tracked, its
                # guarded branch would be charged to the unconditional shape.
                pending.pop(rd(w), None)
                continue
            # Any other write to the register ends what is known about it.
            pending.pop(rd(w), None)
    return stubbed, checked


def survey(bundle, arch="arm64", wanted=None, quiet=False):
    """(called unconditionally, null-tested, referenced at all) across a bundle's Mach-Os,
    cached on its executable: the scan reads every text segment of every Mach-O in it."""
    files = list(bundle_machos(bundle))
    cache = None
    if files:
        st = os.stat(files[0])
        cache_dir = os.path.join(tempfile.gettempdir(), "oslift-weakcheck")
        os.makedirs(cache_dir, exist_ok=True)
        cache = os.path.join(cache_dir, f"{os.path.basename(files[0])}.{arch}."
                                        f"{st.st_size}.{int(st.st_mtime)}.json")
        if os.path.exists(cache):
            with open(cache) as f:
                got = json.load(f)
            out = (set(got["stubbed"]), set(got["checked"]), set(got["seen"]))
            return out if wanted is None else tuple(s & wanted for s in out)

    stubbed, checked, seen = set(), set(), set()
    for i, path in enumerate(files, 1):
        slots = fixup_map(path, arch)
        seen |= set(slots.values())
        if not slots:
            continue
        try:
            img = Image(path, arch)
        except (ValueError, OSError) as e:
            print(f"  !! {path}: {e}", file=sys.stderr)
            continue
        s, c = scan(img, slots)
        stubbed |= s
        checked |= c
        if not quiet:
            print(f"  [{i}/{len(files)}] {os.path.basename(path)}: "
                  f"{len(slots)} slot(s), {len(s)} stubbed, {len(c)} checked", file=sys.stderr)
    if cache:
        with open(cache, "w") as f:
            json.dump({"stubbed": sorted(stubbed), "checked": sorted(checked),
                       "seen": sorted(seen)}, f)
    if wanted is None:
        return stubbed, checked, seen
    return stubbed & wanted, checked & wanted, seen & wanted


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("bundle")
    ap.add_argument("--symbols", help="file of symbol names, one per line; default is all binds")
    a = ap.parse_args()

    wanted = None
    if a.symbols:
        with open(a.symbols) as f:
            wanted = {line.strip() for line in f if line.strip()}

    stubbed, checked, seen = survey(a.bundle, wanted=wanted)
    hazards = sorted(stubbed)
    safe = sorted(checked - stubbed)
    untouched = sorted(seen - stubbed - checked)
    print(f"\ncalled unconditionally -- a null here is a branch to zero ({len(hazards)}):")
    for s in hazards:
        print(f"  {s}{'   (also null-tested somewhere)' if s in checked else ''}")
    print(f"\nnull-tested before use ({len(safe)}):")
    for s in safe:
        print(f"  {s}")
    print(f"\nreferenced but neither stubbed nor tested -- data, not a call ({len(untouched)}):")
    for s in untouched[:40]:
        print(f"  {s}")
    if len(untouched) > 40:
        print(f"  ... and {len(untouched) - 40} more")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Decode a mangled type name out of a Mach-O, resolving every symbolic reference in it.

  mangled.py <Mach-O> <offset>              decode the name at that image offset
  mangled.py <Mach-O> --kind 12             every name in the image using that reference kind
  mangled.py <Mach-O> --unresolvable gap    every name that refers to a symbol this OS lacks
  mangled.py <Mach-O> --newer               every type reference holding HX or HO, the
                                            conformance operators no runtime before Swift 6 reads
"""
import argparse
import glob
import json
import os
import re
import struct
import subprocess
import sys
from collections import defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import binreader  # noqa: E402

# A symbolic reference is a marker byte in this range followed by a 32-bit offset relative to the
# offset's own position.
SYMBOLIC_FIRST = 0x01
SYMBOLIC_LAST = 0x17
SYMBOLIC_SIZE = 5
INDIRECT_CONTEXT = 0x02

KINDS = {
    0x01: ("context descriptor", "direct"),
    0x02: ("context descriptor", "indirect"),
    0x09: ("accessor function", "direct"),
    0x0A: ("unique extended existential shape", "direct"),
    0x0B: ("non-unique extended existential shape", "direct"),
    0x0C: ("objc protocol", "direct"),
}
# iOS 17 ships Swift 5.9, which has no case for 0x0c: a name using it fails to parse at all and
# the lookup returns null.
KNOWN_TO_SWIFT_59 = {0x01, 0x02, 0x09, 0x0A, 0x0B}

# Where mangled names live; a marker byte elsewhere is more likely small data than a reference.
NAME_SECTIONS = ("__swift5_typeref", "__swift5_reflstr", "__const", "__cstring")
SECTION_LINE = re.compile(r"^\s+(?:sectname|segname|addr|size)\s")
NAME_LIMIT = 512
SHOWN_NAMES = 2
SHOWN_HITS = 40

HERE = os.path.dirname(os.path.abspath(__file__))
# A stand-in for a dylib is a file in lib/; one for a framework is a file inside a .framework with
# no extension, so the two are collected by where they are rather than by what they are named.
STANDINS = os.path.join(HERE, "..", "shim", "oslift", "build")
PLAN = os.path.join(HERE, "..", "build", "oslift", "plan.json")


def parse_sections(listing):
    """[(segment, section, addr, size)] from an `otool -l` listing."""
    found, cur = [], {}
    for line in listing.splitlines():
        parts = line.split()
        if len(parts) != 2 or not SECTION_LINE.match(line):
            continue
        key, value = parts
        if key == "sectname":
            cur = {"sect": value}
        elif key == "segname":
            cur["seg"] = value
        elif key == "addr":
            cur["addr"] = int(value, 16)
        elif key == "size":
            cur["size"] = int(value, 16)
            if "sect" in cur and "addr" in cur:
                found.append((cur["seg"], cur["sect"], cur["addr"], cur["size"]))
    return found


def parse_segments(listing):
    """[(vmaddr, vmsize, fileoff)] from an `otool -l` listing."""
    out, seg = [], {}
    for line in listing.splitlines():
        parts = line.split()
        if len(parts) != 2:
            continue
        key, value = parts
        if key in ("vmaddr", "vmsize"):
            seg[key] = int(value, 16)
        elif key in ("fileoff", "filesize"):
            seg[key] = int(value)
        if len(seg) == 4:
            # An empty filesize drops __PAGEZERO, which would otherwise answer for every address
            # in the low half of the space and own the image's base.
            if seg["vmsize"] and seg["filesize"]:
                out.append((seg["vmaddr"], seg["vmsize"], seg["fileoff"]))
            seg = {}
    return out


class Slice:
    """One architecture of a Mach-O, addressed by link-time address."""

    def __init__(self, path, arch="arm64"):
        self.path = path
        with open(path, "rb") as f:
            self.data = f.read()
        listing = subprocess.run(["xcrun", "otool", "-arch", arch, "-l", path],
                                 capture_output=True, text=True).stdout
        self.sections = parse_sections(listing)
        self.map = parse_segments(listing)

    def base(self):
        return min((a for a, _s, _o in self.map), default=0)

    def at(self, addr, count):
        """`count` bytes at a link-time address, or None if it is not in any segment."""
        for vmaddr, vmsize, fileoff in self.map:
            if vmaddr <= addr < vmaddr + vmsize:
                start = fileoff + (addr - vmaddr)
                if start + count <= len(self.data):
                    return self.data[start:start + count]
        return None

    def section_of(self, addr):
        for seg, sect, a, size in self.sections:
            if a <= addr < a + size:
                return f"{seg},{sect}"
        return "(no section)"

    def cstring(self, addr, limit=192):
        raw = self.at(addr, limit)
        if raw is None:
            return None
        end = raw.find(b"\x00")
        return raw[:end if end >= 0 else limit]

    def name_bytes(self):
        """(segment, section, addr, bytes) for each section mangled names live in."""
        for seg, sect, addr, size in self.sections:
            if sect in NAME_SECTIONS:
                raw = self.at(addr, size)
                if raw:
                    yield seg, sect, addr, raw


def printable(raw):
    return bool(raw) and all(0x20 <= b < 0x7F for b in raw)


def relative(image, field):
    """The target of a 32-bit relative pointer stored at `field`."""
    raw = image.at(field, 4)
    if not raw:
        return None
    delta = struct.unpack("<i", raw)[0]
    return field + delta if delta else None


def describe_target(image, target):
    detail = ""
    # A record that carries a mangled name of its own -- an existential shape does, at its second
    # word -- says in text what the reference stands for.
    for field_offset in (4, 8):
        carried = relative(image, target + field_offset)
        if carried is None:
            continue
        text = image.cstring(carried)
        if printable(text) and len(text) > 2:
            detail = f"  +{field_offset} -> {image.section_of(carried)} {text.decode()!r}"
            break
    words = image.at(target, 16)
    if words:
        flags = struct.unpack_from("<I", words, 0)[0]
        detail = f"  flags {flags:#x}" + detail
    return f"{target:#x} in {image.section_of(target)}{detail}"


def decode(image, addr, limit=NAME_LIMIT):
    """(text, [(kind, target)]) for the name at `addr`."""
    raw = image.at(addr, limit)
    if raw is None:
        return None, []
    out, refs, i = [], [], 0
    while i < len(raw):
        b = raw[i]
        if b == 0:
            break
        if SYMBOLIC_FIRST <= b <= SYMBOLIC_LAST:
            if i + SYMBOLIC_SIZE > len(raw):
                # The reference runs past what was read, so its offset is not in hand.
                out.append(f"<{b:#04x} truncated at {limit} bytes>")
                break
            target = addr + i + 1 + struct.unpack_from("<i", raw, i + 1)[0]
            refs.append((b, target))
            kind, directness = KINDS.get(b, ("unknown", "?"))
            out.append(f"<{b:#04x} {kind} {directness} -> {target:#x}>")
            i += SYMBOLIC_SIZE
            continue
        out.append(chr(b))
        i += 1
    return "".join(out), refs


def scan_for_kind(image, kind):
    hits = []
    for seg, sect, addr, raw in image.name_bytes():
        for i, b in enumerate(raw):
            if b != kind or i + SYMBOLIC_SIZE > len(raw):
                continue
            # A marker is followed by an offset that has to land inside the image.
            target = addr + i + 1 + struct.unpack_from("<i", raw, i + 1)[0]
            if image.section_of(target) != "(no section)":
                hits.append((f"{seg},{sect}", addr + i, target))
    return hits


def name_around(image, section_addr, raw, index):
    """The whole name a reference at `index` sits in, as text, with its start address."""
    start = raw.rfind(b"\x00", 0, index) + 1
    text, _refs = decode(image, section_addr + start)
    return section_addr + start, text


def unresolvable(image, missing):
    """{symbol: [(name address, name text)]} for names that reach a symbol this OS lacks.

    Only an indirect reference is looked at: a direct one points at a descriptor in this binary,
    which is there whatever the OS, while the indirect one points at a slot that binds a symbol.
    """
    slots = binreader.fixup_map(image.path, "arm64")
    found = defaultdict(list)
    for _seg, _sect, addr, raw in image.name_bytes():
        i = raw.find(bytes([INDIRECT_CONTEXT]))
        while i >= 0 and i + SYMBOLIC_SIZE <= len(raw):
            slot = addr + i + 1 + struct.unpack_from("<i", raw, i + 1)[0]
            symbol = slots.get(slot)
            if symbol and symbol in missing:
                found[symbol].append(name_around(image, addr, raw, i))
            i = raw.find(bytes([INDIRECT_CONTEXT]), i + 1)
    return found


def answered_by_shim():
    """{symbol: what answers it} -- the plan's forwards, plus what each stand-in defines."""
    covered = {}
    if os.path.exists(PLAN):
        with open(PLAN) as f:
            for e in json.load(f)["entries"]:
                if e["how"] in ("forward", "reexport"):
                    covered[e["sym"]] = e.get("src", e.get("home", e["how"]))
    standins = sorted(glob.glob(os.path.join(STANDINS, "lib", "*.dylib")))
    for fw in sorted(glob.glob(os.path.join(STANDINS, "Frameworks", "*.framework"))):
        name = os.path.basename(fw)[: -len(".framework")]
        if os.path.exists(os.path.join(fw, name)):
            standins.append(os.path.join(fw, name))
    for path in standins:
        out = subprocess.run(["nm", "-gU", path], capture_output=True, text=True).stdout
        for line in out.splitlines():
            parts = line.split()
            if len(parts) == 3 and parts[1] != "U":
                covered.setdefault(parts[2], os.path.basename(path))
    return covered


def report_unresolvable(image, gap_path):
    with open(gap_path) as f:
        gap = json.load(f)
    missing = {s for d in gap["missing"].values() for syms in d.values() for s in syms}
    covered = answered_by_shim()
    found = unresolvable(image, missing)
    base = image.base()
    uses = sum(len(v) for v in found.values())
    print(f"{len(found)} missing symbol(s) are reached by name from this image, in {uses} name(s)"
          f"; {sum(1 for s in found if s in covered)} are answered by the shim")
    for sym, names in sorted(found.items(), key=lambda kv: (-len(kv[1]), kv[0])):
        mark = f"answered by {covered[sym]}" if sym in covered else "NOT ANSWERED"
        print(f"\n  {sym}\n    {len(names)} name(s) reach it -- {mark}")
        for at, text in names[:SHOWN_NAMES]:
            print(f"    +{at - base:#x}  {text}")


# A symbolic reference by absolute pointer: a marker and eight bytes.
ABSOLUTE_FIRST = 0x18
ABSOLUTE_LAST = 0x1F
ABSOLUTE_SIZE = 9
# A chained fixup's rebase target: the low 36 bits, an offset from the image's base or an address.
CHAINED_TARGET_MASK = (1 << 36) - 1
# A context descriptor's kind, in the low bits of its flags: a module (0) and a protocol (3) are
# named as a type (16 and up) is; an opaque type (4) is not.
DESCRIPTOR_KIND_MASK = 0x1F
DESCRIPTOR_KIND_OPAQUE = 4
DESCRIPTOR_KIND_FIRST_TYPE = 16
NAMED_DESCRIPTOR_KINDS = (0, 3)


def typeref_names(image):
    """(addr, bytes) of each name in __swift5_typeref: a name ends at a nul outside its references,
    whose offsets hold any byte, and names are padded apart with nuls."""
    for seg, sect, addr, raw in image.name_bytes():
        if sect != "__swift5_typeref":
            continue
        i = 0
        while i < len(raw):
            if raw[i] == 0:
                i += 1
                continue
            start = i
            while i < len(raw) and raw[i]:
                b = raw[i]
                i += (SYMBOLIC_SIZE if SYMBOLIC_FIRST <= b <= SYMBOLIC_LAST else
                      ABSOLUTE_SIZE if ABSOLUTE_FIRST <= b <= ABSOLUTE_LAST else 1)
            yield addr + start, raw[start:i]


def holds_newer(raw):
    """Whether HX or HO stands in the name as the pack's scan finds it -- shim/mangled_tree.h's
    mt_newer_at: HX after the end of a conformance list (C, _, O, X) or an empty one (y), HO after
    an HD earlier in the name."""
    i, seen_hd = 0, False
    while i < len(raw):
        b = raw[i]
        if SYMBOLIC_FIRST <= b <= SYMBOLIC_LAST:
            i += SYMBOLIC_SIZE
            continue
        if ABSOLUTE_FIRST <= b <= ABSOLUTE_LAST:
            i += ABSOLUTE_SIZE
            continue
        if b == ord("H") and i + 1 < len(raw):
            nxt, before = raw[i + 1], raw[i - 1] if i else 0
            if nxt == ord("D"):
                seen_hd = True
            elif nxt == ord("X") and before in b"C_OXy":
                return True
            elif nxt == ord("O") and seen_hd:
                return True
        i += 1
    return False


def reference_name(image, slots, kind, target):
    """What a reference leads to, as the shim's describer prints it: a descriptor's own name, or
    the symbol an indirect reference's slot binds."""
    if kind == INDIRECT_CONTEXT:
        if target in slots:
            return slots[target]
        raw = image.at(target, 8)
        if not raw:
            return f"slot {target:#x}"
        value = struct.unpack("<Q", raw)[0] & CHAINED_TARGET_MASK
        target = value if value >= image.base() else image.base() + value
    # A module's, a protocol's or a type's descriptor keeps its name third; an opaque type's has
    # none, and is named by where it is.
    flags = image.at(target, 4)
    kind = struct.unpack("<I", flags)[0] & DESCRIPTOR_KIND_MASK if flags else None
    if kind == DESCRIPTOR_KIND_OPAQUE:
        return f"opaque type at +{target - image.base():#x}"
    name = relative(image, target + 8) if kind in NAMED_DESCRIPTOR_KINDS or (
        kind is not None and kind >= DESCRIPTOR_KIND_FIRST_TYPE) else None
    text = image.cstring(name) if name else None
    return text.decode() if printable(text) else f"{target:#x}"


def report_newer(image):
    slots = binreader.fixup_map(image.path, "arm64")
    base = image.base()
    names = list(typeref_names(image))
    hits = [(at, raw) for at, raw in names if holds_newer(raw)]
    print(f"{len(names)} names in __swift5_typeref, {len(hits)} holding HX or HO -- a pack's or an "
          f"opaque type's conformance, which 17.0's demangler stops at")
    for at, raw in hits:
        out, i = [], 0
        while i < len(raw):
            b = raw[i]
            if SYMBOLIC_FIRST <= b <= SYMBOLIC_LAST:
                target = at + i + 1 + struct.unpack_from("<i", raw, i + 1)[0]
                out.append("{" + reference_name(image, slots, b, target) + "}")
                i += SYMBOLIC_SIZE
            elif ABSOLUTE_FIRST <= b <= ABSOLUTE_LAST:
                out.append("{absolute}")
                i += ABSOLUTE_SIZE
            else:
                out.append(chr(b) if 0x20 <= b < 0x7F else f"\\x{b:02x}")
                i += 1
        print(f"  +{at - base:#x}  {''.join(out)}")


def report_kind(image, kind):
    hits = scan_for_kind(image, kind)
    what, directness = KINDS.get(kind, ("unknown", "?"))
    base = image.base()
    print(f"reference kind {kind:#04x} ({what}, {directness}): {len(hits)} use(s)"
          f"{'' if kind in KNOWN_TO_SWIFT_59 else ' -- Swift 5.9 cannot parse these'}")
    for section, at, target in hits[:SHOWN_HITS]:
        print(f"  {section}  name byte at +{at - base:#x}  -> target +{target - base:#x} "
              f"in {image.section_of(target)}")
    if len(hits) > SHOWN_HITS:
        print(f"  ... and {len(hits) - SHOWN_HITS} more")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("macho")
    ap.add_argument("offset", nargs="?",
                    help="image offset of the name, as the shim's trace prints")
    ap.add_argument("--kind", type=lambda v: int(v, 0),
                    help="instead, find every name using this reference kind")
    ap.add_argument("--unresolvable", metavar="GAP",
                    help="instead, every name that reaches a symbol this gap report calls missing")
    ap.add_argument("--newer", action="store_true",
                    help="instead, every type reference holding HX or HO")
    a = ap.parse_args()

    image = Slice(a.macho)
    if a.newer:
        report_newer(image)
    elif a.unresolvable:
        report_unresolvable(image, a.unresolvable)
    elif a.kind is not None:
        report_kind(image, a.kind)
    elif not a.offset:
        ap.error("give an offset, or --kind")
    else:
        addr = image.base() + int(a.offset, 0)
        text, refs = decode(image, addr)
        if text is None:
            print(f"{addr:#x} is not in any segment")
            return
        print(f"name at +{addr - image.base():#x} ({image.section_of(addr)}):")
        print(f"  {text}")
        for kind, target in refs:
            known = "" if kind in KNOWN_TO_SWIFT_59 else "  <- Swift 5.9 has no case for this kind"
            print(f"  {kind:#04x} -> {describe_target(image, target)}{known}")


if __name__ == "__main__":
    main()

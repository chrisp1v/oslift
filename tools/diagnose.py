#!/usr/bin/env python3
"""diagnose.py <log> --app <Foo.app> -- what faulted, and which call produced the bad value."""
import argparse
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import binreader  # noqa: E402
from machoimports import bundle_machos  # noqa: E402

FAULT = re.compile(r"^\[oslift\] fatal signal (\d+) code (\d+) at (0x[0-9a-f]+)")
REGS = re.compile(r"^\[oslift\]\s+pc (0x[0-9a-f]+) lr (0x[0-9a-f]+)")
FRAME = re.compile(r"^\[oslift\]\s+(\d+) (0x[0-9a-f]+)\s+(\S+)\+(0x[0-9a-f]+)")
SLOT = re.compile(r"^\[oslift\]\s+called through the slot at (0x[0-9a-f]+)")
NULL_LOOKUP = re.compile(r"^\[oslift\] type trace: (.*) -> NULL")
UNRESOLVED = re.compile(r"^\[oslift\] unresolved (weak|strong) import (\S+), wanted from (\S+)")
UNRESOLVED_COUNT = re.compile(r"^\[oslift\] (\d+) unresolved import")
# At run time the fixup chain that named the slot has been overwritten by the binding, so the
# shim reports the reference by address and the name is recoverable from the binary, not the log.
EMPTY_SLOT = re.compile(r"empty slot at (\S+?)\+(0x[0-9a-f]+).*?\[name at (\S+?)\+(0x[0-9a-f]+)\]")
# How a missing stand-in reaches the user: not as a signal oslift reports, but as an ObjC exception
# raised far from the symbol that was wrong. This was added after a layer that aliased
# _OBJC_CLASS_$_UICanvasFeedbackGenerator onto NSObject killed the app on opening a document,
# while every oslift-side check -- binds filled, process alive, log line count -- read healthy.
EXCEPTION = re.compile(
    r"(\*\*\* Terminating app due to uncaught exception.*"
    r"|[-+]\[\S+ \S+\]: unrecognized selector sent to (?:class|instance).*"
    r"|libc\+\+abi: terminating due to uncaught exception.*"
    r"|Fatal error:.*|Swift runtime failure:.*)")

ARCH = "arm64"
FRAMES = 4
CONTEXT_BEFORE = 6
CONTEXT_AFTER = 2
SHOWN_UNRESOLVED = 10


def parse(log):
    faults, lookups, unresolved, empty_slots = [], [], [], []
    exceptions = []
    count = None
    cur = None
    with open(log, errors="replace") as f:
        for line in f:
            m = EXCEPTION.search(line)
            if m:
                exceptions.append(m.group(0).strip())
            m = FAULT.match(line)
            if m:
                cur = {"signal": int(m.group(1)), "code": int(m.group(2)),
                       "addr": int(m.group(3), 16), "frames": [], "slot": None,
                       "pc": None, "lr": None}
                faults.append(cur)
                continue
            if cur:
                m = REGS.match(line)
                if m:
                    cur["pc"] = int(m.group(1), 16)
                    cur["lr"] = int(m.group(2), 16)
                    continue
                m = FRAME.match(line)
                if m:
                    cur["frames"].append((int(m.group(1)), int(m.group(2), 16),
                                          m.group(3), int(m.group(4), 16)))
                    continue
                m = SLOT.match(line)
                if m:
                    cur["slot"] = int(m.group(1), 16)
                    continue
            m = NULL_LOOKUP.match(line)
            if m:
                lookups.append(m.group(1))
                continue
            m = UNRESOLVED.match(line)
            if m:
                unresolved.append((m.group(1), m.group(2), m.group(3)))
                continue
            m = UNRESOLVED_COUNT.match(line)
            if m:
                count = int(m.group(1))
                continue
            m = EMPTY_SLOT.search(line)
            if m:
                empty_slots.append((m.group(1), int(m.group(2), 16),
                                    m.group(3), int(m.group(4), 16)))
    return faults, lookups, unresolved, count, empty_slots, exceptions


def explain_address(addr):
    signed = addr - (1 << 64) if addr >> 63 else addr
    if addr == 0:
        return "a null call: an import that bound to nothing"
    if -0x1000 < signed < 0:
        return (f"a read at [null{signed:+#x}] -- metadata that came back null, read through "
                f"{'its value witness table' if signed == -8 else 'a negative field'}")
    if addr < 0x1000:
        return f"a read at [null+{addr:#x}] -- a null object or null metadata"
    return None


def describe_frame(img, slots, frame_addr, label):
    start = frame_addr - CONTEXT_BEFORE * 4
    words = img.words(start, CONTEXT_BEFORE + CONTEXT_AFTER + 1)
    if not words:
        print(f"    {label}: {frame_addr:#x} is not in the file")
        return
    # The return address follows the call, so the call is the instruction before it.
    sym, slot = binreader.resolve_call(img, slots, frame_addr - 4)
    print(f"    {label}:")
    for addr, word, text in binreader.disassemble(words, start):
        mark = "  <-- returns here" if addr == frame_addr else ""
        print(f"      {addr:#x}  {word:08x}  {text}{mark}")
    if sym:
        print(f"      the call it returned from reaches {sym}  (through the slot at {slot:#x})")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("log")
    # Optional, so the checks that need nothing but the log still run. It used to be required,
    # which meant that without an extracted .app on hand cycle.sh skipped diagnosis entirely --
    # and an uncaught exception needs no bundle to be recognised.
    ap.add_argument("--app")
    a = ap.parse_args()

    faults, lookups, unresolved, count, empty_slots, exceptions = parse(a.log)
    # First, because an uncaught exception is the end of the run and everything below it describes
    # a process that was already gone.
    if exceptions:
        print(f"{len(exceptions)} uncaught exception(s) -- the app did not survive:")
        for e in exceptions[:5]:
            print(f"  {e[:300]}")
    images = ({os.path.basename(p): p for p in bundle_machos(a.app)}
              if a.app and os.path.isdir(a.app) else {})
    loaded, maps = {}, {}

    def image_for(name):
        if name not in images:
            return None, {}
        if name not in loaded:
            try:
                loaded[name] = binreader.Image(images[name], ARCH)
            except (ValueError, OSError) as e:
                print(f"  !! {name}: {e}", file=sys.stderr)
                loaded[name] = None
            if loaded[name]:
                print(f"  (indexing {name}'s fixups, cached after the first run)", file=sys.stderr)
                maps[name] = binreader.fixup_map(images[name], ARCH)
        return loaded[name], maps.get(name, {})

    if lookups:
        print(f"type lookups that returned null ({len(lookups)}):")
        for name in dict.fromkeys(lookups):
            print(f"  {name}")
        print("  -- each of these is metadata the caller will read a witness table from.\n")

    if empty_slots:
        print(f"descriptors referred to through an empty slot ({len(set(empty_slots))}) -- a weak "
              f"import the runtime would have aborted on:")
        for image, slot_offset, name_image, name_offset in dict.fromkeys(empty_slots):
            path = images.get(image)
            symbol = (binreader.fixup_map(path, ARCH).get(0x100000000 + slot_offset)
                      if path else None)
            print(f"  {image}+{slot_offset:#x} binds {symbol or '(no fixup recorded there)'}")
            print(f"    named by the type at {name_image}+{name_offset:#x} "
                  f"(tools/mangled.py decodes it)")
        print()

    if count is not None:
        print(f"unresolved imports: {count} (null, and a call to one branches to zero)")
        for kind, sym, lib in unresolved[:SHOWN_UNRESOLVED]:
            print(f"  {kind} {sym}  wanted from {lib}")
        if len(unresolved) > SHOWN_UNRESOLVED:
            print(f"  ... and {len(unresolved) - SHOWN_UNRESOLVED} more listed in the log")
        print()

    if not faults:
        print("no fault in this log.")
        return 1 if exceptions else 0

    for fault in faults:
        print(f"fault: signal {fault['signal']} code {fault['code']} at {fault['addr']:#x}")
        why = explain_address(fault["addr"])
        if why:
            print(f"  which is {why}")
        if fault["slot"]:
            print(f"  the shim decoded the call's got slot as {fault['slot']:#x}")
        shown = 0
        for _n, _addr, image, offset in fault["frames"]:
            if shown >= FRAMES:
                break
            img, slots = image_for(image)
            if not img:
                continue
            shown += 1
            describe_frame(img, slots, img.text_vmaddr + offset, f"{image}+{offset:#x}")
        print()
    return 1 if exceptions else 0


if __name__ == "__main__":
    # Non-zero when the log holds an uncaught exception, so a crash cannot read as a pass in a
    # script that only looks at exit status.
    sys.exit(main())

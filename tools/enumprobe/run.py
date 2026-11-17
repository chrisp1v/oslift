#!/usr/bin/env python3
"""Checks the layer's stand-in enums on the phone: a case of an enum this OS does not have, made
from Swift as an app makes one, and used.

    tools/enumprobe/run.py [--out DIR] [--keep] [--dev DEVICE-DIR] [--pack DYLIB] [--tables DIR]

tools/enumprobe/enumprobe.swift through tools/throwprobe/run.py's steps, its files on the device
named ep-*: its gap computed with osliftgap, its layer written with liftd's arguments and checked
with trylayer, and each check run with the layer and the pack inserted, against this tree's mklayer
and the installed one's. The enum table is the pack's (shim/forwards/standin_enum.c), so --pack
names a pack built from this tree where the installed one does not have it yet.
"""
import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location(
    "throwprobe_run", os.path.join(HERE, "..", "throwprobe", "run.py"))
steps = importlib.util.module_from_spec(spec)
spec.loader.exec_module(steps)

# The outcomes of the probe's gap that are listed: the stand-in, its cases' words, its members.
steps.LISTED = ("standin", "zero-data", "conformance", "default:zero", "stub-report")

# Each check, the line it must print, and what it reaches. ActivityStyle's stand-in has one case
# and no bytes, and every case's WC word is zero: each case an app makes is that one.
CHECKS = {
    "make": ("made ActivityStyle", "ActivityStyle.standard: its WC tag, destructiveInjectEnumTag"),
    "compare": ("true true true true",
                "== through Equatable's table, and `if case .standard` of either case: getEnumTag"),
    "switch": ("standard standard",
               "a switch over either case: every tag matches, and .standard's test wins"),
    "optional": ("true true standard",
                 "ActivityStyle?: a value, nil, and a value unwrapped: its tag byte"),
    "array": ("3 3 0 1", "[ActivityStyle] of three: each .standard; size 0, stride 1"),
    "describe": ("ActivityKit.ActivityStyle",
                 "printed: no field records, so its type's name, the stand-in's dotted one"),
    "tag": ("0 0", "getEnumTag read out of the metadata, of either case"),
}

if __name__ == "__main__":
    sys.exit(steps.main("enumprobe", "ep", CHECKS))

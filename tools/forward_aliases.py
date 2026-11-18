#!/usr/bin/env python3
"""Writes the OSLIFT_ALIAS lines that publish a forward's opaque result types under the names the
app asks for.

A forward that stands in for a function returning `some View` is given the function's own name with
@_silgen_name, but its opaque type descriptor is mangled from the forward's Swift name, and an app
names the descriptor -- `<function>QOMQ` -- in every type built on the function. So each one is
aliased: this compiles the forward as mkshim does, finds the descriptor of each function declared
right after an @_silgen_name (its Swift name, length-prefixed, is in the symbol), and writes
`OSLIFT_ALIAS: <ours> <the function's name>QOMQ` between the file's OSLIFT_ALIASES_BEGIN and
OSLIFT_ALIASES_END lines, after an OSLIFT_PROVIDES line for the function itself, so that nothing
else in the pack stands in for it. Functions with no opaque result have no descriptor and get only
the PROVIDES line.

    tools/forward_aliases.py shim/forwards6/view_modifiers17.swift
"""
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SHIM = os.path.join(ROOT, "shim")


def compile_forward(path):
    target = "17.0" if os.sep + "forwards6" + os.sep in path else "15.0"
    flags = []
    with open(path) as f:
        for line in f:
            m = re.search(r"OSLIFT_SWIFTFLAGS:\s*(.*)$", line)
            if m:
                flags += [x.replace("{SHIM}", SHIM) for x in m.group(1).split()]
    out = os.path.join(tempfile.mkdtemp(), "forward.o")
    cmd = ["xcrun", "-sdk", "iphoneos", "swiftc", "-emit-object", "-target",
           f"arm64-apple-ios{target}", "-module-name", "osliftforwards", "-O",
           "-parse-as-library", "-Xfrontend", "-disable-availability-checking", *flags, "-o", out,
           path]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        sys.exit(r.stderr[-4000:])
    nm = subprocess.run(["nm", "-gU", out], capture_output=True, text=True).stdout
    return [line.split()[-1] for line in nm.splitlines()]


def silgen_functions(text):
    """(published name, Swift function name) for each function right after an @_silgen_name."""
    out = []
    for m in re.finditer(r'@_silgen_name\("([^"]+)"\)\s*(?:public\s+|internal\s+)?'
                         r'(?:static\s+)?func\s+([A-Za-z_0-9]+)', text):
        out.append((m.group(1), m.group(2)))
    return out


def main():
    path = os.path.abspath(sys.argv[1])
    text = open(path).read()
    if "OSLIFT_ALIASES_BEGIN" not in text or "OSLIFT_ALIASES_END" not in text:
        sys.exit(f"{path} has no OSLIFT_ALIASES_BEGIN / OSLIFT_ALIASES_END lines")
    symbols = compile_forward(path)
    lines = []
    for published, name in silgen_functions(text):
        lines.append(f"// OSLIFT_PROVIDES: _{published}")
        ident = f"{len(name)}{name}"
        ours = [s for s in symbols if s.endswith("QOMQ") and ident in s]
        if len(ours) > 1:
            sys.exit(f"{name}: more than one opaque descriptor carries its name: {ours}")
        if ours:
            lines.append(f"// OSLIFT_ALIAS: {ours[0]} _{published}QOMQ")
    begin = text.index("OSLIFT_ALIASES_BEGIN")
    begin = text.index("\n", begin) + 1
    end = text.rindex("\n", 0, text.index("OSLIFT_ALIASES_END")) + 1
    text = text[:begin] + "".join(l + "\n" for l in lines) + text[end:]
    with open(path, "w") as f:
        f.write(text)
    print(f"{len(lines)} provides/alias line(s) written to {path}")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Would this dylib load on a given iOS, judged against that OS's export baseline?

  packcheck.py build/oslift/liboslift.dylib baseline/ios-16.5.json.gz

The pack is linked against the newest SDK, so nothing at build time says whether the libraries and
symbols it binds to exist on an older device. -Wl,-U buys a build error for a symbol missing from
the *SDK*, which is a different question. This asks the real one, per slice:

  - every dylib it loads is present on that OS, or is one oslift ships a stand-in for, or is
    weak-linked and imported from only weakly
  - every import with a library ordinal is exported by that library there
  - every self-ordinal import is answered by the pack itself or by something it re-exports
  - every flat-namespace import exists somewhere on that OS

Exits nonzero if a required binding has no answer, which is the condition under which dyld refuses
the image.
"""
import argparse
import gzip
import json
import os
import re
import subprocess
import sys

# Libraries absent from older systems that the tweak carries its own build of; a load command
# naming one of these is answered through DYLD_LIBRARY_PATH rather than by the OS.
STANDIN_DIRS = ("shim/oslift/build/lib", "shim/oslift/build/Frameworks")


def shipped_standins(root):
    names = set()
    for d in STANDIN_DIRS:
        full = os.path.join(root, d)
        for _dirpath, _dirnames, filenames in os.walk(full):
            for f in filenames:
                names.add(f)
    return names


def shipped_file(root, name):
    for d in STANDIN_DIRS:
        for dirpath, _dirnames, filenames in os.walk(os.path.join(root, d)):
            if name in filenames:
                return os.path.join(dirpath, name)
    return None


def slices_of(path):
    out = subprocess.run(["xcrun", "lipo", "-archs", path], capture_output=True,
                         text=True).stdout.split()
    return out or ["(single)"]


def dependents(path, arch):
    """[(load path, is_reexport, is_weak)] in load-command order, which is ordinal order."""
    cmd = ["xcrun", "dyld_info", "-dependents"]
    if arch != "(single)":
        cmd += ["-arch", arch]
    text = subprocess.run(cmd + [path], capture_output=True, text=True).stdout
    deps, seen_header = [], False
    for line in text.splitlines():
        if "load path" in line:
            seen_header = True
            continue
        if not seen_header:
            continue
        s = line.strip()
        # The next section -- "-rpaths:" in a tweak binary -- lists search paths, not libraries;
        # read as more of this one, each was reported as a library the OS lacks.
        if s.startswith("-"):
            break
        if not s or s.endswith(":"):
            continue
        parts = s.split()
        if len(parts) >= 2 and not parts[0].startswith("/"):
            deps.append((parts[-1], "re-export" in s, "weak-link" in s))
        elif parts[0].startswith("/") or parts[0].startswith("@"):
            deps.append((parts[0], False, False))
    return deps


# How dyld_info names the special ordinals: self=0, main executable=-1, flat lookup=-2, weak
# lookup=-3.
SPECIAL = {"<this-image>": "self", "<main-executable>": "main", "<flat-namespace>": "flat",
           "<weak-def-coalesce>": "weak"}
IMPORT_LINE = re.compile(r"\s*(?:0x[0-9A-Fa-f]+\s+)?(\S+)\s+(\[weak-import\]\s+)?\(from (.+)\)\s*$")


def leaf(path):
    """The name dyld_info gives a library: its file name up to the first dot."""
    return os.path.basename(path).split(".")[0]


def imports(path, arch, deps):
    """[(kind, libraries, weak, symbol)] for one slice, kind being "self", "main", "flat", "weak"
    or "lib", and libraries the dependencies an import of kind "lib" can name.

    Read with dyld_info rather than out of the chained-fixups table, because a slice need not have
    one: the SDK-planned pack's arm64 slice binds through LC_DYLD_INFO opcodes, and reading only
    chained fixups checked nothing in the slice an arm64 app loads, while crediting it with the
    other slice's imports. dyld_info decodes both and names each import's library by its leaf.
    """
    cmd = ["xcrun", "dyld_info", "-imports"]
    if arch != "(single)":
        cmd += ["-arch", arch]
    text = subprocess.run(cmd + [path], capture_output=True, text=True).stdout
    by_leaf = {}
    for p, _re, _weak in deps:
        by_leaf.setdefault(leaf(p), []).append(p)
    out = []
    for line in text.splitlines():
        m = IMPORT_LINE.match(line)
        if not m:
            continue
        sym, weak, source = m.group(1), bool(m.group(2)), m.group(3)
        if source in SPECIAL:
            out.append((SPECIAL[source], [], weak, sym))
        else:
            out.append(("lib", by_leaf.get(source, []), weak, sym))
    return out


def own_exports(path, arch):
    cmd = ["nm", "-gU"]
    if arch != "(single)":
        cmd += ["-arch", arch]
    text = subprocess.run(cmd + [path], capture_output=True, text=True).stdout
    return {l.split()[-1] for l in text.splitlines() if l.strip() and not l.endswith(":")}


def closure(images, path, seen=None):
    """Everything `path` exports on this OS, following its re-exports."""
    if seen is None:
        seen = set()
    if path in seen or path not in images:
        return set()
    seen.add(path)
    img = images[path]
    syms = set(img.get("exports") or ())
    for r in img.get("reexports") or ():
        syms |= closure(images, r, seen)
    return syms


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dylib")
    ap.add_argument("baseline")
    ap.add_argument("--quiet", action="store_true")
    a = ap.parse_args()

    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    base = json.load(gzip.open(a.baseline))
    images, meta = base["images"], base.get("meta", {})
    standins = shipped_standins(root)
    everything = None
    problems = 0

    for arch in slices_of(a.dylib):
        deps = dependents(a.dylib, arch)
        mine = own_exports(a.dylib, arch)
        # A weak-linked library dyld leaves unloaded when the OS has no file for it, which is how
        # the pack loads on 15.0 without AppIntents: whether that is enough is then a question of
        # its imports, every one of which has to be weak too, and is asked below.
        missing_libs, absent_ok, absent_weak, searched = [], [], [], []
        for p, _re, weak_lib in deps:
            if p in images:
                continue
            # @rpath and its kind are the jailbreak's or the bundle's, which no OS baseline holds:
            # CydiaSubstrate in the tweak's own dylibs, for one.
            if not p.startswith("/"):
                searched.append(p)
            elif os.path.basename(p) in standins:
                absent_ok.append(p)
            elif weak_lib:
                absent_weak.append(p)
            else:
                missing_libs.append(p)

        # A self-ordinal import is answered by this image or by anything it re-exports.
        selfable = set(mine)
        for p, is_re, _weak in deps:
            if is_re:
                selfable |= closure(images, p)
                # A library this OS lacks that the package ships is answered by the shipped file:
                # the Observation stand-in, whose protocol descriptor a forward conforming to or
                # constrained on Observable names.
                if p not in images and os.path.basename(p) in standins:
                    shipped = shipped_file(root, os.path.basename(p))
                    if shipped:
                        selfable |= set(own_exports(shipped, arch))

        unresolved = []
        entries = imports(a.dylib, arch, deps)
        for kind, libs, weak, sym in entries:
            if weak:
                continue
            if kind == "self":
                if sym not in selfable:
                    unresolved.append((sym, "self/re-export"))
            elif kind in ("flat", "main", "weak"):
                if kind == "weak":
                    continue        # a weak lookup binds to null when absent, by design
                if everything is None:
                    everything = set()
                    for p in images:
                        everything |= set(images[p].get("exports") or ())
                if sym not in everything and sym not in selfable:
                    unresolved.append((sym, f"{kind} namespace"))
            elif not libs:
                unresolved.append((sym, "a library none of the load commands names"))
            elif any(p in searched for p in libs):
                continue            # found through a search path; see above
            else:
                present = [p for p in libs if p in images]
                if present and not any(sym in closure(images, p) for p in present):
                    unresolved.append((sym, os.path.basename(present[0])))
                elif not present and any(p in absent_weak for p in libs):
                    # dyld finds no loader for the ordinal and refuses a strong import from it.
                    unresolved.append((sym, f"{os.path.basename(libs[0])}, weak-linked and absent"))

        print(f"{arch}: {len(deps)} dylibs, "
              f"{len(missing_libs)} absent without a stand-in, "
              f"{len(absent_ok)} absent but shipped, "
              f"{len(absent_weak)} absent and weak-linked, "
              f"{len(unresolved)} unresolved symbol(s)")
        for p in missing_libs:
            print(f"    no such library on {meta.get('os', '?')}: {p}")
        if not a.quiet:
            for p in absent_ok:
                print(f"    absent, shipped as a stand-in: {p}")
            for p in absent_weak:
                print(f"    absent, weak-linked, left unloaded: {p}")
            for p in searched:
                print(f"    not an OS path, so not checked: {p}")
        for sym, where in unresolved[:40]:
            print(f"    unresolved in {where}: {sym}")
        if len(unresolved) > 40:
            print(f"    ... and {len(unresolved) - 40} more")
        problems += len(missing_libs) + len(unresolved)

    if problems:
        sys.exit(f"{problems} binding(s) {meta.get('os', 'that OS')} cannot answer")
    print(f"every binding resolves on {meta.get('os', '?')} {meta.get('build', '')}".rstrip())


if __name__ == "__main__":
    main()

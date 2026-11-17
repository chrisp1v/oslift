#!/usr/bin/env python3
"""Proposes equivalents.txt type rows for types the newer SDK declares in another module than an
older OS does.

    tools/modulemoves.py [--worklist build/sdk/<ver>/worklist.json] [--baseline <older OS's>]
                         [--min 1] [-v]

A type that moved module is spelled anew in every symbol that names it, so the older OS's own
function under the old spelling is the answer and nothing says so: the 27.0 SDK declares CGFloat in
CoreFoundation where every older OS has it in CoreGraphics, and an app built with it imports
`CoreFoundation.CGFloat` in Charts' and SwiftUI's signatures. This finds every such type by its
nominal type descriptor: one the SDK exports and the older OS lacks, whose name below its module the
older OS has in another module. A candidate counts only as far as it answers: each symbol of the SDK
the older OS lacks that names the type is rewritten in its demangled text to the older module, and
counted when that text is exactly one of the older OS's exports.

It proposes; it does not decide. A type of the same name in another module can be another type --
equivalents.txt says why each row it carries holds -- so every row printed here is read before it is
added, as tools/renamefamilies.py's are.
"""
import argparse
import collections
import gzip
import json
import os
import re
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
DESCRIPTOR = "nominal type descriptor for "


def demangle(names):
    """{symbol: its demangled text}, for symbols with the leading underscore."""
    out = subprocess.run(["xcrun", "swift-demangle"], capture_output=True, text=True, check=True,
                         input="\n".join(n[1:] for n in names)).stdout.splitlines()
    return dict(zip(names, out))


def sdk_exports(worklist):
    """(the SDK's Swift exports, the modules it has an interface for -- the ones an app imports)."""
    with open(worklist) as f:
        w = json.load(f)
    names = set()
    for e in w["entries"]:
        if e.get("mangled"):
            names.add("_" + e["mangled"])
        for s in e.get("symbols") or []:
            names.add(s if isinstance(s, str) else s.get("name", ""))
    return {n for n in names if n.startswith("_$s")}, set(w["modules"])


def baseline_exports(path):
    with gzip.open(path) as f:
        images = json.load(f)["images"]
    return {s for v in images.values() for s in v.get("exports", []) if s.startswith("_$s")}


def type_names(demangled):
    """{qualified name of a type: (its module, its mangling without $s)} for the nominal type
    descriptors among `demangled` -- the mangling as equivalents.txt rows spell a type."""
    out = {}
    for sym, text in demangled.items():
        if text.startswith(DESCRIPTOR) and "<" not in text and "(" not in text:
            name = text[len(DESCRIPTOR):]
            out[name] = (name.split(".", 1)[0], sym[len("_$s"):-len("Mn")])
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--worklist", default=os.path.join(ROOT, "build", "sdk", "27.0",
                                                       "worklist.json"))
    ap.add_argument("--baseline", default=os.path.join(ROOT, "baseline", "ios-17.0-full.json.gz"))
    ap.add_argument("--min", type=int, default=1, help="propose a row only if it answers this many")
    ap.add_argument("-v", action="store_true", help="print the symbols each row answers")
    a = ap.parse_args()

    sdk, public = sdk_exports(a.worklist)
    older = baseline_exports(a.baseline)
    missing = sorted(sdk - older)
    print(f"{len(missing)} Swift symbols the SDK exports and the older OS lacks", file=sys.stderr)
    texts = demangle(missing)
    descriptors = lambda names: [n for n in names if n.endswith("Mn")]
    # Only modules an app can import, on both sides: a private framework's vendored copy of a
    # type (MusicUnderstanding's OrderedSet, CollectionsInternal's) is another type of the same
    # name, and no app names it.
    new_types = {q: v for q, v in type_names({s: texts[s] for s in descriptors(missing)}).items()
                 if v[0] in public}
    old_types = {q: v for q, v in type_names(demangle(descriptors(sorted(older)))).items()
                 if v[0] in public}
    # Below its module a type's name is the same on both sides; only the module differs.
    by_rest = collections.defaultdict(list)
    for name, (module, _) in old_types.items():
        by_rest[name[len(module):]].append(name)
    # A type whose own descriptor kept the older module -- CGFloat's -- has no new descriptor; the
    # new spelling shows only in the symbols that name it. Its mangling is the namesake's with the
    # module swapped.
    qualified = re.compile(r"\b(" + "|".join(sorted(map(re.escape, public), key=len,
                                                     reverse=True)) + r")((?:\.[A-Za-z_]\w*)+)")
    for text in texts.values():
        for module, rest in qualified.findall(text):
            name = module + rest
            if name in new_types or name in old_types or rest not in by_rest:
                continue
            old_module, old_mangled = old_types[by_rest[rest][0]]
            prefix = f"{len(old_module)}{old_module}"
            new_types[name] = (module, f"{len(module)}{module}" + old_mangled[len(prefix):])
    # The same name on both sides is a type whose descriptor changed -- a struct that became an
    # enum -- which is a different layout, not a move.
    candidates = {new: [old for old in by_rest[new[len(module):]] if old != new]
                  for new, (module, _) in new_types.items() if new[len(module):] in by_rest}
    candidates = {new: olds for new, olds in candidates.items() if olds}
    print(f"{len(new_types)} types the older OS lacks, {len(candidates)} with a namesake in "
          f"another module", file=sys.stderr)
    if not candidates:
        return 0

    old_texts = set(demangle(sorted(older)).values())
    rows = []
    for new, olds in sorted(candidates.items()):
        word = re.compile(re.escape(new) + r"(?![\w])")
        naming = [s for s in missing if new in texts[s] and word.search(texts[s])]
        for old in olds:
            answered = [s for s in naming if word.sub(old, texts[s]) in old_texts]
            if len(answered) >= a.min:
                rows.append((len(answered), len(naming), new, old, answered))
    for n, total, new, old, answered in sorted(rows, key=lambda r: (-r[0], r[2])):
        new_mangled, old_mangled = new_types[new][1], old_types[old][1]
        kinds = "" if new_mangled[-1] == old_mangled[-1] else \
            f"; its kind differs, {new_mangled[-1]} and {old_mangled[-1]}, so it is not this type"
        print(f"# {new} -> {old}: answers {n} of the {total} symbols that name it{kinds}")
        print(f"type\t{new_mangled}\t{old_mangled}")
        for s in answered[:None if a.v else 3]:
            print(f"#   {texts[s][:150]}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

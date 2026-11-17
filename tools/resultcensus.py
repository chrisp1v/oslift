#!/usr/bin/env python3
"""What a layer's stubs give back, SDK-wide: the result of every Swift function an SDK exports
that an OS lacks, by the typed default shim/ondevice/mklayer_stubs.c gives it, and by shape where
it gives none.

    tools/resultcensus.py <missing.json> [--baseline B] [--frozen-layouts F] [--sdk SDK]
                          [--reports DIR] [--json OUT]

<missing.json> is a JSON list of the symbols the SDK exports and the OS does not. The baseline is
the OS's exports (tools/build_baseline.py), which say which nominal types it has; the frozen
layouts are mkshim's table, which says how the SDK lays out a frozen type the OS lacks; the SDK's
interfaces say which of the rest the SDK declares @frozen, and an enum's payloads.

This reads the Mac's demangler, not the OS's, and does not know an app's gap: a type the OS lacks
is counted as a stand-in, which it is in a layer only when the app's gap names it, so those rows are
an upper bound. With --reports, the result hazards of the accepted coverage reports are put in the
same shapes.
"""
import argparse
import collections
import glob
import gzip
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
sys.path.insert(0, HERE)

# stub_classify's suffixes (mklayer_stubs.c), longest first.
NULL_SUF = ("Tq", "Tl", "Tn")
DATA_SUF = ("QOMQ", "vpMV", "MV", "MQ", "WC", "Mn", "Mp", "Mc", "MD", "ML", "WP", "Wa", "Tu", "Tb",
            "Tn", "N")
CODE_SUF = ("Ts5", "Ma", "Tj", "fC", "fD", "FZ", "vg", "vs", "ig", "vM", "iM", "is", "vr", "ir",
            "vw", "vW", "au", "lu", "fc", "fd", "fi", "fP", "fE", "fe", "Mu", "TW", "TE", "F", "Z")

# return_class's lists, and what each answers as.
NAMED = {}
for t in ("()", "Swift.Bool", "Swift.Int", "Swift.UInt", "Swift.Int8", "Swift.Int16",
          "Swift.Int32", "Swift.Int64", "Swift.UInt8", "Swift.UInt16", "Swift.UInt32",
          "Swift.UInt64", "Swift.OpaquePointer", "Swift.UnsafeRawPointer",
          "Swift.UnsafeMutableRawPointer"):
    NAMED[t] = "zero"
for t in ("Swift.Double", "Swift.Float", "Swift.Float16", "CoreGraphics.CGFloat", "__C.CGPoint",
          "__C.CGSize", "__C.CGVector", "__C.CGRect", "SwiftUI.EdgeInsets", "__C.UIEdgeInsets",
          "__C.NSDirectionalEdgeInsets"):
    NAMED[t] = "float"
for t in ("Swift.Int128", "Swift.UInt128", "Swift.String?", "Swift.Character?"):
    NAMED[t] = "zero-pair"
for t in ("Swift.Int?", "Swift.UInt?", "Swift.Int64?", "Swift.UInt64?", "Swift.Double?",
          "CoreGraphics.CGFloat?"):
    NAMED[t] = "nil-tagged"
for t in ("Swift.Int128?", "Swift.UInt128?"):
    NAMED[t] = "nil-pair"
for t in ("Swift.UInt8?", "Swift.Int8?", "Swift.UInt16?", "Swift.Int16?", "Swift.UInt32?",
          "Swift.Int32?", "Swift.Float?", "Swift.Unicode.Scalar?", "__C.NSDecimal?",
          "Foundation.Data?"):
    NAMED[t] = "words"
NAMED["Swift.Bool?"] = "nil-byte"
NAMED["Swift.String"] = "string"
NAMED["__C.NSDecimal"] = "scalars"

# The names return_class had before the result shapes: the rest of NAMED is new.
NEW_NAMES = {"Swift.Character?", "Swift.Int128?", "Swift.UInt128?", "__C.NSDecimal"} | \
    {t for t, a in NAMED.items() if a == "words"}
KEY = re.compile(r"<A where A: ([\w.]+)>\((?:\w+: )?A\.Type\) -> A\.Value$")
EXTENSION = re.compile(r"^\(extension in [^)]*\):")


def classify(s):
    if s.startswith(("_OBJC_CLASS_$_", "_OBJC_METACLASS_$_")):
        return "objc"
    if not s.startswith(("_$s", "_$S")):
        return "c"
    if s.endswith(NULL_SUF):
        return "null"
    if s.endswith("Tu"):
        return "tu"
    if s.endswith(DATA_SUF):
        return "data"
    return "code" if s.endswith(CODE_SUF) else "data"


def top_split(t, sep):
    out, depth, start, i = [], 0, 0, 0
    while i < len(t):
        c = t[i]
        if c in "([<":
            depth += 1
        elif c in ")]" or (c == ">" and t[i - 1] != "-"):
            depth -= 1
        elif depth == 0 and t.startswith(sep, i):
            out.append(t[start:i])
            start = i + len(sep)
            i += len(sep)
            continue
        i += 1
    out.append(t[start:])
    return out


def result_of(d, last_arrow=False):
    """result_of in mklayer_stubs.c; `last_arrow` is how it read a function's result before."""
    if any(k in d for k in (".setter : ", ".didset : ", ".willset : ")) or \
            d.endswith(".__deallocating_deinit"):
        return None if last_arrow else "()"
    if ".subscript.getter : " in d and not last_arrow:
        parts = top_split(d.split(".subscript.getter : ", 1)[1], " -> ")
        return " -> ".join(parts[1:]) if len(parts) > 1 else None
    if ".getter : " in d:
        return d.split(".getter : ", 1)[1]
    parts = top_split(d, " -> ")
    if len(parts) < 2:
        return None
    return parts[-1] if last_arrow else " -> ".join(parts[1:])


def base_name(t):
    t = EXTENSION.sub("", t)
    depth, out = 0, []
    for i, c in enumerate(t):
        if c == "<":
            depth += 1
        elif c == ">" and t[i - 1] != "-":
            depth -= 1
        elif depth == 0:
            out.append(c)
    return "".join(out)


class Types:
    """What the census knows of a type by its text: whether the OS has it and how, whether the
    SDK freezes it, and its frozen row where the OS lacks it."""

    def __init__(self, missing, dem, baseline, frozen, sdk):
        mn = {s: img for img, v in baseline["images"].items() for s in v["exports"]
              if s.startswith("_$s") and s.endswith("Mn")}
        texts = demangle(list(mn))
        self.os = {d[28:]: s[-3] for s, d in texts.items()
                   if d.startswith("nominal type descriptor for ")}
        self.objc = {s[14:] for v in baseline["images"].values() for s in v["exports"]
                     if s.startswith("_OBJC_CLASS_$_")}
        self.objc |= {s[14:] for s in missing if s.startswith("_OBJC_CLASS_$_")}
        self.new = {d[28:]: s[-3] for s, d in dem.items()
                    if s.endswith("Mn") and d.startswith("nominal type descriptor for ")}
        rows = {}
        for line in open(frozen):
            if line.startswith("_$s"):
                sym, rest = line.rstrip("\n").split("\t", 1)
                rows[sym] = rest.split("\t")[-1]
        rtexts = demangle(list(rows))
        self.frozen = {EXTENSION.sub("", d[28:]): rows[s] for s, d in rtexts.items()
                       if d.startswith("nominal type descriptor for ")}
        import frozenlayout
        self.decls = {}
        reg = frozenlayout.Registry(sdk)
        for d in reg.decls:
            names, p = [d["name"]], d["parent"]
            while p is not None and p["kind"] != "extension":
                names.insert(0, p["name"])
                p = p["parent"]
            if p is not None:
                names[:0] = [leaf for _m, leaf in frozenlayout.components(p["name"])]
            self.decls.setdefault(".".join(names), d)

    def decl(self, b):
        parts = b.split(".")
        return self.decls.get(".".join(parts[1:])) if len(parts) > 1 else None

    def shape(self, t):
        """A shape word for a result no default answers."""
        t = t.strip()
        if t.endswith("?"):
            return "optional " + self.shape(t[:-1].strip("()") if t.startswith("((") else t[:-1])
        if len(top_split(t, " -> ")) > 1:
            return "function"
        if t.startswith("("):
            return "tuple"
        if t.endswith((".Type", ".Protocol")):
            return "metatype"
        if t.startswith("any ") or t in ("Any", "Swift.AnyObject", "Swift.Error") or " & " in t:
            return "existential"
        if t.startswith("some"):
            return "opaque"
        if re.match(r"^(Self|[A-Z][0-9]*)(\.|$)", t):
            return "generic"
        b = base_name(t)
        if b.startswith("__C.") and "." not in b[4:]:
            return "class" if b[4:] in self.objc else "imported C"
        if b in self.new:
            if self.new[b] == "C":
                return "class"
            return "frozen, the OS lacks it" if b in self.frozen else "the OS lacks it"
        d = self.decl(b)
        kind = self.os.get(b)
        if kind == "C" or (d and d["kind"] in ("class", "actor")):
            return "class"
        if d and d["kind"] == "protocol":
            return "existential"
        if kind is None and d is None:
            return "unresolved"
        frozen = "frozen" if d and any(x.startswith("@frozen") for x in d["attrs"]) else \
            "resilient"
        what = d["kind"] if d else {"V": "struct", "O": "enum"}.get(kind, "type")
        if what == "enum" and d is not None and not any(p for _n, p in d["cases"]):
            what = "enum without payloads"
        return f"{frozen} {what} the OS has"

    def answer(self, d):
        """The typed default the layer gives a result, or None, read as mklayer_stubs.c does."""
        t = result_of(d)
        if t is None:
            return None
        t = EXTENSION.sub("", t)
        if t in NAMED:
            return NAMED[t]
        if t.startswith("[") and t.endswith("]"):
            return "empty-dictionary" if re.search(r"^\[[^\[\]]* : ", t) else "empty-array"
        for p, a in (("Swift.Array<", "empty-array"), ("Swift.Dictionary<", "empty-dictionary"),
                     ("Swift.Set<", "empty-set")):
            if t.startswith(p):
                return a
        if re.match(r"^Swift\.Unsafe(Mutable)?Pointer<.*>$", t):
            return "zero"
        m = KEY.search(d)
        if m:
            return "defaultValue"
        if t.endswith("?"):
            inner = t[:-1]
            sh = self.shape(inner)
            if sh == "class" or inner == "Swift.AnyObject" or \
                    re.match(r"^(\[.*\]|Swift\.(Array|Dictionary|Set)<.*>)$", inner):
                return "zero"
            b = base_name(inner)
            if b in self.frozen:
                return "nil-byte" if self.frozen[b] == "e:2" else None
            return "nil bytes" if sh == "the OS lacks it" else None
        b = base_name(t)
        if b in self.frozen:
            return frozen_answer(self.frozen[b])
        return "standin" if self.shape(t) == "the OS lacks it" else None


def answer_before(d):
    """What return_class gave before the result shapes: the last arrow's type, by name."""
    t = result_of(d, last_arrow=True)
    if t is None or t in NEW_NAMES:
        return None
    if t in NAMED:
        return NAMED[t]
    if (t.startswith("[") and t.endswith("]")) or \
            t.startswith(("Swift.Array<", "Swift.Dictionary<", "Swift.Set<")):
        return "collection"
    return "zero" if re.match(r"^Swift\.Unsafe(Mutable)?Pointer<.*>$", t) else None


def frozen_answer(tokens):
    toks = tokens.split()
    if len(toks) == 1 and toks[0].startswith("e:"):
        return "zero"
    scalars = data = 0
    for t in toks:
        if t.startswith("s:"):
            continue
        if not t.startswith("d:"):
            return None
        _, size, align = t.split(":")[:3]
        if size != align or int(size) > 8:
            return None
        scalars += 1
        data += int(size)
    return "scalars" if scalars <= 4 else "bytes" if data > 32 else None


def demangle(syms):
    out = subprocess.run(["xcrun", "swift-demangle"], input="\n".join(s[1:] for s in syms) + "\n",
                         capture_output=True, text=True, check=True).stdout.split("\n")
    return dict(zip(syms, out))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("missing")
    ap.add_argument("--baseline", default=os.path.join(ROOT, "baseline", "ios-17.0-full.json.gz"))
    ap.add_argument("--frozen-layouts",
                    default=os.path.join(ROOT, "build", "oslift", "frozen-layouts.txt"))
    ap.add_argument("--sdk", default=subprocess.run(
        ["xcrun", "--sdk", "iphoneos", "--show-sdk-path"], capture_output=True,
        text=True).stdout.strip())
    ap.add_argument("--reports", help="a directory of coverage reports to put in the same shapes")
    ap.add_argument("--json", help="write every function's class here")
    a = ap.parse_args()
    missing = json.load(open(a.missing))
    code = [s for s in missing if classify(s) == "code" and s.startswith("_$s")]
    wanted = code + [s for s in missing if s.endswith(("Mn", "Tu")) and s.startswith("_$s")]
    dem = demangle(wanted)
    with gzip.open(a.baseline, "rt") as f:
        types = Types(missing, dem, json.load(f), a.frozen_layouts, a.sdk)
    asyncs = {s[:-2] for s in missing if s.endswith("Tu")}

    rows, counts = {}, collections.Counter()
    for s in code:
        d = dem.get(s, "")
        if s.endswith("Ma"):
            counts["metadata accessor"] += 1
            continue
        if s.endswith(("vpZ", "vp")):
            counts["property descriptor, classified code"] += 1
            continue
        if re.search(r"\.(modify|read|modify2|read2|unsafeAddressor|unsafeMutableAddressor) : ", d):
            rows[s] = (None, "coroutine or addressor")
            continue
        new = types.answer(d) if d else None
        t = result_of(d) if d else None
        shape = None if new else types.shape(EXTENSION.sub("", t)) if t else "no result read"
        rows[s] = (new, shape, bool(d and answer_before(d)))
    print(f"{len(missing)} symbols; {len(code)} Swift code, of which "
          + ", ".join(f"{n} {k}" for k, n in counts.items()))
    answered = collections.Counter(r[0] for r in rows.values() if r[0])
    before = collections.Counter(r[0] for r in rows.values() if r[0] and r[2])
    left = collections.Counter(r[1] for r in rows.values() if not r[0])
    print(f"\n{len(rows)} stubs: {sum(answered.values())} with a typed default "
          f"({sum(before.values())} of them with one before), {sum(left.values())} without")
    print("     now  before")
    for k, n in answered.most_common():
        print(f"  {n:7} {before[k]:7} {k}")
    print("without, by shape:")
    for k, n in left.most_common():
        print(f"  {n:7} {k}")
    a_ok = sum(1 for s in asyncs if s in rows and rows[s][0])
    a_before = sum(1 for s in asyncs if s in rows and rows[s][2])
    print(f"\nasync entries: {len(asyncs & set(rows))}, {a_ok} resuming their caller "
          f"({a_before} before)")

    if a.reports:
        hazards = {}
        for p in sorted(glob.glob(os.path.join(a.reports, "*.json"))):
            for s, v in json.load(open(p))["symbols"].items():
                if v.get("hazard") in ("result-unknown", "indirect-result", "async"):
                    hazards[s[:-2] if s.endswith("Tu") else s] = v["hazard"]
        dem.update(demangle([s for s in hazards if s not in dem]))
        by = collections.Counter()
        for s, h in hazards.items():
            d = dem.get(s, "")
            t = result_of(d) if d else None
            new = types.answer(d) if d else None
            by[(h, f"now {new}" if new else types.shape(EXTENSION.sub("", t)) if t
                else "no result read")] += 1
        print(f"\n{len(hazards)} distinct result hazards in {a.reports}, by what the census reads "
              f"each as now:")
        for (h, sh), n in sorted(by.items(), key=lambda kv: (kv[0][1][:4] != "now ", -kv[1])):
            print(f"  {n:5} {h:16} {sh}")
    if a.json:
        with open(a.json, "w") as f:
            json.dump(rows, f)


if __name__ == "__main__":
    main()

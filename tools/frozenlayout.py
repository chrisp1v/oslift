#!/usr/bin/env python3
"""frozenlayout.py -- where the stored properties of each @frozen type an SDK adds sit, in terms the
device can evaluate without the SDK. Mac, once per SDK; tools/sdkmap.py runs it.

  frozenlayout.py --worklist build/sdk/<ver>/worklist.json [--out DIR] [--table frozen-layouts.txt]

(The standalone form reads the new nominal type descriptors out of a worklist sdkmap has already
written and prints what plan() makes of them, for a look without rerunning sdkmap.)

A stand-in the layer writes on the phone has the empty tuple's value witnesses: size 0. That is
right for a resilient type, which an app only ever handles through its metadata, and wrong for a
@frozen one, whose layout the app inlines. ChatGPT passes `_ContainerValueWritingModifier<Bool>?`
as two registers, a key path and a Bool, and tests `nil` as the key path being 0; SwiftUI's
generic code copies the same value through the stand-in's metadata, 0 bytes of it.

What a frozen type's layout is made of is in its .swiftinterface: a frozen type has to print
every stored property, private ones included, in declaration order. What each property's type
is made of is a harder question to answer from text -- typealiases, C types, dependent members,
sugar -- so the compiler answers it. For every type a "mirror" is compiled, a struct with the same
generic signature and the same stored properties, plus one single-property mirror per property,
with `swiftc -emit-ir` against the SDK. From the IR come, per property:

  * the property's type as the runtime mangles it, out of the mirror's reflection field
    descriptor. Its symbolic references are relative pointers to descriptors, and the global
    holding the name lists each one's textual mangling, so the plain name is rebuilt from those.
  * the property's layout, when it is fixed: the single-property mirror's value witness table is a
    constant with size, stride, flags and extra inhabitants, or is one the runtime exports
    ($sBoWV for a native reference, $sBOWV for one that may be Objective-C, $sBi64_WV...).

and per type, the whole mirror's layout when it is fixed, which the device checks its own sum
against. Each property then becomes one of:

  param  a generic argument, by its index among the type's flattened generic parameters
  pod    plain data of a size and alignment with no extra inhabitants: copied with memcpy
  native a reference with native Swift refcounting (swift_retain)
  unknown a reference that may be an Objective-C object (swift_unknownObjectRetain)
  type   anything else, by its mangled name, which the device resolves with
         swift_getTypeByMangledNameInContext in the stand-in's own generic context -- with the
         property's fixed layout beside it when it has one, for the device to check
  struct another frozen type this SDK adds, laid out in place from its own properties

Where a type references something no supported OS has, it is reduced to what has the same layout
everywhere when the shape allows it -- a class to a reference, an Optional class to
Optional<AnyObject>, a closure to `() -> ()` -- and is otherwise "unknown", which leaves the
whole type to the empty stand-in it gets today, with the reason recorded.

A frozen enum without payloads is its tag and nothing else, so its layout is a single row,
`enum` and its case count, checked against a mirror enum of as many cases: one byte for up to 256,
the values past the last case its extra inhabitants. ChatGPT's `ScrollPhase?` is one byte whose
nil is 5 -- swiftc's code for it compares the byte with 5 -- and a stand-in of size 0 under it
moved every field after it in ChatGPT's own runtime-laid-out structs. An enum with payloads is
left out: its witnesses are the payload cases' (single payload), or its tag is in the payloads'
spare bits, which only the compiler knows (several).
"""
import argparse
import glob
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
sys.path.insert(0, HERE)

MIRROR_MODULE = "osliftmirror"
# Compiling all mirrors at once takes about as long as one; a mirror that does not compile is
# taken out and the rest compiled again, this many times at most.
COMPILE_ROUNDS = 6

# The value witness flags this cares about, as swift_initStructMetadata reads them.
ALIGNMENT_MASK = 0x000000FF
IS_NON_POD = 0x00010000
INCOMPLETE = 0x00400000

# Value witness tables the runtime exports, which IRGen gives a mirror whose single property has
# that layout, and what each one is: (kind, size, alignment).
KNOWN_WITNESSES = {
    "$sBoWV": ("native", 8, 8),
    "$sBOWV": ("unknown", 8, 8),
    "$sBi8_WV": ("pod", 1, 1),
    "$sBi16_WV": ("pod", 2, 2),
    "$sBi32_WV": ("pod", 4, 4),
    "$sBi64_WV": ("pod", 8, 8),
    # Int128 and SIMD4<Float>: 16 bytes at 16-byte alignment, measured in a mirror
    # { Int8, Int128 } that comes out 32 bytes.
    "$sBi128_WV": ("pod", 16, 16),
    "$sytWV": ("pod", 0, 1),
}
# The Builtin types a frozen type stores directly: (row, a type every OS has with that layout).
# RawPointer's one extra inhabitant is null, as UnsafeRawPointer's is (a mirror of
# UnsafeMutablePointer<Int> reports 1), so it is looked up as that.
BUILTINS = {
    "Int8": (["pod", 1, 1], "Swift.Int8"),
    "Int16": (["pod", 2, 2], "Swift.Int16"),
    "Int32": (["pod", 4, 4], "Swift.Int32"),
    "Int64": (["pod", 8, 8], "Swift.Int64"),
    "Word": (["pod", 8, 8], "Swift.Int"),
    "Int128": (["pod", 16, 16], "Swift.Int128"),
    "RawPointer": (["type", "SV", 8, 8, 1], "Swift.UnsafeRawPointer"),
    "NativeObject": (["native"], "Swift.AnyObject"),
}

# Layout-equivalent stand-ins for a property whose own type some supported OS lacks. Every thick
# Swift function is a function pointer and a native context: 16 bytes, the pointer's extra
# inhabitants. An Optional class reference is one word whose 0 is nil, and Optional<AnyObject>
# retains through swift_unknownObjectRetain, which is right for a native object too.
THICK_FUNCTION = "yyc"
OPTIONAL_REFERENCE = "yXlSg"

# What the Swift parser in sdkmap's SDK prints. Stripped before anything else is read, so that a
# brace in a string or a comment does not move the depth.
STRING = re.compile(r'"""[\s\S]*?"""|#"[^\n]*?"#|"(?:\\.|[^"\\\n])*"')
BLOCK_COMMENT = re.compile(r"/\*[\s\S]*?\*/")
LINE_COMMENT = re.compile(r"//[^\n]*")
MODULE_ABI = re.compile(r"-module-abi-name\s+(?P<abi>[A-Za-z_][A-Za-z0-9_]*)")
WORD = re.compile(r"[A-Za-z_][A-Za-z0-9_]*|`[^`]+`")
QUALIFIED = re.compile(r"(?:[A-Za-z_][A-Za-z0-9_]*|`[^`]+`)"
                       r"(?:(?:::|\.)(?:[A-Za-z_][A-Za-z0-9_]*|`[^`]+`))*")

KEYWORDS = {"struct", "enum", "class", "actor", "protocol", "extension", "var", "let", "func",
            "init", "deinit", "subscript", "typealias", "associatedtype", "case", "macro",
            "operator", "precedencegroup", "import"}
NOMINAL = {"struct", "enum", "class", "actor", "protocol"}
MODIFIERS = {"public", "internal", "private", "fileprivate", "package", "open", "final", "static",
             "nonisolated", "indirect", "mutating", "nonmutating", "override", "required",
             "convenience", "dynamic", "lazy", "weak", "unowned", "optional", "prefix",
             "postfix", "infix", "distributed", "isolated", "consuming", "borrowing",
             "__consuming", "unsafe"}
# `class` is a modifier only in front of a member.
CLASS_MEMBER = {"func", "var", "let", "subscript", "final", "override", "public", "open",
                "internal", "package", "private", "fileprivate", "nonisolated"}
# Attributes a stored property can carry that do not change its storage. Anything else could be
# a property wrapper, whose storage is the wrapper and not the type written.
STORAGE_NEUTRAL = re.compile(r"^@(?:usableFromInline|_hasStorage|_documentation|"
                             r"_alwaysEmitIntoClient|available|_spi|preconcurrency|safe|unsafe|"
                             r"_preInverseGenerics|exclusivity|_borrowed|_noMetadata|objc|"
                             r"_optimize|inline|_semantics|_effects|"
                             r"(?:[A-Za-z_][A-Za-z0-9_]*(?:::|\.))*[A-Za-z_]*Actor)\b")
# Which modifiers change what a stored property stores.
STORAGE_MODIFIERS = re.compile(r"^(?:weak|unowned|lazy)\b")


# ---------------------------------------------------------------------------------------------
# Reading the interfaces

def interfaces(sdk):
    """[(module, path)] for every Swift module the SDK has an interface for, one per module."""
    out = {}
    for pattern in ("System/Library/Frameworks/*.framework/Modules/*.swiftmodule",
                    "usr/lib/swift/*.swiftmodule"):
        for d in sorted(glob.glob(os.path.join(sdk, pattern))):
            module = os.path.basename(d)[: -len(".swiftmodule")]
            for arch in ("arm64e-apple-ios", "arm64-apple-ios"):
                path = os.path.join(d, arch + ".swiftinterface")
                if os.path.exists(path):
                    out.setdefault(module, path)
                    break
    return sorted(out.items())


def matching(text, i):
    """The index of the bracket closing the one at text[i]. `->` closes nothing."""
    pairs = {"(": ")", "[": "]", "<": ">", "{": "}"}
    stack = []
    while i < len(text):
        c = text[i]
        if c in pairs:
            stack.append(pairs[c])
        elif c == ">" and i and text[i - 1] == "-":
            pass
        elif stack and c == stack[-1]:
            stack.pop()
            if not stack:
                return i
        i += 1
    return len(text) - 1


def split_top(text, sep=","):
    """text split at `sep` where no bracket is open."""
    out, depth, start, i = [], 0, 0, 0
    while i < len(text):
        c = text[i]
        if c in "([<{":
            depth += 1
        elif c in ")]}" or (c == ">" and not (i and text[i - 1] == "-")):
            depth -= 1
        elif depth == 0 and text.startswith(sep, i):
            out.append(text[start:i])
            start = i + len(sep)
            i += len(sep)
            continue
        i += 1
    out.append(text[start:])
    return [p.strip() for p in out if p.strip()]


def find_top(text, word):
    """The index of `word` standing alone where no bracket is open, or -1."""
    depth = 0
    for i, c in enumerate(text):
        if c in "([<{":
            depth += 1
        elif c in ")]}" or (c == ">" and not (i and text[i - 1] == "-")):
            depth -= 1
        elif depth == 0 and text.startswith(word, i) and \
                (i == 0 or not (text[i - 1].isalnum() or text[i - 1] == "_")) and \
                (i + len(word) == len(text) or not (text[i + len(word)].isalnum() or
                                                    text[i + len(word)] == "_")):
            return i
    return -1


def leading(line):
    """(attributes, modifiers, keyword, rest) of a declaration line; keyword None for a line of
    attributes alone; None for anything else."""
    s, i, attrs, mods = line.strip(), 0, [], []
    while i < len(s):
        while i < len(s) and s[i] == " ":
            i += 1
        if i >= len(s):
            break
        if s[i] == "@":
            j = i + 1
            while j < len(s) and (s[j].isalnum() or s[j] in "_:."):
                j += 1
            if j < len(s) and s[j] == "(":
                j = matching(s, j) + 1
            attrs.append(s[i:j])
            i = j
            continue
        m = WORD.match(s, i)
        if not m:
            return None
        w, j = m.group(0), m.end()
        if j < len(s) and s[j] == "(" and w in ("nonisolated", "unowned", "private", "internal",
                                                "public", "package", "fileprivate", "open"):
            j = matching(s, j) + 1
            mods.append(s[i:j])
            i = j
            continue
        if w == "class":
            nxt = WORD.match(s, j + 1) if j < len(s) else None
            if nxt and nxt.group(0) in CLASS_MEMBER:
                mods.append(w)
                i = j
                continue
        if w in MODIFIERS:
            mods.append(w)
            i = j
            continue
        if w in KEYWORDS:
            return attrs, mods, w, s[j:].strip()
        return None
    return attrs, mods, None, ""


def header(rest):
    """(name, [generic parameter texts], inheritance, where) of a type or extension header."""
    rest = rest.rstrip()
    if rest.endswith("{"):
        rest = rest[:-1].rstrip()
    m = QUALIFIED.match(rest)
    if not m:
        return None
    name, i = m.group(0), m.end()
    params = []
    if i < len(rest) and rest[i] == "<":
        j = matching(rest, i)
        params = split_top(rest[i + 1:j])
        i = j + 1
    tail = rest[i:].strip()
    where = ""
    w = find_top(tail, "where")
    if w >= 0:
        where, tail = tail[w + len("where"):].strip(), tail[:w].strip()
    inherits = tail[1:].strip() if tail.startswith(":") else ""
    return name, params, inherits, where


def components(name):
    """`SwiftUICore::Text.SwiftUICore::Layout` -> [(SwiftUICore, Text), (SwiftUICore, Layout)]."""
    out = []
    for part in re.split(r"\.(?![^<]*>)", name):
        module, _, leaf = part.rpartition("::")
        out.append((module or None, leaf.strip("`")))
    return out


def stored_properties(attrs, mods, rest):
    """[(name, type text)] a property declaration stores, or [] for a computed one."""
    if "static" in mods or "class" in mods:
        return []
    accessor = rest.endswith("{") or find_top(rest, "get") >= 0 and "{" in rest
    if accessor and "@_hasStorage" not in attrs:
        return []
    body = rest
    brace = body.find("{")
    if brace >= 0:
        body = body[:brace]
    out = []
    for binding in split_top(body):
        eq = find_top(binding, "=")
        if eq >= 0:
            binding = binding[:eq]
        name, colon, typ = binding.partition(":")
        if not colon:
            return None
        out.append((name.strip().strip("`"), typ.strip()))
    return out


def parse_interface(module, path):
    """(abi module, [declarations], [extensions]) out of one interface.

    A declaration: {"module", "kind", "name", "attrs", "mods", "params", "inherits", "where",
    "parent": a declaration, an extension or None, "fields": [field], "cases": [(name, payload)]}.
    Inside `#if` only the first branch is read: the interface printer writes a declaration once
    per feature guard, each a whole declaration, and the first is the newest compiler's.
    """
    with open(path, errors="replace") as f:
        raw = f.read()
    abi = MODULE_ABI.search(raw[:8000])
    abi = abi.group("abi") if abi else module
    text = LINE_COMMENT.sub("", STRING.sub('""', BLOCK_COMMENT.sub(" ", raw)))
    decls, extensions = [], []
    scopes = []          # (body depth, the declaration or extension)
    depth, pending, branches = 0, [], []
    for line in text.splitlines():
        s = line.strip()
        if s.startswith("#if"):
            branches.append(True)
            continue
        if s.startswith("#else") or s.startswith("#elseif"):
            if branches:
                branches[-1] = False
            continue
        if s.startswith("#endif"):
            if branches:
                branches.pop()
            continue
        if not all(branches):
            continue
        top = scopes[-1][1] if scopes else None
        if (scopes[-1][0] if scopes else 0) == depth and s:
            lead = leading(s)
            if lead and lead[2] is None:
                pending += lead[0]
                continue
            if lead:
                attrs, mods, kw, rest = pending + lead[0], lead[1], lead[2], lead[3]
                pending = []
                if kw in NOMINAL or kw == "extension":
                    h = header(rest)
                    if h and s.endswith("{"):
                        name, params, inherits, where = h
                        rec = {"module": module, "abi": abi, "kind": kw, "name": name,
                               "attrs": attrs, "mods": mods, "params": params,
                               "inherits": inherits, "where": where, "parent": top,
                               "fields": [], "cases": [], "line": s}
                        (extensions if kw == "extension" else decls).append(rec)
                        scopes.append((depth + 1, rec))
                elif kw in ("var", "let") and top is not None and top["kind"] == "struct":
                    props = stored_properties(attrs, mods, rest)
                    if props is None:
                        top.setdefault("unreadable", s)
                    for name, typ in props or ():
                        top["fields"].append({"name": name, "type": typ, "attrs": attrs,
                                              "mods": mods})
                elif kw == "typealias" and top is not None and top["kind"] == "struct":
                    # A struct's own typealiases, for a stored property spelled with one: an
                    # internal alias cannot be named by a mirror compiled outside the module, but
                    # its right-hand side is often written in public types (SwiftUI's
                    # FillShapeView.ViewType is ModifiedContent<_ShapeView<...>, ...>).
                    name, eq, rhs = rest.partition("=")
                    if eq and WORD.match(name.strip()):
                        top.setdefault("aliases", {})[name.strip()] = rhs.strip()
                elif kw == "case" and top is not None and top["kind"] == "enum":
                    for c in split_top(rest):
                        cm = WORD.match(c)
                        if cm:
                            top["cases"].append((cm.group(0), "(" in c))
            else:
                pending = []
        depth += line.count("{") - line.count("}")
        while scopes and scopes[-1][0] > depth:
            scopes.pop()
    return abi, decls, extensions


class Registry:
    """Every nominal type the interfaces declare, by its ABI-qualified path."""

    def __init__(self, sdk):
        self.by_path, self.abi_of, self.decls = {}, {}, []
        parsed = []
        for module, path in interfaces(sdk):
            abi, decls, extensions = parse_interface(module, path)
            self.abi_of[module] = abi
            parsed.append((module, decls, extensions))
        # Two passes: an extension can extend a type another interface declares.
        for module, decls, _ext in parsed:
            for d in decls:
                if not isinstance(d["parent"], dict) or d["parent"]["kind"] != "extension":
                    self._place(d)
        for module, decls, _ext in parsed:
            for d in decls:
                if isinstance(d["parent"], dict) and d["parent"]["kind"] == "extension":
                    self._place(d)

    def path_of(self, d):
        if "path" in d:
            return d["path"]
        p = d["parent"]
        if p is None:
            d["path"] = (d["abi"], (d["name"],))
        elif p["kind"] == "extension":
            target = self.extended(p)
            d["path"] = (target["path"][0], target["path"][1] + (d["name"],)) if target else \
                (d["abi"], ("<extension of %s>" % p["name"], d["name"]))
        else:
            parent = self.path_of(p)
            d["path"] = (parent[0], parent[1] + (d["name"],))
        return d["path"]

    def _place(self, d):
        path = self.path_of(d)
        self.by_path.setdefault(path, d)
        self.decls.append(d)

    def extended(self, ext):
        if "target" not in ext:
            ext["target"] = self.lookup(ext["name"], ext["module"])
        return ext["target"]

    def lookup(self, name, module):
        """The declaration a qualified type name written in `module` names, or None."""
        comps = components(name)
        if not comps:
            return None
        first_module = comps[0][0]
        leaves = [leaf for _m, leaf in comps]
        candidates = []
        if first_module:
            candidates.append((self.abi_of.get(first_module, first_module), tuple(leaves)))
        elif len(leaves) > 1 and leaves[0] in self.abi_of:
            candidates.append((self.abi_of[leaves[0]], tuple(leaves[1:])))
        candidates.append((self.abi_of.get(module, module), tuple(leaves)))
        for c in candidates:
            if c in self.by_path:
                return self.by_path[c]
        hits = [d for p, d in self.by_path.items() if p[1] == tuple(leaves)]
        return hits[0] if len(hits) == 1 else None

    def levels(self, d):
        """([generic parameter texts, outermost first], [where clauses]) of a declaration."""
        params, where = [], []
        p = d["parent"]
        if p is not None:
            if p["kind"] == "extension":
                target = self.extended(p)
                if target is not None:
                    params, where = self.levels(target)
                    params, where = list(params), list(where)
                if p["where"]:
                    where.append(p["where"])
            else:
                params, where = self.levels(p)
                params, where = list(params), list(where)
        params += d["params"]
        if d["where"]:
            where.append(d["where"])
        return params, where


def param_name(text):
    """`Content : SwiftUICore::View` -> Content; `each T` -> T; `let count : Int` -> count."""
    text = re.sub(r"^(?:each|let)\s+", "", text.strip())
    return WORD.match(text).group(0).strip("`")


# ---------------------------------------------------------------------------------------------
# Mirrors

def expand_own_alias(text, d):
    """A property's type written with one of its own struct's typealiases -- `ViewType`, or
    `Module::Struct<A, B>.Module::ViewType` -- as the alias's right-hand side, which is in the
    struct's own generic parameters and may name only public types where the alias is internal."""
    aliases = d.get("aliases") or {}
    m = re.fullmatch(r"\s*(?:(?P<owner>.+)\.)?(?:\w+::)?(?P<name>\w+)\s*", text)
    if not m or m.group("name") not in aliases:
        return text
    owner = m.group("owner")
    if owner is not None:
        bare = re.sub(r"^(?:\w+::)?", "", owner.strip())
        if not (bare == d["name"] or bare.startswith(d["name"] + "<")):
            return text
    return aliases[m.group("name")]


def substitute(text, mapping):
    """A type's text with each generic parameter named in `mapping` replaced by what it is
    bound to, where it stands as a whole name and is not a member of something else."""
    def repl(m):
        bound = mapping[m.group(0)]
        return f"({bound})" if re.search(r"->|&|\bany\b|\bsome\b", bound) else bound
    if not mapping:
        return text
    rx = re.compile(r"(?<![\w.:`])(" + "|".join(re.escape(k) for k in mapping) + r")(?![\w`])"
                    r"(?!\s*::)")
    return rx.sub(repl, text)


def bound_arguments(text, registry, module):
    """(the declaration a field's type text names as a plain nominal, [argument texts, flattened
    across levels]) or (None, None) when the text is anything but a path of names."""
    t = text.strip()
    parts, i = [], 0
    while i < len(t):
        m = QUALIFIED.match(t, i)
        if not m:
            return None, None
        # A qualified match runs across dots; split it back into the levels it names.
        segs = re.split(r"\.(?!:)", m.group(0))
        i = m.end()
        args = []
        if i < len(t) and t[i] == "<":
            j = matching(t, i)
            args = split_top(t[i + 1:j])
            i = j + 1
        for s in segs[:-1]:
            parts.append((s, []))
        parts.append((segs[-1], args))
        if i < len(t):
            if t[i] != ".":
                return None, None
            i += 1
    name = ".".join(p for p, _a in parts)
    d = registry.lookup(name, module)
    if d is None:
        return None, None
    return d, [a for _p, args in parts for a in args]


class Mirrors:
    """The Swift source of every mirror, one struct to a line, so a compile error's line number
    says which mirror it is."""

    def __init__(self):
        self.lines, self.modules, self.enums = [], set(), set()

    def add(self, name, params, where, fields, module, attrs="", suppress=""):
        generics = f"<{', '.join(params)}>" if params else ""
        clause = f" where {', '.join(where)}" if where else ""
        # `let`, which lays out the same as `var` and is the only way a @_staticExclusiveOnly
        # type such as Synchronization's _MutexHandle may be stored.
        body = "; ".join(f"let f{i}: {t}" for i, t in enumerate(fields))
        conformances = f" : {suppress}" if suppress else ""
        self.lines.append((name, f"{attrs}struct {name}{generics}{conformances}{clause} "
                                 f"{{ {body} }}"))
        # Every module a name is qualified with, either way an interface writes it, and the one
        # that declared the type, whose own names it may leave unqualified.
        self.modules.add(module)
        for t in fields + params + where:
            self.modules.update(re.findall(r"(?<![\w.:])([A-Za-z_][A-Za-z0-9_]*)(?:::|\.)", t))

    def add_enum(self, name, cases):
        """A no-payload enum of `cases` cases: its layout is its case count's, whatever they are
        called, and whatever raw type or generic parameters the real one has."""
        self.enums.add(name)
        names = ", ".join(f"c{i}" for i in range(cases))
        self.lines.append((name, f"enum {name} {{ case {names} }}"))

    def source(self, dropped, imports):
        head = [f"import {m}" for m in sorted(imports)]
        out, at = list(head), {}
        for name, line in self.lines:
            if name in dropped:
                continue
            out.append(line)
            at[len(out)] = name
        return "\n".join(out) + "\n", at


def compile_mirrors(mirrors, sdk, target, work, import_name):
    """({mirror name: what its IR says}, {mirror name: the first compile error that named it}).

    `import_name(module)` is the module to import for names qualified with `module`, or None:
    SwiftUICore cannot be imported ("an implementation detail of SwiftUI") and its names resolve
    through SwiftUI's re-export, module selector and all."""
    os.makedirs(work, exist_ok=True)
    src, ll = os.path.join(work, "mirrors.swift"), os.path.join(work, "mirrors.ll")
    imports = {n for n in (import_name(m) for m in mirrors.modules) if n}
    dropped = {}
    for _round in range(COMPILE_ROUNDS):
        text, at = mirrors.source(dropped, imports)
        with open(src, "w") as f:
            f.write(text)
        cmd = ["xcrun", "swiftc", "-emit-ir", "-target", target, "-sdk", sdk,
               "-module-name", MIRROR_MODULE, "-parse-as-library",
               "-Xfrontend", "-disable-availability-checking", src, "-o", ll]
        p = subprocess.run(cmd, capture_output=True, text=True)
        if p.returncode == 0:
            with open(ll) as f:
                return read_ir(f.read(), [n for n, _l in mirrors.lines if n not in dropped],
                               mirrors.enums), \
                    dropped
        bad, unimportable = {}, set()
        for m in re.finditer(r"mirrors\.swift:(\d+):\d+: error: (.*)", p.stderr):
            line, why = int(m.group(1)), m.group(2).strip()
            if line in at:
                bad.setdefault(at[line], why)
            elif line <= len(imports):
                unimportable.add(sorted(imports)[line - 1])
        if not bad and not unimportable:
            raise RuntimeError("the mirrors do not compile, and no error names one:\n" +
                               p.stderr[-2000:])
        dropped.update(bad)
        imports -= unimportable
    raise RuntimeError(f"the mirrors still do not compile after {COMPILE_ROUNDS} rounds")


# ---------------------------------------------------------------------------------------------
# Reading the IR

def mangled_prefix(name, kind="V"):
    return f"$s{len(MIRROR_MODULE)}{MIRROR_MODULE}{len(name)}{name}{kind}"


GLOBAL = re.compile(r'^@"(?P<name>[^"]+)" = (?P<rest>.*)$', re.M)
LLVM_ESCAPE = re.compile(r"\\([0-9A-Fa-f]{2})")


def initializer_elements(rest):
    """The top-level elements of a global's initializer. Its type comes first and its value
    second, and both open with the same bracket."""
    first = rest.find("{")
    open_value = rest.find("{", matching(rest, first) + 1)
    return split_top(rest[open_value + 1:matching(rest, open_value)])


def symbolic_name(global_name, rest):
    """(the plain mangled name, [descriptor symbols it refers to], whether rebuilding it may have
    moved a back-reference) out of a `symbolic ...` global: its name lists each reference's
    textual mangling in order, its initializer says where each one sits among the literal bytes."""
    texts = iter(global_name.split(" ")[2:])
    out, targets, pieces = [], [], []
    elements = initializer_elements(rest)
    k = 0
    while k < len(elements):
        e = elements[k]
        lit = re.match(r'\[\d+ x i8\] c"(.*)"$', e)
        num = re.match(r"i8 (\d+)$", e)
        if lit:
            pieces.append(("literal",
                           LLVM_ESCAPE.sub(lambda m: chr(int(m.group(1), 16)), lit.group(1))))
        elif num and 1 <= int(num.group(1)) <= 0x17 and k + 1 < len(elements) and \
                elements[k + 1].startswith("i32"):
            target = re.search(r'@"(?:got\.)?([^"]+)"', elements[k + 1])
            targets.append(target.group(1) if target else None)
            pieces.append(("ref", next(texts)))
            k += 1
        elif num and int(num.group(1)) == 0:
            break
        elif num:
            pieces.append(("literal", chr(int(num.group(1)))))
        k += 1
    out = [text for _kind, text in pieces]
    return "".join(out), targets, moved_back_reference(pieces)


# The pieces of a type mangling whose digits are not an identifier's length.
NOT_LENGTH = re.compile(r"q(?:d\d*_)?\d*_|Q[yY]\d*_|B[ifv]\d+_|S[a-zA-Z]|Sc[a-zA-Z]")


def back_references(text):
    """(whether a piece of a mangling holds a back-reference, whether it names anything a later
    back-reference could count). A back-reference is a substitution, `A` and an index, or a word
    substitution, an identifier whose length starts with 0. Identifiers are skipped by their
    length prefix; anything not understood counts as a back-reference."""
    i, refers, names = 0, False, False
    while i < len(text):
        m = NOT_LENGTH.match(text, i)
        if m:
            i = m.end()
            continue
        c = text[i]
        if c.isdigit():
            j = i
            while j < len(text) and text[j].isdigit():
                j += 1
            refers |= text[i] == "0"
            names = True
            i = j + int(text[i:j])
            continue
        refers |= c == "A"
        i += 1
    return refers, names


def demangles_as(mangled, text, params):
    """Whether a rebuilt mangling that moved_back_reference cannot vouch for still names the type
    its mirror declared: it demangles, with its generic parameters as the demangler prints them --
    A, B, C at one level -- to the declared text with module qualifiers dropped. Positions are what
    the check guards; this compares the result, so a back-reference that did move fails it."""
    if not text or not params or len(params) > 26:
        return False
    try:
        out = subprocess.run(["xcrun", "swift-demangle", "--simplified"], input=f"$s{mangled}D",
                             capture_output=True, text=True).stdout.strip()
    except OSError:
        return False
    if not out or out == f"$s{mangled}D":
        return False
    declared = re.sub(r"\b[A-Za-z_]\w*::", "", text)
    for k, name in enumerate(params):
        declared = re.sub(rf"\b{re.escape(name)}\b", chr(ord("A") + k), declared)
    def bare(t):
        return re.sub(r"\s+", "", re.sub(r"\b(?:Swift|SwiftUI|SwiftUICore|CoreFoundation|"
                                        r"CoreGraphics|Foundation)\.", "", t))
    # The demangler names an associated type with its protocol -- A.InsettableShape.InsetShape --
    # where a declaration writes the parameter's member alone: Content.InsetShape.
    out = re.sub(r"\b([A-Z]\d*)\.(?:[A-Za-z_]\w*\.)+([A-Za-z_]\w*)\b", r"\1.\2", bare(out))
    return out == bare(declared)


def moved_back_reference(pieces):
    """Whether rebuilding a name may have moved one of its back-references. A symbolic reference
    is one entry of the substitution table and adds no words; its textual mangling is several
    entries and several words, and was mangled on its own. So a back-reference in a literal after
    a reference may now count differently, and so may one inside a reference's text once
    anything that names something precedes it."""
    seen_ref = seen_name = False
    for kind, text in pieces:
        refers, names = back_references(text)
        if refers and (seen_ref if kind == "literal" else seen_name):
            return True
        seen_ref |= kind == "ref"
        seen_name |= names or kind == "ref"
    return False


def read_ir(ir, names, enums=()):
    """{mirror name: {"fields": [(mangled, [targets], risky)], "facts": layout or None}}.

    facts is (size, stride, flags, extra inhabitants) from a constant table, or the name of a
    table the runtime exports; None when the layout is computed at runtime."""
    globals_ = {m.group("name"): m.group("rest") for m in GLOBAL.finditer(ir)}
    symbolic = {}
    out = {}
    for name in names:
        prefix = mangled_prefix(name, "O" if name in enums else "V")
        fd = globals_.get(prefix + "MF")
        if fd is None:
            continue
        refs = re.findall(r'ptr @"(symbolic [^"]*)"', fd)
        fields = []
        for g in refs[1:]:
            if g not in symbolic:
                symbolic[g] = symbolic_name(g, globals_[g])
            fields.append(symbolic[g])
        facts = None
        vwt = globals_.get(prefix + "WV")
        if vwt is not None:
            m = re.search(r"i64 (\d+), i64 (\d+), i32 (\d+), i32 (\d+) \}", vwt)
            if m:
                size, stride, flags, xi = (int(x) for x in m.groups())
            # An enum's table goes on past the extra inhabitants with its three enum witnesses.
            m = m or re.search(r"i64 (\d+), i64 (\d+), i32 (\d+), i32 (\d+), ptr", vwt)
            if m:
                size, stride, flags, xi = (int(x) for x in m.groups())
                if not flags & INCOMPLETE:
                    facts = (size, stride, flags, xi)
        else:
            for holder in (prefix + "Mf", prefix + "MP"):
                m = re.search(r'@"(?:got\.)?(\$s[^"]*WV)"', globals_.get(holder, ""))
                if m:
                    facts = m.group(1)
                    break
        out[name] = {"fields": fields, "facts": facts}
    return out


# ---------------------------------------------------------------------------------------------
# Shapes, from the demangler

def shapes(manglings):
    """{mangled type: (its node kind, the node kind of an Optional's payload or None)}, read off
    the demangler's tree: Global, TypeMangling and Type, then the type itself two spaces deeper
    each time; an Optional's payload is the first node under its TypeList's Type."""
    names = sorted(set(manglings))
    if not names:
        return {}
    p = subprocess.run(["xcrun", "swift-demangle", "--tree-only"],
                       input="\n".join(f"$s{n}D" for n in names), capture_output=True, text=True)
    out = {}
    for block in re.split(r"^Demangling for ", p.stdout, flags=re.M)[1:]:
        lines = block.splitlines()
        nodes = [(len(l) - len(l.lstrip()), l.strip().split(",")[0].replace("kind=", ""),
                  l.strip()) for l in lines[1:] if "kind=" in l]
        top = next((k for d, k, _t in nodes if d == 6), "")
        payload = None
        if top == "BoundGenericEnum" and any('text="Optional"' in t for _d, _k, t in nodes[:8]):
            at = next((i for i, (d, k, _t) in enumerate(nodes) if d == 8 and k == "TypeList"),
                      None)
            if at is not None:
                payload = next((k for d, k, _t in nodes[at + 1:] if d == 12), None)
        out[lines[0].strip()[2:-1]] = (top, payload)
    return out


# ---------------------------------------------------------------------------------------------
# From a field to its row

def generic_index(mangled):
    """The flattened index of a mangled generic parameter at depth 0, or None."""
    if mangled == "x":
        return 0
    m = re.fullmatch(r"q(\d*)_", mangled)
    if m:
        return (int(m.group(1)) + 2) if m.group(1) else 1
    return None


def describe_facts(facts):
    """(kind, size, align, extra inhabitants, pod) for a fixed layout, or None."""
    if facts is None:
        return None
    if isinstance(facts, str):
        kind = KNOWN_WITNESSES.get(facts)
        if kind is None:
            return None
        k, size, align = kind
        return (k, size, align, 0x7fffffff if k in ("native", "unknown") else 0, k == "pod")
    size, _stride, flags, xi = facts
    pod = not flags & IS_NON_POD
    return ("fixed", size, (flags & ALIGNMENT_MASK) + 1, xi, pod)


class Planner:
    def __init__(self, registry, present, new_frozen):
        self.registry, self.present, self.new_frozen = registry, present, new_frozen
        self.mirrors = Mirrors()
        self.plans = {}        # descriptor -> plan tree before compiling
        self.counter = 0

    def name(self, tag):
        self.counter += 1
        return f"{tag}{self.counter}"

    def signature(self, d):
        """The mirror's generic parameters and requirements, and whether it is noncopyable: a
        noncopyable property only compiles in a struct that is one too. A nonescapable mirror
        does not compile at all ("an implicit initializer cannot return a ~Escapable result"),
        and Span's properties are plain pointers and counts, so the mirror stays escapable and a
        property that is itself nonescapable is laid out in place instead."""
        params, where = self.registry.levels(d)
        noncopyable = re.search(r"~\s*(?:Swift(?:::|\.))?Copyable\b", d["inherits"])
        return params, where, "~Copyable" if noncopyable else ""

    def plan_type(self, d, params, where, suppress, mapping, depth=0):
        """The mirrors for one frozen struct, its properties written in the context `params`
        with the struct's own generic parameters replaced per `mapping`. Returns a plan node:
        {"whole": mirror name, "fields": [{"mirror", "text", "nested"}]} or a reason string."""
        why = unsupported(d)
        if why:
            return why
        if d["kind"] == "enum":
            # Without payloads an enum is its tag: none for one case (or none, a namespace),
            # which the empty stand-in already is, else the smallest integer that counts the
            # cases, whose values past the last case are its extra inhabitants.
            cases = len(d["cases"])
            if cases <= 1:
                return {"whole": None, "fields": []}
            whole = self.name("E")
            self.mirrors.add_enum(whole, cases)
            return {"whole": whole, "fields": [], "enum": cases}
        fields = []
        for f in d["fields"]:
            if any(not STORAGE_NEUTRAL.match(a) for a in f["attrs"]):
                bad = next(a for a in f["attrs"] if not STORAGE_NEUTRAL.match(a))
                return f"property {f['name']} carries {bad}, which may be a property wrapper"
            if any(STORAGE_MODIFIERS.match(m) for m in f["mods"]):
                return f"property {f['name']} is {' '.join(f['mods'])}, a reference with its " \
                       f"own storage rules"
            text = substitute(expand_own_alias(f["type"], d), mapping)
            node = {"mirror": self.name("F"), "text": text, "nested": None, "name": f["name"],
                    "params": [param_name(p) for p in params] if isinstance(params, list) else None,
                    "builtin": None}
            b = re.fullmatch(r"\s*Builtin(?:::|\.)(\w+)\s*", text)
            if b:
                # Builtin's types cannot be named outside the standard library, so a mirror of
                # one does not compile; what each one is is fixed, and the whole mirror is
                # written with a type of the same layout in its place.
                if b.group(1) not in BUILTINS:
                    return f"property {f['name']} is Builtin.{b.group(1)}, which has no table row"
                node["builtin"], node["text"] = BUILTINS[b.group(1)]
                fields.append(node)
                continue
            self.mirrors.add(node["mirror"], params, where, [text], d["module"],
                             suppress=suppress)
            inner, args = bound_arguments(text, self.registry, d["module"])
            if inner is not None and inner is not d and depth < 4 and \
                    self.registry.path_of(inner) in self.new_frozen and inner["kind"] == "struct":
                inner_params = [param_name(p) for p in self.registry.levels(inner)[0]]
                if len(inner_params) == len(args):
                    nested = self.plan_type(inner, params, where, suppress,
                                            dict(zip(inner_params, args)), depth + 1)
                    node["nested"] = nested
            fields.append(node)
        whole = self.name("M")
        alignment = next((a for a in d["attrs"] if a.startswith("@_alignment")), "")
        self.mirrors.add(whole, params, where, [f["text"] for f in fields], d["module"],
                         attrs=(alignment + " ") if alignment else "", suppress=suppress)
        return {"whole": whole, "fields": fields, "alignment": alignment_of(alignment)}

    def classify(self, node, ir, shape, errors):
        """A plan node -> {"fields": [...], "expect": ...} or a reason string."""
        if isinstance(node, str):
            return node
        fields = []
        for f in node["fields"]:
            row = self.classify_field(f, ir, shape, errors)
            if isinstance(row, str):
                return f"property {f['name']}: {row}"
            fields.append(row)
        if node.get("enum"):
            fields = [["enum", node["enum"]]]
            if node["whole"] not in ir:
                return f"the enum's mirror does not compile: {errors.get(node['whole'])}"
        out = {"fields": fields}
        whole = ir.get(node["whole"], {}).get("facts")
        facts = describe_facts(whole) if whole is not None else None
        if facts:
            _k, size, align, xi, _pod = facts
            stride = whole[1] if isinstance(whole, tuple) else max(size, 1)
            out["expect"] = [size, stride, align, xi]
        if node.get("alignment"):
            out["alignment"] = node["alignment"]
        return out

    def classify_field(self, f, ir, shape, errors):
        if f["builtin"] is not None:
            return f["builtin"]
        got = ir.get(f["mirror"])
        if got is None or not got["fields"]:
            if f["nested"] is not None:
                return self.in_place(f, ir, shape, errors)
            reason = errors.get(f["mirror"], "the mirror compiled no field descriptor")
            fallback = self.fallback(f)
            return fallback if fallback else f"{f['text']} does not compile here: {reason}"
        mangled, targets, risky = got["fields"][0]
        facts = describe_facts(got["facts"])
        index = generic_index(mangled)
        if index is not None:
            return ["param", index]
        if facts and facts[0] in ("native", "unknown"):
            return [facts[0]]
        if facts and facts[4] and facts[3] == 0:
            return ["pod", facts[1], facts[2]]
        top, payload = shape.get(mangled, ("", None))
        absent = [t for t in targets if t and not self.present("_" + t)]
        foreign = [t for t in targets if t and t.startswith("$sSo")]
        if top in ("Class", "BoundGenericClass"):
            return ["unknown"]
        if top == "FunctionType":
            return ["type", THICK_FUNCTION, 16, 8, 0x7fffffff]
        if top == "BoundGenericEnum" and payload in ("Class", "BoundGenericClass"):
            return ["type", OPTIONAL_REFERENCE, 8, 8, 0x7ffffffe]
        if f["nested"] is not None:
            return self.in_place(f, ir, shape, errors)
        if risky and not demangles_as(mangled, f.get("text"), f.get("params")):
            return f"its mangled name {mangled} refers back past a symbolic reference"
        if foreign:
            return f"it is the imported C type {foreign[0]}, which the runtime cannot look up " \
                   f"by name, and not plain data"
        if absent:
            return f"it refers to {absent[0][:-2]}, which no supported OS has"
        row = ["type", mangled]
        if facts:
            row += [facts[1], facts[2], facts[3]]
        return row

    def in_place(self, f, ir, shape, errors):
        nested = self.classify(f["nested"], ir, shape, errors)
        if isinstance(nested, str):
            return f"{f['text']} is laid out in place, and {nested}"
        return ["struct", nested["fields"]] + ([nested["alignment"]]
                                                if nested.get("alignment") else [])

    def fallback(self, f):
        """A property whose type cannot be named from outside its module -- an internal class --
        is still a reference if the interface declares it a class."""
        d, _args = bound_arguments(f["text"], self.registry, "")
        if d is not None and d["kind"] in ("class", "actor"):
            return ["unknown"]
        return None


def alignment_of(attr):
    m = re.match(r"@_alignment\((\d+)\)", attr or "")
    return int(m.group(1)) if m else None


def unsupported(d):
    """Why a declaration's layout is not something a field table can say, or None."""
    attrs = " ".join(d["attrs"])
    if d["kind"] == "enum":
        payloads = sum(1 for _n, p in d["cases"] if p)
        if payloads == 0:
            return None
        if payloads == 1:
            return "single-payload enum: its witnesses switch on the payload's own extra " \
                   "inhabitants (swift_initEnumMetadataSinglePayload and its case accessors)"
        return f"multi-payload enum ({payloads} payloads): a fixed one packs its tag into the " \
               f"payloads' spare bits, which only the compiler knows"
    if "@_rawLayout" in attrs:
        return "raw layout: its storage is declared like another type's, not as properties"
    if d.get("unreadable"):
        return f"a stored property this cannot read: {d['unreadable'][:80]}"
    for p in d["params"]:
        if re.match(r"\s*let\s", p):
            return "value generic parameter: no runtime before iOS 26 lays one out"
        if re.match(r"\s*each\s", p):
            return "parameter pack: the layout of a pack's tuple is the pack runtime's"
    return None


def frozen_types(sdk):
    """The ABI-qualified name of each @frozen struct and enum the SDK's interfaces declare, as the
    phone's demangler prints one: SwiftUI.Edge, Swift.Int8, SwiftUI.Axis.Set. An app lays such a
    type out as the SDK does, so it takes one a function returns in its registers where it fits,
    whether or not it ever reads the type's metadata."""
    registry = Registry(sdk)
    out = set()
    for d in registry.decls:
        if d["kind"] in ("struct", "enum") and \
                ("@frozen" in d["attrs"] or "@_fixed_layout" in d["attrs"]):
            abi, path = registry.path_of(d)
            if not any(p.startswith("<") for p in path):
                out.add(f"{abi}.{'.'.join(path)}")
    return sorted(out)


def plan(sdk, target, descriptors, present, work):
    """({descriptor: layout}, {descriptor: why it is left out}) for each @frozen nominal type among
    `descriptors` ({nominal type descriptor symbol: its demangled name}). `present(symbol)` says
    which supported OSes export a symbol. A layout is {"fields": [field], "expect": [size,
    stride, alignment, extra inhabitants] where fixed}; an enum with no cases has no fields."""
    registry = Registry(sdk)
    frozen = {}
    for d in registry.decls:
        if d["kind"] in ("struct", "enum") and \
                ("@frozen" in d["attrs"] or "@_fixed_layout" in d["attrs"]):
            abi, path = registry.path_of(d)
            frozen.setdefault(f"{abi}.{'.'.join(path)}", d)
    wanted = {}
    for sym, text in descriptors.items():
        name = re.sub(r"^nominal type descriptor for ", "", text or "")
        name = re.sub(r"^\(extension in [A-Za-z0-9_]+\):", "", name)
        if name in frozen:
            wanted[sym] = frozen[name]
    new_paths = {registry.path_of(d) for d in wanted.values()}
    planner = Planner(registry, present, new_paths)
    nodes = {}
    for sym, d in sorted(wanted.items()):
        params, where, suppress = planner.signature(d)
        nodes[sym] = planner.plan_type(d, params, where, suppress, {})
    def import_name(module):
        if module not in registry.abi_of or module == "Swift":
            return None
        abi = registry.abi_of[module]
        return abi if abi != module and abi in registry.abi_of else module

    ir, errors = compile_mirrors(planner.mirrors, sdk, target, work, import_name)
    shape = shapes(f[0] for got in ir.values() for f in got["fields"])
    layouts, left = {}, {}
    for sym, node in sorted(nodes.items()):
        got = planner.classify(node, ir, shape, errors)
        if isinstance(got, str):
            left[sym] = got
        else:
            layouts[sym] = got
    return layouts, left


# ---------------------------------------------------------------------------------------------
# The device's table

def field_tokens(fields):
    """A layout's fields as frozen-layouts.txt spells them (see main_sdk in tools/mkshim.py)."""
    out = []
    for f in fields:
        kind = f[0]
        if kind == "param":
            out.append(f"g:{f[1]}")
        elif kind == "pod":
            out.append(f"d:{f[1]}:{f[2]}")
        elif kind == "native":
            out.append("o")
        elif kind == "unknown":
            out.append("u")
        elif kind == "type":
            out.append("t:" + ":".join(str(x) for x in f[1:]))
        elif kind == "enum":
            out.append(f"e:{f[1]}")
        elif kind == "struct":
            inner = field_tokens(f[1])
            align = f":{f[2]}" if len(f) > 2 else ""
            out.append(f"s:{len(f[1])}{align}")
            out += inner
        else:
            raise ValueError(f"no token for field kind {kind}")
    return out


def row(descriptor, layout):
    expect = ":".join(str(x) for x in layout["expect"]) if layout.get("expect") else "-"
    align = str(layout.get("alignment") or "-")
    return f"{descriptor}\t{expect}\t{align}\t{' '.join(field_tokens(layout['fields']))}"


# ---------------------------------------------------------------------------------------------
# Resilient enums' case tags

ENUM_CASE = re.compile(r"^enum case for (?P<type>[^<(]+)\.(?P<case>[^.<(]+)\(")
TYPE_DESCRIPTOR = re.compile(r"^nominal type descriptor for (?P<type>[^<(]+)$")


def enum_tags(sdk, symbols, demangled=None):
    """The case tags of every resilient enum without payloads among `symbols`.

    An app makes a case of a resilient enum by loading its tag from the case's symbol (WC) and
    calling the type's destructiveInjectEnumTag, and switches over one by comparing getEnumTag's
    answer with those symbols. swiftc numbers the cases with payloads first and then the others,
    each in declaration order (checked by compiling a resilient library), so an enum without
    payloads has its cases' tags in declaration order, the first case 0. The order is the
    interface's: the symbol graph does not keep it.

    Returns ({type prefix: [(suffix, tag)]}, {type prefix: why}), where a case symbol is the
    prefix -- its descriptor less `Mn` -- then the suffix, then `WC`. An enum is written only
    when its interface's cases are exactly the cases it exports a symbol for; one with a payload
    is left out, its tags not being all a stand-in of no storage could answer.
    """
    import sdkmap
    symbols = list(symbols)
    descriptors = [s for s in symbols if s.endswith("OMn") and s.startswith("_$s")]
    cases = [s for s in symbols if s.endswith("WC") and s.startswith("_$s")]
    if demangled is None:
        demangled = sdkmap.demangle(descriptors + cases)
    by_type = {}
    for s in cases:
        m = ENUM_CASE.match(demangled.get(s, ""))
        if m:
            by_type.setdefault(m.group("type"), []).append((s, m.group("case")))
    registry = Registry(sdk)
    rows, left = {}, {}
    for mn in sorted(descriptors):
        m = TYPE_DESCRIPTOR.match(demangled.get(mn, ""))
        prefix = mn[:-2]
        if not m:
            continue
        text = m.group("type")
        exported = by_type.get(text, [])
        if not exported:
            continue
        module, _, rest = text.partition(".")
        d = registry.by_path.get((module, tuple(rest.split(".")))) if rest else None
        if d is None or d["kind"] != "enum":
            left[prefix] = "no enum of this name in the interfaces"
            continue
        if any(a.startswith("@frozen") for a in d["attrs"]):
            left[prefix] = "@frozen: an app inlines its tags"
            continue
        declared = [(name.strip("`"), payload) for name, payload in d["cases"]]
        if any(payload for _name, payload in declared):
            left[prefix] = "a case has a payload"
            continue
        order = {name: tag for tag, (name, _payload) in enumerate(declared)}
        if len(order) != len(declared) or set(order) != {c for _s, c in exported}:
            left[prefix] = (f"the interface declares {sorted(order)}, the library exports "
                            f"{sorted(c for _s, c in exported)}")
            continue
        if not all(s.startswith(prefix) for s, _c in exported):
            left[prefix] = "a case symbol does not start with the type's"
            continue
        rows[prefix] = sorted((s[len(prefix):-2], order[c]) for s, c in exported)
    return rows, left


def main():
    import sdkmap
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--worklist", required=True)
    ap.add_argument("--out", help="where the mirrors are compiled; beside the worklist by default")
    ap.add_argument("--table", help="also write the device's table here")
    a = ap.parse_args()
    header_, entries = sdkmap.read_worklist(a.worklist)
    floor = header_["floor"]
    found, present_on = {}, {}
    for e in entries:
        for sym, have in (e.get("symbols") or {}).items():
            present_on[sym] = have
            if sym.endswith("Mn") and sym.startswith("_$s") and floor not in have:
                found[sym] = None
    names = sdkmap.demangle(found)
    baselines = {}
    for v, info in header_["baselines"].items():
        path = info["path"]
        if not os.path.exists(path):
            path = os.path.join(ROOT, "baseline", os.path.basename(path))
        baselines[v] = path
    exports = load_exports(baselines.values())

    def present(sym):
        return sym in exports

    out = a.out or os.path.join(os.path.dirname(os.path.abspath(a.worklist)), "frozen")
    layouts, left = plan(header_["sdk"]["path"], header_["target"], names, present, out)
    summarize(layouts, left)
    if a.table:
        with open(a.table, "w") as f:
            f.write("".join(row(s, l) + "\n" for s, l in sorted(layouts.items())))


def load_exports(paths):
    """Every symbol some baseline exports. The standalone form's `present`: a field's type is
    worth looking up on the device when some supported OS has it."""
    import gzip
    out = set()
    for path in paths:
        with gzip.open(path, "rt") as f:
            b = json.load(f)
        for v in b["images"].values():
            out.update(s for s in v["exports"] if s.endswith(("Mn", "Mp")))
    return out


CATEGORIES = (
    ("single-payload enum", "a single-payload enum"),
    ("multi-payload enum", "a multi-payload enum"),
    ("raw layout", "raw layout (Atomic, _Cell, and what stores them)"),
    ("parameter pack", "a parameter pack"),
    ("value generic", "a value generic parameter"),
    ("is inaccessible", "a property's type is internal to its module"),
    ("is unavailable in iOS", "a property's type is unavailable on iOS"),
    ("no supported OS has", "a property's type no supported OS has, with no layout-equal stand-in"),
    ("refers back past", "a mangled name whose back-references cannot be rebuilt"),
    ("property wrapper", "a property wrapper"),
    ("its own storage rules", "a weak, unowned or lazy property"),
    ("does not compile here", "a property's type does not compile outside its module"),
)


def category(why):
    """What a reason comes down to, for the summary; the first of CATEGORIES it mentions."""
    for needle, name in CATEGORIES:
        if needle in why:
            return name
    return why[:90]


def summarize(layouts, left, out=sys.stdout):
    empty = sum(1 for l in layouts.values() if not l["fields"])
    print(f"  frozen types newer than the floor: {len(layouts) + len(left)}; described "
          f"{len(layouts)}, {len(layouts) - empty} with stored properties and {empty} without, "
          f"whose empty stand-in is already right; left out {len(left)}:", file=out)
    reasons = {}
    for why in left.values():
        reasons[category(why)] = reasons.get(category(why), 0) + 1
    for why, n in sorted(reasons.items(), key=lambda kv: (-kv[1], kv[0])):
        print(f"    {n:4}  {why}", file=out)


if __name__ == "__main__":
    main()

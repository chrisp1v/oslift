"""Answers an entry point an older OS lacks with what the SDK's own code does on that OS.

An SDK interface carries the bodies of its inlinable declarations (`@export(implementation)`,
`@_alwaysEmitIntoClient`, `@inlinable`, `@backDeployed`), and an app compiled against it carries a
copy of each it calls. Some of those bodies branch on the OS: `if #available(iOS 18.1, *) { return
popoverCore(...) }`, then what to do below 18.1. The copy can still call the newer entry point on an
older OS -- the app's deployment target makes the check constant, or the opaque result type names
the type of another branch than the code that runs -- and the entry point is missing there. The SDK
has already said what to do instead: the branch it falls back to.

So this reads every such body, and for each newer entry point E a guarded branch returns, writes a
stand-in for E whose body is the fallback branch: E's parameters bound to the arguments the branch
passed E, the wrapper's other parameters to their defaults, every call the fallback makes reaching
the declaration the SDK's own code reaches, by its symbol where that declaration cannot be named
from outside its module. The pack exports the stand-in under E's own symbol (and, for an opaque
result, E's descriptor under E's descriptor's), so the layer leaves E to it.

A declaration whose own body is printed and whose symbol only an OS newer than every supported one
exports is the same case with one branch: the body is its stand-in's (`Planner.bodies`).

A fallback is accepted only when everything it uses is bound or is on every supported OS, which is
checked twice: by reading the body against the SDK's symbol graphs and the baselines, and by
compiling the stand-in and asking the object what it imports. Everything else is refused with a
reason, and the reasons are the report (`report()`).

  fallbacks.py [--worklist build/sdk/<ver>/worklist.json] [--baseline 15.0=<baseline>]
               [--app <coverage.json>] [--out <dir>] [-v]

prints the report for an SDK; with --out it also writes and compile-checks the stand-ins there.
tools/mkshim.py builds them into the pack (plan(), check(), emit(), resolve()) and writes the
report beside it as fallbacks.txt.
"""
import collections
import dataclasses
import functools
import glob
import gzip
import json
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import opaquegen  # noqa: E402
import swiftcache  # noqa: E402

DEFAULT_SDK = ("/Applications/Xcode.app/Contents/Developer/Platforms/iPhoneOS.platform/"
               "Developer/SDKs/iPhoneOS27.0.sdk")
# The oldest OS the pack loads on. A branch whose condition this OS already meets is never a gap.
FLOOR = (15, 0)


# ---------------------------------------------------------------------------------------------
# Reading Swift
#
# Enough of the language to walk an interface's declarations and the bodies printed in it: every
# token is classified so that a bracket inside a string, a comment or a character run is never
# counted, and the brackets that are counted always balance. What this cannot read is refused by
# raising ReadError with the place, never guessed past.

class ReadError(Exception):
    pass


@dataclasses.dataclass
class Token:
    kind: str    # ident, number, string, regex, punct, op, pound, attr, directive
    text: str
    start: int
    end: int
    nl: bool     # a line break comes between this token and the one before it


# A name can be any letter followed by letters, digits and combining marks: the standard library
# has a `q̂`, Foundation a `māori`.
IDENT = re.compile(r"[^\W\d][\ẁ-ͯ᷀-᷿⃐-⃿︠-︯]*|"
                   r"\$[A-Za-z0-9_]+|`[^`\n]+`")
NUMBER = re.compile(r"0x[0-9A-Fa-f_]+(?:\.[0-9A-Fa-f_]+)?(?:[pP][+-]?\d+)?|0b[01_]+|0o[0-7_]+|"
                    r"\d[\d_]*(?:\.\d[\d_]*)?(?:[eE][+-]?\d+)?")
OPERATOR = re.compile(r"[/=\-+!*%<>&|^~?]+")
PUNCT = "()[]{},:;.@#\\"


def _string_end(text, i):
    """The index past the string literal starting at text[i], interpolations included."""
    hashes = 0
    while text[i] == "#":
        hashes += 1
        i += 1
    multi = text.startswith('"""', i)
    quote = '"""' if multi else '"'
    close = quote + "#" * hashes
    escape = "\\" + "#" * hashes
    i += len(quote)
    while i < len(text):
        if text.startswith(close, i):
            return i + len(close)
        if text.startswith(escape, i):
            i += len(escape)
            if i < len(text) and text[i] == "(":
                i = _balanced_end(text, i)
            else:
                i += 1
            continue
        if not multi and text[i] == "\n":
            break
        i += 1
    raise ReadError(f"an unterminated string literal at offset {i}")


def _balanced_end(text, i):
    """The index past the parenthesised interpolation at text[i], strings inside it included."""
    depth = 0
    while i < len(text):
        c = text[i]
        if c == '"' or (c == "#" and re.match(r'#+"', text[i:])):
            i = _string_end(text, i)
            continue
        if c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
            if depth == 0:
                return i + 1
        i += 1
    raise ReadError(f"an unterminated interpolation at offset {i}")


def tokens(text):
    out, i, nl = [], 0, True
    n = len(text)
    while i < n:
        c = text[i]
        if c == "\n":
            nl, i = True, i + 1
            continue
        if c in " \t\r":
            i += 1
            continue
        if text.startswith("//", i):
            j = text.find("\n", i)
            i = n if j < 0 else j
            continue
        if text.startswith("/*", i):
            depth, j = 1, i + 2
            while depth and j < n:
                if text.startswith("/*", j):
                    depth, j = depth + 1, j + 2
                elif text.startswith("*/", j):
                    depth, j = depth - 1, j + 2
                else:
                    j += 1
            if depth:
                raise ReadError(f"an unterminated comment at offset {i}")
            nl = nl or "\n" in text[i:j]
            i = j
            continue
        start = i
        if c == '"' or (c == "#" and re.match(r'#+"', text[i:i + 8])):
            i = _string_end(text, i)
            kind = "string"
        elif text.startswith("#/", i):
            j = text.find("/#", i + 2)
            if j < 0:
                raise ReadError(f"an unterminated regex literal at offset {i}")
            i, kind = j + 2, "regex"
        elif c == "#" and i + 1 < n and (text[i + 1].isalpha() or text[i + 1] == "_"):
            m = IDENT.match(text, i + 1)
            word = m.group(0)
            if word in ("if", "elseif", "else", "endif"):
                # A directive is the rest of its line.
                j = text.find("\n", i)
                i, kind = (n if j < 0 else j), "directive"
            else:
                i, kind = m.end(), "pound"
        elif c == "@" and i + 1 < n and (text[i + 1].isalpha() or text[i + 1] == "_"):
            i, kind = IDENT.match(text, i + 1).end(), "attr"
        elif c.isdigit():
            i, kind = NUMBER.match(text, i).end(), "number"
        elif c.isalpha() or c in "_$`":
            m = IDENT.match(text, i)
            if not m:
                raise ReadError(f"an unreadable name at offset {i}")
            i, kind = m.end(), "ident"
        elif text.startswith("::", i):
            i, kind = i + 2, "punct"
        elif c in PUNCT:
            i, kind = i + 1, "punct"
        else:
            m = OPERATOR.match(text, i)
            if not m:
                raise ReadError(f"an unexpected character {c!r} at offset {i}")
            i, kind = m.end(), "op"
            # A `?` or `!` against what it follows is a postfix operator of its own, as Swift lexes
            # it: `init?<T>` is a failable init with a generic clause, `Item?>` closes one.
            if c in "?!" and out and out[-1].end == start and i > start + 1 and \
                    (out[-1].kind in ("ident", "number", "string") or out[-1].text in ")]>"):
                i = start + 1
        out.append(Token(kind, text[start:i], start, i, nl))
        nl = False
    return out


# `#if` conditions as the compiler that reads these interfaces for iOS evaluates them: a feature
# check is true, since this compiler is the one the interfaces were printed for. Anything not
# listed is refused rather than taken as either answer.
CONDITION_TRUE = re.compile(r"^(?:compiler|swift)\(>=?[\d.]+\)$|^\$[A-Za-z0-9_]+$|"
                            r"^has(?:Feature|Attribute)\([A-Za-z0-9_]+\)$|"
                            r"^os\((?:iOS|anyAppleOS)\)$|^arch\(arm64e?\)$|^_endian\(little\)$|"
                            r"^_pointerBitWidth\(_64\)$|^true$")
CONDITION_FALSE = re.compile(r"^os\([A-Za-z]+\)$|^arch\([A-Za-z0-9_]+\)$|"
                             r"^targetEnvironment\([A-Za-z]+\)$|^_pointerBitWidth\(_32\)$|"
                             r"^_runtime\(_Native\)$|^false$")
CONDITION_TOKEN = re.compile(r"\s*(&&|\|\||!|\(|\)|[$A-Za-z_][A-Za-z0-9_]*(?:\([^()]*\))?)")


def directive_value(condition):
    """The truth of a `#if` condition, or None where this cannot say."""
    words, i, text = [], 0, condition.strip()
    while i < len(text):
        m = CONDITION_TOKEN.match(text, i)
        if not m:
            return None
        words.append(re.sub(r"\s+", "", m.group(1)))
        i = m.end()
        while i < len(text) and text[i].isspace():
            i += 1

    def term(k):
        if k >= len(words):
            raise ValueError
        w = words[k]
        if w == "!":
            v, k = term(k + 1)
            return (None if v is None else not v), k
        if w == "(":
            v, k = either(k + 1)
            if k >= len(words) or words[k] != ")":
                raise ValueError
            return v, k + 1
        if CONDITION_TRUE.match(w):
            return True, k + 1
        if CONDITION_FALSE.match(w):
            return False, k + 1
        return None, k + 1

    def both(k):
        v, k = term(k)
        while k < len(words) and words[k] == "&&":
            r, k = term(k + 1)
            v = False if False in (v, r) else (None if None in (v, r) else True)
        return v, k

    def either(k):
        v, k = both(k)
        while k < len(words) and words[k] == "||":
            r, k = both(k + 1)
            v = True if True in (v, r) else (None if None in (v, r) else False)
        return v, k

    try:
        value, k = either(0)
    except ValueError:
        return None
    return value if k == len(words) else None


def active(toks):
    """`toks` with every `#if` group reduced to the branch the compiler takes.

    The interfaces wrap a declaration that needs a language feature in `#if compiler(>=5.3) &&
    $Feature`, with the same declaration spelled the older way under `#else`; a reader that kept
    both would read every such body twice.
    """
    out, stack = [], []  # per open group: (this branch is taken, a branch was taken already)
    for t in toks:
        if t.kind != "directive":
            if all(taken for taken, _ in stack):
                out.append(t)
            continue
        word, _, condition = t.text[1:].partition(" ")
        word = word.strip()
        if word == "if":
            value = directive_value(condition)
            if value is None:
                raise ReadError(f"a #if condition this cannot evaluate: {t.text.strip()}")
            stack.append((value, value))
        elif word == "elseif":
            if not stack:
                raise ReadError("a #elseif outside any #if")
            _, done = stack.pop()
            value = False if done else directive_value(condition)
            if value is None:
                raise ReadError(f"a #elseif condition this cannot evaluate: {t.text.strip()}")
            stack.append((value, done or value))
        elif word == "else":
            if not stack:
                raise ReadError("a #else outside any #if")
            _, done = stack.pop()
            stack.append((not done, True))
        elif word == "endif":
            if not stack:
                raise ReadError("a #endif outside any #if")
            stack.pop()
    if stack:
        raise ReadError("a #if without its #endif")
    return out


OPENERS = {"(": ")", "[": "]", "{": "}"}
CLOSERS = {v: k for k, v in OPENERS.items()}


def matching(toks):
    """{index of an opening bracket: index of its closing one}, over ( [ { only.

    Angle brackets are not brackets to this: `a < b` and `Binding<Bool>` are the same tokens, and
    nothing here needs them matched.
    """
    out, stack = {}, []
    for i, t in enumerate(toks):
        if t.kind != "punct":
            continue
        if t.text in OPENERS:
            stack.append(i)
        elif t.text in CLOSERS:
            if not stack or toks[stack[-1]].text != CLOSERS[t.text]:
                raise ReadError(f"an unbalanced {t.text!r} at offset {t.start}")
            out[stack.pop()] = i
    if stack:
        raise ReadError(f"an unclosed {toks[stack[-1]].text!r} at offset {toks[stack[-1]].start}")
    return out


def is_punct(t, text):
    return t.kind == "punct" and t.text == text


# ---------------------------------------------------------------------------------------------
# Declarations

CONTEXT_KEYWORDS = ("extension", "struct", "class", "enum", "actor", "protocol")
MEMBER_KEYWORDS = ("func", "init", "subscript", "var", "let", "deinit")
MODIFIERS = {"public", "open", "internal", "private", "fileprivate", "package", "static", "class",
             "final", "override", "mutating", "nonmutating", "convenience", "required",
             "nonisolated", "dynamic", "lazy", "weak", "unowned", "optional", "indirect", "prefix",
             "postfix", "infix", "distributed", "consuming", "borrowing", "__consuming"}
ACCESSORS = {"get", "set", "_read", "_modify", "read", "modify", "willSet", "didSet",
             "unsafeAddress", "unsafeMutableAddress"}


@dataclasses.dataclass
class Context:
    keyword: str        # extension, struct, class, enum, actor, protocol
    name: str           # as the interface writes it: `SwiftUICore.View`, `ForEach`
    generics: str       # the declared generic parameter clause of a type, `<Data, ID, Content>`
    where: str          # the clause after `where`, or ""
    parent: "Context | None" = None
    attrs: list = dataclasses.field(default_factory=list)
    inherits: str = ""  # the inheritance list after the name, as written

    def type_name(self):
        """The type this context is, qualified as far as the interface says: an extension names
        it in full, a nested type adds its name to its parent's."""
        if self.keyword == "extension" or not self.parent:
            return self.name
        return f"{self.parent.type_name()}.{self.name}"


@dataclasses.dataclass
class Decl:
    module: str
    context: "Context | None"
    keyword: str            # func, init, subscript, var, let
    name: str               # the member's name; `init` and `subscript` for those
    static: bool
    attrs: list
    modifiers: list
    head: tuple             # (keyword, token past the signature)
    body: "tuple | None"    # (first token, token past the last) of the body proper, if printed
    toks: list
    match: dict
    text: str
    offset: int             # where the keyword is in the text

    @property
    def line(self):
        return self.text.count("\n", 0, self.offset) + 1

    def source(self, lo, hi):
        """The interface's own text of tokens lo..hi-1."""
        return self.text[self.toks[lo].start:self.toks[hi - 1].end] if hi > lo else ""

    def where(self):
        return f"{self.module} line {self.line}"

    def public(self):
        return any(m in ("public", "open") for m in self.modifiers)

    def silgen_name(self):
        for a in self.attrs:
            m = re.match(r'@_silgen_name\(\s*"([^"]+)"', a)
            if m:
                return m.group(1)
        return None

    @functools.cached_property
    def signature(self):
        return parse_signature(self)

    def labels(self):
        """The argument labels, in order; None for a property."""
        params = self.signature.params
        return None if params is None else tuple(p.label for p in params)


def _skip_line(toks, match, i, end):
    """The index of the first token on the next line at this depth."""
    i += 1
    while i < end and not toks[i].nl:
        if toks[i].kind == "punct" and toks[i].text in OPENERS:
            i = match[i]
        i += 1
    return i


def _context_header(text, toks, match, i, end):
    """(name, generic clause, where clause, inheritance list, index of the `{`) of the type or
    extension whose keyword is toks[i]."""
    j = i + 1
    while j < end and not is_punct(toks[j], "{"):
        if toks[j].kind == "punct" and toks[j].text in "([":
            j = match[j]
        j += 1
    if j >= end:
        raise ReadError(f"a {toks[i].text} without a body at offset {toks[i].start}")
    header = text[toks[i + 1].start:toks[j - 1].end] if j > i + 1 else ""
    where = ""
    m = re.search(r"\bwhere\b", header)
    if m:
        header, where = header[:m.start()], header[m.end():].strip()
    # The name runs to the generic clause or the inheritance list; `::` is part of a name.
    m = re.match(r"\s*((?:[A-Za-z_][A-Za-z0-9_]*(?:\.|::))*[A-Za-z_][A-Za-z0-9_]*)\s*(<[^:{]*>)?",
                 header)
    if not m:
        raise ReadError(f"an unreadable {toks[i].text} name at offset {toks[i].start}")
    rest = header[m.end():].strip()
    inherits = rest[1:].strip() if rest.startswith(":") else ""
    return m.group(1), m.group(2) or "", where, inherits, j


def _getter(toks, match, lo, hi):
    """The getter's body (first token, token past the last) inside a property's or subscript's
    accessor block, the block itself where it is an implicit getter, or None where the getter has
    no body here."""
    k = lo
    while k < hi and (toks[k].kind == "attr" or toks[k].text in MODIFIERS):
        k += 1
    if k >= hi or toks[k].kind != "ident" or toks[k].text not in ACCESSORS:
        return (lo, hi)
    while k < hi:
        t = toks[k]
        if t.kind == "ident" and t.text == "get":
            j = k + 1
            while j < hi and toks[j].kind == "ident" and toks[j].text in ("async", "throws"):
                j += 1
            if j < hi and is_punct(toks[j], "("):
                j = match[j] + 1  # typed throws
            if j < hi and is_punct(toks[j], "{"):
                return (j + 1, match[j])
            return None
        if t.kind == "punct" and t.text in OPENERS:
            k = match[k]
        k += 1
    return None


def declarations(module, text, contexts=None):
    """Every member declaration in an interface, as Decl, in order; `body` is set on those whose
    body the interface prints. Every type and extension read is appended to `contexts`."""
    toks = active(tokens(text))
    match = matching(toks)
    yield from _members(module, text, toks, match, 0, len(toks), None,
                        [] if contexts is None else contexts)


def _members(module, text, toks, match, i, end, context, contexts):
    while i < end:
        attrs = []
        while i < end and toks[i].kind == "attr":
            j = _attribute_end(toks, match, i, end)
            attrs.append(text[toks[i].start:toks[j - 1].end])
            i = j
        static, modifiers = False, []
        while i < end and toks[i].kind == "ident" and toks[i].text in MODIFIERS:
            if toks[i].text == "class" and i + 1 < end and \
                    toks[i + 1].text not in MEMBER_KEYWORDS and toks[i + 1].text not in MODIFIERS:
                break  # the keyword of a class declaration, not a modifier
            if toks[i].text in ("static", "class"):
                static = True
            word = toks[i].text
            i += 1
            if i < end and is_punct(toks[i], "(") and not toks[i].nl:
                # private(set), nonisolated(nonsending), kept whole
                word += text[toks[i].start:toks[match[i]].end]
                i = match[i] + 1
            modifiers.append(word)
        if i >= end:
            break
        t = toks[i]
        if t.kind == "ident" and t.text in CONTEXT_KEYWORDS:
            name, generics, where, inherits, brace = _context_header(text, toks, match, i, end)
            inner = Context(t.text, name, generics, where, context, attrs, inherits)
            contexts.append(inner)
            yield from _members(module, text, toks, match, brace + 1, match[brace], inner,
                                contexts)
            i = match[brace] + 1
            continue
        if not (t.kind == "ident" and t.text in MEMBER_KEYWORDS):
            i = _skip_line(toks, match, i, end)
            continue
        # The signature runs to its body's brace, or to the end of its line where it has none.
        j = i + 1
        while j < end and not toks[j].nl and not is_punct(toks[j], "{"):
            if toks[j].kind == "punct" and toks[j].text in "([":
                j = match[j]
            j += 1
        name = t.text if t.text in ("init", "subscript", "deinit") else \
            (toks[i + 1].text if i + 1 < end else "")
        decl = Decl(module, context, t.text, name, static, attrs, modifiers, (i, j), None, toks,
                    match, text, t.start)
        if j >= end or not is_punct(toks[j], "{") or toks[j].nl:
            yield decl
            i = j
            continue
        close = match[j]
        decl.body = (j + 1, close)
        if t.text in ("var", "let", "subscript"):
            decl.body = _getter(toks, match, j + 1, close)
        yield decl
        i = close + 1


# ---------------------------------------------------------------------------------------------
# Signatures

@dataclasses.dataclass
class Param:
    label: str              # the argument label, `_` for none
    name: str               # the name the body uses
    type: str               # as the interface writes it, `@escaping` and the like included
    default: "str | None"
    text: str               # the whole parameter, attributes and default included


@dataclasses.dataclass
class Signature:
    generics: str           # `<Item, Content>`, or ""
    params: "list | None"   # None for a property
    effects: str            # `async throws`, `throws(E)`, or ""
    result: str             # the result type, "" where there is none
    where: str              # the generic where clause, or ""
    failable: str = ""      # `?` or `!` after `init`


def angle_delta(t):
    """How far a token moves the depth of angle brackets: `<`, `>` and `?>` count, `->` does
    not, and nothing in a string or a name does."""
    if t.kind != "op":
        return 0
    text = t.text.replace("->", "")
    return text.count("<") - text.count(">")


def split_top(toks, match, lo, hi, sep=","):
    """[(lo, hi)] of the pieces of toks[lo:hi] between `sep` punctuation at depth 0, angle
    brackets included."""
    out, start, angle, k = [], lo, 0, lo
    while k < hi:
        t = toks[k]
        if t.kind == "punct" and t.text in OPENERS:
            k = match[k] + 1
            continue
        angle += angle_delta(t)
        if angle == 0 and t.kind == "punct" and t.text == sep:
            out.append((start, k))
            start = k + 1
        k += 1
    if start < hi:
        out.append((start, hi))
    return out


def _generic_clause_end(toks, k, hi):
    """The index past a generic clause starting at toks[k], or k where none starts there."""
    if k >= hi or toks[k].kind != "op" or not toks[k].text.startswith("<"):
        return k
    angle = 0
    while k < hi:
        angle += angle_delta(toks[k])
        k += 1
        if angle <= 0:
            return k
    raise ReadError("an unclosed generic clause")


def _attribute_end(toks, match, k, hi):
    """The index past the attribute whose `@name` is toks[k]: a qualified name, a generic clause
    (`@Builder<Value>`) and an argument list are all part of it."""
    k += 1
    while True:
        if k < hi and toks[k].start == toks[k - 1].end:
            k = _generic_clause_end(toks, k, hi)
        if k + 1 < hi and toks[k].text in (".", "::") and toks[k + 1].kind == "ident":
            k += 2
            continue
        break
    if k < hi and is_punct(toks[k], "(") and toks[k].start == toks[k - 1].end:
        k = match[k] + 1
    return k


def parse_param(d, lo, hi):
    toks, k = d.toks, lo
    while k < hi and toks[k].kind == "attr":
        k = _attribute_end(toks, d.match, k, hi)
    colon = next((j for j in range(k, hi) if is_punct(toks[j], ":")), None)
    if colon is None:
        raise ReadError(f"a parameter without a type at {d.where()}")
    names = [t.text for t in toks[k:colon] if t.kind == "ident"]
    if not names or len(names) > 2:
        raise ReadError(f"an unreadable parameter name at {d.where()}")
    label, name = (names[0], names[-1])
    eq = next((j for j in range(colon + 1, hi) if toks[j].kind == "op" and toks[j].text == "="
               and not any(toks[i].kind == "punct" and toks[i].text in OPENERS
                           and d.match[i] > j for i in range(colon + 1, j))), None)
    type_hi = eq if eq is not None else hi
    return Param(label, name, d.source(colon + 1, type_hi),
                 d.source(eq + 1, hi) if eq is not None else None, d.source(lo, hi))


def parse_signature(d):
    toks, (lo, hi) = d.toks, d.head
    k = lo + 1
    failable = ""
    if d.keyword == "deinit":
        return Signature("", [], "", "", "")
    if d.keyword in ("var", "let"):
        k += 1
    elif d.keyword == "func":
        # A name, or an operator, which can begin with a dot and runs up to the space before its
        # parameter list: `func .< (lhs:rhs:)`.
        k += 1
        if toks[k - 1].kind != "ident":
            while k < hi and toks[k].start == toks[k - 1].end and \
                    (toks[k].kind == "op" or is_punct(toks[k], ".")):
                k += 1
    if d.keyword == "init" and k < hi and toks[k].kind == "op" and toks[k].text in ("?", "!"):
        failable, k = toks[k].text, k + 1
    if d.keyword in ("var", "let"):
        if k >= hi or not is_punct(toks[k], ":"):
            raise ReadError(f"a property without a type at {d.where()}")
        end = next((j for j in range(k + 1, hi) if toks[j].kind == "op" and toks[j].text == "="),
                   hi)
        return Signature("", None, "", d.source(k + 1, end), "")
    g_end = _generic_clause_end(toks, k, hi)
    generics = d.source(k, g_end)
    k = g_end
    if k >= hi or not is_punct(toks[k], "("):
        raise ReadError(f"a {d.keyword} without a parameter list at {d.where()}")
    close = d.match[k]
    params = [parse_param(d, a, b) for a, b in split_top(toks, d.match, k + 1, close)]
    k = close + 1
    where_at = next((j for j in range(k, hi) if toks[j].kind == "ident" and toks[j].text == "where"
                     and not any(toks[i].kind == "punct" and toks[i].text in OPENERS
                                 and d.match[i] > j for i in range(k, j))), hi)
    arrow = next((j for j in range(k, where_at) if toks[j].kind == "op" and toks[j].text == "->"),
                 None)
    effects = d.source(k, arrow if arrow is not None else where_at)
    result = d.source(arrow + 1, where_at) if arrow is not None else ""
    where = d.source(where_at + 1, hi) if where_at < hi else ""
    return Signature(generics, params, effects, result, where, failable)


# ---------------------------------------------------------------------------------------------
# Availability branches

@dataclasses.dataclass
class Arm:
    condition: "tuple | None"   # (first token, token past the last) of the condition; None: else
    block: tuple                # the block's contents
    available: "tuple | None"   # the iOS version an availability condition asks for
    inverted: bool = False      # #unavailable: the block runs below the version


@dataclasses.dataclass
class Chain:
    keyword: str        # if, guard
    start: int          # the `if` or `guard`
    end: int            # past the last block
    arms: list
    top: bool           # a statement of the body itself, not inside a closure or another block


def version_tuple(text):
    parts = [int(p) for p in text.split(".")]
    return tuple(parts + [0] * (3 - len(parts)))[:3]


def ios_version(toks, lo, hi):
    """The iOS version an `#available(...)` list at toks[lo:hi] asks for, (0, 0, 0) where iOS is
    left to `*` (always true on iOS), or None where it is not one this reads. `anyAppleOS 27`
    names every platform, iOS among them, unless iOS is listed on its own."""
    k, platform, any_apple = lo, None, None
    while k < hi:
        t = toks[k]
        if t.kind == "ident" and k + 1 < hi and toks[k + 1].kind == "number":
            if t.text == "iOS":
                return version_tuple(toks[k + 1].text)
            if t.text == "anyAppleOS":
                any_apple = version_tuple(toks[k + 1].text)
            k += 2
            continue
        if t.kind == "ident" and t.text == "iOS":
            platform = t  # `iOS, unavailable` and the like
        k += 1
    if platform:
        return None
    return any_apple or (0, 0, 0)


def _condition(d, lo, hi):
    """(the version, inverted) when toks[lo:hi] is a single availability condition, else None."""
    toks = d.toks
    if hi - lo < 3 or toks[lo].kind != "pound" or toks[lo].text not in ("#available",
                                                                         "#unavailable"):
        return None
    if not is_punct(toks[lo + 1], "(") or d.match[lo + 1] != hi - 1:
        return None
    version = ios_version(toks, lo + 2, hi - 1)
    return None if version is None else (version, toks[lo].text == "#unavailable")


def mentions_availability(d, lo, hi):
    return any(t.kind == "pound" and t.text in ("#available", "#unavailable")
               for t in d.toks[lo:hi])


def _if_chain(d, k, hi):
    """The arms of the if statement at toks[k] and the index past it."""
    toks, match, arms = d.toks, d.match, []
    while True:
        j = k + 1
        while j < hi and not is_punct(toks[j], "{"):
            if toks[j].kind == "punct" and toks[j].text in "([":
                j = match[j]
            j += 1
        if j >= hi:
            raise ReadError(f"an if without a block at {d.where()}")
        cond = _condition(d, k + 1, j)
        arms.append(Arm((k + 1, j), (j + 1, match[j]), cond and cond[0], bool(cond and cond[1])))
        after = match[j] + 1
        if after < hi and toks[after].kind == "ident" and toks[after].text == "else":
            if after + 1 < hi and toks[after + 1].kind == "ident" and toks[after + 1].text == "if":
                k = after + 1
                continue
            if after + 1 < hi and is_punct(toks[after + 1], "{"):
                close = match[after + 1]
                arms.append(Arm(None, (after + 2, close), None))
                return arms, close + 1
            raise ReadError(f"an else without a block at {d.where()}")
        return arms, after


def _guard(d, k, hi):
    toks, match = d.toks, d.match
    j = k + 1
    while j < hi and not (toks[j].kind == "ident" and toks[j].text == "else"):
        if toks[j].kind == "punct" and toks[j].text in OPENERS:
            j = match[j]
        j += 1
    if j + 1 >= hi or not is_punct(toks[j + 1], "{"):
        raise ReadError(f"a guard without its else block at {d.where()}")
    cond = _condition(d, k + 1, j)
    close = d.match[j + 1]
    # The guarded code of a guard is everything after it; its else block is what runs below.
    return [Arm((k + 1, j), (close + 1, None), cond and cond[0], bool(cond and cond[1])),
            Arm(None, (j + 2, close), None)], close + 1


def chains(d):
    """Every if or guard in d's body that has an availability condition, outermost first."""
    lo, hi = d.body
    toks, match = d.toks, d.match
    # The opener each token sits directly inside, to tell the body's own statements from others.
    inside, stack = {}, []
    for k in range(lo, hi):
        t = toks[k]
        inside[k] = stack[-1] if stack else None
        if t.kind == "punct" and t.text in OPENERS:
            stack.append(k)
        elif t.kind == "punct" and t.text in CLOSERS:
            stack.pop()
    out, k = [], lo
    while k < hi:
        t = toks[k]
        if t.kind == "ident" and t.text in ("if", "guard") and \
                not (k > lo and toks[k - 1].kind == "ident" and toks[k - 1].text == "else"):
            if t.text == "if":
                arms, end = _if_chain(d, k, hi)
            else:
                arms, end = _guard(d, k, hi)
            if any(a.condition and mentions_availability(d, *a.condition) for a in arms):
                if t.text == "guard":
                    arms[0].block = (arms[0].block[0], hi if inside[k] is None else
                                     match[inside[k]])
                out.append(Chain(t.text, k, end, arms, inside[k] is None))
        k += 1
    return out


# ---------------------------------------------------------------------------------------------
# Expressions
#
# Only as much as a branch that hands back one call needs: the references of a postfix
# expression -- `popover(item: item, ...)`, `self.ornamentV264(...)`, `.principal`,
# `Section.create(...)` -- with their arguments, and the statements of a block.

@dataclasses.dataclass
class Ref:
    kind: str               # name (bare), dot (`.name`, an implicit member), member (`x.name`),
                            # subscript, apply (a call of a call's result)
    name: str
    lo: int                 # the expression's first token
    hi: int                 # past this reference, its arguments included
    base: tuple             # the receiver's tokens, (lo, lo) when there is none
    generics: str = ""
    args: "list | None" = None      # [(label or None, lo, hi)] when it is called
    trailing: list = dataclasses.field(default_factory=list)

    def call_labels(self):
        """The labels a call passes, `_` for a positional argument and `*` for a trailing closure
        whose label the call does not say; None where it is not a call."""
        if self.args is None and not self.trailing:
            return None
        return tuple([label or "_" for label, _a, _b in self.args or ()] +
                     [label or "*" for label, _a, _b in self.trailing])

    def arguments(self):
        """[(label or None, lo, hi, is a trailing closure)] of everything the call passes."""
        return [(label, lo, hi, False) for label, lo, hi in self.args or ()] + \
            [(label, lo, hi, True) for label, lo, hi in self.trailing]


def _argument(d, lo, hi):
    toks = d.toks
    if hi - lo >= 2 and toks[lo].kind == "ident" and is_punct(toks[lo + 1], ":"):
        return (toks[lo].text, lo + 2, hi)
    return (None, lo, hi)


def postfix(d, lo, hi):
    """The references of the one postfix expression toks[lo:hi], in order, or None where the
    range is not one."""
    refs, end = postfix_at(d, lo, hi)
    return refs if end == hi else None


def postfix_at(d, lo, hi):
    """(the references of the longest postfix expression that starts at toks[lo], its end), or
    (None, lo) where none does."""
    toks, match = d.toks, d.match
    if lo >= hi:
        return None, lo
    refs, k, t = [], lo, toks[lo]
    if is_punct(t, ".") and lo + 1 < hi and toks[lo + 1].kind == "ident":
        refs.append(Ref("dot", toks[lo + 1].text, lo, lo + 2, (lo, lo)))
        k = lo + 2
    elif t.kind == "ident":
        refs.append(Ref("name", t.text, lo, lo + 1, (lo, lo)))
        k = lo + 1
    elif t.kind in ("number", "string"):
        k = lo + 1
    elif t.kind == "punct" and t.text in "([":
        k = match[lo] + 1
    else:
        return None, lo
    while k < hi:
        t = toks[k]
        last = refs[-1] if refs and refs[-1].hi == k else None
        if t.kind == "op" and t.text.startswith("<") and t.start == toks[k - 1].end and last:
            end = _generic_clause_end(toks, k, hi)
            last.generics, last.hi, k = d.source(k, end), end, end
        elif is_punct(t, ".") and k + 1 < hi and toks[k + 1].kind in ("ident", "number"):
            refs.append(Ref("member", toks[k + 1].text, lo, k + 2, (lo, k)))
            k += 2
        elif is_punct(t, "(") and not t.nl:
            close = match[k]
            args = [_argument(d, a, b) for a, b in split_top(toks, match, k + 1, close)]
            if last and last.args is None and not last.trailing:
                last.args, last.hi = args, close + 1
            else:
                refs.append(Ref("apply", "", lo, close + 1, (lo, k), args=args))
            k = close + 1
        elif is_punct(t, "{"):
            if not last:
                break
            close = match[k]
            last.trailing.append((None, k, close + 1))
            last.hi = k = close + 1
            # Further trailing closures are labelled: `} footer: { ... }`.
            while k + 2 < hi and toks[k].kind == "ident" and is_punct(toks[k + 1], ":") and \
                    is_punct(toks[k + 2], "{"):
                close = match[k + 2]
                last.trailing.append((toks[k].text, k + 2, close + 1))
                last.hi = k = close + 1
        elif is_punct(t, "["):
            close = match[k]
            args = [_argument(d, a, b) for a, b in split_top(toks, match, k + 1, close)]
            refs.append(Ref("subscript", "subscript", lo, close + 1, (lo, k), args=args))
            k = close + 1
        elif t.kind == "op" and t.text in ("?", "!") and t.start == toks[k - 1].end:
            k += 1          # optional chaining or a force unwrap: the next reference follows
            if last:
                last.hi = k
        else:
            break
    return refs, k


@dataclasses.dataclass
class Result:
    form: str               # return, value, assign-self (`self = X`), init (`self.init(...)`)
    effects: str            # `try await` and the like, as written
    lo: int
    hi: int                 # the expression after them
    refs: list


def statements(d, lo, hi):
    """[(lo, hi)] of the statements of a block, split where a line or a `;` begins one at the
    block's own depth -- unless the line continues the one before: it begins with `.`, an
    operator or `else`, or the one before ends with an operator, `,`, `:` or `=`."""
    toks, match = d.toks, d.match
    out, start, k = [], lo, lo
    while k < hi:
        t = toks[k]
        if k > start and (t.nl or is_punct(toks[k - 1], ";")):
            prev = toks[k - 1]
            continues = (t.kind == "op" and t.text not in ("?", "!")) or is_punct(t, ".") or \
                is_punct(t, "{") or (t.kind == "ident" and t.text in ("else", "where", "in")) or \
                prev.kind == "op" or (prev.kind == "punct" and prev.text in ",:")
            if not continues or is_punct(prev, ";"):
                end = k - 1 if is_punct(prev, ";") else k
                out.append((start, end))
                start = k
        if t.kind == "punct" and t.text in OPENERS:
            k = match[k] + 1
            continue
        k += 1
    if start < hi:
        out.append((start, hi))
    return [(a, b) for a, b in out if b > a]


def result_of(d, lo, hi):
    """What a block of one statement hands back: `return X`, `X` (an if expression's value, or a
    call made for its effect), `self = X` or `self.init(...)` in an initialiser. None where the
    block is not one such statement."""
    toks = d.toks
    parts = statements(d, lo, hi)
    if len(parts) != 1:
        return None
    lo, hi = parts[0]
    form, k = "value", lo
    if toks[k].kind == "ident" and toks[k].text == "return":
        form, k = "return", k + 1
    elif toks[k].kind == "ident" and toks[k].text == "self" and k + 1 < hi and \
            toks[k + 1].kind == "op" and toks[k + 1].text == "=":
        form, k = "assign-self", k + 2
    effects = []
    while k < hi and toks[k].kind == "ident" and toks[k].text in ("try", "await"):
        word = toks[k].text
        k += 1
        if word == "try" and k < hi and toks[k].kind == "op" and toks[k].text in ("?", "!") \
                and toks[k].start == toks[k - 1].end:
            word += toks[k].text
            k += 1
        effects.append(word)
    refs = postfix(d, k, hi)
    if not refs:
        return None
    if form == "value" and len(refs) == 2 and refs[0].kind == "name" and \
            refs[0].name == "self" and refs[1].kind == "member" and refs[1].name == "init":
        form = "init"
    return Result(form, " ".join(effects), k, hi, refs)


EXITS = ("return", "throw", "fatalError", "preconditionFailure")
# What begins a statement that is not an expression.
STATEMENT_WORDS = {"return", "throw", "let", "var", "if", "guard", "switch", "for", "while", "do",
                   "repeat", "defer", "break", "continue"}


def is_expression(d, lo, hi):
    """Whether a block is one expression, the value of the if expression it is a branch of."""
    parts = statements(d, lo, hi)
    if len(parts) != 1 or d.toks[parts[0][0]].text in STATEMENT_WORDS:
        return False
    # An assignment is a statement too: `self = X` in an initialiser.
    k, (a, z) = parts[0][0], parts[0]
    while k < z:
        t = d.toks[k]
        if t.kind == "op" and t.text == "=":
            return False
        k = d.match[k] + 1 if t.kind == "punct" and t.text in OPENERS else k + 1
    return True


def exits(d, lo, hi):
    """Whether a block always leaves the function: its last statement returns or throws."""
    parts = statements(d, lo, hi)
    return bool(parts) and d.toks[parts[-1][0]].kind == "ident" and \
        d.toks[parts[-1][0]].text in EXITS


def traps(d, lo, hi):
    """Whether a block does nothing but trap: the SDK saying there is no answer below."""
    parts = statements(d, lo, hi)
    return len(parts) == 1 and d.toks[parts[0][0]].text in ("fatalError", "preconditionFailure")


# Words that begin a statement or join expressions rather than name anything.
KEYWORDS = {"let", "var", "if", "else", "guard", "return", "try", "await", "in", "for", "while",
            "switch", "case", "default", "do", "catch", "throw", "defer", "where", "as", "is",
            "func", "repeat", "break", "continue", "fallthrough", "some", "any", "inout",
            "consume", "copy", "nil", "true", "false", "super", "throws", "rethrows", "async",
            "nonisolated", "unowned", "weak", "lazy", "static", "class", "struct", "enum",
            "import", "_", "each"}


def references(d, lo, hi):
    """Every postfix expression in toks[lo:hi] that begins with a name or an implicit member, as
    its references, outermost expressions and those in their arguments alike."""
    toks = d.toks
    k = lo
    while k < hi:
        t = toks[k]
        starts = t.kind == "ident" and t.text not in KEYWORDS and \
            not (k > lo and is_punct(toks[k - 1], ".")) and \
            not (k + 1 < hi and is_punct(toks[k + 1], ":") and k > lo and
                 toks[k - 1].kind == "punct" and toks[k - 1].text in "(,")
        if is_punct(t, ".") and k + 1 < hi and toks[k + 1].kind == "ident" and \
                (k == lo or toks[k - 1].kind == "op" or
                 (toks[k - 1].kind == "punct" and toks[k - 1].text in "([{,:=") or
                 (toks[k - 1].kind == "ident" and toks[k - 1].text in KEYWORDS)):
            starts = True
        if starts:
            refs, _end = postfix_at(d, k, hi)
            if refs:
                yield refs
        k += 1


# ---------------------------------------------------------------------------------------------
# The SDK: its interfaces, and the symbol graphs that say what each declaration's symbol is

MODULE_ABI = re.compile(r"-module-abi-name\s+(?P<abi>[A-Za-z_][A-Za-z0-9_]*)")
MODULE_PUBLIC = re.compile(r"-public-module-name\s+(?P<public>[A-Za-z_][A-Za-z0-9_]*)")
PROPERTY_KINDS = ("swift.property", "swift.type.property", "swift.var", "swift.subscript",
                  "swift.type.subscript")
STATIC_KINDS = ("swift.type.method", "swift.type.property", "swift.type.subscript")


def interface_paths(sdk):
    """{module: its interface} for every Swift module in an SDK, the arm64e one where both are."""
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
    return out


def without_generic_arguments(text):
    while True:
        out = re.sub(r"<[^<>]*>", "", text)
        if out == text:
            return out
        text = out


def type_path(name, modules):
    """A type as the graphs path it: `SwiftUICore.View` is ("View",),
    `StoreKit::Product.StoreKit::SubscriptionInfo` ("Product", "SubscriptionInfo"); the module
    and any generic arguments are not part of it."""
    parts = [p.strip().split("::")[-1] for p in without_generic_arguments(name).split(".")]
    if len(parts) > 1 and parts[0] in modules:
        parts = parts[1:]
    return tuple(p for p in parts if p)


def demangled_entity(text, modules):
    """(context path, name, labels, static, kind, parameter types) of a function, initialiser
    or getter as swift-demangle prints it, or None: `static SwiftUI.ToolbarItemPlacement._title.
    getter : ...` is ((ToolbarItemPlacement,), _title, None, True, getter, [])."""
    static = text.startswith("static ")
    if static:
        text = text[len("static "):]
    text = re.sub(r"^\(extension in [^)]*\):", "", text)
    parts, depth, piece, i = [], 0, "", 0
    while i < len(text):
        c = text[i]
        if text.startswith("->", i):
            piece, i = piece + "->", i + 2
            continue
        if c == "(" and depth == 0:
            break
        if c in "<([":
            depth += 1
        elif c in ">)]":
            depth -= 1
        elif depth == 0 and c == ".":
            parts.append(piece)
            piece, i = "", i + 1
            continue
        elif depth == 0 and c == " ":
            break
        piece, i = piece + c, i + 1
    parts.append(piece)
    parts = [without_generic_arguments(p) for p in parts]
    types = []
    if text.startswith(" : ", i) and len(parts) >= 3 and parts[-1] == "getter":
        name, context, labels, kind = parts[-2], parts[:-2], None, "getter"
    elif i < len(text) and text[i] == "(" and len(parts) >= 2:
        depth, j = 0, i
        while j < len(text):
            if text[j] in "<([":
                depth += 1
            elif text[j] in ">)]" and not text.startswith("->", j - 1):
                depth -= 1
                if depth == 0:
                    break
            j += 1
        labels, types = [], []
        for p in _split_demangled(text[i + 1:j]):
            m = re.match(r"^([A-Za-z_][A-Za-z0-9_]*): ", p)
            labels.append(m.group(1) if m else "_")
            types.append(p[m.end():] if m else p)
        name, context = parts[-1], parts[:-1]
        kind = "init" if name in ("init", "__allocating_init") else "function"
        name = "init" if kind == "init" else name
        labels = tuple(labels)
    else:
        return None
    if context and (context[0] in modules or context[0] in ("__C", "Swift", "_Concurrency")):
        context = context[1:]
    return tuple(context), name, labels, static, kind, types


def _split_demangled(text):
    out, depth, piece = [], 0, ""
    for i, c in enumerate(text):
        if c in "<([":
            depth += 1
        elif c in ">)]" and not (c == ">" and i and text[i - 1] == "-"):
            depth -= 1
        if c == "," and depth == 0:
            out.append(piece.strip())
            piece = ""
        else:
            piece += c
    if piece.strip():
        out.append(piece.strip())
    return out


@dataclasses.dataclass
class GraphSymbol:
    usr: str
    kind: str
    access: str
    title: str
    text: str               # the declaration, from its fragments
    constraints: tuple = ()  # its extension's requirements, `Content:View`, `ID==Int`

    def static(self):
        return self.kind in STATIC_KINDS

    @functools.cached_property
    def decl(self):
        """The declaration read as an interface would print it, or None."""
        try:
            found = list(declarations("graph", self.text))
        except ReadError:
            return None
        return found[0] if len(found) == 1 else None


# Every module name an SDK has, once one is read: a qualified name's first word is a module only if
# it is one of these.
MODULES = set()


class SDK:
    """The interfaces of an SDK, read on demand, and its symbol graphs (tools/sdkmap.py)."""

    def __init__(self, root=DEFAULT_SDK, graphs=None):
        self.root, self.graphs = root, graphs
        self.paths = interface_paths(root)
        self.modules = set(self.paths)
        MODULES.update(self.modules)
        self.public, self.abi = {}, {}
        for module, path in self.paths.items():
            with open(path, errors="replace") as f:
                head = f.read(4000)
            m = MODULE_PUBLIC.search(head)
            self.public[module] = m.group("public") if m else module
            m = MODULE_ABI.search(head)
            self.abi[module] = m.group("abi") if m else module
        self._decls, self._members, self._types, self._graph = {}, {}, {}, {}
        self._entities, self._symbols = {}, {}

    def decls(self, module):
        if module not in self._decls:
            with open(self.paths[module], errors="replace") as f:
                text = f.read()
            contexts = []
            found = list(declarations(module, text, contexts))
            members = collections.defaultdict(list)
            for d in found:
                path = type_path(d.context.type_name(), self.modules) if d.context else ()
                members[(path, d.name)].append(d)
            types = collections.defaultdict(list)
            for c in contexts:
                types[type_path(c.type_name(), self.modules)].append(c)
            self._decls[module], self._members[module] = found, members
            self._types[module] = types
        return self._decls[module]

    @functools.lru_cache(maxsize=None)
    def imports(self, module):
        """The modules a module's interface imports."""
        if module not in self.paths:
            return set()
        with open(self.paths[module], errors="replace") as f:
            head = f.read(20000)
        return set(re.findall(r"^(?:@_exported\s+)?import\s+(?:(?:struct|class|enum|protocol|"
                              r"func|var|typealias)\s+)?([A-Za-z_][A-Za-z0-9_]*)", head, re.M))

    def members(self, path, name, modules):
        out = []
        for module in modules:
            if module in self.paths:
                self.decls(module)
                out += self._members[module].get((path, name), [])
        return out

    def contexts(self, path, modules):
        out = []
        for module in modules:
            if module in self.paths:
                self.decls(module)
                out += self._types[module].get(path, [])
        return out

    def is_type(self, path, modules):
        return any(c.keyword != "extension" for c in self.contexts(path, modules))

    def conforms(self, path, protocol, modules):
        """Whether the interfaces declare `path` conforming to `protocol`, on the type or in an
        extension of it."""
        return any(re.search(rf"\b{re.escape(protocol)}\b", c.inherits)
                   for c in self.contexts(path, modules))

    def graph(self, module):
        """{(path of the context, name): [GraphSymbol]} for a module's symbol graphs."""
        if module not in self._graph:
            index = collections.defaultdict(list)
            for path in sorted(glob.glob(os.path.join(self.graphs or "", module,
                                                      "*.symbols.json"))):
                with open(path) as f:
                    doc = json.load(f)
                for s in doc.get("symbols", ()):
                    usr = s["identifier"]["precise"]
                    components = s.get("pathComponents") or []
                    if "::SYNTHESIZED::" in usr or not components:
                        continue
                    title = components[-1]
                    constraints = tuple(sorted(
                        self.normalized(f"{c['lhs']}{'==' if c['kind'] == 'sameType' else ':'}"
                                        f"{c['rhs']}")
                        for c in (s.get("swiftExtension") or {}).get("constraints") or ()))
                    index[(tuple(components[:-1]), title.split("(")[0])].append(GraphSymbol(
                        usr, s["kind"]["identifier"], s.get("accessLevel", ""), title,
                        "".join(f.get("spelling", "") for f in s.get("declarationFragments")
                                or ()),
                        constraints))
            self._graph[module] = index
        return self._graph[module]

    def rewrite(self, text):
        """Interface text in names this module's source can use: a module whose public name is
        another's is written as that one (SwiftUICore as SwiftUI), and a module selector inside
        a qualified name, `StoreKit::Product.StoreKit::SubscriptionInfo`, is dropped."""
        text = re.sub(r"(?<=\.)[A-Za-z_][A-Za-z0-9_]*::", "", text)
        text = text.replace("::", ".")
        for module, public in self.public.items():
            if public != module:
                text = re.sub(rf"\b{re.escape(module)}\.", f"{public}.", text)
        return text

    def normalized(self, text):
        """A type as written, less what does not distinguish two overloads by it: attributes,
        ownership words, module names and space."""
        text = re.sub(r"@[A-Za-z_][\w.:]*(?:<[^<>]*>)?(?:\([^()]*\))?\s*", "", text)
        text = re.sub(r"\b(?:sending|__owned|__shared|consuming|borrowing|isolated|_const)\s+",
                      "", text)
        text = re.sub(r"\b([A-Za-z_][A-Za-z0-9_]*)(?:::|\.)(?=[A-Za-z_])",
                      lambda m: "" if m.group(1) in self.modules or m.group(1) == "__C"
                      else m.group(0), text)
        return re.sub(r"\s+", "", text)

    def requirements(self, where):
        """A where clause's requirements as the graphs' constraints are compared: `A:B`,
        `A==B`, each normalized."""
        out = []
        for piece in _split_demangled(where):
            m = re.match(r"(.+?)\s*(==|:)\s*(.+)$", piece)
            if m:
                out.append(self.normalized(f"{m.group(1)}{m.group(2)}{m.group(3)}"))
        return out

    def type_key(self, d):
        """What tells d from an overload of the same name and labels."""
        sig = d.signature
        return tuple(self.normalized(p.type) for p in sig.params or ()) + \
            (self.normalized(sig.result),)

    def graph_symbol(self, d):
        """(the graph's record of the interface declaration d, None) or (None, why not)."""
        path = type_path(d.context.type_name(), self.modules) if d.context else ()
        labels = d.labels()
        title = d.name if labels is None else f"{d.name}({''.join(l + ':' for l in labels)})"
        if d.keyword == "subscript":
            title = f"subscript({''.join(l + ':' for l in labels)})"
        found = []
        for module in dict.fromkeys([d.module, self.public.get(d.module, d.module)]):
            found += [s for s in self.graph(module).get((path, d.name), ())
                      if s.title == title and s.static() == (d.static and d.keyword != "init")]
        if len(found) > 1:
            key = self.type_key(d)
            found = [s for s in found if s.decl and self.type_key(s.decl) == key]
        if len(found) > 1 and d.context and d.context.where:
            # Extensions under different requirements can declare the same member: SwiftUI's
            # ForEach has an init(_:content:) for views and another for table rows.
            mine = set(self.requirements(d.context.where))
            found = [s for s in found if mine <= set(s.constraints)]
        if len(found) > 1:
            # A public wrapper and the internal declaration it falls back to can have the same
            # types; the access level is what tells them apart.
            access = "public" if d.public() else "internal"
            found = [s for s in found if (s.access if s.access != "open" else "public") == access]
        if not found:
            return None, f"the symbol graphs have no {'.'.join(path + (title,))}"
        if len(found) > 1:
            return None, f"the symbol graphs have {len(found)} declarations of " \
                         f"{'.'.join(path + (title,))} this cannot tell apart"
        return found[0], None

    def symbol(self, d):
        """(d's exported entry point, None) or (None, why it has none this can name).

        The symbol graphs first, whose record of a declaration carries its mangling; where they
        have none -- the extractor leaves out every name that begins with an underscore, which
        is most of what an inlinable body calls -- the library's own exports, demangled."""
        if id(d) not in self._symbols:
            self._symbols[id(d)] = (d, self._symbol(d))
        return self._symbols[id(d)][1]

    def _symbol(self, d):
        name = d.silgen_name()
        if name:
            return "_" + name, None
        g, why = self.graph_symbol(d)
        if g and not g.usr.startswith("s:"):
            return None, "it is an Objective-C declaration, which the method stand-ins answer"
        if g:
            sym = "_$s" + g.usr[2:]
            if g.kind in PROPERTY_KINDS:
                m = re.match(r"^(.*)([vi])p(Z?)$", sym)
                sym = f"{m.group(1)}{m.group(2)}g{m.group(3)}" if m else None
            elif g.kind == "swift.init" and sym.endswith("fc"):
                sym = sym[:-1] + "C"
            # A graph spells a member of an extension of a moved type as the type's own
            # (`ForEach.create`), where the library exports it as the extension's
            # (`ForEach(extension in SwiftUI).create`); only a symbol the library has is one.
            if sym and any(sym in self.library_exports(m) for m in self.library_modules(d)):
                return sym, None
            why = f"the library does not export the graph's {sym}"
        sym, why_not = self.exported_symbol(d)
        return (sym, None) if sym else (None, f"{why}, and {why_not}")

    def library_modules(self, d):
        return list(dict.fromkeys([d.module, self.public.get(d.module, d.module)]))

    @functools.lru_cache(maxsize=None)
    def library_exports(self, module):
        """Every symbol the SDK's library for `module` exports, from its .tbd as sdkmap caches
        it beside the graphs."""
        import sdkmap
        found = set()
        for rel in (f"System/Library/Frameworks/{module}.framework/{module}.tbd",
                    f"usr/lib/swift/libswift{module}.tbd"):
            tbd = os.path.join(self.root, rel)
            if not os.path.exists(tbd):
                continue
            cache = os.path.join(os.path.dirname(self.graphs or ""), "tbd", rel + ".json")
            _tbd, cache, err = sdkmap._readtapi((tbd, cache))
            if err:
                continue
            with open(cache) as f:
                doc = json.load(f)
            for lib in [doc.get("main_library", {})] + list(doc.get("libraries", ())):
                found |= sdkmap._library_exports(lib)[1]
        return found

    def entities(self, module):
        """{(context path, name): [(symbol, labels, static, kind)]} for the functions,
        initialisers and getters a module's library exports, read off their demangled names."""
        if module not in self._entities:
            syms = sorted(s for s in self.library_exports(module)
                          if s.startswith("_$s") and re.search(r"(?:F|FZ|fC|vg|vgZ|ig|igZ)$", s))
            index = collections.defaultdict(list)
            for sym, text in opaquegen.demangle(syms).items():
                entity = demangled_entity(text, self.modules)
                if entity:
                    path, name, labels, static, kind, types = entity
                    index[(path, name)].append(
                        (sym, labels, static, kind, tuple(self.normalized(t) for t in types)))
            self._entities[module] = index
        return self._entities[module]

    def type_generics(self, d):
        """The generic parameters of the type d is a member of."""
        if not d.context:
            return []
        path = type_path(d.context.type_name(), self.modules)
        for c in self.contexts(path, self.library_modules(d) + [self.public.get(d.module, "")]):
            if c.keyword != "extension":
                return generic_names(c.generics)
        return []

    def exported_symbol(self, d):
        path = type_path(d.context.type_name(), self.modules) if d.context else ()
        kind = {"init": "init", "var": "getter", "let": "getter", "subscript": "getter"}.get(
            d.keyword, "function")
        static = d.static and d.keyword != "init"
        found = []
        for module in self.library_modules(d):
            found += [(sym, types) for sym, labels, s, k, types
                      in self.entities(module).get((path, d.name), ())
                      if labels == d.labels() and s == static and k == kind]
        # The parameter types too, even for one candidate: an `@export(implementation)` overload
        # is emitted into its client and exported by no library, and the one export of its name
        # and labels is then another overload -- onGeometryChange(for:of:action:) with a
        # one-value action has none, with an old-and-new one is exported. The demangler renames
        # generic parameters A, B, A1..., so a generic parameter matches any.
        generics = set(generic_names(d.signature.generics)) | set(self.type_generics(d))
        mine = tuple(self.comparable(p.type, generics) for p in d.signature.params or ())
        found = [(sym, types) for sym, types in found
                 if tuple(self.comparable(t, None) for t in types) == mine]
        found = sorted({sym for sym, _types in found})
        if len(found) == 1:
            return found[0], None
        if not found:
            return None, "its library exports nothing of that name, labels and types"
        return None, f"its library exports {len(found)} of that name, labels and types"

    def comparable(self, text, generics):
        """A parameter type as an interface and the demangler can both be compared in: no
        argument names inside a function type, Void as (), and each generic parameter as `_` --
        the declaration's own names where `generics` says them, else the demangler's."""
        t = self.normalized(re.sub(r"\b_\s+[A-Za-z_][A-Za-z0-9_]*\s*:\s*", "", text))
        t = re.sub(r"\bVoid\b", "()", t)
        if generics is None:
            t = re.sub(r"\b[A-Z]\d*\b", "_", t)
        elif generics:
            t = re.sub(r"\b(?:" + "|".join(map(re.escape, sorted(generics))) + r")\b", "_", t)
        # Without the dots, as the demangler names an imported Objective-C type by its own name:
        # source's CKRecord.ID is __C.CKRecordID.
        return t.replace(".", "")


# ---------------------------------------------------------------------------------------------
# What every supported OS exports

class Presence:
    """Which supported OSes export a symbol, read from the baselines (tools/build_baseline.py)
    for only the symbols asked about: the whole export table of three OSes is several GB of
    Python objects, and these are a few hundred."""

    def __init__(self, baselines):
        self.baselines = dict(baselines)        # {version: path}
        self.known = {}

    def probe(self, symbols):
        need = set(symbols) - set(self.known)
        if not need:
            return
        have = {s: set() for s in need}
        for version, path in self.baselines.items():
            with gzip.open(path, "rt") as f:
                base = json.load(f)
            for image in base["images"].values():
                for s in image.get("exports") or ():
                    if s in have:
                        have[s].add(version)
        self.known.update({s: frozenset(v) for s, v in have.items()})

    def lacking(self, sym):
        """The supported OSes that do not export sym, oldest first."""
        return sorted(set(self.baselines) - self.known[sym], key=version_tuple)

    def everywhere(self, sym):
        return not self.lacking(sym)

    def newest(self):
        return max(self.baselines, key=version_tuple)

    def oldest(self):
        return min(self.baselines, key=version_tuple)


# ---------------------------------------------------------------------------------------------
# Branches

@dataclasses.dataclass
class Branch:
    decl: Decl
    chain: Chain
    index: int
    version: "tuple | None"
    newer: "tuple | None" = None    # the code that runs at or above the version
    fallback: list = dataclasses.field(default_factory=list)   # [(condition or None, block)]
    expression: bool = False        # the chain is the body's value, each arm an expression
    problem: str = ""

    def where(self):
        return self.decl.where()


def read_branches(d):
    """A Branch for each availability condition in d's body."""
    if d.body is None or not mentions_availability(d, *d.body):
        return []
    found = chains(d)
    return [_branch(d, c, i, found) for c in found for i, arm in enumerate(c.arms)
            if arm.condition is not None and mentions_availability(d, *arm.condition)]


def _rest(d, lo, hi, found):
    """What runs after an if statement whose branch returned: one more if statement with an
    else is its arms, anything else one block."""
    if lo >= hi:
        return []
    parts = statements(d, lo, hi)
    inner = next((c for c in found if c.start == lo and c.end == hi), None)
    if len(parts) == 1 and inner and inner.keyword == "if" and inner.arms[-1].condition is None:
        return [(a.condition, a.block) for a in inner.arms]
    return [(None, (lo, hi))]


def _branch(d, c, i, found):
    arm = c.arms[i]
    b = Branch(d, c, i, arm.available)
    if arm.available is None:
        b.problem = "its condition is not one availability check"
        return b
    body_lo, body_hi = d.body
    b.expression = c.keyword == "if" and c.top and c.start == body_lo and c.end == body_hi
    rest = (c.end, body_hi) if c.top else None
    following = [(a.condition, a.block) for a in c.arms[i + 1:]]
    has_else = c.arms[-1].condition is None
    if c.keyword == "guard":
        newer, below = arm.block, c.arms[1].block
        if not c.top:
            b.problem = "its guard is inside another statement"
        elif arm.inverted:
            b.newer, b.fallback = below, [(None, newer)]
        else:
            b.newer, b.fallback = newer, [(None, below)]
        return b
    if not arm.inverted:
        b.newer, b.fallback = arm.block, following
        if not has_else:
            if b.expression:
                pass
            elif rest is None:
                b.problem = "it is inside another statement with nothing after it to fall back to"
            elif exits(d, *arm.block):
                b.fallback = following + _rest(d, *rest, found)
        return b
    # #unavailable: the block is what runs below the version, the newer code what follows.
    b.fallback = [(None, arm.block)]
    if has_else and len(following) == 1:
        b.newer = following[0][1]
    elif not following and rest is not None and exits(d, *arm.block):
        b.newer = rest
    else:
        b.problem = "its #unavailable chain has more than one branch above the version"
    return b


# ---------------------------------------------------------------------------------------------
# Deciding a branch

@dataclasses.dataclass
class Standin:
    symbol: str             # E's entry point, `_$s...`
    exports: list           # every symbol the pack exports for it
    label: str              # E as the report names it
    context: str            # the type the stand-in extends, as source names it
    where: str              # that extension's where clause
    declaration: str        # the member, from `func` to its result and where clause, `{member}`
                            # where its name goes
    body: list              # its lines
    calls: list             # the symbols of the declarations by symbol the body calls
    opaque: bool            # E's result is `some P`: its descriptor is exported too
    origin: str             # the branch, `SwiftUI line 15292`
    imports: set
    # Published under E's names by the linker rather than named E's by @_silgen_name: where E
    # has a body of its own, swiftc takes a definition under E's name for E's serialized one and
    # holds it to that one's linkage, so the closures in it could not be called.
    renamed: bool = False


@dataclasses.dataclass
class Call:
    """A declaration the stand-ins call by its symbol, because source outside its module cannot
    name it: an `@usableFromInline internal` one, or an overload source would resolve to the
    wrapper itself."""
    symbol: str
    context: str
    where: str
    declaration: str        # `{member}` where its name goes, `{result}` its opaque result type
    alias: str              # the typealias naming its opaque result, or ""
    static: bool
    alias_member: str       # the name it is declared under here
    owner: Decl             # the declaration it is


@dataclasses.dataclass
class Outcome:
    branch: Branch
    status: str             # yield, refused, none (no newer entry point), floor, forward
    reason: str = ""        # the group a refusal is counted in
    detail: str = ""
    entry: "str | None" = None
    label: str = ""
    standin: "Standin | None" = None


class Refusal(Exception):
    def __init__(self, reason, detail=""):
        super().__init__(reason)
        self.reason, self.detail = reason, detail


def _label(d):
    """`SwiftUI.View.popover(item:attachmentAnchor:content:)`: d's module, its type and its
    member with labels."""
    ctx = type_path(d.context.type_name(), MODULES) if d.context else ()
    labels = d.labels()
    member = d.name if labels is None else f"{d.name}({''.join(l + ':' for l in labels)})"
    return ".".join((d.module,) + ctx + (member,))


def introduced(d):
    """The iOS version d says it was introduced in, the latest of its own and its contexts'
    `@available`, or None where none says."""
    found = []
    attrs = list(d.attrs)
    c = d.context
    while c:
        attrs += c.attrs
        c = c.parent
    for a in attrs:
        m = re.match(r"@available\((.*)\)$", a, re.S)
        if not m:
            continue
        v = re.search(r"\biOS\s+(\d+(?:\.\d+)*)", m.group(1)) or \
            re.search(r"\biOS\s*,\s*introduced:\s*(\d+(?:\.\d+)*)", m.group(1))
        if v:
            found.append(version_tuple(v.group(1)))
    return max(found) if found else None


def exported_from(d):
    """The iOS version from which d's library exports d's symbol. That is the version it was
    introduced in, except for a back-deployed declaration: its body is what a client runs on an
    OS before `@backDeployed(before:)`, and the symbol is only exported from that version on, so
    `SubscriptionPeriod.monthly`, introduced in 16.4 and back-deployed before 18.0, is missing
    on 17.0."""
    v = introduced(d)
    for a in d.attrs:
        m = re.match(r"@backDeployed\((.*)\)$", a, re.S)
        b = m and re.search(r"\bbefore:.*?\biOS\s+(\d+(?:\.\d+)*)", m.group(1), re.S)
        if b:
            v = max(v or (0, 0, 0), version_tuple(b.group(1)))
    return v


# Modifiers that change how a member is called, copied from E onto its stand-in.
CONVENTIONS = ("mutating", "nonmutating", "consuming", "__consuming", "borrowing",
               "nonisolated(nonsending)")


def version_text(v):
    return ".".join(str(n) for n in (v[:2] if v[2] == 0 else v))


class Planner:
    """Decides every branch of an SDK: what it falls back to, and the stand-in for the newer
    entry point it calls where everything the fallback needs is there on every supported OS."""

    def __init__(self, sdk, presence, provided=(), absent_library=None):
        self.sdk = sdk
        self.presence = presence
        self.provided = set(provided)    # what the hand-written forwards define
        # module -> the library of it some supported OS has no image for, or None
        self.absent_library = absent_library or (lambda module: None)
        self.calls = {}                  # {symbol: Call}

    # -- looking a reference up --------------------------------------------------------------

    def modules_for(self, d, path_text=""):
        """The modules a reference in d's body is looked up in: d's own, the one its context
        type is from, and the module each of those is the public face of -- as far as d's
        module can see them. SwiftUICore's ForEach.init cannot see SwiftUI's initialisers of
        ForEach; SwiftUI's popover sees SwiftUICore's View."""
        out = [d.module]
        for text in (d.context.type_name() if d.context else "", path_text):
            first = re.split(r"\.|::", text)[0] if text else ""
            if first in self.sdk.modules:
                out.append(first)
        for m in list(out):
            out += [o for o, public in self.sdk.public.items() if public == m and o != m]
            out.append(self.sdk.public.get(m, m))
        visible = {d.module} | self.sdk.imports(d.module)
        return [m for m in dict.fromkeys(out) if m in visible]

    def receiver(self, d, ref):
        """(the type path a reference is a member of, whether it is static) or None where the
        receiver is an expression this does not type."""
        toks = d.toks
        ctx = type_path(d.context.type_name(), self.sdk.modules) if d.context else ()
        lo, hi = ref.base
        if ref.kind == "dot":
            result = d.signature.result or (d.context.type_name() if d.context else "")
            return type_path(result, self.sdk.modules), True
        if ref.kind == "name":
            return ctx, d.static
        words = d.source(lo, hi)
        if words == "self":
            return ctx, d.static
        if words == "Self":
            return ctx, True
        if re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*(?:(?:\.|::)[A-Za-z_][A-Za-z0-9_]*)*", words):
            path = type_path(words, self.sdk.modules)
            if path and self.sdk.is_type(path, self.modules_for(d, words)):
                return path, True
            params = {p.name: p for p in d.signature.params or ()}
            if words in params:
                return type_path(params[words].type.replace("?", ""), self.sdk.modules), False
        return None

    def candidates(self, d, ref):
        """The declarations a reference can name, before overloads are told apart."""
        where = self.receiver(d, ref)
        if where is None:
            return []
        path, static = where
        modules = self.modules_for(d, d.source(*ref.base) if ref.base[1] > ref.base[0] else "")
        labels = ref.call_labels()
        found = []
        if ref.kind in ("member", "dot") and ref.name == "init" or \
                ref.kind == "name" and ref.name == "Self" and labels is not None:
            # `Self(unit: .week, value: 1)` is the enclosing type's own initialiser.
            found = self.sdk.members(path, "init", modules)
        else:
            found = [c for c in self.sdk.members(path, ref.name, modules)
                     if c.keyword != "init"]
            nested = path + (ref.name,)
            if labels is not None and self.sdk.is_type(nested, modules):
                found += self.sdk.members(nested, "init", modules)
            if ref.kind == "name" and not found:
                # A bare name is also a global function, or a type's initialiser.
                found = [c for c in self.sdk.members((), ref.name, modules)
                         if c.context is None]
                if labels is not None and self.sdk.is_type((ref.name,), modules):
                    found += self.sdk.members((ref.name,), "init", modules)
        out = []
        for c in found:
            if c.keyword == "init":
                pass
            elif (c.static and c.context and c.context.keyword != "protocol") != bool(static) \
                    and ref.kind != "name":
                continue
            if labels is None:
                if c.signature.params is None:
                    out.append(c)
            elif c.signature.params is not None and accepts(c.signature.params, labels):
                out.append(c)
        return out

    def pick(self, d, ref, found):
        """The one declaration among `found` the reference names, as the SDK's own compiler
        would choose it: never the wrapper itself (it cannot be its own fallback), the one whose
        parameter types the arguments that are the wrapper's parameters have, and among equals
        the one declared under the wrapper's own constraints."""
        found = [c for c in found if c is not d]
        if len(found) > 1:
            params = {p.name: p for p in d.signature.params or ()}
            scored = []
            for c in found:
                bound = bind_arguments(c.signature.params or [], ref.arguments())
                if bound is None:
                    continue
                score, fits = 0, True
                for index, (lo, hi) in bound.items():
                    words = d.source(lo, hi)
                    want = self.sdk.normalized(c.signature.params[index].type)
                    if words in params:
                        have = self.sdk.normalized(params[words].type)
                        if have == want:
                            score += 1
                        elif want != have + "?" and not want.startswith("@"):
                            fits = False
                    elif words == "nil" and not want.endswith("?"):
                        fits = False
                if fits:
                    scored.append((score, c))
            if scored:
                best = max(s for s, _c in scored)
                found = [c for s, c in scored if s == best]
        # Then, as Swift ranks them: one the call leaves no default to, one not marked
        # disfavoured, one declared under the wrapper's own constraints.
        given = len(ref.arguments())
        for prefer in (lambda c: len(c.signature.params or ()) == given,
                       lambda c: "@_disfavoredOverload" not in c.attrs,
                       lambda c: bool(d.context and c.context) and
                       self.sdk.normalized(c.context.where) ==
                       self.sdk.normalized(d.context.where)):
            if len(found) > 1:
                found = [c for c in found if prefer(c)] or found
        if not found:
            return None
        if len(found) > 1:
            raise Refusal("an overload this cannot choose",
                          f"{ref.name}: {len(found)} declarations take these arguments "
                          f"({', '.join(c.where() for c in found[:4])})")
        return found[0]

    def resolve(self, d, ref):
        found = self.candidates(d, ref)
        return self.pick(d, ref, found) if found else None

    # -- the plan ----------------------------------------------------------------------------

    def symbols_to_probe(self, branches):
        """Every symbol the decisions will ask the baselines about: each branch's newer entry
        point, each body's own, and what each fallback calls. Asked in one go, since each
        question of the baselines reads all three."""
        out = set()
        for b in branches:
            if b.problem:
                continue
            if b.chain is None:
                sym, _why = self.sdk.symbol(b.decl)
                if sym:
                    out.add(sym)
            for lo, hi in ([b.newer] if b.newer else []) + [block for _c, block in b.fallback]:
                for refs in references(b.decl, lo, hi):
                    for ref in refs:
                        try:
                            c = self.resolve(b.decl, ref)
                        except Refusal:
                            continue
                        if c is not None and c.body is None:
                            sym, _why = self.sdk.symbol(c)
                            if sym:
                                out.add(sym)
        return out

    def decide(self, b):
        try:
            return self._decide(b)
        except Refusal as r:
            return Outcome(b, "refused", r.reason, r.detail)

    def _decide(self, b):
        d = b.decl
        if b.version is not None and b.version <= FLOOR + (0,):
            return Outcome(b, "floor", detail=f"iOS {version_text(b.version)}")
        if b.problem:
            raise Refusal(b.problem)
        result = result_of(d, *b.newer)
        if result is None:
            if self.newer_called(d, *b.newer):
                raise Refusal("its newer branch does more than hand back one call")
            return Outcome(b, "none", detail="its newer branch calls nothing newer")
        e_ref = result.refs[-1]
        e = self.resolve(d, e_ref)
        if e is None:
            inner = self.newer_inner(d, result.refs[:-1])
            if inner:
                raise Refusal("the newer entry point's result is not what the branch hands back",
                              f"{inner} is used by .{e_ref.name}")
            if self.newer_called(d, *b.newer):
                raise Refusal("the newer entry point is not a declaration this can find",
                              d.source(e_ref.lo, e_ref.hi)[:80])
            return Outcome(b, "none", detail="its newer branch calls nothing newer")
        label = _label(e)
        if e.body is not None:
            if self.newer_called(d, *b.newer):
                raise Refusal("the newer entry point is an argument, not what the branch hands "
                              "back", label)
            return Outcome(b, "none", detail="its newer branch calls inlinable code only",
                           label=label)
        sym, why = self.sdk.symbol(e)
        if sym is None:
            raise Refusal("the newer entry point has no symbol this can name", f"{label}: {why}")
        self.presence.probe([sym])
        have = sorted(self.presence.known[sym], key=version_tuple)
        if self.presence.everywhere(sym):
            return Outcome(b, "none", detail="its newer entry point is on every supported OS",
                           entry=sym, label=label)
        # On some supported OS but not every one: answered for the ones that lack it. Where an OS
        # has it the layer re-exports that OS's own ahead of the pack's (mklayer_alias.c, "this
        # OS before the pack"), so the stand-in replaces nothing there.
        if sym in self.provided:
            return Outcome(b, "forward", entry=sym, label=label)
        try:
            if len(b.fallback) == 1 and traps(d, *b.fallback[0][1]):
                raise Refusal("the SDK's fallback traps", label)
            standin = self.standin(b, e, sym, label, result, e_ref)
        except Refusal as r:
            # Kept with the entry point it is about, which the report names an app's imports by.
            return Outcome(b, "refused", r.reason, r.detail, entry=sym, label=label)
        return Outcome(b, "yield", entry=sym, label=label, standin=standin)

    def bodies(self):
        """Every declaration whose own body the SDK prints, whose symbol its library exports,
        and which that library exports only from a version after the oldest supported OS -- so
        some supported OS lacks it: the same case as a branch, with one branch. An
        `@_alwaysEmitIntoClient` or `@_transparent` one has no symbol, and one that checks
        availability is a Branch."""
        newest = version_tuple(self.presence.oldest())
        out = []
        for module in sorted(self.sdk.paths):
            with open(self.sdk.paths[module], errors="replace") as f:
                if not re.search(r"@inlinable|@export\(implementation\)|@backDeployed",
                                 f.read()):
                    continue
            for d in self.sdk.decls(module):
                if d.body is None or mentions_availability(d, *d.body) or \
                        any(a.startswith(("@_alwaysEmitIntoClient", "@_transparent"))
                            for a in d.attrs) or \
                        not any(a.startswith(("@inlinable", "@export(implementation)",
                                              "@backDeployed")) for a in d.attrs):
                    continue
                v = exported_from(d)
                if v is not None and v > newest:
                    out.append(d)
        return out

    def decide_body(self, d):
        b = Branch(d, None, -1, exported_from(d), None, [(None, d.body)], True)
        sym = None
        try:
            sym, why = self.sdk.symbol(d)
            if sym is None:
                return Outcome(b, "none", detail=f"it has no exported symbol: {why}",
                               label=_label(d))
            label = _label(d)
            self.presence.probe([sym])
            # On some supported OS only: answered for the others, as in decide.
            if self.presence.everywhere(sym):
                return Outcome(b, "none", detail="it is on every supported OS", entry=sym,
                               label=label)
            if sym in self.provided:
                return Outcome(b, "forward", entry=sym, label=label)
            return Outcome(b, "yield", entry=sym, label=label,
                           standin=self.standin(b, d, sym, label))
        except Refusal as r:
            return Outcome(b, "refused", r.reason, r.detail, entry=sym, label=_label(d))

    def newer_inner(self, d, refs):
        """The first of `refs` that names a declaration some supported OS lacks, or None."""
        for ref in refs:
            try:
                c = self.resolve(d, ref)
            except Refusal:
                continue
            if c is not None and c.body is None:
                sym, _why = self.sdk.symbol(c)
                if sym:
                    self.presence.probe([sym])
                    if not self.presence.everywhere(sym):
                        return _label(c)
        return None

    def newer_called(self, d, lo, hi):
        """Whether code calls anything some supported OS lacks, as far as references this can
        look up say; a guess only where the report needs a reason, never for what is built."""
        for refs in references(d, lo, hi):
            for ref in refs:
                try:
                    c = self.resolve(d, ref)
                except Refusal:
                    continue
                if c is None or c.body is not None:
                    continue
                sym, _why = self.sdk.symbol(c)
                if sym:
                    self.presence.probe([sym])
                    if not self.presence.everywhere(sym):
                        return True
        return False

    # -- the stand-in ------------------------------------------------------------------------

    def kept_arms(self, b):
        """[(condition text or None, block)] of the fallback as the stand-in runs it: a branch no
        supported OS reaches, or one calling what some supported OS lacks, is left out, so the
        next one answers there as it does on the oldest; a branch some supported OS reaches is
        kept behind its own check. A refusal where the last one left calls something missing."""
        d, out = b.decl, []
        newest = version_tuple(self.presence.newest())
        for condition, block in b.fallback:
            available = _condition(d, *condition) if condition else None
            missing = self.missing_calls(d, *block)
            if condition and available is None:
                if missing:
                    raise Refusal("the fallback calls an entry point some supported OS lacks",
                                  missing[0])
                out.append((d.source(*condition), block))
                continue
            if available is not None:
                version, inverted = available
                if inverted:
                    raise Refusal("its fallback has an #unavailable branch of its own")
                if version > newest or missing:
                    continue
                if version > FLOOR + (0,):
                    out.append((d.source(*condition), block))
                    continue
            elif missing:
                raise Refusal("the fallback calls an entry point some supported OS lacks",
                              missing[0])
            out.append((None, block))
            return out
        return out

    def missing_calls(self, d, lo, hi):
        """`label is not on 15.0` for each entry point code calls that some supported OS lacks."""
        out = []
        for refs in references(d, lo, hi):
            for ref in refs:
                c = self.resolve(d, ref)
                if c is None or c.body is not None:
                    continue
                sym, _why = self.sdk.symbol(c)
                if sym:
                    self.presence.probe([sym])
                    if not self.presence.everywhere(sym):
                        out.append(f"{_label(c)} is not on "
                                   f"{', '.join(self.presence.lacking(sym))}")
        return out

    def standin(self, b, e, sym, label, result=None, e_ref=None):
        """E's stand-in: E's declaration, with the branch's fallback as its body (or, for a
        body of E's own, that body), bound to what E is passed."""
        d = b.decl
        sig = e.signature
        if e.context and e.context.keyword == "protocol":
            raise Refusal("the newer entry point is a protocol requirement", label)
        if e.keyword not in ("func", "init", "var", "let"):
            raise Refusal(f"the newer entry point is a {e.keyword}", label)
        void = e.keyword == "func" and self.sdk.normalized(sig.result) in ("", "Void", "()")
        if result and result.form in ("assign-self", "init") and d.keyword != "init":
            raise Refusal("its newer branch assigns self outside an initialiser")
        if result and result.form == "value" and not b.expression and not void:
            raise Refusal("the newer entry point's result is not what the branch hands back",
                          label)
        if any("some " in p.type for p in sig.params or ()):
            raise Refusal("the newer entry point takes an opaque parameter", label)
        arms = self.kept_arms(b)
        if not arms and not void:
            raise Refusal("the SDK falls back to nothing", label)
        if arms and all(traps(d, *block) for _c, block in arms):
            raise Refusal("the SDK's fallback traps", label)

        edits, bindings, calls = {}, [], set()
        if result:
            self.bind(b, e_ref, e, arms, edits, bindings)
        self.redirect_calls(b, arms, edits, calls)
        if d.keyword == "init":
            self.returns_for_self(b, arms, edits)

        member_static = e.static or e.keyword == "init"
        lines = [f'_ = osliftFallbackUsed("{label}")'] + bindings
        lines += self.render_arms(b, arms, edits, void)
        ctx_type, ctx_where = self.extension_of(e)
        opaque = sig.result.strip().startswith("some ")
        # The entry point, its opaque result's descriptor, and an async function's pointer.
        exports = [sym] + ([sym + "QOMQ"] if opaque else []) + \
            ([sym + "Tu"] if re.search(r"\basync\b", sig.effects) else [])
        # What says how E is called beyond its signature: the actor it runs on, how it takes
        # self, and an async function's isolation, which a nonsending one is passed by its caller.
        attrs = [a for a in e.attrs + (e.context.attrs if e.context else [])
                 if re.match(r"@(?:_Concurrency(?:\.|::))?MainActor\b|@concurrent\b", a)]
        conventions = [m for m in e.modifiers if m in CONVENTIONS]
        declaration = " ".join(self.sdk.rewrite(a) for a in dict.fromkeys(attrs))
        declaration += (" " if declaration else "") + "public " + \
            ("static " if member_static else "") + \
            "".join(m + " " for m in conventions) + self.member_declaration(e)
        imports = self.imports(d, e, *[self.calls[c].owner for c in calls])
        for module in sorted(imports):
            library = self.absent_library(module)
            if library:
                raise Refusal("its module's library is not on every supported OS",
                              f"{label} needs {library}")
        return Standin(sym, exports, label, ctx_type, ctx_where, declaration, lines,
                       sorted(calls), opaque, b.where(), imports, e.body is not None)

    def extension_of(self, c):
        """(the type an extension holding a member of c's context names, its where clause), or
        ("", "") for a global function, which is declared at the top level."""
        if not c.context:
            return "", ""
        return self.qualified(c), self.sdk.rewrite(c.context.where)

    def qualified(self, c):
        """c's context type as source here names it: an extension names it in full already, a
        type declared in its module's own scope is qualified with the module, since another
        module can declare one of the same name (SwiftUI and StoreKit both have a Transaction)."""
        root = c.context
        while root.parent:
            root = root.parent
        name = self.sdk.rewrite(c.context.type_name())
        if root.keyword == "extension":
            return name
        return f"{self.sdk.public.get(c.module, c.module)}.{name}"

    def imports(self, *decls):
        out = set()
        for c in decls:
            public = self.sdk.public.get(c.module, c.module)
            out.add(public)
        return out

    def member_declaration(self, c, result_alias=None):
        """c's declaration as a member named `{member}`, an initialiser as the static function
        that is called alike, a property as its getter: parameters without their defaults and
        builders, names as source outside the module writes them.

        An initialiser takes its arguments owned and a function borrows them, so each of an
        initialiser's parameters is marked `__owned`: otherwise the stand-in for one leaks what
        it is passed, and a call through a declaration by symbol hands the initialiser a
        reference it then releases once too often. swiftc says as much when it can see both:
        it would not deserialize ForEach.init(_:content:) through a declaration without it."""
        sig = c.signature
        owned = c.keyword == "init"
        params = ", ".join(param_text(self.sdk, p, owned) for p in sig.params or ())
        result = sig.result
        if c.keyword == "init":
            result = self.self_type(c) + sig.failable.replace("!", "?")
        result = result_alias or result
        effects = f" {sig.effects}" if sig.effects else ""
        arrow = f" -> {self.sdk.rewrite(result)}" if result else ""
        where = f" where {self.sdk.rewrite(sig.where)}" if sig.where else ""
        return f"func {{member}}{sig.generics}({params}){effects}{arrow}{where}"

    def self_type(self, c):
        """What an initialiser of c's context returns, as a static function writes it."""
        path = type_path(c.context.type_name(), self.sdk.modules)
        kinds = {x.keyword for x in self.sdk.contexts(path, self.modules_for(c))
                 if x.keyword != "extension"}
        if "class" in kinds:
            raise Refusal("the newer entry point initialises a class", _label(c))
        return "Self"

    def bind(self, b, e_ref, e, arms, edits, bindings):
        """Gives every name the fallback uses of the wrapper's parameters a value in the
        stand-in: the argument E was passed for it, the expression E was passed of it, the one
        value of it that gives E's argument, or its default."""
        d = b.decl
        wrapper = {p.name: p for p in d.signature.params or ()}
        mine = {p.name for p in e.signature.params or ()}
        direct, given = {}, []
        bound = bind_arguments(e.signature.params or [], e_ref.arguments()) \
            if e.signature.params is not None else {}
        if bound is None:
            raise Refusal("the call's arguments do not fit the newer entry point", _label(e))
        for index, (lo, hi) in sorted(bound.items()):
            p = e.signature.params[index]
            words = d.source(lo, hi)
            if words in wrapper:
                direct.setdefault(words, p.name)
            else:
                given.append((lo, hi, p))
        lo, hi = e_ref.base
        if e_ref.kind == "member" and d.source(lo, hi) in wrapper:
            direct[d.source(lo, hi)] = "self"
        used = collections.defaultdict(list)
        for _c, (lo, hi) in arms:
            for k in range(lo, hi):
                t = d.toks[k]
                if t.kind == "ident" and t.text in wrapper and not is_punct(d.toks[k - 1], ".") \
                        and not (is_punct(d.toks[k + 1], ":") and d.toks[k - 1].kind == "punct"
                                 and d.toks[k - 1].text in "(,"):
                    used[t.text].append(k)
        for name, places in sorted(used.items()):
            if name in direct:
                if direct[name] != name:
                    bindings.append(f"let {name} = {direct[name]}")
                continue
            if self.substitute(d, name, places, given, arms, edits):
                continue
            if name in mine:
                raise Refusal("a parameter of the newer entry point has a name the fallback "
                              "uses for another value", name)
            p = wrapper[name]
            source = next(((lo, hi, q) for lo, hi, q in given
                           if any(d.toks[k].text == name for k in range(lo, hi))), None)
            if source and self.preimage(b, p, source, bindings):
                continue
            if p.default is not None:
                bindings.append(f"let {name}: {self.sdk.rewrite(p.type)} = "
                                f"{self.sdk.rewrite(p.default)}")
                continue
            raise Refusal("the fallback uses a parameter the newer entry point is not passed",
                          f"{name} in {_label(d)}")
        self.check_generics(b, e, arms)

    def substitute(self, d, name, places, given, arms, edits):
        """Replaces each use of `name` that is inside the very expression E was passed for one of
        its parameters with that parameter, where every use is: Section's fallback calls
        `header()`, and Section.create was passed `header: header()`."""
        cover = {}
        for lo, hi, p in given:
            pattern = [d.toks[k].text for k in range(lo, hi)]
            if name not in pattern:
                continue
            for _c, (a, z) in arms:
                k = a
                while k + len(pattern) <= z:
                    if [d.toks[j].text for j in range(k, k + len(pattern))] == pattern:
                        cover[(k, k + len(pattern))] = p.name
                        k += len(pattern)
                    else:
                        k += 1
        if not cover or not all(any(a <= k < z for a, z in cover) for k in places):
            return False
        for (a, z), replacement in cover.items():
            edits[a] = (z, replacement)
        return True

    def preimage(self, b, p, source, bindings):
        """Binds a wrapper parameter E was passed only an expression of, by finding the one value
        of it that gives the argument E has: possible where the parameter's type has few values
        -- Bool, a CaseIterable enum, an Optional of one -- and the argument's type compares.
        popover passes popoverCore `arrowEdges: arrowEdge.map { .init($0) }`; the fallback wants
        arrowEdge. A value no argument maps back from gets the parameter's default."""
        d = b.decl
        lo, hi, target = source
        values = self.values(d, p.type)
        if values is None or p.default is None:
            return False
        t = self.sdk.rewrite(p.type)
        expression = self.sdk.rewrite(d.source(lo, hi))
        bindings.append(
            f"let {p.name}: {t} = ({values}).first(where: {{ ({p.name}: {t}) -> Swift.Bool in "
            f"({expression}) as {self.sdk.rewrite(target.type)} == {target.name} }}) ?? "
            f"{self.sdk.rewrite(p.default)}")
        return True

    def values(self, d, type_text):
        """Every value of a type with few, as an array expression, or None."""
        t = type_text.strip()
        if t.endswith("?"):
            inner = self.values(d, t[:-1])
            return None if inner is None else \
                f"[{self.sdk.rewrite(t)}.none] + ({inner}).map {{ $0 }}"
        if self.sdk.normalized(t) == "Bool":
            return "[false, true]"
        path = type_path(t, self.sdk.modules)
        if path and self.sdk.conforms(path, "CaseIterable", self.modules_for(d, t)):
            return f"{self.sdk.rewrite(t)}.allCases"
        return None

    def check_generics(self, b, e, arms):
        """The fallback can name the wrapper's own generic parameters only where E declares the
        same names; the context's are the stand-in's too."""
        d = b.decl
        own = generic_names(d.signature.generics)
        theirs = set(generic_names(e.signature.generics))
        for _c, (lo, hi) in arms:
            for k in range(lo, hi):
                t = d.toks[k]
                if t.kind == "ident" and t.text in own and t.text not in theirs:
                    raise Refusal("the fallback names a generic parameter the newer entry point "
                                  "does not declare", t.text)

    def redirect_calls(self, b, arms, edits, calls):
        """Points each call the fallback makes that source outside the SDK's module could not
        make -- to an `@usableFromInline internal` declaration, or to an overload of the wrapper
        itself, which source here would resolve to the wrapper -- at a declaration of the same
        symbol here."""
        d = b.decl
        for _c, (lo, hi) in arms:
            for refs in references(d, lo, hi):
                for ref in refs:
                    c = self.resolve(d, ref)
                    if c is None:
                        continue
                    same = c.name == d.name and c.labels() == d.labels()
                    if c.public() and not same:
                        continue
                    if c.body is not None:
                        raise Refusal("the fallback calls an internal declaration whose body is "
                                      "inlined, which has no symbol", _label(c))
                    sym, why = self.sdk.symbol(c)
                    if sym is None:
                        raise Refusal("the fallback calls a declaration with no symbol this can "
                                      "name", f"{_label(c)}: {why}")
                    call = self.call(c, sym)
                    k = {"name": ref.lo, "dot": ref.lo + 1, "member": ref.base[1] + 1}.get(ref.kind)
                    if k is None:
                        raise Refusal("the fallback calls an internal declaration in a way this "
                                      "cannot redirect", _label(c))
                    name = call.alias_member if ref.args is not None or ref.trailing else \
                        call.alias_member + "()"
                    edits[k] = (k + 1, name)
                    calls.add(sym)

    def call(self, c, sym):
        if sym in self.calls:
            return self.calls[sym]
        n = len(self.calls)
        member = f"oslift_fallback_call_{n}"
        sig = c.signature
        result_alias = None
        alias = ""
        if sig.result.strip().startswith("some "):
            names = self.context_generics(c) + generic_names(sig.generics)
            result_alias = f"OsliftFallbackResult{n}" + \
                (f"<{', '.join(generic_names(sig.generics))}>" if sig.generics else "")
            where = f" where {self.sdk.rewrite(sig.where)}" if sig.where else ""
            alias = (f"typealias OsliftFallbackResult{n}{self.sdk.rewrite(sig.generics)} = "
                     f'@_opaqueReturnTypeOf("{sym[1:]}", 0) __<{", ".join(names)}>{where}')
        if any("some " in p.type for p in sig.params or ()):
            raise Refusal("the fallback calls an internal declaration with an opaque parameter",
                          _label(c))
        declaration = self.member_declaration(c, result_alias)
        if c.keyword in ("var", "let"):
            declaration = f"func {{member}}() -> {self.sdk.rewrite(sig.result)}"
        ctx_type, ctx_where = self.extension_of(c)
        call = Call(sym, ctx_type, ctx_where, declaration, alias,
                    c.static or c.keyword == "init", member, c)
        self.calls[sym] = call
        return call

    def context_generics(self, c):
        """The generic arguments an opaque result type of a member of c's context takes ahead of
        the member's own: Self for a protocol's, a generic type's parameters for its."""
        path = type_path(c.context.type_name(), self.sdk.modules)
        for x in self.sdk.contexts(path, self.modules_for(c)):
            if x.keyword == "protocol":
                return ["Self"]
            if x.keyword != "extension":
                return generic_names(x.generics)
        raise Refusal("the fallback calls a member of a type this cannot find", _label(c))

    def returns_for_self(self, b, arms, edits):
        """An initialiser's fallback assigns self; the static function standing in for E
        returns it instead. A bare return after that is dropped."""
        d = b.decl
        for _c, (lo, hi) in arms:
            converted = False
            parts = statements(d, lo, hi)
            if not any(d.toks[a].text == "self" for a, _z in parts):
                raise Refusal("an initialiser that sets its type's storage itself, which a "
                              "function standing in for it cannot")
            for a, z in parts:
                t = d.toks
                if t[a].text == "self" and a + 1 < z and t[a + 1].kind == "op" and \
                        t[a + 1].text == "=":
                    edits[a] = (a + 2, "return")
                    converted = True
                elif t[a].text == "self" and a + 3 < z and is_punct(t[a + 1], ".") and \
                        t[a + 2].text == "init":
                    edits[a] = (a + 3, "return Self")
                    converted = True
                elif t[a].text == "return" and z == a + 1:
                    if not converted:
                        raise Refusal("an initialiser's fallback returns before assigning self")
                    edits[a] = (a + 1, "")
                elif any(t[k].text == "self" and not is_punct(t[k - 1], ".")
                         for k in range(a, z)):
                    raise Refusal("an initialiser's fallback uses self before assigning it")

    def render_arms(self, b, arms, edits, void):
        d = b.decl
        out = []
        for i, (condition, (lo, hi)) in enumerate(arms):
            code = render(self.sdk, d, lo, hi, edits)
            if b.expression and not void and is_expression(d, lo, hi):
                code = "return " + code
            body = reindent(code, d.toks[lo], d.text)
            if condition is None and i == 0:
                return body
            keyword = "if" if i == 0 else ("} else if" if condition else "} else")
            out.append(f"{keyword} {self.sdk.rewrite(condition)} {{" if condition else
                       f"{keyword} {{")
            out += ["\t" + line if line else line for line in body]
        return out + (["}"] if out else [])


def generic_names(clause):
    """The parameter names a generic clause declares: `<Item, Content : View>` is Item and
    Content."""
    inner = clause.strip()[1:-1] if clause.strip().startswith("<") else ""
    names = []
    depth = 0
    piece = ""
    for ch in inner + ",":
        if ch in "<([":
            depth += 1
        elif ch in ">)]":
            depth -= 1
        if ch == "," and depth == 0:
            word = re.match(r"\s*(?:each\s+)?([A-Za-z_][A-Za-z0-9_]*)", piece)
            if word:
                names.append(word.group(1))
            piece = ""
        else:
            piece += ch
    return names


def param_text(sdk, p, owned=False):
    """A parameter as a declaration here writes it: its label and name, and its type with the
    attributes that are the type's (`@escaping`, `@Sendable`); a result builder and a default
    are the caller's business. `owned` marks it consumed, unless it says otherwise already."""
    names = p.name if p.label == p.name else f"{p.label} {p.name}"
    t = sdk.rewrite(p.type)
    if owned and not re.match(r"\s*(?:inout|__owned|__shared|consuming|borrowing)\b", t):
        t = f"__owned {t}"
    return f"{names}: {t}"


def accepts(params, labels):
    """Whether a call passing arguments with these labels (`_` positional, `*` a trailing closure
    without one) can call a declaration with these parameters."""
    return bind_arguments(params, [(None if l in ("_", "*") else l, 0, 0, l == "*")
                                   for l in labels]) is not None


def bind_arguments(params, args):
    """{parameter index: the argument's tokens} for a call's arguments, [(label or None, lo, hi,
    is a trailing closure)], or None where they do not fit: each argument takes the next
    parameter of its label, one with a default can be left out, and a trailing closure without a
    label takes the next parameter."""
    out, i = {}, 0
    for label, lo, hi, trailing in args:
        while i < len(params):
            p = params[i]
            if (trailing and label is None) or p.label == (label or "_"):
                break
            if p.default is None:
                return None
            i += 1
        else:
            return None
        out[i] = (lo, hi)
        i += 1
    if any(p.default is None for p in params[i:]):
        return None
    return out


def render(sdk, d, lo, hi, edits):
    """The interface's text of toks[lo:hi] with each edit {first token: (past token, text)}
    made, and every name rewritten as source here writes it; string literals stay as written."""
    toks, text = d.toks, d.text
    pieces, k, pos = [], lo, toks[lo].start
    while k < hi:
        if k in edits:
            end, new = edits[k]
            pieces.append((True, text[pos:toks[k].start] + new))
            pos, k = toks[end - 1].end, end
            continue
        t = toks[k]
        pieces.append((t.kind != "string", text[pos:t.end]))
        pos, k = t.end, k + 1
    out, run = [], []
    for code, piece in pieces + [(False, "")]:
        if code:
            run.append(piece)
            continue
        out.append(sdk.rewrite("".join(run)))
        run = []
        out.append(piece)
    return "".join(out)


def reindent(code, first, text):
    """Lines of code out of an interface, less the indentation of its first line there."""
    column = len(text[text.rfind("\n", 0, first.start) + 1:first.start].expandtabs(4))
    lines = code.expandtabs(4).split("\n")
    out = [lines[0].rstrip()]
    for line in lines[1:]:
        lead = len(line) - len(line.lstrip(" "))
        out.append(line[min(lead, column):].rstrip())
    while out and not out[-1]:
        out.pop()
    # Tabs, as the rest of the generated Swift is written.
    return [re.sub(r"^( {4})+", lambda m: "\t" * (len(m.group(0)) // 4), line) for line in out]


# ---------------------------------------------------------------------------------------------
# The plan

def read_sdk(sdk):
    """Every Branch in an SDK's interfaces. Only an interface that mentions an availability
    check is read for them; the rest are read when a lookup needs them."""
    out = []
    for module, path in sorted(sdk.paths.items()):
        with open(path, errors="replace") as f:
            if not re.search(r"#(?:un)?available\b", f.read()):
                continue
        for d in sdk.decls(module):
            out += read_branches(d)
    return out


def plan(sdk, presence, provided=(), absent_library=None, own_bodies=True):
    """(the planner, [Outcome] for every branch). Where two branches give one entry point a
    stand-in, they have to give it the same one, or neither is kept. Without `own_bodies` the
    declarations whose own body would be their stand-in are not read at all."""
    planner = Planner(sdk, presence, provided, absent_library)
    branches = read_sdk(sdk)
    bodies = planner.bodies() if own_bodies else []
    presence.probe(planner.symbols_to_probe(
        branches + [Branch(d, None, -1, None, None, [(None, d.body)], True) for d in bodies]))
    outcomes = [planner.decide(b) for b in branches]
    outcomes += [planner.decide_body(d) for d in bodies]
    by_entry = collections.defaultdict(list)
    for o in outcomes:
        if o.status == "yield":
            by_entry[o.entry].append(o)
    for entry, same in by_entry.items():
        bodies = {(o.standin.declaration, tuple(o.standin.body)) for o in same}
        if len(bodies) > 1:
            for o in same:
                o.status, o.reason = "refused", "two wrappers fall back differently"
                o.detail, o.standin = f"{o.label}: {', '.join(x.branch.where() for x in same)}", \
                    None
    return planner, outcomes


def standins(outcomes):
    """{E's symbol: Standin}, one per entry point."""
    out = {}
    for o in outcomes:
        if o.status == "yield":
            out.setdefault(o.entry, o.standin)
    return out


# ---------------------------------------------------------------------------------------------
# The Swift

NAME = "oslift_fallback_{}"
SOURCE = "standin_fallbacks.swift"


def emit(out_dir, chosen, calls):
    """Writes the stand-ins; returns (the source, {our member: E's symbol}).

    Every stand-in, and every declaration by symbol, opens with its symbol on a line of its own,
    which is how a compiler error is traced back to the one it is about (drop_uncompilable)."""
    used = {c for s in chosen.values() for c in s.calls}
    imports = sorted({m for s in chosen.values() for m in s.imports})
    L = ["// Generated by tools/fallbacks.py -- what the SDK's own inlinable code does on an older",
         "// OS, for each newer entry point that code calls. Do not edit.",
         "//",
         "// Each stand-in is the newer entry point's declaration with the SDK's fallback as its",
         "// body: the branch the wrapper takes below the version it checks, with the wrapper's",
         "// parameters bound to what the newer entry point was passed. A declaration the",
         "// fallback calls that source outside its module cannot name is declared here by its",
         "// symbol, and is on every supported OS."]
    L += [f"import {m}" for m in imports]
    L += ["",
          '@_silgen_name("oslift_standin_reached")',
          "func osliftFallbackReached(_ name: UnsafePointer<UInt8>, _ length: Int, "
          "_ forwarded: Bool)",
          "",
          "// Says so the first time each stand-in runs, as the opaque stand-ins do. Usable from",
          "// inlinable code: swiftc can serialise a public generic stand-in, and a serialised",
          "// body cannot call a private or a plain internal function.",
          "@usableFromInline @inline(never)",
          "func osliftFallbackUsed(_ name: StaticString) -> Bool {",
          "\tosliftFallbackReached(name.utf8Start, name.utf8CodeUnitCount, true)",
          "\treturn true",
          "}",
          ""]
    for sym in sorted(used):
        c = calls[sym]
        inner = ([c.alias, ""] if c.alias else []) + \
            [f'@_silgen_name("{sym[1:]}")',
             ("static " if c.static else "") + c.declaration.replace("{member}", c.alias_member)]
        L += [f"// {sym}"] + extension(c.context, c.where, inner) + [""]
    members = {}
    for i, (sym, s) in enumerate(sorted(chosen.items())):
        member = NAME.format(i)
        members[member] = sym
        inner = ([] if s.renamed else [f'@_silgen_name("{sym[1:]}")']) + \
            [s.declaration.replace("{member}", member) + " {"]
        inner += ["\t" + line if line else line for line in s.body] + ["}"]
        L += [f"// {sym}", f"// {s.label}, from {s.origin}"] + \
            extension(s.context, s.where, inner) + [""]
    path = os.path.join(out_dir, SOURCE)
    with open(path, "w") as f:
        f.write("\n".join(L))
    return path, members


def extension(context, where, lines):
    """Lines inside an extension of `context`, or at the top level for a global function."""
    if not context:
        return lines
    clause = f" where {where}" if where else ""
    return [f"extension {context}{clause} {{"] + ["\t" + l if l else l for l in lines] + ["}"]


ERROR_LINE = re.compile(r"^[^:\n]+:(\d+):\d+: error: (.*)$", re.M)
MAX_PASSES = 8


def _owners(path):
    """[(line, symbol)] of each block's opening line in a source emit() wrote."""
    with open(path) as f:
        return [(n, line[3:].strip()) for n, line in enumerate(f, 1)
                if line.startswith("// _") and " " not in line[3:].strip()]


def drop_uncompilable(out_dir, chosen, calls, swiftc_args):
    """Removes from `chosen` each stand-in swiftc rejects, and each that calls a declaration by
    symbol swiftc rejects; returns {symbol: the first error}. An error outside every block is in
    the shared prelude, which dropping a stand-in cannot fix, so it is fatal."""
    dropped = {}
    for _ in range(MAX_PASSES):
        if not chosen:
            break
        path, _members = emit(out_dir, chosen, calls)
        p = swiftcache.run(["xcrun", "-sdk", "iphoneos", "swiftc", "-typecheck", *swiftc_args,
                            path])
        if p.returncode == 0:
            break
        starts = _owners(path)
        bad = {}
        for m in ERROR_LINE.finditer(p.stderr):
            line, owner = int(m.group(1)), None
            for start, sym in starts:
                if start > line:
                    break
                owner = sym
            if owner is None:
                raise SystemExit(f"the fallback stand-ins' prelude does not compile:\n"
                                 f"{p.stderr[-3000:]}")
            if owner in calls:
                for sym, s in chosen.items():
                    if owner in s.calls:
                        bad.setdefault(sym, f"{calls[owner].alias_member}: {m.group(2)}")
            else:
                bad.setdefault(owner, m.group(2))
        if not bad:
            raise SystemExit(f"swiftc rejected the fallback stand-ins without naming a line:\n"
                             f"{p.stderr[-3000:]}")
        for sym, why in bad.items():
            dropped[sym] = why
            chosen.pop(sym, None)
    else:
        raise SystemExit(f"the fallback stand-ins still do not compile after {MAX_PASSES} passes")
    return dropped


# Defined in the pack: by its runtime half (shim/standin_report.c), and by the compiler's runtime
# library the link brings in for every `#available` a body checks.
PACK_DEFINES = {"_oslift_standin_reached", "___isPlatformVersionAtLeast", "___isOSVersionAtLeast"}


def undefined(obj):
    """What an object imports. An autolink marker is not a record (mkshim defines every one the
    objects ask for), and `_objc_msgSend$sel` is a stub the linker writes from objc_msgSend."""
    text = subprocess.run(["nm", "-u", obj], capture_output=True, text=True).stdout
    return {l.strip() for l in text.splitlines()
            if l.strip() and "_swift_FORCE_LOAD_$_" not in l and
            not l.strip().startswith("_objc_msgSend$")}


def drop_unbindable(out_dir, chosen, calls, swiftc_args, presence, defined=frozenset()):
    """Removes each stand-in whose compiled code imports a symbol some supported OS does not
    export and the pack does not define; returns {symbol: what it imports}.

    This is the check that holds whatever the reading of the body got wrong: an inlined
    declaration whose own body reaches for something newer, a type in a signature, a default.
    Compiled together first; only when something is missing are they halved until each that
    fails is alone."""
    dropped = {}
    obj = os.path.join(out_dir, "standin_fallbacks.check.o")

    def missing(subset):
        """What the subset imports that some supported OS lacks, or the compiler's first error
        where it does not lower: a type check passes code SIL verification can still refuse."""
        path, _members = emit(out_dir, subset, calls)
        p = swiftcache.run(["xcrun", "-sdk", "iphoneos", "swiftc", "-emit-object", "-O",
                            *swiftc_args, "-o", obj, path])
        if p.returncode != 0:
            errors = ERROR_LINE.findall(p.stderr)
            return [f"swiftc: {errors[0][1] if errors else p.stderr.strip()[:200]}"]
        need = undefined(obj) - set(defined) - PACK_DEFINES - set(subset)
        need -= {e for s in subset.values() for e in s.exports}
        presence.probe(need)
        return [f"{s} (not on {', '.join(presence.lacking(s))})"
                for s in sorted(need) if not presence.everywhere(s)]

    def culprits(subset):
        """{symbol: why} of the stand-ins in subset that fail alone, found by halving it."""
        lacking = missing(subset)
        if not lacking:
            return {}
        if len(subset) == 1:
            return {sym: ", ".join(lacking[:3]) for sym in subset}
        keys = sorted(subset)
        half = len(keys) // 2
        return {**culprits({k: subset[k] for k in keys[:half]}),
                **culprits({k: subset[k] for k in keys[half:]})}

    if chosen:
        dropped = culprits(chosen)
        for sym in dropped:
            chosen.pop(sym)
        if chosen and missing(chosen):
            raise SystemExit("the fallback stand-ins fail together where each alone does not")
    return dropped


# What a demangled name of one of our member's symbols begins with when it is a record about the
# member rather than the member itself.
RECORDS = ("opaque type descriptor", "async function pointer", "method descriptor",
           "dispatch thunk", "protocol witness", "property descriptor", "merged", "outlined",
           "partial apply", "reabstraction", "closure", "implicit closure", "default argument")


def resolve(obj, members, chosen):
    """[(a symbol built here, the name to publish it as too)] and the exports of each stand-in
    the object does not define (an empty list when it is right).

    An opaque result's descriptor is named after our member, so it is found by demangling, as
    opaquestandin's are. So is a renamed stand-in's entry point, and an async one's function
    pointer; the others carry E's own names already."""
    text = subprocess.run(["nm", "-gU", obj], capture_output=True, text=True).stdout
    defined = {l.split()[-1] for l in text.splitlines() if l.split()}
    ours = sorted(s for s in defined if s.startswith("_$s") and "osliftforwards" in s or
                  s.startswith("_$s14osliftforwards") or s.endswith(opaquegen.SUFFIX))
    names = opaquegen.demangle(ours)
    aliases, found = [], set()
    pattern = re.compile(r"\b" + NAME.format(r"\d+") + r"\b")
    for sym in ours:
        text = names.get(sym, "")
        member = next((m for m in pattern.findall(text) if m in members), None)
        if member is None:
            continue
        entry = members[member]
        if sym.endswith(opaquegen.SUFFIX) and text.startswith("opaque type descriptor"):
            target = entry + opaquegen.SUFFIX
        elif chosen[entry].renamed and not text.startswith(RECORDS) and \
                re.search(r"\b" + member + r"\b", without_generic_arguments(re.sub(
                    r"^(?:static )?\(extension in [^)]*\):", "", text)).split("(")[0]):
            target = entry
        elif chosen[entry].renamed and text.startswith("async function pointer to") and \
                not text[len("async function pointer to "):].startswith(RECORDS):
            target = entry + "Tu"
        else:
            continue
        aliases.append((sym, target))
        found.add(target)
    unmade = [e for s in chosen.values() for e in s.exports
              if e not in defined and e not in found]
    return aliases, unmade


# ---------------------------------------------------------------------------------------------
# The report

def report(outcomes, apps=None, out=sys.stdout):
    """The counts by outcome and module, the refusals grouped by reason, and the entry points
    the given apps import (`reports/*.coverage.json`, {app: set of symbols}), for the branches
    and for the bodies of their own apart."""
    branches = [o for o in outcomes if o.branch.chain is not None]
    bodies = [o for o in outcomes if o.branch.chain is None]
    gaps = [o for o in branches if o.status != "floor"]
    print(f"{len(branches)} availability branches in inlinable bodies; "
          f"{len(branches) - len(gaps)} check a version the oldest supported OS already has",
          file=out)
    _summary(gaps, out)
    newer = [o for o in bodies if o.status != "none"]
    print(f"\n{len(bodies)} inlinable bodies without a branch, of declarations introduced after "
          f"the newest supported OS; {len(newer)} of them an exported entry point no supported "
          f"OS has (unconditional bodies)", file=out)
    _summary(newer, out)
    for app, symbols in sorted((apps or {}).items()):
        mine = sorted({(o.status, o.label, o.reason, "body" if o.branch.chain is None else
                        "branch") for o in outcomes if o.entry and o.entry in symbols})
        print(f"\n{app} imports {len(mine)} of these entry points:", file=out)
        for status, label, reason, kind in mine:
            print(f"    {status:8} {kind:6} {label}{'  (' + reason + ')' if reason else ''}",
                  file=out)


def _summary(outcomes, out):
    by = collections.Counter(o.status for o in outcomes)
    print("  " + ", ".join(f"{n} {status}" for status, n in by.most_common()), file=out)
    modules = collections.defaultdict(collections.Counter)
    for o in outcomes:
        modules[o.branch.decl.module][o.status] += 1
    print("  by module:", file=out)
    for module, c in sorted(modules.items(), key=lambda kv: (-sum(kv[1].values()), kv[0])):
        print(f"    {module:24} " + ", ".join(f"{n} {s}" for s, n in c.most_common()), file=out)
    reasons = collections.Counter(o.reason for o in outcomes if o.status == "refused")
    if reasons:
        print("  refused, by reason:", file=out)
    for reason, n in reasons.most_common():
        example = next(o for o in outcomes if o.reason == reason)
        print(f"    {n:4}  {reason}\n          e.g. {example.branch.where()}"
              f"{': ' + example.detail if example.detail else ''}", file=out)
    yielded = sorted({(o.label, o.entry) for o in outcomes if o.status == "yield"})
    print(f"  {len(yielded)} entry points answered:", file=out)
    for label, entry in yielded:
        print(f"    {label}", file=out)


def check(out_dir, outcomes, planner, swiftc_args, defined=frozenset()):
    """{E's symbol: Standin} of every yielded stand-in that compiles and imports only what every
    supported OS exports or the pack defines; the others become refusals in `outcomes`."""
    chosen = standins(outcomes)
    for sym, why in drop_uncompilable(out_dir, chosen, planner.calls, swiftc_args).items():
        _refuse(outcomes, sym, "swiftc rejected the stand-in", why)
    for sym, why in drop_unbindable(out_dir, chosen, planner.calls, swiftc_args,
                                    planner.presence, defined).items():
        _refuse(outcomes, sym, "its compiled stand-in imports what some supported OS lacks", why)
    return chosen


def _refuse(outcomes, sym, reason, detail):
    for o in outcomes:
        if o.entry == sym and o.status == "yield":
            o.status, o.reason, o.detail, o.standin = "refused", reason, detail, None


def main():
    import argparse
    import mkshim
    import sdkmap
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--worklist", default=os.path.join(root, "build/sdk/27.0/worklist.json"),
                    help="sdkmap's worklist: its SDK, baselines, graphs and absent libraries")
    ap.add_argument("--baseline", action="append", default=[], metavar="VERSION=PATH",
                    help="another supported OS's baseline: 15.0=baseline/ios-15.0.json.gz")
    ap.add_argument("--app", action="append", default=[], metavar="COVERAGE",
                    help="an app's coverage.json, to name the entry points it imports")
    ap.add_argument("--out", help="write the stand-ins here and compile-check them")
    ap.add_argument("-v", "--verbose", action="store_true", help="every branch's outcome")
    a = ap.parse_args()
    header, _entries = sdkmap.read_worklist(a.worklist)
    baselines = {v: (b["path"] if os.path.exists(b["path"]) else
                     os.path.join(root, "baseline", os.path.basename(b["path"])))
                 for v, b in header["baselines"].items()}
    baselines.update(dict(b.split("=", 1) for b in a.baseline))
    absent = set(header["libraries"])
    shipped = {os.path.basename(p) for p in mkshim.standin_libraries(mkshim.STANDINS)}
    sdk = SDK(header["sdk"]["path"], os.path.join(os.path.dirname(a.worklist), "graphs"))
    planner, outcomes = plan(
        sdk, Presence(baselines),
        provided=mkshim.forwards_provided((mkshim.FORWARDS, mkshim.FORWARDS6)),
        absent_library=lambda m: mkshim.module_library_absent(m, absent, shipped))
    if a.out:
        os.makedirs(a.out, exist_ok=True)
        args = ["-target", f"arm64-apple-ios{mkshim.TARGET_OS}", "-module-name",
                "osliftforwards", "-parse-as-library", "-Xfrontend",
                "-disable-availability-checking"]
        emit(a.out, check(a.out, outcomes, planner, args), planner.calls)
    apps = {}
    for path in a.app:
        with open(path) as f:
            apps[os.path.basename(path).split("-")[0]] = set(json.load(f)["symbols"])
    if a.verbose:
        for o in outcomes:
            print(f"{o.branch.where():28} iOS {version_text(o.branch.version or (0, 0, 0)):6} "
                  f"{o.status:8} {o.label or '-'}  {o.reason}"
                  f"{': ' + o.detail if o.detail else ''}")
    report(outcomes, apps)


if __name__ == "__main__":
    main()

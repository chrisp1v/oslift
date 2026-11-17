"""Supplies an opaque type descriptor this OS has none of by compiling one of the same shape.

A declaration of the same generic signature is compiled here, with `self` as the underlying type.
The device writes the same descriptor and member itself (shim/ondevice/mklayer_opaque.c) from
opaque-self.txt, which this reads out of the SDK and the compiler, so a pack built for the package
keeps none of these. A member whose answer is not `self` but what the SDK's own code does on an
older OS -- popover's, through the overload that OS has -- is tools/fallbacks.py's.
"""
import glob
import os
import re
import subprocess
from collections import defaultdict

import opaquegen
import swiftcache

SUFFIX = opaquegen.SUFFIX
# The member this stand-in stands in for, as a name no mangling will substitute a word of.
NAME = "oslift_opaque_{}"
DEFAULT_SDK = ("/Applications/Xcode.app/Contents/Developer/Platforms/iPhoneOS.platform/"
               "Developer/SDKs/iPhoneOS27.0.sdk")
# `some SwiftUICore.View`. Some interfaces qualify with `::` rather than `.`, so both separators
# are part of a name here.
SOME_TYPE = re.compile(r"\bsome\s+(?P<protocol>[A-Za-z_][A-Za-z0-9_]*"
                       r"(?:(?:\.|::)[A-Za-z_][A-Za-z0-9_]*)*)")
# A module whose ABI name is another module's: the interface spells SwiftUICore, every mangled
# symbol says SwiftUI, and what goes in the generated source has to compile.
MODULE_ABI = re.compile(r"-module-abi-name\s+(?P<abi>[A-Za-z_][A-Za-z0-9_]*)")
# And the name source has to use: SwiftUICore cannot be imported at all ("an implementation detail
# of SwiftUI"), so a type it declares is written with the public name.
MODULE_PUBLIC = re.compile(r"-public-module-name\s+(?P<public>[A-Za-z_][A-Za-z0-9_]*)")
# A result builder on a parameter transforms the call site, not the signature.
BUILDER = re.compile(r"@[A-Za-z_][A-Za-z0-9_.:]*Builder\s+")
# A default argument is the caller's business: the symbol for it belongs to the module that
# declared it.
DEFAULT = re.compile(r"\s*=\s*")


def interfaces(sdk):
    """{module: (text, mangled-as, written-as)} for every Swift interface in an SDK."""
    out = {}
    for path in sorted(glob.glob(os.path.join(
            sdk, "System/Library/Frameworks/*/Modules/*.swiftmodule/*-apple-ios.swiftinterface"))):
        module = os.path.basename(os.path.dirname(path))[: -len(".swiftmodule")]
        with open(path, errors="replace") as f:
            text = f.read()
        head = text[:4000]
        abi = MODULE_ABI.search(head)
        public = MODULE_PUBLIC.search(head)
        out[module] = (text, abi.group("abi") if abi else module,
                       public.group("public") if public else module)
    return out


def arguments(text, i):
    """The top-level pieces of the parenthesised list at text[i], and the index past its ')'."""
    depth, start, out = 0, i + 1, []
    while i < len(text):
        c = text[i]
        if c in "([<{":
            depth += 1
        # The `>` of a function arrow closes nothing: `(Item) -> Content` is one parameter.
        elif c in ")]>}" and not (c == ">" and i and text[i - 1] == "-"):
            depth -= 1
            if depth == 0:
                out.append(text[start:i])
                return [p for p in out if p.strip()], i + 1
        elif c == "," and depth == 1:
            out.append(text[start:i])
            start = i + 1
        i += 1
    return out, i


def labels(text, member):
    """The argument labels of `member` where it is written in `text`, or None.

    They are what tells two overloads apart: popoverCore is declared twice, once taking
    isPresented: and once taking item:, and only one of them is the symbol being answered.
    """
    # A demangled type can name the extension that declared it, colon and all --
    # `(extension in CoreText):Foundation.AttributedString.LineHeight?` -- which is no label.
    text = re.sub(r"\(extension in [A-Za-z0-9_]+\):", "", text)
    m = re.search(rf"\b{re.escape(member)}\b", text)
    if not m:
        return None
    i = m.end()
    if i < len(text) and text[i] == "<":
        _generics, i = arguments(text, i)
    if i >= len(text) or text[i] != "(":
        return []
    parts, _ = arguments(text, i)
    return [parameter_label(p) for p in parts]


def parameter_label(parameter):
    """A parameter's argument label, which is the first word of it and not the last.

    An interface writes both names where they differ -- `_ action: (ScrollPhase) -> Void` has the
    label `_` and the internal name `action` -- and a mangling only ever says the label, so taking
    the last word made every such declaration look like a different overload and none matched.
    An attribute can come first and is not a name: `@ViewBuilder content:` is labelled `content`.
    """
    if ":" not in parameter:
        return "_"
    words = [w for w in parameter.split(":", 1)[0].split() if not w.startswith("@")]
    return words[0] if words else "_"


def without_defaults(parameter):
    m = DEFAULT.search(parameter)
    return parameter[: m.start()] if m else parameter


# A line of an interface that starts in the first column and opens a block: the declaration every
# member indented under it belongs to, up to the next one.
BLOCK = re.compile(r"^\S[^\n]*\{[ \t]*$", re.M)
_blocks = {}


def blocks(text):
    """[(start, end, opening line)] of the top-level blocks of an interface, read once each."""
    if id(text) not in _blocks:
        found = [(m.start(), m.group(0)) for m in BLOCK.finditer(text)]
        ends = [start for start, _line in found[1:]] + [len(text)]
        # The text is kept with them, so the id it is filed under cannot be another's.
        _blocks[id(text)] = (text, [(s, e, line) for (s, line), e in zip(found, ends)])
    return _blocks[id(text)][1]


# A keyword that introduces a member, and the name after it. Zero-width, so that every keyword is
# found, as a search for one name finds it, even right after another.
DECLARED = re.compile(r"\b(?=(func|var|subscript)\s+(\w+))")
_declared = {}


def declared(text):
    """{name: [(offset, keyword)]} of an interface, in the text's order, read once each."""
    if id(text) not in _declared:
        names = {}
        for m in DECLARED.finditer(text):
            names.setdefault(m.group(2), []).append((m.start(), m.group(1)))
        _declared[id(text)] = (text, names)
    return _declared[id(text)][1]


def declarations(keywords, member, text, owner):
    """The offsets of `member` declared by one of `keywords` in `text`, those in an extension of
    `owner` first, lazily.

    A protocol can declare a member of the same name and labels as one it refines, returning a
    different protocol: ToolbarContent.hidden(_:) is `some ToolbarContent` and is declared ahead
    of CustomizableToolbarContent.hidden(_:), which is `some CustomizableToolbarContent`. Taking
    the first gave the second member the first one's result. Only the owner's own blocks are
    searched ahead of the rest, not the whole text sorted: the caller takes the first that fits.
    An interface can qualify the extended name with a module selector, `extension
    SwiftUICore::VisualEffect`, which a pattern that took only dots never matched: every member of
    such an extension was read off the first declaration of its name anywhere, and
    VisualEffect.blendMode(_:) came out as View.blendMode(_:)'s `some View`.

    Looked up in declared()'s index rather than searched for: the whole SDK asks 26,000 times, and
    a search of SwiftUI's interface each time was 75 s of a build. A name that is not one word --
    an operator -- is searched for as it was, since the index holds words only.
    """
    if not re.fullmatch(r"\w+", member):
        pattern = rf"\b(?:{'|'.join(keywords)})\s+{re.escape(member)}\b"
        if owner:
            own = re.compile(rf"extension\s+(?:[A-Za-z_][A-Za-z0-9_]*(?:\.|::))*{re.escape(owner)}\b")
            compiled = re.compile(pattern)
            for start, end, line in blocks(text):
                if own.match(line):
                    yield from (m.start() for m in compiled.finditer(text, start, end))
        yield from (m.start() for m in re.finditer(pattern, text))
        return
    found = [at for at, keyword in declared(text).get(member, ()) if keyword in keywords]
    if owner and found:
        own = re.compile(rf"extension\s+(?:[A-Za-z_][A-Za-z0-9_]*(?:\.|::))*{re.escape(owner)}\b")
        for start, end, line in blocks(text):
            if own.match(line):
                yield from (at for at in found if start <= at < end)
    yield from found


def declaration_text(member, want_labels, text, rewrite, our_name, owner=None):
    """`member`'s declaration from an interface, rewritten into something that compiles here.

    The signature itself is left exactly as the SDK has it, because that is the ABI: parameters
    that differ pass the generic metadata in registers the app's call does not use. With no
    `rewrite`, the interface's own spelling is kept, module selectors and all -- `SwiftUICore::Edge.
    SwiftUICore::Set` -- which swiftc reads as the interface means it, where taking the `::` for a
    dot gave `SwiftUI.Edge.SwiftUI.Set`.
    """
    return next(declaration_texts(member, want_labels, text, rewrite, our_name, owner), None)


def declaration_texts(member, want_labels, text, rewrite, our_name, owner=None):
    """Every declaration declaration_text could take, in the order it would, lazily: overloads with
    the same labels differ in their types -- DynamicProfile.onResponse(perform:) takes a closure of
    a Response, another protocol's one of nothing -- which only compiling them can tell apart."""
    for at in declarations(("func",), member, text, owner):
        line = text[at:text.find("\n", at)]
        if want_labels is not None and labels(line, member) != want_labels:
            continue
        i = line.index(member) + len(member)
        generics = ""
        if i < len(line) and line[i] == "<":
            end = arguments(line, i)[1]
            generics, i = line[i:end], end
        if i >= len(line) or line[i] != "(":
            continue
        parts, after = arguments(line, i)
        # An @inlinable declaration carries the opening brace of its body on the same line, and
        # the stand-in writes its own.
        rest = line[after:].rstrip()
        if rest.endswith("{"):
            rest = rest[:-1].rstrip()
        if "some" not in rest:
            continue
        params = ", ".join(without_defaults(BUILDER.sub("", p)).strip() for p in parts)
        decl = f"func {our_name}{generics}({params}){rest}"
        if rewrite is None:
            yield decl
            continue
        # `::` comes off before the module names are rewritten, or the rewrite misses them.
        decl = decl.replace("::", ".")
        # The declaration the name came from is not necessarily the one the types come from, so
        # every module whose public name differs is rewritten wherever it appears.
        for module, public in rewrite.items():
            decl = re.sub(rf"\b{re.escape(module)}\.", f"{public}.", decl)
        yield decl


def declared_return(member, want_labels, text, owner=None):
    """The protocol after `some` on the declaration of `member`, as that interface spells it.

    Only a declaration with the labels the mangling says counts, as in declaration_text: SwiftUI
    declares CustomHoverEffect.hoverEffect(_:in:isEnabled:) before View.hoverEffect(_:isEnabled:)
    is declared anywhere, and reading the first returned `some CustomHoverEffect` -- a protocol
    this OS lacks -- for a modifier whose answer is the view it was handed.
    """
    for at in declarations(("func", "var", "subscript"), member, text, owner):
        # One line, because that is what a declaration is in an interface file; more would read
        # the next declaration's return type when this one has no opaque return at all.
        line = text[at:text.find("\n", at)]
        if want_labels is not None and labels(line, member) != want_labels:
            continue
        # After the last arrow, because a parameter can be opaque too: `glassEffect(_:in:)` takes
        # `in shape: some Shape`.
        tail = line.rsplit("->", 1)[-1] if "->" in line else line
        r = SOME_TYPE.search(tail)
        if r:
            return r.group("protocol")
    return None


def extension_module(sym):
    """The module the extension holding this member was written in: `PAAE` is the protocol's own
    module, `P15ImagePlaygroundE` names another."""
    head = sym.split(opaquegen.RETURN_MARKER, 1)[0]
    m = re.search(r"P(?:AA|(?P<len>\d+)(?P<name>[A-Za-z_][A-Za-z0-9_]*))E", head)
    if not m or not m.group("len"):
        return None
    return m.group("name")[: int(m.group("len"))]


def spelled(protocol):
    # The bare name: `import SwiftUI` makes SwiftUICore's names visible, and the ABI name the
    # symbol comes out with is SwiftUI either way.
    return re.split(r"\.|::", protocol)[-1]


def available_protocols(available):
    """{name: descriptor symbol} for every protocol this OS has.

    Read by demangling rather than by computing the symbol, since the standard library's are
    abbreviated (Equatable is `$sSQMp`) and computing one wrong would drop a usable declaration.
    The symbol is what a generated witness-table bind needs to name the protocol; a membership
    test is the same on the keys.
    """
    descriptors = sorted(s for s in available if s.endswith("Mp"))
    out = {}
    for sym, text in opaquegen.demangle(descriptors).items():
        if text.startswith("protocol descriptor for "):
            out[text[len("protocol descriptor for "):]] = sym
    return out


def as_mangled(protocol, abi_of):
    # An interface qualifies a name with the module that declares it; the symbol carries that
    # module's ABI name instead, and `SwiftUICore.View` is `SwiftUI.View` in every symbol.
    parts = re.split(r"\.|::", protocol)
    if len(parts) == 2 and parts[0] in abi_of:
        return f"{abi_of[parts[0]]}.{parts[1]}"
    return ".".join(parts)


def constrained_to(constraint):
    if ":" not in constraint:
        return None
    return constraint.split(":", 1)[1].strip()


def qualified(leaf):
    return rf"(?:[A-Za-z_][A-Za-z0-9_]*(?:\.|::))*{re.escape(leaf)}"


def unconstrained(verbatim, protocol):
    """`verbatim` with `protocol`'s conformance dropped and its parameter kept, or None.

    The parameter has to stay: its position is what the mangling counts and what the caller
    supplies an argument for. Only the requirement goes, and only because the body never reads
    the value -- the call was typechecked where it was written, and the one runtime use of the
    requirement is the descriptor's own generic signature, which this OS has no protocol
    descriptor to put in.
    """
    if not verbatim:
        return None
    leaf = protocol.split(".")[-1]
    opaque = re.compile(rf"\bsome\s+{qualified(leaf)}\b")
    found = opaque.findall(verbatim)
    if found:
        # Written as `some P`, which declares a generic parameter after every one before it. The
        # rewrite can only keep that order when this is the last of them.
        if len(SOME_TYPE.findall(verbatim.split("->")[0])) != 1:
            return None
        name = f"Unconstrained{leaf}"
        head, rest = opaque.sub(name, verbatim, count=1).split("(", 1)
        head = head.rstrip()
        head = head[:-1] + f", {name}>" if head.endswith(">") else head + f"<{name}>"
        return f"{head}({rest}"
    # Otherwise it is a where-clause conformance on a parameter declared in the angle brackets.
    where = re.compile(rf",?\s*\b[A-Za-z_][A-Za-z0-9_]*\s*:\s*{qualified(leaf)}\b")
    if not where.search(verbatim):
        return None
    out = where.sub("", verbatim, count=1)
    out = re.sub(r"\s+where\s*$", "", out)
    return re.sub(r"\bwhere\s*,\s*", "where ", out)


def returns_self_protocol(protocol, returns, abi_of):
    """Whether a member of `protocol`'s extension returns `some` of that same protocol, which is
    what makes `self` an answer the device can write without a compiler. An interface can name the
    returned protocol without its module; then the names are compared."""
    if re.search(r"\.|::", returns):
        return as_mangled(returns, abi_of) == as_mangled(protocol, abi_of)
    return re.split(r"\.|::", protocol)[-1] == returns


# The members by which a conformance gives its content, whose `some P` is the content and not the
# value they are called on: answered with self, a view's body would be the view, which SwiftUI
# would then ask for its body again.
CONTENT_MEMBERS = {"body", "makeBody", "_body", "internalBody"}


def identifier_end(s, i):
    """Where the identifier at s[i] ends, as the demangler reads one -- a length and that many
    characters, or `0` and word substitutions around length-prefixed parts -- or None where s[i]
    does not start one (mklayer_opaque.c's identifier_end)."""
    if i >= len(s) or not s[i].isdigit():
        return None
    words = s[i] == "0"
    if words:
        i += 1
        if i < len(s) and s[i] == "0":
            return None
    while True:
        while words and i < len(s) and s[i].isalpha():
            if s[i].isupper():
                words = False
            i += 1
        if i < len(s) and s[i] == "0":
            return i + 1
        m = re.match(r"[1-9]\d*", s[i:])
        if not m:
            return None
        i += len(m.group(0)) + int(m.group(0))
        if i > len(s):
            return None
        if not words:
            return i


def extension_descriptor(sym):
    """The protocol descriptor of the protocol a member's extension extends, `$s7SwiftUI4ViewMp`
    for `$s7SwiftUI4ViewPAAE...`, read as mklayer_opaque.c's extension_protocol reads it: every
    identifier before the marker skipped whole, so a P inside one is not taken for it. None where
    the symbol is no member of a protocol's extension."""
    body = sym[sym.index("$s") + 2:] if "$s" in sym else ""
    i = 0
    while i < len(body):
        end = identifier_end(body, i)
        if end is not None:
            i = end
            continue
        if body[i] == "P":
            module = identifier_end(body, i + 1)
            if body[i + 1:i + 4] == "AAE" or \
                    (module is not None and body[module:module + 1] == "E"):
                return f"$s{body[:i]}Mp"
        i += 1
    return None


def self_member(kind, owner, nparams, decls, text, protocol):
    """What the table and member_locations need of a member answered with self: whether it is a
    protocol extension's ("self") or a type's ("concrete"), the protocol or type it is a member of
    (dotted, as the mangling names it), how many generic parameters it declares, the declarations
    with its labels as the interface spells them, its descriptor's declaration as demangled, and
    the protocol descriptor its result conforms to."""
    return {"kind": kind, "owner": owner, "params": nparams, "decls": decls, "text": text,
            "protocol": protocol}


# Overloads of one name and labels member_locations compiles before it gives up on a member: the
# most the 27.0 SDK has is fewer.
MAX_CANDIDATES = 8


def plan_standins(missing, sdk=DEFAULT_SDK, names=None, protocols=None, self_returning=None,
                  results=None, concrete=None):
    """({symbol: spec}, {symbol: why not}) -- what can be compiled, and what cannot.

    `protocols` is every protocol name this OS has. A declaration naming one it does not have is
    dropped: the requirement would have no descriptor to check against, and a descriptor published
    with a null requirement is worse than one never published.

    `self_returning`, a dict when given, gets every protocol extension member returning `some` of
    its own protocol, compiled here or not, as a self_member(): the per-SDK table from which the
    device writes these descriptors (self_table_rows). `results` is what the SDK's symbol graphs say
    each result conforms to, {descriptor: (its type's generic parameters, [protocol descriptors])}
    (mkshim's opaque-protocols.txt), and where it has a row it decides: a member whose row is its
    own protocol alone returns self's kind, whatever the interface's text was read as.

    `concrete`, a dict when given, gets every member of a type that is not generic and not a
    protocol, returning `some P` of the one protocol its row names, that `self` could answer: an
    instance method -- not an accessor, nor a static member, nor the requirement a conformance
    gives its content by (CONTENT_MEMBERS) -- that is a modifier of the type, as
    Image.widgetAccentedRenderingMode(_:) is. Whether the type conforms to P is the compiler's to
    say (member_locations), and whether this OS's does the device's.
    """
    wanted = sorted(s for s in missing if s.endswith(SUFFIX))
    if not wanted:
        return {}, {}
    if names is None:
        names = opaquegen.demangle(wanted)
    sdk_text = interfaces(sdk)
    rewrite = {m: public for m, (_t, _abi, public) in sdk_text.items() if m != public}
    abi_of = {m: abi for m, (_t, abi, _p) in sdk_text.items()}
    # Which members each interface declares at all, read once. A module that does not declare the
    # member cannot say what it returns, and asking all 280 of them per symbol, with a regex over
    # megabytes of text each, took over an hour for an SDK's 1766 descriptors.
    declares = {m: set(re.findall(r"\b(?:func|var|subscript)\s+([A-Za-z_][A-Za-z0-9_]*)", t))
                for m, (t, _abi, _public) in sdk_text.items()}
    plan, skipped = {}, {}
    for sym in wanted:
        text = names.get(sym)
        decl = opaquegen.declaration(text)
        sig = opaquegen.signature(text, sym)
        if not decl or not sig:
            skipped[sym] = "its declaration could not be read from the mangling"
            continue
        owner, nparams, constraints = sig
        m = opaquegen.MEMBER.match(opaquegen.EXTENSION_IN.sub("", decl))
        member = m.group("member") if m else None
        if not member:
            skipped[sym] = "its member name could not be read from the mangling"
            continue
        # The module the extension was written in first, then the protocol's own, then anywhere:
        # the same member name on another type's extension returns something else.
        home = extension_module(sym)
        order = ([home] if home else []) + [owner.split(".")[0]] + sorted(sdk_text)
        want = labels(decl, member)
        returns, verbatim = None, None
        # The overload with the mangling's labels, in whichever module declares it -- View's
        # hoverEffect(_:isEnabled:) is in SwiftUICore, behind SwiftUI's CustomHoverEffect one.
        # Only when no module has it, the member's first opaque return anywhere: an SDK can lack the
        # exact overload an app was built against and still say what every overload returns.
        modules = [m for m in order if m in sdk_text and member in declares[m]]
        # The member's own context: a type's members are keyed as any non-generic context's in
        # `owner`, which is no name to search an interface for.
        context = m.group("owner").rstrip(".")
        leaf = context.split(".")[-1]
        for module, by_labels in [(m, want) for m in modules] + [(m, None) for m in modules]:
            itext = sdk_text[module][0]
            returns = declared_return(member, by_labels, itext, leaf)
            if returns:
                verbatim = declaration_text(member, want, itext, rewrite,
                                            "oslift_opaque_PLACEHOLDER", leaf)
                break
        # Every declaration with the mangling's labels, as the interface spells it, for
        # member_locations to compile and hold to the symbol; the owner's own first. Read only for
        # a member answered with self, since it means reading every module that declares the name.
        def candidates():
            raws = []
            for module in modules:
                for d in declaration_texts(member, want, sdk_text[module][0], None,
                                           "oslift_opaque_PLACEHOLDER", leaf):
                    if d not in raws:
                        raws.append(d)
            return raws[:MAX_CANDIDATES]

        row = (results or {}).get(sym)
        if not opaquegen.is_protocol_extension(sym):
            if concrete is not None and row and len(row[1]) == 1 and not row[0] \
                    and sym.endswith("F" + SUFFIX) and member not in CONTENT_MEMBERS \
                    and "<" not in context:
                concrete[sym] = self_member("concrete", context, nparams, candidates(), decl,
                                            row[1][0])
            skipped[sym] = "its context is not a protocol extension, so there is no self to return"
            continue
        protocol = owner.rstrip(".")
        gone = []
        own = extension_descriptor(sym)
        if row:
            returns_self = own is not None and row[1] == [own]
        else:
            returns_self = bool(returns) and returns_self_protocol(protocol, returns, abi_of)
        if self_returning is not None and returns_self:
            self_returning[sym] = self_member("self", protocol, nparams, candidates(), decl, own)
        if not returns:
            skipped[sym] = "the SDK does not say what it returns"
            continue
        if protocols is not None:
            # The extension's own protocol and the one it returns have to be here: the first is
            # where the stand-in is written and the second is what makes `self` a valid answer.
            absent = [as_mangled(p, abi_of) for p in (protocol, returns)
                      if as_mangled(p, abi_of) not in protocols]
            if absent:
                skipped[sym] = f"this OS has no protocol {', '.join(sorted(set(absent)))}"
                continue
            if any(constrained_to(c) is None for c in constraints):
                skipped[sym] = "one of its constraints is not a conformance"
                continue
            gone = [c for c in constraints
                    if as_mangled(constrained_to(c), abi_of) not in protocols]
            for c in gone:
                rewritten = unconstrained(verbatim, constrained_to(c)) if verbatim else None
                if verbatim and not rewritten:
                    skipped[sym] = (f"its constraint to {constrained_to(c)}, which this OS has no "
                                    f"protocol for, could not be dropped from the declaration")
                    break
                verbatim = rewritten
            if sym in skipped:
                continue
            constraints = tuple(c for c in constraints if c not in gone)
        # The verbatim signature is only used when its generic parameters agree with what the
        # mangling says: that count is the descriptor's shape, and the name the app holds supplies
        # exactly that many arguments. A member with none has to compare equal to zero rather than
        # to the empty list it has no brackets to read.
        if verbatim:
            has_generics = "<" in verbatim.split("(")[0]
            declared = len(arguments(verbatim, verbatim.index("<"))[0]) if has_generics else 0
            # `some Shape` in a parameter is a generic parameter written the short way, and the
            # mangling counts it as one: glassEffect(_:in:) has no angle brackets and one of these.
            declared += sum(len(SOME_TYPE.findall(p))
                            for p in arguments(verbatim, verbatim.index("("))[0])
            if declared != nparams:
                verbatim = None
        # Only modules that are their own public name: the others are reached through the module
        # that re-exports them, which the rewrite above already did.
        needed = sorted({m for m in re.findall(r"\b([A-Z][A-Za-z0-9_]*)\.", verbatim or "")
                         if m in sdk_text and m not in rewrite})
        plan[sym] = {"protocol": protocol, "returns": returns, "params": nparams,
                     "constraints": constraints, "member": member, "verbatim": verbatim,
                     "imports": needed,
                     "dropped": sorted({constrained_to(c) for c in gone})}
    return plan, skipped


def emit(out_dir, plan, functions=()):
    """Writes the stand-ins; returns ([sources], {our member name: the symbol to publish as}).

    A declaration whose own member is in `functions` claims it with @_silgen_name and becomes the
    implementation as well as the descriptor: the two symbols are one mangling, one with QOMQ on
    the end.
    """
    if not plan:
        return [], {}
    L = ["// Generated by tools/opaquestandin.py -- a declaration of the same generic shape for",
         "// each opaque type descriptor this OS does not have. Do not edit.",
         "//",
         "// The record the linker publishes under the missing name is the declaration's own, and",
         "// where the member itself is missing too this is its implementation. Each returns self,",
         "// so the type a name resolves to is the view the missing modifier was applied to -- the",
         "// size the position expects, with a conformance it really has -- and the modifier's",
         "// effect is what is lost."]
    for module in sorted({"SwiftUI"} | {m for s in plan.values() for m in s.get("imports", ())}):
        L.append(f"import {module}")
    # Each stand-in says so the first time it runs. A dropped modifier is otherwise invisible: it
    # does not fail and nothing resolves to nothing.
    L += ["",
          '@_silgen_name("oslift_standin_reached")',
          "func osliftStandinReached(_ name: UnsafePointer<UInt8>, _ length: Int, _ forwarded: Bool)",
          "",
          "@inline(never) func osliftUsed(_ name: StaticString, _ forwarded: Bool) -> Bool {",
          "\tosliftStandinReached(name.utf8Start, name.utf8CodeUnitCount, forwarded)",
          "\treturn true",
          "}",
          ""]
    members = {}
    for i, (sym, spec) in enumerate(sorted(plan.items())):
        member = NAME.format(i)
        members[member] = sym
        implements = sym[: -len(SUFFIX)] if sym[: -len(SUFFIX)] in functions else None
        if implements and spec.get("verbatim"):
            # The symbol on a line of its own opens every stand-in, which is how a compiler error
            # is traced back to the one stand-in it is about -- see drop_uncompilable.
            L += [f"// {sym}",
                  f"// {spec['protocol']}.{spec['member']}",
                  f"extension {spelled(spec['protocol'])} {{",
                  f'\t@_silgen_name("{implements.lstrip("_")}")',
                  "\tpublic " + spec["verbatim"].replace("oslift_opaque_PLACEHOLDER", member)
                  + " {\n\t\t_ = osliftUsed(\""
                  + f"{spec['protocol']}.{spec['member']}\", false)"
                  + "\n\t\treturn self\n\t}",
                  "}",
                  ""]
            continue
        params = ", ".join(f"A{j}" for j in range(spec["params"]))
        generics = f"<{params}>" if params else ""
        arguments = ", ".join(f"_ a{j}: A{j}" for j in range(spec["params"]))
        # The constraints come back with their subjects written as positions, which is the order
        # the parameters are declared in here.
        where = [re.sub(r"\bp(\d+)\b", lambda m: f"A{m.group(1)}", c) for c in spec["constraints"]]
        clause = f" where {', '.join(where)}" if where else ""
        L += [f"// {sym}",
              f"extension {spelled(spec['protocol'])} {{",
              f"\tpublic func {member}{generics}({arguments}) "
              f"-> some {spelled(spec['returns'])}{clause} {{",
              f"\t\t_ = osliftUsed(\"{spec['protocol']}.{spec['member']}\", false)",
              "\t\treturn self",
              "\t}",
              "}",
              ""]
    path = os.path.join(out_dir, "standin_opaques.swift")
    with open(path, "w") as f:
        f.write("\n".join(L))
    return [path], members


OUR_MEMBER = re.compile(r"\b" + NAME.format(r"\d+") + r"\b")


def resolve(obj, members):
    """[(the descriptor built here, the name to publish it as)], matched by demangling because an
    extension member's symbol substitutes repeated words.

    The member's name is read out of the demangled text and looked up, rather than every member
    being searched for in every name: an SDK's plan has thousands of each.
    """
    out = subprocess.run(["nm", "-gU", obj], capture_output=True, text=True).stdout
    ours = sorted({l.split()[-1] for l in out.splitlines()
                   if l.split() and l.split()[-1].endswith(SUFFIX)})
    names = opaquegen.demangle(ours)
    aliases, unmatched = [], dict(members)
    for sym in ours:
        for member in OUR_MEMBER.findall(names.get(sym, "")):
            if member in members:
                aliases.append((sym, members[member]))
                unmatched.pop(member, None)
                break
    return aliases, sorted(unmatched)


# A stand-in the compiler rejects is dropped and the rest are checked again, until they compile.
# Each pass removes every stand-in an error was reported in, so this bounds a pathological case
# rather than an expected one.
MAX_PASSES = 8
ERROR_LINE = re.compile(r"^[^:\n]+:(\d+):\d+: error: (.*)$", re.M)


def drop_uncompilable(out_dir, plan, functions, swiftc_args):
    """Removes from `plan` (and its member from `functions`) each stand-in swiftc rejects.

    Returns {symbol: the first error}. An app's gap gave a handful of these, all checked by hand;
    an SDK gives thousands, written out from interface text, and one declaration that does not
    compile in this module -- a type only spelled one way in the interface, an attribute this
    context does not allow -- would otherwise fail the whole pack. An error outside every stand-in
    is in the shared prelude and is not something dropping one could fix, so it is fatal.
    """
    dropped = {}
    for _ in range(MAX_PASSES):
        srcs, _members = emit(out_dir, plan, functions)
        if not srcs:
            break
        p = swiftcache.run(["xcrun", "-sdk", "iphoneos", "swiftc", "-typecheck", *swiftc_args,
                            srcs[0]])
        if p.returncode == 0:
            break
        with open(srcs[0]) as f:
            starts = [(n, line[3:].strip()) for n, line in enumerate(f, 1)
                      if line.startswith("// _$s") or line.startswith("// $s")]
        bad = {}
        for m in ERROR_LINE.finditer(p.stderr):
            line = int(m.group(1))
            owner = None
            for start, sym in starts:
                if start > line:
                    break
                owner = sym
            if owner is None:
                raise SystemExit(f"the opaque stand-ins' prelude does not compile:\n"
                                 f"{p.stderr[-3000:]}")
            bad.setdefault(owner, m.group(2))
        if not bad:
            raise SystemExit(f"swiftc rejected the opaque stand-ins without naming a line:\n"
                             f"{p.stderr[-3000:]}")
        for sym, why in bad.items():
            dropped[sym] = why
            plan.pop(sym, None)
            functions.discard(sym[: -len(SUFFIX)])
    else:
        raise SystemExit(f"the opaque stand-ins still do not compile after {MAX_PASSES} passes")
    return dropped


# Where Self's metadata reaches a member, read off the IR swiftc lowers a declaration of it to
# (member_locations), so the device can write the member without a compiler. An argument takes the
# next of x0-x7 when it is an integer or a pointer and the next of v0-v7 when it is floating-point,
# and past those goes on the stack at its own size and alignment, which is how Apple's arm64 lays
# out a call; the indirect result (sret, x8) and self (swiftself, x20) take none of them.
# Unoptimised, because the optimiser merges members with the same body into thunks whose arguments
# have lost their names, and %Self is how the metadata is told from the rest -- 32 of the 27.0
# SDK's 251 at -O. The lowering is the same at any level.
IR_DEFINE = re.compile(r'^define [^@]*@"?(?P<name>[^"(]+)"?\((?P<args>.*)\)[^)]*\{$', re.M)
GPR_BYTES = {"i1": 1, "i8": 1, "i16": 2, "i32": 4, "i64": 8, "ptr": 8}
FPR_BYTES = {"half": 2, "float": 4, "double": 8}
IN_ITS_OWN_REGISTER = ("sret", "swiftself", "swifterror", "swiftasync")


def ir_arguments(args):
    out, depth, start = [], 0, 0
    for i, c in enumerate(args):
        if c in "([{<":
            depth += 1
        elif c in ")]}>":
            depth -= 1
        elif c == "," and depth == 0:
            out.append(args[start:i].strip())
            start = i + 1
    if args[start:].strip():
        out.append(args[start:].strip())
    return out


def self_location(args):
    """Where %Self arrives among a define's arguments, "x2" or "sp+16", or None where it does not
    or an argument before it is of a type this does not place."""
    gpr = fpr = stack = 0
    for arg in ir_arguments(args):
        words = arg.split()
        if any(w.startswith(IN_ITS_OWN_REGISTER) for w in words[1:]):
            continue
        ty, where = words[0], None
        if ty in GPR_BYTES and gpr < 8:
            where, gpr = f"x{gpr}", gpr + 1
        elif ty in FPR_BYTES and fpr < 8:
            fpr += 1
        elif ty in GPR_BYTES or ty in FPR_BYTES:
            size = GPR_BYTES.get(ty) or FPR_BYTES[ty]
            stack = (stack + size - 1) // size * size
            where, stack = f"sp+{stack}", stack + size
        else:
            return None
        if words[-1] == "%Self":
            return where
    return None


# ---- where a member answered with self finds what it copies, for every one the SDK declares ----
#
# The pack's stand-ins said where Self's metadata arrives only for the members whose stand-in
# compiled against every supported OS: one naming a protocol 15.0 lacks (TabContent,
# MatchedTransitionSourceConfiguration, ControlWidgetConfiguration), a module some OS has no
# library of, or a declaration the rewrite to dotted names broke, said nothing, and the device
# could only count -- which abirewrite.c refuses for any parameter it cannot size. Where an argument
# arrives depends on the declaration as the SDK spells it and on nothing an OS has, so each one is
# compiled here on its own, against the SDK as it is, with availability checking off, and read off
# the IR. Each is held to its symbol: the demangled name of what was compiled, less its module and
# member name, has to be the SDK's, or what was read is another declaration's.
#
# A member of a type is read the same way, for what the device needs to copy self: self is the
# last of a method's formal parameters, after the others and before the generic ones -- a pointer in
# x20 (swiftself) where the type is resilient to the caller, its values in the next registers where
# it is loadable -- so a free function of the same parameters says how many registers the others
# take, and what is left is self's.

WHERE_MODULE = "osliftwhere"
WHERE_NAME = "oslift_where_{}_{}"
OUR_WHERE = re.compile(r"\boslift_where_(\d+)_(\d+)(_free)?\b")
# The generic parameters' metadata and witness tables, which swiftc names; formal parameters and
# self it leaves numbered.
NAMED_ARG = re.compile(r"%[A-Za-z_$.\"][^ ,]*$")


# What this swiftc leaves out of a mangling the SDK's has, and moves no argument: a requirement to
# Sendable, a marker with no witness table -- glassEffectID(_:in:)'s `some (Hashable & Sendable)`
# is `A1: Swift.Hashable, A1: Swift.Sendable` there and the first alone here -- and a closure
# parameter's main-actor isolation or @Sendable, which leave it the same two words. Two signatures
# are compared without them. @isolated(any) is not among them: it adds the isolation to the value.
SENDABLE_REQUIREMENT = re.compile(r"(?:, )?\b[A-Za-z0-9_.]+: Swift\.Sendable\b")
CLOSURE_MARKERS = re.compile(r"@(?:Swift\.MainActor|Sendable) ")


def without_sendable(text):
    text = CLOSURE_MARKERS.sub("", SENDABLE_REQUIREMENT.sub("", text))
    return text.replace("where , ", "where ").replace(" where >", ">")


def modules_named(text, modules):
    """The modules `text` names, by `Module::` or `Module.`, of those in `modules`."""
    return {m for m in re.findall(r"\b([A-Za-z_][A-Za-z0-9_]*)(?:::|\.)", text) if m in modules}


def where_source(members, sdk_text):
    """The source member_locations compiles: for each member, numbered in sorted order, each
    declaration it has left as `oslift_where_<member>_<declaration>`, after a line naming both."""
    public = {m: pub for m, (_t, _abi, pub) in sdk_text.items()}
    imports = {"SwiftUI"}
    for spec in members.values():
        for m in modules_named(" ".join([spec["owner"], *filter(None, spec["decls"])]), public):
            imports.add(public[m])
    L = ["// Generated by tools/opaquestandin.py: each member answered with self, declared as the",
         "// SDK declares it, for where its arguments arrive. Do not edit.",
         ""]
    L += [f"import {m}" for m in sorted(imports)]
    L.append("")
    for i, sym in enumerate(sorted(members)):
        spec = members[sym]
        for k, decl in enumerate(spec["decls"]):
            if decl is None:
                continue
            name = WHERE_NAME.format(i, k)
            decl = decl.replace("oslift_opaque_PLACEHOLDER", name)
            L += [f"// {sym} {k}", f"extension {spec['owner']} {{", f"\tpublic {decl} {{ self }}",
                  "}"]
            if spec["kind"] == "concrete":
                # The same generic clause and parameters, with a result that takes no register.
                at = len(f"func {name}")
                params_at = arguments(decl, at)[1] if decl[at:at + 1] == "<" else at
                params_end = arguments(decl, params_at)[1]
                rest = decl[params_end:]
                effects = rest.split("->", 1)[0]
                clause = rest[rest.index(" where "):] if " where " in rest else ""
                L.append(f"public func {name}_free{decl[at:params_end]}{effects}-> Swift.Int"
                         f"{clause} {{ 0 }}")
            L.append("")
    return "\n".join(L)


def where_arguments(args):
    """A define's arguments as (type, attributes, name): sret, swiftself and the rest as written."""
    out = []
    for arg in ir_arguments(args):
        words = arg.split()
        out.append((words[0], words[1:-1], words[-1]))
    return out


def place_arguments(args):
    """Where each of `args` goes -- the next of x0-x7 for an integer or pointer, of v0-v7 for
    floating point, the stack at natural alignment past those -- as a list, None for one in a
    register of its own; None in place of the list for a type this does not place."""
    gpr = fpr = stack = 0
    out = []
    for ty, attrs, _name in args:
        if any(a.startswith(IN_ITS_OWN_REGISTER) for a in attrs):
            out.append(None)
        elif ty in GPR_BYTES and gpr < 8:
            out.append(f"x{gpr}")
            gpr += 1
        elif ty in FPR_BYTES and fpr < 8:
            out.append(f"d{fpr}")
            fpr += 1
        elif ty in GPR_BYTES or ty in FPR_BYTES:
            size = GPR_BYTES.get(ty) or FPR_BYTES[ty]
            stack = (stack + size - 1) // size * size
            out.append(f"sp+{stack}")
            stack += size
        else:
            return None
    return out


def concrete_self(member, free):
    """Where a type's member finds self, from its define's arguments and those of a free function
    of the same parameters: "x20", the address in swiftself; "x1", the value alone in a register;
    or (None, why)."""
    if any(a.startswith("swiftself") for _t, attrs, _n in member for a in attrs):
        return "x20", None

    # The formal parameters and then self, which swiftc leaves numbered; the generic arguments it
    # names come after them, and sret, swifterror and the like take a register of their own.
    def plain(args):
        return [a for a in args if not NAMED_ARG.match(a[2])
                and not any(x.startswith(IN_ITS_OWN_REGISTER) for x in a[1])]

    formal, mine = plain(free), plain(member)
    own = mine[len(formal):]
    if len(own) != 1:
        return None, f"self arrives as {len(own)} values, which the device does not copy from"
    places = place_arguments(mine)
    if places is None:
        return None, "an argument before self is of a type this does not place"
    if not places[-1].startswith("x"):
        return None, f"self arrives in {places[-1]}, not in a general register"
    return places[-1], None


def member_locations(out_dir, members, sdk, swiftc_args):
    """({descriptor: where}, {descriptor: why not}) for each of `members` -- {descriptor:
    self_member()} -- one of whose declarations compiles and is the symbol's: where a member of a
    protocol's extension finds Self's metadata, "x2" or "sp+16", and where a member of a type finds
    self, "x20" or "x1"."""
    sdk_text = interfaces(sdk)
    order = sorted(members)
    want = {s: dict(members[s], decls=list(members[s]["decls"] or ())) for s in order}
    left = {s: "no declaration with its labels in the SDK's interfaces"
            for s in order if not want[s]["decls"]}
    rejected = {}
    path = os.path.join(out_dir, "self_locations.swift")
    args = list(swiftc_args) if "-module-name" in swiftc_args else \
        [*swiftc_args, "-module-name", WHERE_MODULE]
    # A declaration that does not compile here is dropped and the rest are checked again.
    for _ in range(MAX_PASSES):
        with open(path, "w") as f:
            f.write(where_source(want, sdk_text))
        p = swiftcache.run(["xcrun", "-sdk", "iphoneos", "swiftc", "-typecheck", *args, path])
        if p.returncode == 0:
            break
        with open(path) as f:
            starts = [(n, line[3:].split()) for n, line in enumerate(f, 1)
                      if line.startswith("// _$s") or line.startswith("// $s")]
        bad = {}
        for m in ERROR_LINE.finditer(p.stderr):
            line, at = int(m.group(1)), None
            for start, where in starts:
                if start > line:
                    break
                at = where
            if at is None:
                raise SystemExit(f"the self locations' prelude does not compile:\n"
                                 f"{p.stderr[-3000:]}")
            bad.setdefault((at[0], int(at[1])), m.group(2))
        if not bad:
            raise SystemExit(f"swiftc rejected the self locations without naming a line:\n"
                             f"{p.stderr[-3000:]}")
        for (sym, k), why in bad.items():
            want[sym]["decls"][k] = None
            rejected.setdefault(sym, f"swiftc rejected the declaration: {why}")
    else:
        raise SystemExit(f"the self locations still do not compile after {MAX_PASSES} passes")
    ll = os.path.join(out_dir, "self_locations.ll")
    p = swiftcache.run(["xcrun", "-sdk", "iphoneos", "swiftc", "-emit-ir", "-Onone", *args,
                        "-o", ll, path])
    if p.returncode != 0:
        raise SystemExit(f"the self locations compile and do not lower:\n{p.stderr[-3000:]}")
    with open(ll) as f:
        defines = {m.group("name"): m.group("args") for m in IR_DEFINE.finditer(f.read())}
    texts = opaquegen.demangle(sorted(defines))
    lowered, free_of = defaultdict(list), {}
    for name, text in texts.items():
        m = OUR_WHERE.search(text)
        if not m or int(m.group(1)) >= len(order):
            continue
        key = (order[int(m.group(1))], int(m.group(2)))
        if m.group(3):
            free_of[key] = name
        else:
            lowered[key[0]].append((key[1], name, text))
    out = {}
    for sym in order:
        if sym in left:
            continue
        spec = want[sym]
        member = opaquegen.MEMBER.match(opaquegen.EXTENSION_IN.sub("", spec["text"]))
        theirs = without_sendable(opaquegen.EXTENSION_IN.sub("", spec["text"])) + " ->"
        # The first declaration whose signature, less module and member name, is the SDK's own.
        where, why = None, rejected.get(sym, "swiftc lowered none of its declarations")
        for k, name, text in sorted(lowered[sym]):
            ours = without_sendable(re.sub(r"^\(extension in [A-Za-z0-9_]+\):", "",
                                           OUR_WHERE.sub(member.group("member"), text)))
            if not ours.startswith(theirs):
                why = f"no declaration with its labels is the symbol's: {ours}"
                continue
            if spec["kind"] == "self":
                where = self_location(defines[name])
                why = None if where else "its Self metadata is not among the arguments placed"
            elif (sym, k) not in free_of:
                why = "swiftc lowered no free function of its parameters"
            else:
                where, why = concrete_self(where_arguments(defines[name]),
                                           where_arguments(defines[free_of[sym, k]]))
            break
        if where:
            out[sym] = where
        else:
            left[sym] = why
        # A type's member whose `{ self }` compiled is one whose type conforms to what it returns,
        # wherever self arrives; one that did not is no row of the table at all.
        if spec["kind"] == "concrete" and (where or why.startswith("self arrives")):
            out.setdefault(sym, "-")
    return out, left


def self_table_rows(self_returning, where, concrete=None):
    """opaque-self.txt's rows: a descriptor, its member's generic parameter count and where the
    member's Self metadata arrives, `-` where no declaration of it compiled to say. A member of a
    type has a fourth column, `concrete`, and its third says where self itself arrives: `x20`, its
    address, or `x1`, its value alone in that register; it is a row only where `{ self }`
    compiled, which is the type conforming to what the member returns (member_locations)."""
    rows = [f"{sym}\t{spec['params']}\t{where.get(sym, '-')}\n"
            for sym, spec in self_returning.items()]
    rows += [f"{sym}\t{spec['params']}\t{where[sym]}\tconcrete\n"
             for sym, spec in (concrete or {}).items() if sym in where]
    return sorted(rows)


# The words of a demangled name that say what kind of record it is rather than which declaration.
RECORD_WORDS = {"protocol", "descriptor", "conformance", "nominal", "type", "metadata", "accessor",
                "for", "in", "opaque", "return", "of", "some", "associated", "method", "dispatch",
                "thunk", "async", "function", "pointer", "extension", "getter", "setter",
                "witness", "table", "property", "base", "requirements", "Swift", "SwiftUI",
                "SwiftUICore", "Foundation", "UIKit"}


def drop_unbindable(out_dir, plan, functions, swiftc_args, unbindable):
    """Removes each stand-in whose compiled code refers to a symbol in `unbindable` -- one some
    supported OS does not export -- and returns {symbol: the reference it was dropped for}.

    An interface declaration can name a type or protocol newer than every supported OS in a place
    the mangling of the descriptor it stands for does not show: a parameter, a default, a where
    clause. Compiled, that is an import of the newer record, which binds to null on the device and
    is read as soon as the stand-in's generic signature is. The reference is traced back by name --
    the declaration it belongs to is spelled in the stand-in's text -- and a reference no
    stand-in names is fatal, because then the rule that found it is wrong.
    """
    dropped = {}
    obj = os.path.join(out_dir, "standin_opaques.check.o")
    for _ in range(MAX_PASSES):
        srcs, _members = emit(out_dir, plan, functions)
        if not srcs:
            break
        p = swiftcache.run(["xcrun", "-sdk", "iphoneos", "swiftc", "-emit-object", "-O",
                            *swiftc_args, "-o", obj, srcs[0]])
        if p.returncode != 0:
            raise SystemExit(f"the opaque stand-ins stopped compiling:\n{p.stderr[-3000:]}")
        text = subprocess.run(["nm", "-u", obj], capture_output=True, text=True).stdout
        # An autolink marker is not a record: mkshim defines every one the objects ask for.
        bad = sorted({l.strip() for l in text.splitlines()
                      if l.strip() in unbindable and "_swift_FORCE_LOAD_$_" not in l})
        if not bad:
            break
        names = opaquegen.demangle(bad)
        found = False
        for sym in bad:
            # A qualified name less its module, `Text.Layout` rather than `Layout`, which a dozen
            # unrelated declarations also mention; a bare word only where nothing is qualified.
            spelled = {m.split(".", 1)[1] for m in
                       re.findall(r"\b[A-Za-z_][A-Za-z0-9_]*(?:\.[A-Za-z_][A-Za-z0-9_]*)+",
                                  names.get(sym, "")) if "." in m}
            if not spelled:
                spelled = {w for w in re.findall(r"[A-Za-z_][A-Za-z0-9_]*", names.get(sym, ""))
                           if w not in RECORD_WORDS and len(w) > 2}
            for standin, spec in list(plan.items()):
                said = " ".join(str(spec.get(k) or "") for k in ("verbatim", "returns",
                                                                 "protocol", "constraints"))
                if any(re.search(rf"\b{re.escape(w)}\b", said) for w in spelled):
                    dropped[standin] = names.get(sym, sym)
                    plan.pop(standin)
                    functions.discard(standin[: -len(SUFFIX)])
                    found = True
        if not found:
            raise SystemExit("the opaque stand-ins refer to records no supported OS has, and no "
                             "stand-in names them:\n  " + "\n  ".join(
                                 f"{s}  ({names.get(s, '?')})" for s in bad))
    else:
        raise SystemExit(f"the opaque stand-ins still refer to newer records after {MAX_PASSES} "
                         f"passes")
    return dropped

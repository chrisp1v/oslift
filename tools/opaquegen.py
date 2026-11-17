"""Which opaque type descriptors an OS has can stand in for one it has not: a donor of the same
generic signature, so the arguments an app's type name supplies are the ones the donor's signature
asks for and it resolves to a type that forms.

The device makes the choice, from its own OS's exports, and re-exports the app's name to the donor
(shim/ondevice/mklayer_donor.c, whose key is signature() here, step for step). This is the same
choice made against a baseline, which says how many an SDK's descriptors have a donor on every
supported OS.
"""
import re
import subprocess

SUFFIX = "QOMQ"

DECLARATION = re.compile(r"opaque return type of (?P<decl>.*?) (?:->|:) some>>")
# `(extension in SwiftUI):SwiftUI.View.onScrollVisibilityChange(threshold:_:)` -- the member's own
# name ends the context, and a generic clause after it belongs to the member.
MEMBER = re.compile(r"^(?P<owner>.*\.)(?P<member>[A-Za-z_][A-Za-z0-9_]*)"
                    r"(?:<(?P<generics>.*)>)?(?:\(.*\))?$")
EXTENSION_IN = re.compile(r"^\(extension in [A-Za-z0-9_]+\):")
# A protocol, then the module an extension of it was written in: `4ViewPAAE`, or `11ButtonStyleP`
# followed by a spelled-out module. The letter is what distinguishes a protocol from a type, and
# the demangled text does not carry it, so the mangling is where this is read.
PROTOCOL_EXTENSION = re.compile(r"P(?:AA|\d+[A-Za-z_][A-Za-z0-9_]*)E")
RETURN_MARKER = "Qr"
# What a context contributing no generic parameters of its own is keyed as. A member of a
# non-generic type and a member of another non-generic type ask the runtime for the same thing, so
# keying on the type would turn "nothing in scope" into as many groups as there are types.
ANY_CONCRETE = "<a non-generic context>"


def demangle(syms):
    syms = list(syms)
    if not syms:
        return {}
    p = subprocess.run(["xcrun", "swift-demangle", "--compact"],
                       input="\n".join(syms), capture_output=True, text=True)
    out = p.stdout.splitlines()
    return dict(zip(syms, out)) if len(out) == len(syms) else {}


def declaration(text):
    m = DECLARATION.search(text or "")
    return m.group("decl") if m else None


def is_protocol_extension(sym):
    return bool(PROTOCOL_EXTENSION.search(sym.split(RETURN_MARKER, 1)[0]))


def signature(text, sym=None):
    """The generic signature a donor has to match, as (context, parameters, constraints).

    Read off the demangled form, because neither the context's generic parameters nor the
    member's own are in the mangling.
    """
    m = DECLARATION.search(text or "")
    if not m:
        return None
    m = MEMBER.match(EXTENSION_IN.sub("", m.group("decl")))
    if not m:
        return None
    clause = (m.group("generics") or "").split(" where ")
    params = [p.strip() for p in clause[0].split(",") if p.strip()]
    constraints = [c.strip() for c in clause[1].split(",")] if len(clause) > 1 else []
    # A constraint names the parameter it is about, and the name is the declaration's own choice:
    # two signatures of the same shape differ only in spelling until the names are positions.
    for i, name in enumerate(params):
        constraints = [re.sub(rf"\b{re.escape(name)}\d*\b", f"p{i}", c) for c in constraints]
    owner = m.group("owner")
    if sym is not None and "<" not in owner and not is_protocol_extension(sym):
        owner = ANY_CONCRETE
    return owner, len(params), tuple(constraints)


def module_of(sym):
    m = re.match(r"^_?\$s(\d+)", sym)
    if not m:
        return None
    start = m.end()
    return sym[start:start + int(m.group(1))]


def plan_opaques(missing, available, loaded=()):
    """({missing descriptor: [donors, best first]}, {missing descriptor: signature}) -- matched
    and not.

    `available` is the baseline's {symbol: [images]}; `loaded` -- the libraries the app links --
    breaks ties, as it does on the device.
    """
    wanted = sorted(s for s in missing if s.endswith(SUFFIX))
    if not wanted:
        return {}, {}
    pool = sorted(s for s in available if s.endswith(SUFFIX) and s not in missing)
    loaded = set(loaded)
    names = demangle(wanted + pool)
    by_signature = {}
    for donor in pool:
        key = signature(names.get(donor), donor)
        if key:
            by_signature.setdefault(key, []).append(donor)
    plan, unmatched = {}, {}
    for sym in wanted:
        key = signature(names.get(sym), sym)
        donors = by_signature.get(key, [])
        if not donors:
            unmatched[sym] = key
            continue
        # The app's own module first, then any library it links, whose images the app loads
        # already. Shortest after that, which only reads better.
        def rank(d):
            home = available.get(d) or [""]
            return (module_of(d) != module_of(sym),
                    not any(h in loaded for h in home), len(d))
        plan[sym] = sorted(donors, key=rank)
    return plan, unmatched

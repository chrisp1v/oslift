"""Reading Swift manglings for the ABI differences oslift papers over.

The SE-0420 `isolation:` overloads against the entry point an older OS has (older_candidates),
the dispatch thunks and method siblings tools/thunkgen.py rotates registers for, and which stubs
are not inert when they return a zero word (zero_word_hazard). Pure string work on symbols: nothing
here reads a binary.
"""
import re

# The mangled spelling of an `isolated (any Actor)?` parameter, and its label.
ISOLATION_LABEL = "9isolation"
ISOLATION_TYPE = "ScA_pSgYi"

SUFFIX_DISPATCH_THUNK = "Tj"
SUFFIX_METHOD_DESCRIPTOR = "Tq"
SUFFIX_ASYNC_FUNCTION_POINTER = "Tu"

# A typed throws clause mangles the error type before `YK`; untyped throws is a bare `K`. A
# signature can contain several -- a throwing closure parameter carries its own -- and the last is
# the function's, since the closure's is inside the parameter list that precedes it.
TYPED_THROWS = re.compile(r"(7FailureQz|q_|x)YK")

# Constraints the newer declaration added alongside the isolation parameter.
ADDED_REQUIREMENTS = ("s8SendableRz",)


class Unrecognized(Exception):
    pass


def strip_prefix(sym):
    for p in ("_$s", "$s"):
        if sym.startswith(p):
            return p, sym[len(p):]
    raise Unrecognized(f"not a Swift mangling: {sym}")


def split_suffix(body):
    suffixes = []
    while True:
        for s in (SUFFIX_ASYNC_FUNCTION_POINTER, SUFFIX_DISPATCH_THUNK, SUFFIX_METHOD_DESCRIPTOR):
            if body.endswith(s):
                suffixes.insert(0, s)
                body = body[: -len(s)]
                break
        else:
            return body, suffixes


def older_candidates(sym):
    """Spellings this OS might have for the same entry point, best first, or [] if not an edit."""
    prefix, body = strip_prefix(sym)
    body, suffixes = split_suffix(body)
    if ISOLATION_LABEL not in body or ISOLATION_TYPE not in body:
        return []

    body = body.replace(ISOLATION_LABEL, "", 1)
    # The parameter list is `<types>t` for several parameters and `y` when empty, so removing the
    # only parameter has to collapse the list rather than leave a stray terminator.
    if ISOLATION_TYPE + "_t" in body:
        body = body.replace(ISOLATION_TYPE + "_t", "y", 1)
    else:
        body = body.replace(ISOLATION_TYPE, "", 1)

    matches = list(TYPED_THROWS.finditer(body))
    bodies = [body]
    if matches:
        last = matches[-1]
        bodies = [body[: last.start()] + "K" + body[last.end():]]

    out = []
    for b in bodies:
        out.append(b)
        for added in ADDED_REQUIREMENTS:
            if added in b:
                out.append(b.replace(added, "", 1))
    return [prefix + b + "".join(suffixes) for b in out]


def method_sibling(sym):
    """For a requirement's dispatch thunk, the protocol extension member with the same signature."""
    prefix, body = strip_prefix(sym)
    body, suffixes = split_suffix(body)
    if SUFFIX_DISPATCH_THUNK not in suffixes:
        return None
    # A standard-library substitution is `S` plus one letter, or `Sc` plus one for the concurrency
    # module; what follows a protocol's is the length-prefixed member name.
    m = re.match(r"^(Sc[a-zA-Z]|S[a-zA-Z])(?=\d)", body)
    if not m:
        raise Unrecognized(f"no protocol substitution at the start of {sym}")
    proto, rest = m.group(1), body[len(m.group(1)):]
    keep = [s for s in suffixes if s != SUFFIX_DISPATCH_THUNK]
    # `sE` is the extension marker, which is what turns the requirement into the member.
    return prefix + proto + "sE" + rest + "".join(keep)


def has_indirect_error(sym):
    _prefix, body = strip_prefix(sym)
    body, _suffixes = split_suffix(body)
    return TYPED_THROWS.search(body) is not None


# Longest suffix first, because `CMn` must not be read as `Mn`.
ZERO_WORD_MEANS = [
    ("CN",   "class metadata", "objects carry it as their isa; the first method call or release "
                               "on one dereferences null"),
    ("VN",   "struct metadata", "its value witness table is read from eight bytes before it, so "
                                "any copy or destroy of the type reads null-8"),
    ("ON",   "enum metadata", "as for a struct: the value witness table is read from before it"),
    ("CMn",  "class descriptor", "metadata instantiation reads its flags and field counts"),
    ("Mn",   "type descriptor", "a mangled-name lookup of the type reads its kind and name, and "
                                "a generic one calls the access function inside it"),
    # Not the launch-time scan: that walks each image's own __swift5_proto, whose records are
    # relative and never stubbed. One of these is an import, bound into __DATA_CONST,__got, and it
    # is read when a witness table for the conformance is instantiated -- which needs a value of
    # the conforming type, so what produces that value decides whether it is ever reached.
    ("Mc",   "conformance descriptor", "instantiating the witness table reads its kind and its "
                                       "relative pointers, which a zero word resolves to itself"),
    ("WP",   "witness table", "a protocol call indexes it and branches through the slot"),
    ("Mp",   "protocol descriptor", "a conformance to it is sized from its requirement count, so "
                                    "a zero makes the conformance malformed rather than absent"),
    ("Tu",   "async function pointer", "a caller reads the entry point and context size out of "
                                       "the record, so the call branches to the record itself"),
    ("MQ",   "opaque type descriptor", "resolving the `some` type it stands for reads it"),
    ("Wv",   "field offset", "a stored property is addressed at offset zero, which is the "
                             "object's own header"),
]


def zero_word_hazard(sym):
    for suffix, what, effect in ZERO_WORD_MEANS:
        if sym.endswith(suffix):
            return what, effect
    return None


SUFFIX_CONFORMANCE = "Mc"
SUFFIX_TYPE_DESCRIPTOR = "Mn"
NOMINAL_KINDS = "VCO"


def conforming_type(sym):
    """For a conformance descriptor, (mangled nominal prefixes, its type descriptor symbol).

    The prefixes run outermost first, so a nested type is listed under what encloses it: a value
    of `Outer.Inner` can only be had through an `Outer`.
    """
    prefix, body = strip_prefix(sym)
    if not body.endswith(SUFFIX_CONFORMANCE):
        raise Unrecognized(f"not a conformance descriptor: {sym}")
    # The module comes first: `s` for the standard library, a length-prefixed name otherwise.
    if body.startswith("s"):
        i = 1
    else:
        m = re.match(r"\d+", body)
        if not m:
            raise Unrecognized(f"no module at the start of {sym}")
        i = m.end() + int(m.group())
    # Then the type, as length-prefixed names each followed by a kind letter. Generic arguments,
    # the protocol and the generic signature all follow, and none of them begins with a digit, so
    # the first component that is not a nominal type ends the prefix.
    prefixes = []
    while True:
        m = re.match(r"\d+", body[i:])
        if not m:
            break
        j = i + m.end() + int(m.group())
        if j >= len(body) or body[j] not in NOMINAL_KINDS:
            break
        i = j + 1
        prefixes.append(body[:i])
    if not prefixes:
        raise Unrecognized(f"no nominal type in {sym}")
    return prefixes, prefix + prefixes[-1] + SUFFIX_TYPE_DESCRIPTOR

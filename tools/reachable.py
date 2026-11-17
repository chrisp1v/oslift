#!/usr/bin/env python3
"""Which value-returning stubs the app can actually reach on this OS.

A code stub logs its name and returns, which answers nothing where the signature answers with a
value: the caller reads a register the stub never set, or a return buffer it never filled, and holds
whatever was already there. That is how UIListContentConfiguration.header() ended with UIKit sending
-copy to four words of stack, faulting in objc_msgSend with none of the app on the stack and nothing
naming the symbol that was missing.

Most of them cannot happen. A call needs a receiver and arguments, so a member of a type this OS
does not have can never be called -- nothing here can produce one to call it on -- and neither can
one whose parameter is a type this OS cannot make a value of. What is left is the set worth a
forward, and it is small enough to write by hand.

The compiler is the authority on what this OS has: a type introduced later fails to typecheck
against the older target and says which version it needs. Nothing here guesses.
"""
import os
import re
import subprocess
import sys
import tempfile

EXTENSION = re.compile(r"\(extension in \w+\):")
PLACEHOLDER = re.compile(r"^(?:some|any|[A-Z]\d*)$")
# The leading bracket is array sugar: [Swift.String] is a type, and a gate anchored on a letter
# rejects it and reads as a type that cannot be named at all.
TYPE_OK = re.compile(r"^\[?[A-Za-z_][A-Za-z0-9_]*(?:[.<>\[\]?,]|[A-Za-z0-9_])*$")

# A generic parameter as the demangler writes one: a letter, or a letter and a depth. A component of
# a spelling that is one makes the whole spelling meaningless outside its own generic context.
GENERIC = re.compile(r"(?:^|[.<\[,])\s*[A-Z]\d*\s*(?:$|[.>\]?,])")

# Zero is a value of these, so a stub that leaves zero behind has answered.
ZERO_IS_A_VALUE = {"()", "Void", "Never", "Bool", "Int", "UInt", "Int8", "UInt8", "Int16", "UInt16",
                   "Int32", "UInt32", "Int64", "UInt64", "Float", "Double", "CGFloat"}

# Imported so that the probe file can name what the signatures name. A module missing from here
# reads as a type this OS does not have, so the list covers every framework the stubs mention.
MODULES = ["Foundation", "UIKit", "SwiftUI", "MetricKit", "AppIntents", "Charts", "WidgetKit",
           "CoreGraphics", "OSLog", "Combine", "CoreLocation", "Network", "PhotosUI", "StoreKit",
           "UniformTypeIdentifiers", "CoreData", "AVFoundation", "PencilKit", "ActivityKit",
           "CloudKit", "CoreSpotlight", "LinkPresentation", "QuickLook", "DeveloperToolsSupport",
           "Observation", "SwiftData", "CoreTransferable"]

VERDICT_FORWARD = "a forward can answer with a real value"
VERDICT_NO_VALUE = "iOS 17 has no value of the type it answers with"
# Not "no forward is possible": a forward that calls an older overload returns that overload's
# result and never has to name the type. It is fabricating a value that this rules out, which is
# what TaskLocal.withValue and the isolation: overloads around it are forwarded without.
VERDICT_GENERIC = ("no value of its return type can be made here -- it is a generic the caller\n        chooses, so only a forward to an older overload can answer it")
VERDICT_DELIBERATE = "left as a stub on purpose"
# The app was built against a newer SDK than the one being analysed with, so some of the types it
# names are not declared here at all. Reporting such a stub as one a forward could answer invites
# writing a forward for a type that cannot even be named; it is an unknown, and the way to resolve
# it is to analyse with the SDK the app was built against.
VERDICT_UNKNOWN_OWNER = "its owner is not declared in the SDK this was analysed with"

# Reachable by the test above -- the owner and the arguments all exist here -- and deliberately not
# forwarded anyway. The test is a type-level one: it cannot see an availability check inside the
# inlined SDK code that calls a symbol, nor that another forward has already made a value
# unobtainable. Each of these was read and decided, and the reason is kept here so that the build
# states it rather than asking again.
LEFT_AS_STUBS = {
    # Previews are a DeveloperToolsSupport facility that nothing in a shipping build reaches, and
    # the trait it answers with is a generic this cannot construct from outside.
    "$s21DeveloperToolsSupport12PreviewTraitV7SwiftUIAA0D0V10ViewTraitsORszlE8modifieryACyAHGqd__AD"
    "0D8ModifierRd__lFZ": "a preview-only facility, unreachable in a shipping build",
    # Unobtainable now that SubscriptionInfo.winBackOffers answers with an empty array: the option
    # can only be built out of an offer, and there are none. Every PurchaseOption that can be
    # constructed here changes what the purchase asks the App Store for, so none is a stand-in.
    "$s8StoreKit7ProductV14PurchaseOptionV12winBackOfferyAeC012SubscriptionH0VFZ":
        "needs a win-back offer, and winBackOffers now answers with none",
}


def split_top(text):
    """Comma-separated pieces at bracket depth zero."""
    out, depth, start = [], 0, 0
    for i, c in enumerate(text):
        if c in "<([":
            depth += 1
        elif c in ">)]":
            depth -= 1
        elif c == "," and depth == 0:
            out.append(text[start:i])
            start = i + 1
    out.append(text[start:])
    return [p.strip() for p in out if p.strip()]


def opens_at(text):
    """The index of the '(' matching a trailing ')', or None."""
    if not text.endswith(")"):
        return None
    depth = 0
    for i in range(len(text) - 1, -1, -1):
        if text[i] == ")":
            depth += 1
        elif text[i] == "(":
            depth -= 1
            if not depth:
                return i
    return None


def parse(signature):
    """(owner, member, [parameter types], return type), or None for one this cannot read."""
    t = EXTENSION.sub("", signature.strip())
    # The async entry point and its function pointer are two symbols over one signature; the
    # pointer's demangling says so in a prefix that is not part of the signature.
    t = re.sub(r"^async function pointer to\s+", "", t)
    t = re.sub(r"^static\s+", "", t)
    params = []
    if ".getter : " in t:
        head, ret = t.split(".getter : ", 1)
    elif "->" in t:
        head, ret = t.rsplit("->", 1)
        # The effect clauses sit between the parameter list and the arrow, so they come off before
        # the list is looked for -- otherwise the head does not end with its own ')' and the owner
        # is read out of the middle of a signature.
        head = re.sub(r"(?:\s+(?:async|throws|rethrows|mutating|consuming|borrowing))+$", "",
                      head.strip()).strip()
        at = opens_at(head)
        if at is not None:
            for p in split_top(head[at + 1:-1]):
                p = re.sub(r"^\w+\s*:\s*", "", p)
                p = re.sub(r"^(?:inout|__owned|__shared|consuming|borrowing)\s+", "", p)
                params.append(p.replace("...", "").replace("@escaping ", "").strip())
            head = head[:at]
    else:
        return None
    # A generic clause on the owner or the member says nothing about what a caller must supply.
    head = re.sub(r"<[^<>]*>", "", head).strip()
    if "." not in head:
        return None
    owner, member = head.rsplit(".", 1)
    owner = owner.strip()
    # A free function's owner is its module, which is not a type and asks for no receiver: anything
    # that can call it has everything it needs. Reported with no owner so it is not asked about.
    if owner in MODULES or owner == "Swift":
        owner = None
    return owner, member.strip(), params, ret.strip()


def nameable(t):
    """`t` as Swift source, or None where it cannot be written as a type here."""
    t = EXTENSION.sub("", t).replace("__C.", "").strip()
    t = re.sub(r"\s*\.Type$", "", t)
    t = re.sub(r"\s*,\s*", ",", t)
    # No spelling worth asking about holds a space: what does is a phrase the demangler wrote
    # rather than a type -- an effect clause, a pack expansion, "async function pointer to".
    if not t or " " in t or PLACEHOLDER.match(t) or not TYPE_OK.match(t) or GENERIC.search(t):
        return None
    if t.count("<") != t.count(">") or t.count("[") != t.count("]"):
        return None
    return t


# The module a qualified spelling begins with: CoreML.MLShapedArray needs `import CoreML`, and
# without it the compiler says it cannot find the type -- which read as the OS not having it. One
# missing import silently turned a reachable stub into a dismissed one, so the list is taken from
# the spellings themselves rather than kept by hand.
def modules_for(spellings, sdk, path):
    # The leading component of a qualified spelling is a module for CoreML.MLShapedArray and a type
    # for UIView.LayoutRegion, and nothing in the name says which. The SDK's own framework
    # directories do, and asking the compiler instead does not: it stops at the first import it
    # cannot resolve, so a single `import UISlider` left the whole probe file unanswered and every
    # type in it reading as present.
    roots = [os.path.join(sdk, "System", "Library", "Frameworks"),
             os.path.join(sdk, "System", "Library", "PrivateFrameworks")]
    candidates = {t.split(".")[0] for t in spellings if "." in t and t[0].isupper()}
    real = {m for m in candidates
            if any(os.path.isdir(os.path.join(r, m + ".framework")) for r in roots)}
    ordered = sorted(real | set(MODULES))

    # Checked anyway, and dropped until it compiles: a framework directory is not a guarantee that
    # the module can be imported for this target.
    for _attempt in range(4):
        with open(path, "w") as f:
            f.write("\n".join(f"import {m}" for m in ordered) + "\n")
        p = subprocess.run(["xcrun", "swiftc", "-typecheck", "-sdk", sdk, "-target", target_of(sdk),
                            path], capture_output=True, text=True)
        missing = set(re.findall(r"no such module '([\w.]+)'", p.stderr))
        if not missing:
            return ordered
        ordered = [m for m in ordered if m not in missing]
    return ordered


def target_of(_sdk):
    return "arm64-apple-ios17.0"


# A diagnostic that means the probe could not be asked, rather than an answer about the OS.
UNASKABLE = ("cannot find type", "no such module", "cannot find '", "is not a member type")


def absent_types(spellings, sdk, target, out_dir=None):
    """({spelling: why this OS does not have it}, {spelling: why it could not be asked}).

    The demangler prints an imported type under its ObjC name -- __C.NSUnitDuration -- where Swift
    spells it UnitDuration. That is a spelling this does not know and the compiler does, so the
    rename it suggests is applied rather than guessed at.
    """
    probes = sorted(spellings)
    if not probes:
        return {}, {}
    source = dict(zip(probes, probes))
    renamed = set()
    directory = out_dir or tempfile.mkdtemp(prefix="oslift-reachable")
    path = os.path.join(directory, "reachable_probe.swift")
    modules = modules_for(spellings, sdk, os.path.join(directory, "reachable_modules.swift"))
    header = len(modules) + 2
    for _pass in range(5):
        lines = [f"import {m}" for m in modules] + [""]
        lines += [f"typealias OsliftProbe{i} = {source[t]}" for i, t in enumerate(probes)]
        with open(path, "w") as f:
            f.write("\n".join(lines) + "\n")
        p = subprocess.run(["xcrun", "swiftc", "-typecheck", "-sdk", sdk, "-target", target, path],
                           capture_output=True, text=True)
        # A spelling that does not parse derails the declarations after it, and every type then
        # reads as present. There is no partial answer worth keeping from such a run.
        for stop in ("expected", "consecutive statements"):
            if f"error: {stop}" in p.stderr:
                raise ValueError(f"the probe file does not parse ({stop}): "
                                 + next(l for l in p.stderr.splitlines() if "error:" in l))
        bad, unaskable, again = {}, {}, False
        for m in re.finditer(r"reachable_probe\.swift:(\d+):\d+: error: (.+)", p.stderr):
            line = int(m.group(1)) - header
            if not (0 <= line < len(probes)):
                continue
            t, why = probes[line], m.group(2)
            fix = re.search(r"'([\w.]+)' has been renamed to '([\w.]+)'", why)
            if fix and (t, fix.group(1)) not in renamed:
                renamed.add((t, fix.group(1)))
                source[t] = re.sub(rf"\b{re.escape(fix.group(1))}\b", fix.group(2), source[t])
                again = True
                continue
            if any(k in why for k in UNASKABLE):
                unaskable.setdefault(t, why)
            else:
                bad.setdefault(t, why)
        if not again:
            return bad, unaskable
    return bad, unaskable


AVAILABLE = re.compile(r"#available\(([^)]*)\)")
IOS_VERSION = re.compile(r"\bios?\s*(\d+)(?:\.(\d+))?", re.IGNORECASE)
CALL = re.compile(r"\b(?:(\w+)\s*\.\s*)?(\w+)\s*\(")
DECLARES = re.compile(r"\b(?:func|init|subscript|typealias|associatedtype)\b")
KEYWORDS = frozenset(("if", "available", "return", "while", "for", "guard", "switch", "catch",
                      "try", "await", "repeat", "throw", "where", "case", "in", "is", "as"))


def _ios_of(clause):
    m = IOS_VERSION.search(clause)
    return (int(m.group(1)), int(m.group(2) or 0)) if m else None


def guarded_calls(sdk):
    """{member: the lowest iOS an SDK call site of it is guarded by}, or None where any is unguarded.

    A member the app imports is not a member the app calls. The SDK's inlinable wrappers choose
    between entry points with a real `if #available`, and where the newest branch is above the
    running OS it is the older branch that runs -- so the newer symbol is bound and never reached.
    SwiftUI's Section.init does exactly this: create() on iOS 26, an unsafeBitCast of the fields
    below it. That cannot be seen in a signature, only in the body that calls it.

    A member counts as guarded only when every call site of it is, since one unguarded call is
    enough to reach it.
    """
    out = {}
    root = os.path.join(sdk, "System", "Library", "Frameworks")
    for base, _dirs, files in os.walk(root):
        for fn in files:
            if not fn.endswith(".swiftinterface"):
                continue
            # (brace depth the guard opened at, the iOS it requires)
            guards = []
            depth = 0
            with open(os.path.join(base, fn), errors="replace") as f:
                for line in f:
                    # An else branch is the fallback, not the guarded path, so the guard ends there.
                    if guards and re.match(r"\s*}\s*else\b", line):
                        guards.pop()
                    opened = _ios_of(AVAILABLE.search(line).group(1)) if AVAILABLE.search(line) \
                        else None
                    inside = guards[-1][1] if guards else None
                    # A declaration is not a call site. Counting one made every member look as
                    # though it had an unguarded caller -- its own declaration -- and nothing came
                    # back guarded at all.
                    declares = DECLARES.search(line)
                    for owner, member in [] if declares else CALL.findall(line):
                        if member in KEYWORDS:
                            continue
                        # Keyed by the owner the call names as well as by the bare member, because
                        # a name like create() belongs to a dozen frameworks and one unguarded
                        # caller anywhere would otherwise clear every one of them.
                        for key in ((owner or "", member), ("", member)):
                            was = out.get(key, "unset")
                            if was == "unset":
                                out[key] = inside
                            elif was is not None and inside != was:
                                out[key] = None if inside is None else min(was, inside)
                    depth += line.count("{") - line.count("}")
                    if opened:
                        guards.append((depth, opened))
                    while guards and depth < guards[-1][0]:
                        guards.pop()
    return {k: v for k, v in out.items() if v}


def types_on_device(exports):
    """Every type the running OS names in a nominal type descriptor it exports.

    Better evidence than the SDK, and the only evidence for a type the SDK cannot be asked about:
    the app here was built against 27.1 and the newest SDK installed is 27.0, so some of the types
    it names are declared nowhere this can reach. A descriptor the device exports settles it.
    """
    descriptors = sorted(s.lstrip("_") for s in exports if s.endswith("Mn"))
    if not descriptors:
        return set()
    names = subprocess.run(["xcrun", "swift-demangle", "--compact"],
                           input="\n".join(descriptors), capture_output=True,
                           text=True).stdout.splitlines()
    out = set()
    for text in names:
        m = re.match(r"nominal type descriptor for (.+)$", text)
        if m:
            out.add(m.group(1).strip())
    return out


def classify(signatures, sdk, target, out_dir=None, device_types=None):
    """([reachable], {why: [signature]}) over {symbol: demangled signature}.

    Each reachable entry is (symbol, signature, return type, verdict): whether a forward could
    answer with a real value, and if not, what stands in the way.
    """
    stubs = []
    for sym, sig in signatures.items():
        parsed = parse(sig)
        if not parsed:
            continue
        owner, member, params, ret = parsed
        if not ret or ret.endswith("?") or ret.split(".")[-1] in ZERO_IS_A_VALUE:
            continue
        stubs.append((sym, sig, owner, member, params, ret))

    wanted = {n for _s, _t, owner, _m, params, ret in stubs
              for n in (nameable(t) for t in ([owner] if owner else []) + [ret, *params]) if n}
    missing, unaskable = absent_types(wanted, sdk, target, out_dir)
    guarded = guarded_calls(sdk)
    running = _ios_of(target) or (0, 0)

    def state(t):
        """(is it missing here, was it a spelling worth asking about)"""
        n = nameable(t)
        if not n or n in unaskable:
            return (False, False)
        return (n in missing, True)

    reachable, unreachable = [], {}
    for sym, sig, owner, member, params, ret in stubs:
        # Imported is not called. Where every call site the SDK has for a member sits inside an
        # `if #available` above the running OS, the older branch beside it is what runs.
        leaf = owner.split(".")[-1] if owner else ""
        needs = guarded.get((leaf, member)) or guarded.get(("", member))
        if needs and needs > running:
            unreachable.setdefault(
                f"the SDK only calls it inside #available(iOS {needs[0]}.{needs[1]})",
                []).append(sig)
            continue
        gone, asked = state(owner) if owner else (False, False)
        if asked and gone:
            unreachable.setdefault(f"its owner {owner} is not on this OS", []).append(sig)
            continue
        blocked = next((p for p in params if all(state(p))), None)
        if blocked:
            unreachable.setdefault(f"it takes {blocked}, which is not on this OS", []).append(sig)
            continue
        owner_spelling = nameable(owner) if owner else None
        if owner_spelling and owner_spelling in unaskable:
            # The SDK could not be asked, so the device is: a type it exports no descriptor for is
            # not there, whatever any SDK says, and a member of it can never be called.
            if device_types is None:
                reachable.append((sym, sig, ret, VERDICT_UNKNOWN_OWNER))
                continue
            bare = owner.replace("__C.", "").strip()
            # The whole qualified remainder has to match, not its last component: a device name
            # ending in ".Kind" belongs to dozens of unrelated types, and matching on that left
            # UIView.ReservedRegion.Kind looking present while ReservedRegion itself was absent.
            def on_device(name):
                return any(n == name or n.endswith("." + name) for n in device_types)

            # A nested type cannot be there if what encloses it is not.
            parts = bare.split(".")
            enclosing = [".".join(parts[:i]) for i in range(1, len(parts) + 1)]
            if not all(on_device(e) for e in enclosing):
                unreachable.setdefault(
                    f"its owner {owner} is not declared in this SDK and the device exports no "
                    f"descriptor for it", []).append(sig)
                continue
            reachable.append((sym, sig, ret, VERDICT_UNKNOWN_OWNER))
            continue
        if sym.lstrip("_") in LEFT_AS_STUBS:
            reachable.append((sym, sig, ret, VERDICT_DELIBERATE))
            continue
        ret_gone, ret_asked = state(ret)
        reachable.append((sym, sig, ret,
                          VERDICT_NO_VALUE if ret_gone else
                          VERDICT_GENERIC if not ret_asked else VERDICT_FORWARD))
    return reachable, unreachable, unaskable


def main():
    if len(sys.argv) < 3:
        sys.exit("usage: reachable.py <symbols> <demangled signatures> [target]")
    syms = [l.strip().strip('"') for l in open(sys.argv[1]) if l.strip()]
    sigs = [l.rstrip("\n") for l in open(sys.argv[2])]
    if len(syms) != len(sigs):
        sys.exit(f"{len(syms)} symbols against {len(sigs)} signatures")
    sdk = subprocess.run(["xcrun", "--show-sdk-path", "--sdk", "iphoneos"],
                         capture_output=True, text=True).stdout.strip()
    target = sys.argv[3] if len(sys.argv) > 3 else "arm64-apple-ios17.0"
    reachable, unreachable, unaskable = classify(dict(zip(syms, sigs)), sdk, target)

    print(f"{sum(len(v) for v in unreachable.values())} of these cannot be called at all:")
    for why, rows in sorted(unreachable.items(), key=lambda kv: -len(kv[1])):
        print(f"  {len(rows):3}  {why}")
    if unaskable:
        print(f"\n{len(unaskable)} spelling(s) could not be asked about at all -- a gap in this "
              f"tool, not an answer about the OS:")
        for t, why in sorted(unaskable.items()):
            print(f"  {t}: {why}")
    print(f"\n{len(reachable)} are reachable: the app can hold the receiver and make the arguments")
    for verdict in (VERDICT_FORWARD, VERDICT_NO_VALUE, VERDICT_GENERIC):
        rows = [r for r in reachable if r[3] == verdict]
        print(f"\n  {len(rows)}: {verdict}")
        for _sym, sig, ret, _v in sorted(rows, key=lambda r: r[1]):
            print(f"    {sig}\n      -> {ret}")


if __name__ == "__main__":
    main()

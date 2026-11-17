#!/usr/bin/env python3
"""foldcheck.py [plan.json] [--app DIR] [--brief] -- which symbols the shim supplies the app can
actually reach, and which it provably cannot.
"""
import argparse
import glob
import json
import os
import plistlib
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import abi  # noqa: E402
import opaquegen  # noqa: E402
import opaquestandin  # noqa: E402

EXPORTED = re.compile(r"@export\(implementation\)[^\n]*")
# `#available(iOS 26.4, macOS 26.4, *)` -- only the iOS version decides anything here.
IOS_VERSION = re.compile(r"\biOS\s+(\d+)(?:\.(\d+))?")
# A type is constructed by name; a member is called by one. The two are told apart by case, which
# is what keeps `init(` and `modifier(` out of the answer.
TYPE_CALL = re.compile(r"\b(_?[A-Z][A-Za-z0-9_]*)\s*[(<]")
MEMBER_CALL = re.compile(r"\b([a-z][A-Za-z0-9_]*)\s*\(")
DESCRIBES_TYPE = re.compile(r"^(?:nominal type descriptor|type metadata accessor) for "
                            r"[A-Za-z0-9_.]*?([A-Za-z0-9_]+)$")
# The plan demangles compactly: `View.popoverCore<A>(isPresented:...)`.
COMPACT_MEMBER = re.compile(r"\b([A-Za-z_]\w*)\.([A-Za-z_]\w*)\s*[<(]")
# The type an extension extends, written at column 0 in an interface.
EXTENDS = re.compile(r"^extension\s+([A-Za-z0-9_.:]+)", re.MULTILINE)
# A record the runtime dereferences rather than calls, so nothing reports a stub for one.
READ_RECORD = re.compile(r"(?:protocol (?:conformance descriptor|witness table)"
                         r"|associated conformance descriptor"
                         r"|opaque type descriptor)")

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_PLAN = os.path.normpath(os.path.join(HERE, "..", "build", "oslift", "plan.json"))
DEFAULT_APP = os.path.normpath(os.path.join(HERE, "..", "work", "app-extract", "Payload",
                                            "Goodnotes.app"))
RUN_LOG = os.path.join(os.environ.get("TMPDIR", "/tmp"), "oslift-run.log")
INTERFACES = "System/Library/Frameworks/*/Modules/*.swiftmodule/*-apple-ios.swiftinterface"


def version(text):
    m = IOS_VERSION.search(text)
    return (int(m.group(1)), int(m.group(2) or 0)) if m else None


def deployment_target(app):
    """The app's MinimumOSVersion, which is what decided every fold in its binary."""
    path = os.path.join(app, "Info.plist")
    if not os.path.exists(path):
        return None
    with open(path, "rb") as f:
        info = plistlib.load(f)
    return version("iOS " + str(info.get("MinimumOSVersion", "")))


def braces(text, i):
    """(start, end) of the block whose `{` is at or after `i`, or None."""
    i = text.find("{", i)
    if i < 0:
        return None
    depth, j = 0, i
    while j < len(text):
        if text[j] == "{":
            depth += 1
        elif text[j] == "}":
            depth -= 1
            if depth == 0:
                return i, j + 1
        j += 1
    return None


def body_at(text, start):
    """The braced body of the declaration at `start`, or None if it has none: a declaration
    without a body is followed by the next one, so the brace must be on its own line."""
    span = braces(text, start)
    if not span or span[0] > text.find("\n", start) + 1:
        return None
    return text[span[0]:span[1]]


def guarded(body):
    """[(version, text)] per `if #available` block, and the text outside every one of them --
    which is the fallback, or is unconditional when there was no check at all."""
    blocks, spans = [], []
    for m in re.finditer(r"#available\s*\(", body):
        close = body.find(")", m.start())
        want = version(body[m.start():close + 1])
        span = braces(body, close)
        if span is None or want is None:
            continue
        blocks.append((want, body[span[0]:span[1]]))
        spans.append(span)
    outside, cut = [], 0
    for at, end in sorted(spans):
        outside.append(body[cut:max(cut, at)])
        cut = max(cut, end)
    outside.append(body[cut:])
    return blocks, "".join(outside)


def found_in(text, owner, types, members):
    """{name: how} for everything the shim supplies that this piece of a body names."""
    out = {}
    for name in TYPE_CALL.findall(text):
        if name in types:
            out[name] = types[name]
    for name in MEMBER_CALL.findall(text):
        if (owner, name) in members:
            out[name] = members[(owner, name)]
    return out


def answered(plan):
    """({type: how}, {(owner, member): how}) -- what the shim supplies, as source writes it. A
    member is keyed by its declaring type, or every `init` in the plan matches every `init(`."""
    types, members = {}, {}
    for entry in plan["entries"]:
        text = (entry.get("demangled") or "").strip()
        m = DESCRIBES_TYPE.match(text)
        if m:
            types.setdefault(m.group(1), entry["how"])
            continue
        m = COMPACT_MEMBER.search(text)
        if m:
            members.setdefault((m.group(1), m.group(2)), entry["how"])
    return types, members


def fallback_members(plan):
    """The members whose stand-in in the pack is what the SDK's own code does on an older OS
    (tools/fallbacks.py): plan entries from the source "fallback"."""
    syms = [e["sym"] for e in plan["entries"] if e.get("src") == "fallback"]
    names = opaquegen.demangle([s[1:] if s.startswith("_") else s for s in syms])
    return {m.group(2) for text in names.values() for m in [COMPACT_MEMBER.search(text)] if m}


def reachable(blocks, target):
    """(blocks that can run, blocks that cannot, whether the fallback runs).

    Source order decides it: the first check the compiler folds to true is where the function
    ends, so everything after it -- the SDK's own fallback included -- is not in the binary.
    """
    live, dead, folded = [], [], False
    for want, text in blocks:
        if folded:
            dead.append((want, text))
        elif want <= target:
            live.append((want, text))
            folded = "return" in text
        else:
            dead.append((want, text))
    return live, dead, not folded


def scan_sdk(sdk, target, types, members):
    """({name: (member, version)} live, same dead, {name: member} unconditional, {name: how})."""
    live, dead, unconditional, how = {}, {}, {}, {}
    for path in sorted(glob.glob(os.path.join(sdk, INTERFACES))):
        with open(path, errors="replace") as f:
            text = f.read()
        extensions = [(m.start(), m.group(1).split(":")[-1].split(".")[-1])
                      for m in EXTENDS.finditer(text)]
        for m in EXPORTED.finditer(text):
            body = body_at(text, m.start())
            if not body:
                continue
            called = re.search(r"\bfunc\s+([A-Za-z_][A-Za-z0-9_]*)", m.group(0))
            called = called.group(1) if called else "?"
            # What this body's own `self` is, so a member only counts for the type extended here.
            owner = next((name for at, name in reversed(extensions) if at < m.start()), "?")
            blocks, fallback = guarded(body)
            runs, never, fallback_runs = reachable(blocks, target)
            for want, inner in runs:
                for name, answer in found_in(inner, owner, types, members).items():
                    live[name] = (called, want)
                    how[name] = answer
            for want, inner in never:
                for name, answer in found_in(inner, owner, types, members).items():
                    dead.setdefault(name, (called, want))
                    how.setdefault(name, answer)
            if fallback_runs:
                for name, answer in found_in(fallback, owner, types, members).items():
                    unconditional[name] = called
                    how[name] = answer
    return live, dead, unconditional, how


def older_entry_point(sym):
    try:
        return list(abi.older_candidates(sym))
    except abi.Unrecognized:
        return []


def remaining(plan, dead, log):
    stubs = [e for e in plan["entries"] if e["how"] == "stub"]
    reads = [e for e in stubs if READ_RECORD.match(e.get("demangled") or "")]
    forwardable = [e for e in stubs if older_entry_point(e["sym"])]
    unreachable = [e for e in stubs if any(n in (e.get("demangled") or "") for n in dead)]
    accounted = {id(e) for e in reads} | {id(e) for e in forwardable} | {id(e) for e in unreachable}
    rest = [e for e in stubs if id(e) not in accounted]

    print(f"\n{len(stubs)} stub(s) in all, by whether leaving one as a stub is the wrong answer:")
    print(f"  {len(reads):4d}  records the runtime reads rather than calls -- silent if reached, "
          f"and the type in each")
    print(f"        was introduced at or below this app's deployment target, so nothing in the "
          f"binary stops it")
    print(f"  {len(forwardable):4d}  have an older entry point on this OS to forward to, so each "
          f"is a forward to write")
    print(f"  {len(unreachable):4d}  named only on a branch this OS does not take")
    print(f"  {len(rest):4d}  no evidence either way; each says its own name if it is ever called")

    if not os.path.exists(log):
        print(f"\n  (no run log at {log}, so nothing is known about which were called)")
        return
    with open(log, "rb") as f:
        text = f.read().decode("utf-8", "replace")
    hits = sorted({e["sym"] for e in stubs if (e.get("demangled") or e["sym"]) in text})
    print(f"\n  {len(hits)} of them said so in {log}")
    for sym in hits:
        print(f"    {sym}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("plan", nargs="?", default=DEFAULT_PLAN)
    ap.add_argument("--app", default=DEFAULT_APP)
    ap.add_argument("--brief", action="store_true",
                    help="say nothing unless something reachable has no stand-in")
    a = ap.parse_args()

    target = deployment_target(a.app)
    if not target:
        sys.exit(f"cannot read MinimumOSVersion from {a.app}")
    with open(a.plan) as f:
        plan = json.load(f)
    types, members = answered(plan)
    if not a.brief:
        print(f"the app is built for iOS {target[0]}.{target[1]}; {len(plan['entries'])} symbol(s) "
              f"answered by the shim, {len(types)} type(s) and {len(members)} member(s) named\n")

    live, dead, unconditional, how = scan_sdk(opaquestandin.DEFAULT_SDK, target, types, members)
    answers = fallback_members(plan)

    if a.brief:
        # Only what a build has to answer for: something the app always reaches, with nothing
        # behind it but a stub.
        bare = sorted((set(live) | set(unconditional)) - answers)
        for name in bare:
            where = live.get(name, (unconditional.get(name), None))[0]
            print(f"   {name} (from .{where}) is on a path the app always takes and only a "
                  f"{how[name]} stands in for it")
        return 1 if bare else 0

    print(f"{len(live)} on a path the app always takes -- the check folded to true:")
    for name, (owner, want) in sorted(live.items()):
        print(f"  {name}  (from .{owner}, guarded on {want[0]}.{want[1]} <= "
              f"{target[0]}.{target[1]}, answered by {how[name]})"
              + ("  stand-in does what the dropped branch did" if name in answers
                 else "  NOTHING STANDS IN FOR IT"))
    print(f"\n{len(unconditional)} on a path with no check at all -- always reached:")
    for name, owner in sorted(unconditional.items()):
        print(f"  {name}  (from .{owner}, answered by {how[name]})"
              + ("  stand-in does what this OS does" if name in answers
                 else "  NOTHING STANDS IN FOR IT"))
    print(f"\n{len(dead)} unreachable here -- the branch is gone, or its check fails on this OS:")
    for name, (owner, want) in sorted(dead.items()):
        print(f"  {name}  (from .{owner}, guarded on {want[0]}.{want[1]})")

    # Demangled in full rather than compactly: the compact form drops the protocol, and the two
    # BuilderTuple conformances are one line each only when it says which protocol they are.
    deref = sorted(e["sym"] for e in plan["entries"]
                   if e["how"] == "stub" and READ_RECORD.match(e.get("demangled") or ""))
    spelled = opaquegen.demangle(deref)
    print(f"\n{len(deref)} stub(s) the runtime dereferences rather than calls, so nothing reports "
          f"them:")
    for sym in deref:
        print(f"  {spelled.get(sym, sym)}")

    remaining(plan, dead, RUN_LOG)


if __name__ == "__main__":
    sys.exit(main() or 0)

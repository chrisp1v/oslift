"""When the SDK says the declaration behind an exported symbol was introduced, and so whether an app
reaches the symbol on an older OS at all.

An app calls API introduced at or below its deployment target with no availability check -- the
compiler folds every `#available` the target already meets -- so on an older OS that call lands on
whatever the layer answers there. API introduced above the target is behind an `#available` that
the older OS answers false, and the app does not reach it there. A hazard is only a crash waiting
to happen in the first case, which is what tells the two apart.

The SDK says this per declaration, in the symbol graphs tools/sdkmap.py reads into the worklist
(`entries[].introduced`), and only for declarations it documents. A symbol with no entry of its own
is read as its declaration's: a getter as its property, an allocating initialiser as its
initialiser, a dispatch thunk or an async function pointer as its function. Failing that, its
nearest enclosing declaration bounds it from below -- and says nothing when that is older than the
OS, since the symbol being missing there means the member came later than its type. What is left
the symbol graphs do not document at all: exports that are not API (SwiftUICore's to SwiftUI,
`@usableFromInline` internals, conformance records), which an app reaches only through the SDK's
inlined code.

    tools/introduced.py <worklist.json> <symbol>...
"""
import json
import re
import sys

# An accessor's symbol, and the property or subscript declaration it belongs to.
ACCESSOR = re.compile(r"([vi])(?:g|s|M|r|x|w|W|l|a|au|y)(Z?)$")
# Suffixes that name something about a function rather than another declaration.
OF_FUNCTION = ("Tj", "Tq", "TJ", "Tu", "QOMQ")


def version(text):
    return tuple(int(p) for p in text.split("."))


class Introduced:
    def __init__(self, worklist):
        self.by_symbol = {}
        for e in worklist["entries"]:
            v = e.get("introduced")
            if not v:
                continue
            if e.get("mangled"):
                self.by_symbol["_" + e["mangled"]] = v
            for s in e.get("symbols", {}):
                self.by_symbol[s] = v

    def own(self, name):
        """The version the symbol's own declaration says, or None."""
        if name in self.by_symbol:
            return self.by_symbol[name]
        m = ACCESSOR.search(name)
        if m:
            decl = f"{name[:m.start()]}{m.group(1)}p{m.group(2)}"
            if decl in self.by_symbol:
                return self.by_symbol[decl]
        for suffix in OF_FUNCTION:
            if name.endswith(suffix) and name[:-len(suffix)] in self.by_symbol:
                return self.by_symbol[name[:-len(suffix)]]
        if name.endswith("fC") and name[:-2] + "fc" in self.by_symbol:
            return self.by_symbol[name[:-2] + "fc"]
        return None

    def of(self, name, os_version):
        """(version, how): how is "own", "context" (the nearest enclosing declaration, newer than
        os_version) or None, with version None, where neither says."""
        v = self.own(name)
        if v:
            return v, "own"
        for n in range(len(name) - 1, 4, -1):
            v = self.by_symbol.get(name[:n])
            if v:
                return (v, "context") if version(v) > os_version else (None, None)
        return None, None

    def bucket(self, name, os_version, floor):
        """Whether an app whose deployment target is `floor` reaches `name` on `os_version`:
        "reached", "guarded" or "undocumented"."""
        v, _ = self.of(name, os_version)
        if v is None:
            return "undocumented"
        return "reached" if version(v) <= floor else "guarded"


def main():
    if len(sys.argv) < 3:
        print(__doc__.strip().splitlines()[-1], file=sys.stderr)
        return 2
    with open(sys.argv[1]) as f:
        intro = Introduced(json.load(f))
    for name in sys.argv[2:]:
        v, how = intro.of(name, (17, 0))
        print(f"{v or '-':8} {how or '-':8} {name}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

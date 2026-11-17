#!/usr/bin/env python3
"""renamefamilies.py -- identifier renames an SDK made over an older OS, proposed for review. Mac,
once per SDK.

  renamefamilies.py [--worklist build/sdk/<sdk version>/worklist.json]
                    [--baseline 17.0=baseline/ios-17.0-full.json.gz ...]
                    [--reviewed shim/ondevice/rename-families.txt] [--out <report>]

An OS can carry an API before the SDK publishes it, privately and under another name. iOS 17.0's
SwiftUI (and 16.5's) has the iOS 18 Tab API: demangle what an app built against a newer SDK imports,
rename TabContent to SelectableTabs, TabContentBuilder to SelectableTabsBuilder, TabValue to
TabIdentifier and two underscored types likewise, and the text is exactly what 17.0 exports --
TabView.init(selection:content:), the conformance descriptors of ForEach, Group and Optional, the
protocol's requirement descriptors and dispatch thunks. A family of renames like that is a name
pair per identifier, which the phone can apply to the app's gap and publish as re-exports
(shim/ondevice/osliftfamily.c).

Finding them is not something to automate, though. The same structural match that finds the Tab
family finds look-alikes that would run unrelated private code if they were aliased:
SubviewsCollection for _ArchivedViewStates, ContainerValues for ClarityUIPreviewContext,
TransactionStatus for ManagedOrderStatus, safeAreaBar for safeAreaInset. No rule tried on the
evidence separates those from the real one reliably, and an alias is silent when it is wrong. So
this proposes and a person decides: the report ranks each family with what it rests on, and only
the rows someone copies into shim/ondevice/rename-families.txt ever reach a device.

How a family is found, per baseline:

  1. Every Swift symbol the SDK exports and the baseline does not -- the worklist's entries'
     "symbols", absent from that baseline's export table -- and every Swift export of the baseline
     in the same modules are demangled.
  2. Each SDK symbol is compared with the exports whose demangled text has the same shape once
     every identifier is abstracted, in the same module. A candidate differs only in identifiers,
     and only where the SDK's identifier is nowhere in the baseline's module and the baseline's is
     nowhere in the SDK's: a rename, not two names that coexist. Generic parameters, module names
     and a type name for a member name never pair. A shape more than --bucket exports share says
     nothing and is skipped here.
  3. A pair is proposed where some SDK symbol has exactly one candidate carrying it, and pairs
     that occur together in such a symbol are one family.
  4. A family grows from its own renames: an SDK symbol naming one of its newer names is renamed
     and compared again, with no limit on the shape, and if one candidate is left its remaining
     differences join the family. That is how TabValue joins TabContent, through
     `_ConditionalContent<A: TabContent, B: TabContent, A.TabValue == B.TabValue>.init(storage:)`.
     Only the --grow leading families are grown: it is most of the run's time.
  5. A rename is one-to-one. Within a family the best-supported older name is taken for each newer
     one; across families, in the order of the ranking below, a name already taken stays with the
     family that took it, and the rest are listed beside it.
  6. Each family is then checked as the phone would apply it: every SDK symbol naming one of its
     newer identifiers is renamed and looked up, exactly, in the baseline's demangled exports.

Shape alone is weak: `X.hash(into:)` matches every Hashable type the SDK lacks a name for. So each
match is weighed by the names it shares beyond the renamed ones, each counted as the bits it
carries in its module -- log2 of how many of the module's exports there are over how many name it
-- so that sharing `_identifiedView` and `TabView` says far more than sharing `hash` and `Hasher`.
A match carrying --strong bits or more is a strong one, and families are ranked by their strong
matches on the baseline that has the most, then by their bits. That is an ordering for a reader,
not a verdict: look-alikes have strong matches too, and an older name that many newer names were
matched with -- which the report counts -- is the mark of a shape, not a rename.

The report gives each family's renames, the symbols that match on each baseline with their bits,
how many do not, what kinds of symbol they are, the members the renamed types have on each side,
and any other name a newer identifier was matched with. 15.0 is compared only over the worklist's
symbols, which are what is absent from 16.5 or 17.0; what iOS 16 added and 15.0 lacks is not in it.

With --reviewed, the families already in the reviewed file are checked against this SDK the same
way, so a new SDK shows which reviewed rows still hold before the file's header is moved to it.

Measured on iphoneos27.0 (24A430) against 17.0, 16.5 and 15.0: 131 s and 2.2 GB.
"""
import argparse
import collections
import gzip
import json
import math
import os
import re
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sdkmap  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
DEFAULT_BASELINES = ("17.0=baseline/ios-17.0-full.json.gz", "16.5=baseline/ios-16.5.json.gz",
                     "15.0=baseline/ios-15.0.json.gz")
REVIEWED = os.path.join(ROOT, "shim", "ondevice", "rename-families.txt")

# An identifier in demangled text; Unicode letters count, the demangler prints them. Two names have
# the same shape when they are the same once every identifier is replaced by one placeholder.
IDENT = re.compile(r"[^\W\d]\w*")
# A generic parameter as the demangler names it: A, B, A1, B1.
GENERIC = re.compile(r"^[A-Z]\d*$")
MODULE = re.compile(r"^_?\$s(\d+)")
MEMBER = re.compile(r"([^\W\d]\w*)\.([^\W\d]\w*)")
# What the symbol is, read off the front of its demangled text, for the report's tally.
ENTITY = re.compile(r"^(protocol conformance descriptor|nominal type descriptor|type metadata accessor|"
                    r"dispatch thunk|method descriptor|associated type descriptor|associated "
                    r"conformance descriptor|protocol descriptor|protocol requirements base "
                    r"descriptor|property descriptor|opaque type descriptor|protocol witness table|"
                    r"async function pointer|enum case|base conformance descriptor|"
                    r"type metadata|reflection metadata)")
# Rounds of growing a family from its own renames, at most; each round can only add pairs.
GROWTH_ROUNDS = 6
# Matched SDK symbols listed per family and baseline, and unmatched ones, in the report.
SHOW_MATCHED = 14
SHOW_UNMATCHED = 6


def module_of(sym):
    m = MODULE.match(sym)
    return sym[m.end():m.end() + int(m.group(1))] if m else None


def library_module(lib):
    """The module a library is named for: SwiftUI for SwiftUI.framework/SwiftUI, Darwin for
    libswiftDarwin.dylib. Not read off the symbols: an associated type descriptor mangles the
    associated type's name first, and taking that for a module made TabIdentifier one."""
    base = os.path.basename(lib).split(".")[0]
    return base[len("libswift"):] if base.startswith("libswift") and len(base) > 8 else base


def type_like(ident):
    return ident.lstrip("_")[:1].isupper()


def name_words(ident):
    """An identifier's words, lowercased and without a plural s: TabContent and SelectableTabs
    share `tab`."""
    out = re.findall(r"[A-Z]+(?![a-z])|[A-Z]?[a-z0-9]+", ident)
    return {w.lower()[:-1] if len(w) > 3 and w.lower().endswith("s") else w.lower() for w in out}


def rename(text, renames):
    return IDENT.sub(lambda m: renames.get(m.group(0), m.group(0)), text)


def entity(text):
    m = ENTITY.match(text)
    return m.group(1) if m else "function or accessor"


def load_worklist(path):
    """(header, {Swift symbol the SDK exports and some baseline lacks})."""
    with open(path) as f:
        w = json.load(f)
    syms = set()
    for e in w["entries"]:
        syms.update(s for s in (e.get("symbols") or {}) if s.startswith("_$s"))
    header = {k: v for k, v in w.items() if k != "entries"}
    return header, syms


def vocabulary(texts_by_symbol):
    """{module: every identifier in the demangled text of that module's symbols}."""
    vocab = collections.defaultdict(set)
    for s, t in texts_by_symbol.items():
        vocab[module_of(s)].update(IDENT.findall(t))
    return vocab


def members(texts, names):
    """{name: {identifier that follows `name.` anywhere in texts}} for the names asked about."""
    out = collections.defaultdict(set)
    for t in texts:
        for a, b in MEMBER.findall(t):
            if a in names:
                out[a].add(b)
    return out


class Baseline:
    """One OS's Swift exports in the SDK's modules, kept as what the comparisons need: by demangled
    text, by shape, each module's vocabulary, and each identifier's bits."""

    def __init__(self, version, path, missing, modules, module_names):
        with gzip.open(path, "rt") as f:
            base = json.load(f)
        self.version, self.meta = version, base.get("meta", {})
        exports, libs = set(), {}
        for lib, img in base["images"].items():
            libs[lib] = [s for s in img.get("exports") or () if s.startswith("_$s")]
            exports.update(libs[lib])
        del base
        self.absent = {s for s in missing if s not in exports}
        self.names = module_names | {library_module(lib) for lib in libs}
        # Every Swift export of a library that exports any of the SDK's modules, not only those
        # whose leading identifier is one: an associated type descriptor mangles the associated
        # type's name first, and 17.0's `_$s13TabIdentifier7SwiftUI14SelectableTabsPTl` was missed.
        text = sdkmap.demangle(s for syms in libs.values()
                               if any(module_of(x) in modules for x in syms) for s in syms)
        self.count = len(text)
        self.vocab = vocabulary(text)
        self.by_text = collections.defaultdict(list)
        self.shapes = collections.defaultdict(list)
        self.module = {}
        df, n = collections.defaultdict(collections.Counter), collections.Counter()
        for o, t in text.items():
            mod = module_of(o)
            self.by_text[t].append(o)
            self.module[t] = mod
            self.shapes[(mod, IDENT.sub("#", t))].append(t)
            n[mod] += 1
            df[mod].update(set(IDENT.findall(t)))
        # log2 of the module's export count over how many name the identifier; a module name
        # carries nothing.
        self.info = {mod: {i: (0.0 if i in self.names else math.log2(n[mod] / k))
                           for i, k in c.items()} for mod, c in df.items()}

    def eligible(self, a, c, mod, sdk_vocab):
        """Whether a newer name `a` and an older `c` can be a rename here."""
        return (not GENERIC.match(a) and not GENERIC.match(c) and type_like(a) == type_like(c) and
                a not in self.names and c not in self.names and
                a not in self.vocab[mod] and c not in sdk_vocab[mod])

    def candidates(self, text, mod, sdk_vocab, cap=None):
        """[{(newer, older)}] for each export of the same shape that differs from `text` by renames
        alone; None for a shape more than `cap` exports share."""
        bucket = self.shapes.get((mod, IDENT.sub("#", text)), ())
        if cap is not None and len(bucket) > cap:
            return None
        ids = IDENT.findall(text)
        found = []
        for o in bucket:
            diff = {(a, c) for a, c in zip(ids, IDENT.findall(o)) if a != c}
            if diff and all(self.eligible(a, c, mod, sdk_vocab) for a, c in diff):
                found.append(frozenset(diff))
        return found

    def bits(self, text, older):
        """What one match rests on: the bits of every name the export shares with the SDK symbol,
        the renamed ones and the generic parameters aside."""
        weights = self.info.get(self.module.get(text), {})
        return sum(weights.get(i, 0.0) for i in set(IDENT.findall(text))
                   if i not in older and not GENERIC.match(i))


# ---------------------------------------------------------------------------------------------
# Finding families

class Support:
    """For each (newer, older) pair, the (baseline, SDK symbol)s that had it as their one
    candidate, and the pairs it occurred with there."""

    def __init__(self):
        self.symbols = collections.defaultdict(set)
        self.links = collections.defaultdict(set)

    def add(self, version, sym, diff):
        for p in diff:
            self.symbols[p].add((version, sym))
            self.links[p].update(diff - {p})


def discover(b, sdk_text, sdk_vocab, support, bucket_cap):
    before, skipped = len(support.symbols), 0
    for s in b.absent:
        t = sdk_text.get(s)
        if not t:
            continue
        found = b.candidates(t, module_of(s), sdk_vocab, bucket_cap)
        if found is None:
            skipped += 1
        elif len(found) == 1:
            support.add(b.version, s, found[0])
    print(f"  {b.version}: {b.meta.get('os')} {b.meta.get('build')}, {b.count} Swift exports in the "
          f"SDK's modules; {len(b.absent)} SDK symbols absent, {skipped} skipped for a shape more "
          f"than {bucket_cap} exports share; {len(support.symbols) - before} new pair(s)")


def groups_of(pairs, links):
    """Connected groups of pairs, linked where they occurred together."""
    parent = {p: p for p in pairs}

    def root(p):
        while parent[p] != p:
            parent[p] = parent[parent[p]]
            p = parent[p]
        return p

    for p in sorted(pairs):
        for q in links.get(p, ()):
            if q in parent:
                parent[root(p)] = root(q)
    groups = collections.defaultdict(set)
    for p in pairs:
        groups[root(p)].add(p)
    return [g for _r, g in sorted(groups.items())]


def best_renames(group, support, taken_new=(), taken_old=()):
    """{newer: older} for one group: each newer name's best-supported older one, each older name
    kept by the newer name that supports it best, and none already taken elsewhere."""
    options = collections.defaultdict(list)
    for n, o in group:
        if n not in taken_new and o not in taken_old:
            options[n].append((-len(support.symbols[(n, o)]), o))
    best = {n: min(opts) for n, opts in options.items()}
    renames, holder = {}, set()
    for n, (_k, o) in sorted(best.items(), key=lambda kv: (kv[1][0], kv[0])):
        if o not in holder:
            holder.add(o)
            renames[n] = o
    return dict(sorted(renames.items()))


def grow(group, baselines, sdk_text, sdk_vocab, by_name, support, cap):
    """One family grown from its own renames until nothing joins it.

    Only the renamed symbol's remaining differences can join, and only where its one candidate
    keeps every rename the family already has: a renamed name that differs again means the rename
    does not hold on that baseline -- 15.0 has no SelectableTabs, and without this rule its
    NavigationContent joined the Tab family as a rename of SelectableTabs."""
    for _round in range(GROWTH_ROUNDS):
        added = 0
        renames = best_renames(group, support)
        older = set(renames.values())
        for b in baselines:
            for s in sorted(set().union(*(by_name.get(n, ()) for n in renames)) & b.absent):
                t = rename(sdk_text[s], renames)
                if t in b.by_text:
                    continue
                found = b.candidates(t, module_of(s), sdk_vocab, cap)
                if not found or len(found) != 1 or any(a in older or c in older
                                                       for a, c in found[0]):
                    continue
                # The pairs this symbol needed beside the family's own link them to it.
                support.add(b.version, s, found[0] | {(n, o) for n, o in renames.items()
                                                      if n in IDENT.findall(sdk_text[s])})
                added += len(found[0] - group)
                group |= found[0]
        if not added:
            break
    return group


# ---------------------------------------------------------------------------------------------
# Evidence

def check(renames, b, sdk_text, by_name, strong):
    """What one family's renames do on one baseline, applied as the phone applies them."""
    pool = set().union(*(by_name.get(n, ()) for n in renames)) & b.absent
    older = set(renames.values())
    matched, unmatched, ambiguous = [], [], []
    for s in sorted(pool, key=lambda x: sdk_text[x]):
        renamed = rename(sdk_text[s], renames)
        hits = b.by_text.get(renamed, ())
        if len(hits) == 1:
            matched.append((s, hits[0], b.bits(renamed, older)))
        elif hits:
            ambiguous.append((s, hits))
        else:
            unmatched.append(s)
    return {"pool": len(pool), "matched": matched, "unmatched": unmatched, "ambiguous": ambiguous,
            "strong": sum(1 for _s, _o, k in matched if k >= strong),
            "bits": sum(k for _s, _o, k in matched)}


def rank(fam):
    rs = fam["by_os"].values()
    return (-max(r["strong"] for r in rs), -max(r["bits"] for r in rs),
            sorted(fam["renames"].items()))


def read_reviewed(path):
    """(header comment lines, [{newer: older}] for each family) of the reviewed file. A family is a
    run of rows; a blank line ends one."""
    fams, header, comment, rows = [], [], [], {}
    if not os.path.exists(path):
        return header, fams
    with open(path) as f:
        for line in f:
            line = line.rstrip("\n")
            if not line.strip():
                if rows:
                    fams.append(rows)
                    rows = {}
                elif not fams and comment:
                    header += comment
                comment = []
                continue
            if line.startswith("#"):
                comment.append(line)
                continue
            newer, _tab, older = line.partition("\t")
            if older.strip():
                rows[newer.strip()] = older.strip()
    if rows:
        fams.append(rows)
    return header, fams


def describe(w, fam, baselines, sdk_text, sdk_members, os_members, suitors, strong):
    renames = fam["renames"]
    for n, o in renames.items():
        shared = name_words(n) & name_words(o)
        w(f"     {n:32} -> {o:32} "
          f"{'names share: ' + ', '.join(sorted(shared)) if shared else 'names share no word'}\n")
        others = sorted(suitors[o] - {n})
        if others:
            w(f"        {o} was matched with {len(others)} other newer name(s) as well: "
              f"{', '.join(others[:6])}{' ...' if len(others) > 6 else ''}\n")
        for alt, k in fam["others"].get(n, ()):
            w(f"        {n} was matched with {alt} as well, by {k} symbol(s) with one candidate\n")
        if type_like(n):
            mine = sdk_members.get(n, set())
            for b in baselines:
                theirs = os_members[b.version].get(o, set())
                if not theirs:
                    continue
                common = sorted(mine & theirs)
                w(f"        members: {len(common)} shared of {len(mine)} in the SDK and "
                  f"{len(theirs)} on {b.version}"
                  f"{': ' + ', '.join(common[:8]) + (' ...' if len(common) > 8 else '') if common else ''}"
                  f"\n")
    for b in baselines:
        r = fam["by_os"][b.version]
        kinds = collections.Counter(entity(sdk_text[s]) for s, _o, _k in r["matched"])
        w(f"   on {b.version}: {len(r['matched'])} of {r['pool']} SDK symbols naming them match "
          f"exactly, {r['strong']} strong ({strong:.0f} bits or more), {r['bits']:.0f} bits in all")
        if r["ambiguous"]:
            w(f"; {len(r['ambiguous'])} match more than one export")
        w("\n")
        if kinds:
            w("      " + ", ".join(f"{k} {n}" for k, n in kinds.most_common()) + "\n")
    shown = set()
    for b in baselines:
        rows = [m for m in sorted(fam["by_os"][b.version]["matched"], key=lambda m: -m[2])
                if m[0] not in shown]
        if not rows:
            continue
        w(f"   matched on {b.version}{', not already shown' if shown else ''}, most bits first:\n")
        for s, o, k in rows[:SHOW_MATCHED]:
            shown.add(s)
            w(f"      {k:5.1f}  {sdk_text[s][:165]}\n")
            w(f"             = {o}\n")
        if len(rows) > SHOW_MATCHED:
            w(f"      ... {len(rows) - SHOW_MATCHED} more\n")
    first = next((b for b in baselines if fam["by_os"][b.version]["matched"]), baselines[0])
    left = fam["by_os"][first.version]["unmatched"]
    if left:
        w(f"   not matched on {first.version} ({len(left)}), for example:\n")
        for s in left[:SHOW_UNMATCHED]:
            w(f"      {sdk_text[s][:170]}\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--worklist", help="tools/sdkmap.py's worklist.json; the newest under "
                                       "build/sdk by default")
    ap.add_argument("--baseline", action="append",
                    help="<os version>=<baseline.json.gz>, repeatable; 17.0, 16.5 and 15.0 by "
                         "default")
    ap.add_argument("--reviewed", default=REVIEWED,
                    help="the reviewed families, checked against this SDK too")
    ap.add_argument("--out", help="defaults to rename-families-review.txt beside the worklist")
    ap.add_argument("--bucket", type=int, default=64,
                    help="skip, for discovery, an SDK symbol whose shape more exports than this "
                         "share")
    ap.add_argument("--grow", type=int, default=300,
                    help="grow this many of the leading families from their own renames")
    ap.add_argument("--grow-bucket", type=int, default=4096,
                    help="the --bucket of growing, where the renamed names narrow the comparison")
    ap.add_argument("--strong", type=float, default=24.0,
                    help="the bits a match must carry to count as a strong one")
    ap.add_argument("--detail", type=int, default=150,
                    help="families given in full; the rest are one line each")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    a = ap.parse_args()

    worklist = a.worklist
    if not worklist:
        sdk_dir = os.path.join(ROOT, "build", "sdk")
        found = [os.path.join(sdk_dir, d, "worklist.json") for d in
                 (os.listdir(sdk_dir) if os.path.isdir(sdk_dir) else ())
                 if os.path.exists(os.path.join(sdk_dir, d, "worklist.json"))]
        if not found:
            sys.exit("no worklist under build/sdk: run tools/sdkmap.py first, or pass --worklist")
        worklist = max(found, key=lambda p: sdkmap.version_key(os.path.basename(os.path.dirname(p))))
    out_path = a.out or os.path.join(os.path.dirname(worklist), "rename-families-review.txt")
    t0 = time.time()
    header, missing = load_worklist(worklist)
    sdk = header["sdk"]
    print(f"SDK {sdk['name']} ({sdk['build']}): {len(missing)} Swift symbols in the worklist")

    # The SDK's own vocabulary, so that a name it still has is never proposed as the older one:
    # every Swift symbol it exports, from the .tbd files sdkmap already read.
    libs = sdkmap.sdk_exports(sdk["path"], os.path.join(os.path.dirname(worklist), "tbd"), a.jobs)
    sdk_all = {s for syms in libs.values() for s in syms if s.startswith("_$s")}
    sdk_text = sdkmap.demangle(sdk_all | missing)
    sdk_vocab = vocabulary(sdk_text)
    modules = {module_of(s) for s in missing}
    module_names = set(header.get("modules", ())) | {library_module(lib) for lib in libs}
    # Which absent SDK symbols name an identifier: what a family's renames are applied to.
    by_name = collections.defaultdict(set)
    for s in missing:
        for i in set(IDENT.findall(sdk_text.get(s, ""))):
            by_name[i].add(s)
    print(f"  {len(sdk_all)} Swift symbols the SDK exports, demangled ({time.time() - t0:.0f} s)")

    specs = [s if os.path.isabs(s.split("=", 1)[1]) else
             f"{s.split('=', 1)[0]}={os.path.join(ROOT, s.split('=', 1)[1])}"
             for s in (a.baseline or DEFAULT_BASELINES)]
    baselines, support = [], Support()
    for spec in specs:
        v, path = spec.split("=", 1)
        b = Baseline(v, path, missing, modules, module_names)
        discover(b, sdk_text, sdk_vocab, support, a.bucket)
        baselines.append(b)
    print(f"  baselines read and compared ({time.time() - t0:.0f} s)")

    def evaluate(renames):
        return {b.version: check(renames, b, sdk_text, by_name, a.strong) for b in baselines}

    # Ranked once with each group's own best renames; the leading ones are grown, which is where
    # the time goes, and ranked again; then they are walked in that order so that a name one family
    # took is not given to another, and what that changes is evaluated again.
    fams = [{"group": g, "renames": best_renames(g, support)}
            for g in groups_of(set(support.symbols), support.links)]
    for f in fams:
        f["by_os"] = evaluate(f["renames"])
    fams.sort(key=rank)
    for f in fams[:a.grow]:
        before = len(f["group"])
        grow(f["group"], baselines, sdk_text, sdk_vocab, by_name, support, a.grow_bucket)
        if len(f["group"]) != before:
            f["renames"] = best_renames(f["group"], support)
            f["by_os"] = evaluate(f["renames"])
    fams.sort(key=rank)
    print(f"  {len(fams)} groups, the first {a.grow} grown ({time.time() - t0:.0f} s)")
    # Every newer name an older one was matched with anywhere: many is the mark of a shape.
    suitors = collections.defaultdict(set)
    for n, o in support.symbols:
        suitors[o].add(n)
    taken_new, taken_old, kept = set(), set(), []
    for f in fams:
        renames = best_renames(f["group"], support, taken_new, taken_old)
        if not renames:
            continue
        if renames != f["renames"]:
            f["renames"], f["by_os"] = renames, evaluate(renames)
        if not any(r["matched"] for r in f["by_os"].values()):
            continue
        taken_new |= set(renames)
        taken_old |= set(renames.values())
        f["others"] = {n: sorted(((o, len(support.symbols[(n, o)])) for n2, o in f["group"]
                                  if n2 == n and o != renames[n]), key=lambda x: -x[1])
                       for n in renames}
        kept.append(f)
    fams = sorted(kept, key=rank)
    print(f"  {len(fams)} families ({time.time() - t0:.0f} s)")

    reviewed_header, reviewed = read_reviewed(a.reviewed)
    newer = {n for f in fams for n in f["renames"]} | {n for r in reviewed for n in r}
    older = {o for f in fams for o in f["renames"].values()} | \
        {o for r in reviewed for o in r.values()}
    sdk_members = members(sdk_text.values(), newer)
    os_members = {b.version: members(b.by_text, older) for b in baselines}

    with open(out_path, "w") as out:
        w = out.write
        w(f"# Rename families proposed for {sdk['name']} ({sdk['build']}) by tools/renamefamilies.py,\n"
          f"# for review. Nothing here reaches a device: only rows copied, reviewed, into\n"
          f"# shim/ondevice/rename-families.txt do.\n#\n")
        for b in baselines:
            w(f"#   {b.version}: {b.meta.get('os')} {b.meta.get('build')}, {len(b.absent)} of the "
              f"worklist's {len(missing)} Swift symbols absent\n")
        w(f"#\n# {len(fams)} families, ranked by their strong matches on the baseline with the most,\n"
          f"# then by their bits. A match is the SDK symbol's demangled text, renamed, found exactly\n"
          f"# among the baseline's exports; its bits are those of the names it shares beyond the\n"
          f"# renamed ones; a strong one carries {a.strong:.0f} or more. The first {a.detail} are "
          f"given in full.\n\n")
        if reviewed:
            w(f"== the reviewed file, {os.path.relpath(a.reviewed, ROOT)}, against this SDK\n")
            for line in reviewed_header:
                if line.startswith("# Reviewed for"):
                    w(f"   {line[2:]}\n")
            for rows in reviewed:
                by_os = evaluate(rows)
                w(f"   {', '.join(f'{n} -> {o}' for n, o in rows.items())}\n")
                for b in baselines:
                    r = by_os[b.version]
                    w(f"      on {b.version}: {len(r['matched'])} of {r['pool']} match, "
                      f"{r['strong']} strong\n")
                for n, o in rows.items():
                    if not any(n in IDENT.findall(sdk_text[s])
                               for r in by_os.values() for s, _o, _k in r["matched"]):
                        w(f"      {n} -> {o}: no symbol on any baseline matches through it\n")
            w("\n")
        for i, f in enumerate(fams, 1):
            names = ", ".join(f"{n} -> {o}" for n, o in f["renames"].items())
            if i > a.detail:
                v, r = max(f["by_os"].items(), key=lambda kv: kv[1]["bits"])
                w(f"{i}. {names[:120]}  ({v}: {len(r['matched'])} matched, {r['strong']} "
                  f"strong)\n")
                continue
            w(f"== {i}. {names[:150]}\n")
            describe(w, f, baselines, sdk_text, sdk_members, os_members, suitors, a.strong)
            w("   rows, if accepted:\n")
            for n, o in f["renames"].items():
                w(f"      {n}\t{o}\n")
            w("\n")
    print(f"  -> {out_path} ({time.time() - t0:.0f} s)")
    for i, f in enumerate(fams[:15], 1):
        v, r = max(f["by_os"].items(), key=lambda kv: kv[1]["bits"])
        names = ", ".join(f"{n}->{o}" for n, o in f["renames"].items())
        print(f"   {i:3}. {names[:86]:86}  {v}: {len(r['matched'])} matched, {r['strong']} strong")


if __name__ == "__main__":
    main()

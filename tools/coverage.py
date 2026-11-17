#!/usr/bin/env python3
"""What became of an app's gap, and whether it got worse.

    tools/coverage.py show <coverage.json>
    tools/coverage.py diff <accepted.json> <new.json>
    tools/coverage.py reach <coverage.json> <deployment target> [<worklist.json>]

mklayer --report writes coverage.json beside each layer the device builds: one outcome per gap
symbol, and a hazard where the outcome is a promise that breaks on use. reports/ keeps the accepted
one per app and OS, so a change to the generator, the pack or the shim is judged against what the
same app on the same OS got before rather than against a count remembered from a log.

An outcome is either an answer -- something real stands behind the symbol -- or a fallback that
only keeps the image loading: a stub, a zero word, a symbol left undefined, a class left nil.

diff exits 1 when anything got worse: a symbol that had an answer now falls back, or a symbol has
a hazard it did not have. A symbol new to the gap is listed, not failed, since the gap is the app's
and the OS's to change.

reach splits the hazards by whether the app gets to them on the report's OS (tools/introduced.py):
an app calls API introduced up to its deployment target (the Info.plist's MinimumOSVersion) with no
availability check, and API introduced after it only behind one the older OS answers false.
"""
import json
import os
import re
import sys

from introduced import Introduced, version

WORKLIST = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "sdk", "27.0",
                        "worklist.json")

ANSWERS = {"pack", "os-moved", "alias", "shuffle", "rotate", "standin", "enum-tag", "protocol",
           "opaque-self",
           "opaque-concrete", "opaque-donor", "conformance", "equivalent", "memberwise",
           "drop-optional", "drop-parameter", "insert-parameter", "register-form"}


# A typed default is an answer too, whatever its word: default:zero, nil, float, string, the empty
# collections, standin, defaultValue, metadata (a value the pack builds from the type's metadata),
# own-name, and any mklayer adds.
def answered(outcome):
    return outcome in ANSWERS or outcome.startswith("default:")


def load(path):
    with open(path) as f:
        return json.load(f)


def show(report):
    summary = report["summary"]
    parts = [f"{k} {v}" for k, v in summary.items() if k not in ("symbols", "hazards")]
    print(f"{summary['symbols']} gap symbols: {', '.join(parts)}; {summary['hazards']} hazard(s)")


def listed(title, rows, limit=12):
    if not rows:
        return
    print(f"   {title}: {len(rows)}")
    for row in rows[:limit]:
        print(f"      {row}")
    if len(rows) > limit:
        print(f"      ... and {len(rows) - limit} more")


def diff(old, new):
    before, after = old["symbols"], new["symbols"]
    worse, better, hazards, fresh, gone = [], [], [], [], []
    for name, now in sorted(after.items()):
        was = before.get(name)
        if was is None:
            fresh.append(f"{now['outcome']:12} {name}")
            continue
        if answered(was["outcome"]) and not answered(now["outcome"]):
            worse.append(f"{was['outcome']} -> {now['outcome']}  {name}")
        elif not answered(was["outcome"]) and answered(now["outcome"]):
            better.append(f"{was['outcome']} -> {now['outcome']}  {name}")
        if now.get("hazard") and now.get("hazard") != was.get("hazard"):
            hazards.append(f"{now['hazard']:20} {name}")
    gone = sorted(set(before) - set(after))
    show(new)
    listed("WORSE, had an answer and now falls back", worse)
    listed("NEW HAZARD", hazards)
    listed("better", better)
    listed("new in the gap", fresh)
    listed("no longer in the gap", gone)
    if not (worse or hazards or better or fresh or gone):
        print("   unchanged from the accepted report")
    return 1 if worse or hazards else 0


def reach(path, floor, worklist):
    # reports/ names each report <app>-<os>.coverage.json, and the device writes it beside a layer
    # built for the OS it runs.
    m = re.search(r"-(\d+(?:\.\d+)+)\.coverage\.json$", path)
    if not m:
        sys.exit(f"{path}: no OS in the name, as in <app>-17.0.coverage.json")
    report, os_version = load(path), version(m.group(1))
    intro = Introduced(load(worklist))
    rows = {"reached": [], "guarded": [], "undocumented": []}
    for name, r in sorted(report["symbols"].items()):
        if r.get("hazard"):
            v, _ = intro.of(name, os_version)
            rows[intro.bucket(name, os_version, version(floor))].append(
                f"{r['hazard']:20} {v or '-':6} {name}")
    show(report)
    print(f"   by whether an app with a deployment target of {floor} gets to them: "
          + ", ".join(f"{k} {len(v)}" for k, v in rows.items()))
    listed("reached: API introduced up to the deployment target, called with no check",
           rows["reached"], limit=200)
    listed("undocumented: the SDK gives no availability, reached only through inlined SDK code "
           "if at all", rows["undocumented"], limit=200)
    return 0


def main():
    if len(sys.argv) in (4, 5) and sys.argv[1] == "reach":
        return reach(sys.argv[2], sys.argv[3],
                     sys.argv[4] if len(sys.argv) == 5 else WORKLIST)
    if len(sys.argv) == 3 and sys.argv[1] == "show":
        show(load(sys.argv[2]))
        return 0
    if len(sys.argv) == 4 and sys.argv[1] == "diff":
        return diff(load(sys.argv[2]), load(sys.argv[3]))
    print("usage: coverage.py show <coverage.json> | diff <accepted.json> <new.json> | "
          "reach <coverage.json> <deployment target> [<worklist.json>]", file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main())

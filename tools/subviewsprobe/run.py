#!/usr/bin/env python3
"""Checks iOS 18's subviews API and container values on the phone, as the pack this tree builds answers it: a probe built
against the installed SDK at a 17.0 deployment target, through a layer this tree's mklayer writes,
run by tools/uiprobe.py.

    tools/subviewsprobe/run.py [--pack PACK] [--out DIR] [--keep] [check ...]

The layer's outcome for every subviews symbol in the probe's gap is printed first: each is the
pack's once the pack exports it.
"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import uiprobe  # noqa: E402

PROBE = uiprobe.Probe(
    name="subviewsprobe",
    checks=["collection", "typename", "row-body", "row", "foreach-subviews", "slice", "unsplit",
            "container-values", "container-select"],
    symbols=r"Subview|GroupElementsOfContent|8subviews|ContainerValue",
    notes=r"ForEach\(subviews:\)")

if __name__ == "__main__":
    sys.exit(uiprobe.main(PROBE))

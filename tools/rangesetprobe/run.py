#!/usr/bin/env python3
"""Checks RangeSet, RangeSet.Ranges and DiscontiguousSlice on the phone, as the pack this tree
builds answers them (shim/forwards/range_set.swift): a probe built against the installed SDK at a
17.0 deployment target, -O so the SDK's inlinable members are inlined as an app's are, through a
layer this tree's mklayer writes, run by tools/uiprobe.py.

    tools/rangesetprobe/run.py [--pack PACK] [--out DIR] [--keep] [check ...]

What iOS 18's standard library prints, measured with the same file built for macOS 27 and run on
the Mac (swiftc -target arm64-apple-macos15.0 -O -parse-as-library
-Xfrontend -disable-availability-checking):

    build         empty [] true | one [3..<7] false | none [] true | many [0..<3 5..<9 11..<15] |
                  within [1..<4 7..<10] | contains nyynyynnyyn
    edit          [10..<20] [0..<5 10..<20] [0..<7 10..<20] ... [4..<6 12..<39 41..<42] |
                  within [true, false, true, true] [2..<5] [2..<3 4..<5]
    ranges        count 3 indices 0..<3 ... | description
                  [Range(0..<3), Range(5..<9), Range(11..<15)] ...
    algebra       union [0..<6 8..<14] ... | ynyynyynyy
    runtime       hash true true set 3 slices true | casts yyyyynyy | size 8 8 | accessors y y
    slice         small [0..<3 11..<14] even 10 sevens [0..<1 2..<4 5..<6] | [0, 1, 2, 11, 12, 13]
                  count 6 ... start <base: 0, rangeOffset: 0> end <base: 20, rangeOffset: 2> ...
    mutate        [100, 3, 7, 24] base [0, 1, 100, 3, 4, 5, 6, 7, 24, 9] | string owowo 5 4 7 17
    remove        removing [0, 1, 4, 5, 6, 8, 9] 7 | ... | moved [0, 3, 4, 1, 2, 6, 7, 5, 8, 9]
                  3..<7 ...
    entry-points  set [0..<3 4..<6] inverted [3..<4 6..<8] | insert [true, false, true, true, true,
                  false] ... | removed adef [1, 2, 3, 4, 7, 8, 9, 10, 11]

REFERENCE below holds each line in full; a check passes when the phone prints it. "beyond" has no
reference: macOS 27 traps there (rangesetprobe.swift says where), and its answers are checked
against ones the probe works out another way.
"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import uiprobe  # noqa: E402

REFERENCE = {
    "build": "empty [] true | one [3..<7] false | none [] true | many [0..<3 5..<9 11..<15] | "
             "within [1..<4 7..<10] | contains nyynyynnyyn",
    "edit": "[10..<20] [0..<5 10..<20] [0..<7 10..<20] [0..<7 10..<20 30..<40] [0..<7 10..<40] "
            "[0..<7 10..<40] [0..<7 10..<40 41..<42] [0..<2 4..<7 10..<40 41..<42] "
            "[0..<2 4..<6 12..<40 41..<42] [0..<2 4..<6 12..<39 41..<42] "
            "[0..<2 4..<6 12..<39 41..<42] [0..<2 4..<6 12..<39 41..<42] [4..<6 12..<39 41..<42] | "
            "within [true, false, true, true] [2..<5] [2..<3 4..<5]",
    "ranges": "count 3 indices 0..<3 first 0..<3 last 11..<15 [1] 5..<9 iterated "
              "[\"0..<3\", \"5..<9\", \"11..<15\"] reversed [Range(11..<15), Range(5..<9), "
              "Range(0..<3)] dropFirst [Range(5..<9), Range(11..<15)] lengths [3, 4, 4] equal true "
              "false | description [Range(0..<3), Range(5..<9), Range(11..<15)] | set "
              "[Range(0..<3), Range(5..<9), Range(11..<15)] | empty [] true",
    "algebra": "union [0..<6 8..<14] [0..<6 8..<14] | intersection [1..<3 4..<5 9..<12] "
               "[1..<3 4..<5 9..<12] [1..<3 4..<5 9..<12] | symmetric "
               "[0..<1 3..<4 5..<6 8..<9 12..<14] [0..<1 3..<4 5..<6 8..<9 12..<14] | subtracting "
               "[0..<1 3..<4 12..<14] [5..<6 8..<9] [0..<1 3..<4 12..<14] | ynyynyynyy",
    "runtime": "hash true true set 3 slices true | casts yyyyynyy | size 8 8 | accessors y y",
    "slice": "small [0..<3 11..<14] even 10 sevens [0..<1 2..<4 5..<6] | [0, 1, 2, 11, 12, 13] "
             "count 6 false first 0 last 13 | [0, 1, 2, 11, 12, 13] | start <base: 0, "
             "rangeOffset: 0> end <base: 20, rangeOffset: 2> | distance 3 5 | inner "
             "[1, 2, 11, 12] [1..<3 11..<13] | firstIndex Optional(12) nil lastIndex Optional(1) "
             "contains true false | base 20 subranges [0..<3 11..<14] equal true false | empty [] "
             "0 true true",
    "mutate": "[100, 3, 7, 24] base [0, 1, 100, 3, 4, 5, 6, 7, 24, 9] | string owowo 5 4 7 17",
    "remove": "removing [0, 1, 4, 5, 6, 8, 9] 7 | array [0, 1, 4, 5, 6, 8] untouched 10 | string "
              "adegh | moved [0, 3, 4, 1, 2, 6, 7, 5, 8, 9] 3..<7 front "
              "[4, 5, 9, 0, 1, 2, 3, 6, 7, 8] 0..<3 back [2, 3, 4, 5, 6, 7, 8, 9, 0, 1] 8..<10",
    "entry-points": "set [0..<3 4..<6] inverted [3..<4 6..<8] | insert [true, false, true, true, "
                    "true, false] [0..<3 5..<6 10..<22] remove [0..<2 11..<15 16..<22] | made "
                    "[3..<9] [0..<1 4..<6] [0..<6 9..<12] | contains [true, false, true] count 2 3 "
                    "| gaps "
                    "[5..<9 14..<20] [5..<9] [6..<8] intersection [1..<3 4..<5 9..<12] union "
                    "[0..<6 8..<14] | indices [Range(0..<2), Range(1..<1), Range(0..<3), "
                    "Range(3..<3), Range(1..<2)] | set [1..<3 4..<6 8..<12] | slice [2, 3, 8, 9] "
                    "index Optional(8) nil | where [1..<2 6..<7 11..<12] of [0..<2 3..<4] | "
                    "removed adef [1, 2, 3, 4, 7, 8, 9, 10, 11]",
    # Worked out from the slice's elements: 49 pairs of its seven positions, the count, the
    # elements backwards; an empty slice; the gaps of [0..<5 9..<14] in 2..<20 with the range that
    # starts before them clamped; an empty range neither stored nor reported.
    "beyond": "distance 49 of 49 agree with walking, count 6 reversed [13, 12, 11, 2, 1, 0] | "
              "empty removing true 0 [] | gaps [5..<9 14..<20] | empty insert false [0..<5 9..<14]",
}

PROBE = uiprobe.Probe(
    name="rangesetprobe",
    checks=list(REFERENCE),
    symbols=r"RangeSet|DiscontiguousSlice",
    optimize=True,
    expected=REFERENCE,
)

if __name__ == "__main__":
    status = uiprobe.main(PROBE)
    sys.exit(status)

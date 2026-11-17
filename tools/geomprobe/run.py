#!/usr/bin/env python3
"""Checks View.onGeometryChange(for:of:action:) on the phone, both overloads, as the pack this tree
builds answers the old/new one (shim/forwards/geometry_change.swift) and 17.0's back-deployed
modifier the other; onScrollVisibilityChange, from the same file; and iOS 18's scroll observation
(shim/forwards/scroll_observation.swift and scroll_observer.m): a probe built against the
installed SDK at a 17.0 deployment target, through a layer this tree's mklayer writes, run by
tools/uiprobe.py.

    tools/geomprobe/run.py [--pack PACK] [--out DIR] [--keep] [check ...]

What iOS 18 does, measured on macOS 27 where both are the system's: on first layout the one-value
action gets the value and the old/new one (value, value); after a change, the new value and
(previous, new). A view 100 points wide that becomes 150 therefore prints
"one-value: 100.0 150.0" and "old-new: 100.0>100.0 100.0>150.0".

onScrollVisibilityChange, measured the same way: each view's visibility on first layout, then each
change -- a view at the top of a scroll view and one 2,000 points below it, scrolled to the bottom,
print "top true", "bottom false", then after the scroll "bottom true", "top false" (the two of a
pair in either order).

The scroll checks, as iOS 27's own UIKit implementation prints them: the same probe built for Mac
Catalyst, whose SwiftUI is iOS's (geomprobe.swift runs it there in the scene's window), from an app
bundle around the executable -- swiftc with -target arm64-apple-ios18.0-macabi, the macOS SDK's
System/iOSSupport frameworks and Swift libraries, and an Info.plist with a CFBundleIdentifier and a
UIApplicationSceneManifest. The content is 100 points wide and 2,200 tall in a ScrollView 400 tall:

    scroll-geometry    [off 0,0 size 100x2200 insets 0,0,0,0 container 100x400 visible 0,0 100x400
                       bounds 0,0 100x400] | 1800 | 1750 1700 ... 50 0   (one a frame)
    scroll-transform   false>false | false>true | true>false
    scroll-phase       idle>idle at 0 v 0,0 | | idle>animating at 1800 v 0,0
                       animating>idle at 0 v 0,0
    scroll-phase-pair  idle>idle | | idle>animating animating>idle
    scroll-margins     ... [off 0,-30 size 100x2200 insets 30,0,30,0 container 100x340
                       visible 0,-30 100x400 bounds 0,-30 100x340] | 1830 | ... -30
    scroll-rtl         ... [off 0,0 size 2200x100 insets 0,10,0,0 container 290x100
                       visible -10,0 300x100 bounds 0,0 290x100] | 1910 | ... 0
    scroll-window      ... [off 0,-41 ... insets 41,0,0,0 ...] (the title bar's inset; 48 on the
                       phone, the status bar's) | 1202 | ... -41
    scroll-list        [off 0,0 size 300x1752.28 ...] | 1332 [off 0,1452 size 300x1871.88 ...] | 35
                       (estimated row heights; 17.0's rows are taller)
    scroll-inner       no calls
    scroll-first       [off 0,0 size 100x1000 ...]: the first of two scroll views
    scroll-types       iOS 18's debugDescription, setters, == and hashes

The phone prints the same, but that its calls come after onAppear and on the next turn of the main
queue, so a first geometry that iOS 27 reports before layout settles (margins, rtl, window, list)
and an offset changed in the same turn as the content size (list) are not seen, and an animation's
frames follow 17.0's UIKit, which eases where the probe asked for linear. A drag is not checked:
no touch can be synthesised in the probe.
"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import uiprobe  # noqa: E402

PROBE = uiprobe.Probe(
    name="geomprobe",
    checks=["one-value", "old-new", "scroll-visibility", "scroll-geometry", "scroll-transform",
            "scroll-phase", "scroll-phase-pair", "scroll-margins", "scroll-rtl", "scroll-window",
            "scroll-list", "scroll-inner", "scroll-first", "scroll-types"],
    symbols=r"GeometryChange|GeometryAction|ScrollVisibility|ScrollGeometry|ScrollPhase")

if __name__ == "__main__":
    sys.exit(uiprobe.main(PROBE))

#!/usr/bin/env python3
"""Checks the opaque results the layer answers with self beyond View's own extension members, on
the phone: a type's own member (Image.widgetAccentedRenderingMode(_:)), members of protocols 17.0
has no descriptor of (MatchedTransitionSourceConfiguration.clipShape(_:) and background(_:),
ControlWidgetConfiguration.description(_:) and displayName(_:)) and View members whose Self the
pack's stand-ins never placed (glassEffectID(_:in:), glassEffectUnion(id:namespace:)): a probe
built against the installed SDK at a 17.0 deployment target, through a layer this tree's mklayer
writes with the opaque tables beside the pack, run by tools/uiprobe.py.

    tools/opaqueprobe/run.py [--pack PACK] [--out DIR] [--keep] [check ...]

What each check prints on 17.0 with the layer answering the member with self:

    widget-accented    Image, then the accented image's size "as" the plain image's
    glass-id           the glass view's size "as" the same Text padded without the modifier
    glass-union        the same, for glassEffectUnion
    transition-source  the same, for a Text that is a matched transition's source configured with
                       clipShape(_:) and background(_:)
    configuration      clipShape and background on the configuration SwiftUI hands the closure,
                       made from nothing, give back a value of the type they were called on
    control            Control Control: description and displayName on the probe's own control

On iOS 18 and later the members do what they say -- the accented mode, glass, a clipped source --
so a view may draw differently there; the sizes here are the older OS's, where the member is a
styling the OS cannot draw and the view is laid out as it would be without it.
"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import uiprobe  # noqa: E402

PROBE = uiprobe.Probe(
    name="opaqueprobe",
    checks=["widget-accented", "glass-id", "glass-union", "transition-source", "configuration",
            "control"],
    symbols=r"widgetAccentedRenderingMode|glassEffect(ID|Union)|MatchedTransitionSource"
            r"|ControlWidgetConfiguration")

if __name__ == "__main__":
    sys.exit(uiprobe.main(PROBE))

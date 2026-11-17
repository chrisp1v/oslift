#!/usr/bin/env python3
"""Checks the layer's forwarders without a parameter, or with one put in, on the phone: an
initialiser this OS has only without a parameter the newer SDK added, or only with one the newer SDK
made optional, called from Swift as an app calls it, and what comes back.

    tools/dropprobe/run.py [--out DIR] [--keep] [--dev DEVICE-DIR] [--pack DYLIB] [--tables DIR]

tools/dropprobe/dropprobe.swift through tools/throwprobe/run.py's steps, its files on the device
named dp-*: its gap computed with osliftgap, its layer written with liftd's arguments and checked
with trylayer, and each check run with the layer and the pack inserted, against this tree's mklayer
and the installed one's. --tables takes a directory holding equivalents.txt, whose reviewed rows
say which parameters may be left out or put in, where the installed package's does not have them
yet.
"""
import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location(
    "throwprobe_run", os.path.join(HERE, "..", "throwprobe", "run.py"))
steps = importlib.util.module_from_spec(spec)
spec.loader.exec_module(steps)

# Each check, the line it must print, and what it reaches: an EntityProperty or IntentParameter of
# 17.0's, its value set and read back, its title the empty one iOS 18 gives a title-less one, its
# default kept, and a key the initialiser owns released by the forwarder.
CHECKS = {
    "indexing-key": ("EntityProperty<String> oslift",
                     "EntityProperty(title:indexingKey:) as 17.0's (title:), the key path dropped"),
    "custom-indexing-key": ("EntityProperty<String> oslift released",
                            "EntityProperty(title:customIndexingKey:): the key dropped, released"),
    "title-property": ('EntityProperty<String> oslift title ""',
                       "EntityProperty() as 17.0's (title:), the title put in x0"),
    "title-parameter": ('IntentParameter<String> title "" default oslift',
                        "IntentParameter(description:default:...): five registers up one"),
    "title-parameter-stack": ('IntentParameter<Int> title "" 3 4',
                              "(description:default:controlStyle:inclusiveRange:...): x7 to "
                              "the stack, the range's tag in x6"),
    "title-parameter-generic": ('IntentParameter<ProbeColour> title "" blue red',
                                "AppEnum's (description:default:...optionsProvider:): its "
                                "metadata and tables a stack word down"),
    "title-indexing-key": ('EntityProperty<String> oslift title ""',
                           "EntityProperty(indexingKey:) as (title:), the title where the key was"),
    "title-custom-indexing-key": ('EntityProperty<String> oslift title "" released',
                                  "EntityProperty(customIndexingKey:): the same, the key released"),
    "title-lifetimes": ('990 gone, 10 kept, all title ""',
                        "a thousand made: each freed when let go, the kept ones' titles whole"),
}

if __name__ == "__main__":
    sys.exit(steps.main("dropprobe", "dp", CHECKS))

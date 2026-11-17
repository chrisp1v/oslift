#!/usr/bin/env python3
"""Opens a document in the app and checks the app is still running afterwards.

    tools/opendoc.py com.goodnotesapp.x [--doc oslift-test] [--seconds 15] [--shot out.jpg]
    tools/opendoc.py com.openai.chat --send hi [--seconds 30]      (a chat app: send a message)

waitapp.sh launches the app in the background and watches the process list, so every run it
judges is an app sitting on its library. Opening a document is where the canvas, the PDF renderer
and the Metal pipeline come up, and it is the first thing a person does with the app: the first
document opened through ios-mcp died with SIGBUS, a fault no earlier run could have reached.

The document is found by its name inside its label, which is localised ("Dokument „oslift-test“")
but carries the name in every language. Not by the cell's accessibility identifier, which
Goodnotes does set to the bare name: ios-mcp does not expose identifiers, only label text.

A relaunched Goodnotes restores the documents that were open, as tabs, and shows the last one --
and a tab names its document too, so matching the name alone once tapped a tab and opened its info
sheet. A document view has a Home button, whose label is not localised, and the library shows no
tabs; so the library is reached through Home first, and an element naming the document while no
Home button is on screen can only be its library entry.

Then it writes on the page, because a document that opens is not one that takes ink: it draws a
stroke in edit mode, compares the screen before and after inside the stroke's box, and takes the
stroke back with undo so the document stays as it was. The labels it needs are localised and
ios-mcp reports neither identifiers nor which tool is selected, so they are options whose defaults
are this device's German ones, and the pen is only tapped when a stroke drew nothing -- tapping the
pen that is already selected opens its settings sheet instead. The stroke is pressed for 1 ms
before it moves: ios-mcp holds 500 ms by default, which Goodnotes takes for a long press and
answers with its paste menu, and it reads a hold of 0 as unset.

Exit status: 0 the document opened, took ink and the app was alive --seconds later; 1 it was not,
the document never opened, or the stroke drew nothing; 2 the device could not be driven (ios-mcp
unreachable, or locked).
"""
import argparse
import base64
import json
import os
import struct
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from iosmcp import URL, call  # noqa: E402


def fields(result):
    """The JSON object a tool answered with, or {} when it answered with something else."""
    for part in result.get("content", []):
        if part.get("type") == "text":
            try:
                return json.loads(part["text"])
            except ValueError:
                return {"text": part["text"]}
    return {}


HOME = "Home"


def labelled():
    """The labelled elements on screen now."""
    return [e for e in fields(call("get_ui_elements", {})).get("elements", []) if e.get("text")]


def wait_for(found, seconds):
    """The first result of `found` over the labelled elements that is not None, within `seconds`."""
    deadline = time.monotonic() + seconds
    while True:
        result = found(labelled())
        if result is not None or time.monotonic() >= deadline:
            return result
        time.sleep(0.5)


def has_home(elements):
    return True if any(e["text"] == HOME for e in elements) else None


def library_entry(doc):
    def find(elements):
        if any(e["text"] == HOME for e in elements):
            return None
        return next((e for e in elements if doc in e["text"]), None)
    return find


def shoot(path, quiet=False):
    if not path:
        return
    for part in call("screenshot", {}).get("content", []):
        if part.get("type") == "image":
            with open(path, "wb") as f:
                f.write(base64.b64decode(part["data"]))
            if not quiet:
                print(f"   screen: {path}")
            return


# Where the stroke goes, from the centre of the document's content area: below and right of the
# test document's text and its earlier stroke, on blank page. Measured in points on this device.
STROKE = ((23, 45), (63, 85), (103, 55), (143, 105))
# A luminance step bigger than JPEG noise, and how many such pixels make a stroke: this one changes
# a few hundred, a screen that did not change changes none.
INK_STEP = 60
MIN_INK = 40


def luminance(jpeg):
    """The screenshot as (width, height, rows of luminance). sips writes it as a BMP, because the
    standard library reads no JPEG."""
    bmp = jpeg + ".bmp"
    subprocess.run(["sips", "-s", "format", "bmp", jpeg, "--out", bmp], capture_output=True,
                   check=True)
    with open(bmp, "rb") as f:
        data = f.read()
    os.unlink(bmp)
    offset = struct.unpack_from("<I", data, 10)[0]
    width, height = struct.unpack_from("<ii", data, 18)
    depth = struct.unpack_from("<H", data, 28)[0] // 8
    stride = (width * depth + 3) & ~3
    rows = []
    for y in range(abs(height)):
        # A positive height means the rows are stored bottom-up.
        at = offset + (abs(height) - 1 - y if height > 0 else y) * stride
        row = data[at:at + width * depth]
        rows.append([(row[i + 2] * 299 + row[i + 1] * 587 + row[i] * 114) // 1000
                     for i in range(0, len(row), depth)])
    return width, abs(height), rows


def changed(a, b, box):
    """How many pixels inside `box` differ by more than INK_STEP between two screens."""
    x0, y0, x1, y1 = box
    return sum(1 for y in range(max(y0, 0), min(y1, a[1], b[1]))
               for x in range(max(x0, 0), min(x1, a[0], b[0]))
               if abs(a[2][y][x] - b[2][y][x]) > INK_STEP)


def handwriting(opts, tmp):
    """Draws, checks the ink and undoes it. None when it worked, else what went wrong."""
    labels = {e["text"] for e in labelled()}
    entered = opts.undo not in labels
    if entered:
        call("tap_element", {"text": opts.edit, "match": "exact"})
        if not wait_for(lambda els: True if any(e["text"] == opts.undo for e in els) else None, 5):
            return f"no {opts.undo!r} after tapping {opts.edit!r}; not in edit mode"
    area = next((e for e in labelled() if e["text"] == opts.canvas), None)
    if area is None:
        return f"no {opts.canvas!r} on screen to write on"
    cx, cy = area["tap"]["x"], area["tap"]["y"]
    points = [{"x": cx + dx, "y": cy + dy} for dx, dy in STROKE]
    box = (int(min(p["x"] for p in points)) - 6, int(min(p["y"] for p in points)) - 6,
           int(max(p["x"] for p in points)) + 6, int(max(p["y"] for p in points)) + 6)

    def stroke():
        before = os.path.join(tmp, "before.jpg")
        after = os.path.join(tmp, "after.jpg")
        shoot(before, quiet=True)
        call("drag_and_drop", {"points": points, "hold_duration": 1, "move_duration": 400,
                               "steps": 40})
        time.sleep(1)
        shoot(after, quiet=True)
        a, b = luminance(before), luminance(after)
        return a, changed(a, b, box)

    clean, ink = stroke()
    if ink < MIN_INK:
        # Some other tool was selected. Selecting the pen opens its sheet only when it already was.
        call("tap_element", {"text": opts.pen, "match": "exact"})
        time.sleep(0.5)
        if any(e["text"] == opts.close for e in labelled()):
            call("tap_element", {"text": opts.close, "match": "exact"})
            time.sleep(0.5)
        clean, ink = stroke()
    if ink < MIN_INK:
        return f"a stroke changed {ink} pixels; it drew no ink"

    call("tap_element", {"text": opts.undo, "match": "exact"})
    time.sleep(1)
    undone = os.path.join(tmp, "undone.jpg")
    shoot(undone, quiet=True)
    left = changed(clean, luminance(undone), box)
    if entered:
        call("tap_element", {"text": opts.edit, "match": "exact"})
    if left * 4 > ink:
        return f"undo left {left} of the stroke's {ink} pixels on the page"
    print(f"   handwriting: a stroke drew {ink} pixels of ink and undo took it back")
    return None


def tap_until(label, then, attempts=3):
    """Taps `label` until `then` is on screen. A tap on a control that is still sliding in or out --
    a menu opening, a toolbar leaving edit mode -- is dropped without a trace, and each step of a
    flow starts during the previous one's animation."""
    for _ in range(attempts):
        call("tap_element", {"text": label, "match": "exact"})
        if wait_for(lambda els: True if any(e["text"] == then for e in els) else None, 4):
            return True
    return False


def export_page(opts):
    """Exports the open page as a PDF and waits for the share sheet that offers the file.

    Offline it takes about two minutes and ends in an alert first: the PDF's searchable text needs
    handwriting-recognition resources Goodnotes downloads on first use, and it waits for that
    download before exporting without them. That is the app and the network, not this OS, so the
    alert is dismissed and noted rather than failed."""
    for label, then in ((opts.share, opts.export_page), (opts.export_page, opts.export_go)):
        if not tap_until(label, then):
            return f"no {then!r} after tapping {label!r}"
    call("tap_element", {"text": opts.export_go, "match": "exact"})
    deadline = time.monotonic() + 240
    note = None
    while time.monotonic() < deadline:
        texts = [e["text"] for e in labelled()]
        offered = next((t for t in texts if t.startswith(opts.exported)), None)
        if offered:
            call("tap_element", {"text": opts.close_sheet, "match": "exact"})
            print(f"   export: the share sheet offered {offered!r}"
                  + (f", after the note {note!r}" if note else ""))
            return None
        if opts.ok in texts and note is None:
            note = next((t for t in texts if t != opts.ok), "an alert")
            call("tap_element", {"text": opts.ok, "match": "exact"})
        time.sleep(2)
    return "no exported file was offered within 240 s"


def alive_for(seconds, pid, what, shot):
    """Whether the app is still the one in front `seconds` later, saying when it was not."""
    for second in range(1, seconds + 1):
        time.sleep(1)
        now = fields(call("get_frontmost_app", {}))
        if now.get("pid") != pid:
            print(f"died {second}s after {what}; {now.get('bundleId')} is in front now")
            shoot(shot)
            return False
    return True


def send_message(opts, pid):
    """Types opts.send into the composer and sends it. A conversation's first message row is where
    ChatGPT first lays out a message's view, which a launch alone never reaches. The send button
    is the rightmost control on the composer's row: its accessibility label is stale (it still
    reads as the voice button's while the arrow shows), so it is found by position."""
    composer = wait_for(lambda els: next((e for e in els if e["text"] == opts.composer), None), 45)
    if composer is None:
        print(f"no composer {opts.composer!r} on screen")
        shoot(opts.shot)
        return 1
    call("tap_screen", composer["tap"])
    typed = call("input_text", {"text": opts.send})
    if typed.get("isError"):
        call("type_text", {"text": opts.send})
    row = composer["rect"]
    same_row = [e for e in labelled() if abs(e["tap"]["y"] - composer["tap"]["y"]) < row["height"] / 2
                and e["tap"]["x"] > row["x"] + row["width"]]
    if not same_row:
        print("no send button right of the composer")
        shoot(opts.shot)
        return 1
    call("tap_screen", max(same_row, key=lambda e: e["tap"]["x"])["tap"])
    if not alive_for(opts.seconds, pid, f"sending {opts.send!r}", opts.shot):
        return 1
    shoot(opts.shot)
    print(f"sent {opts.send!r}; {opts.bundle} in front {opts.seconds}s later")
    # The composer's text is not in its accessibility element, so a draft an earlier run left
    # there cannot be cleared first; it goes out with this message, which is said here.
    if not any(e["text"] == opts.send for e in labelled()):
        print(f"   no message reading exactly {opts.send!r} on screen: a draft went with it?")
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("bundle")
    ap.add_argument("--doc", default="oslift-test", help="the document's name in the library")
    ap.add_argument("--seconds", type=int, default=15, help="how long the app must survive it")
    ap.add_argument("--shot", help="where to save the screen once the wait is over")
    ap.add_argument("--no-handwriting", action="store_true", help="only open the document")
    ap.add_argument("--launch-only", action="store_true",
                    help="for an app with no document library: launch it, and pass if it is "
                         "still in front --seconds later")
    ap.add_argument("--send", metavar="TEXT",
                    help="for a chat app: type TEXT into its composer and send it, and pass if it "
                         "is still in front --seconds later")
    ap.add_argument("--composer", default="Neue Nachricht",
                    help="the composer's label, for --send (ChatGPT's, in German)")
    ap.add_argument("--edit", default="Bearbeitungsmodus", help="the edit-mode button's label")
    ap.add_argument("--pen", default="Stift", help="the pen tool's label")
    ap.add_argument("--undo", default="Widerrufen", help="the undo button's label")
    ap.add_argument("--close", default="Schließen", help="the pen sheet's close button")
    ap.add_argument("--canvas", default="Dokument-Inhaltsbereich",
                    help="the document content area's label")
    ap.add_argument("--export", action="store_true", help="also export the page as a PDF")
    ap.add_argument("--share", default="Teilen", help="the document's share button")
    ap.add_argument("--export-page", default="Diese Seite exportieren",
                    help="the share menu's export-this-page entry")
    ap.add_argument("--export-go", default="Exportieren", help="the export sheet's confirm button")
    ap.add_argument("--exported", default="PDF-Dokument",
                    help="how the share sheet's file label starts")
    ap.add_argument("--close-sheet", default="Einblendmenü schließen",
                    help="the share sheet's close control")
    ap.add_argument("--ok", default="OK", help="an alert's dismiss button")
    ap.add_argument("--keep-running", action="store_true",
                    help="bring a running copy of the app to the front rather than start it anew")
    opts = ap.parse_args()

    try:
        screen = fields(call("get_screen_info", {}))
    except OSError as e:
        print(f"ios-mcp is not reachable at {URL}: {e}")
        return 2
    if screen.get("locked") or not screen.get("screen_on", True):
        print("the device is locked or its screen is off; unlock it and run again")
        return 2

    # A copy of the app already running keeps the layer and pack it started with: installing a
    # package neither stops it nor reloads it, and a launch only brings it to the front. So it is
    # stopped first, and what runs is what is installed now -- a regression of a package is no
    # regression run on a process from before it (one ran for 18 hours across a day's packages).
    if not opts.keep_running:
        call("kill_app", {"bundle_id": opts.bundle})
        time.sleep(1)
    # The watch on the device launches the app first, and ios-mcp reports a launch whose app was
    # already in front as failed; being in front is what this needs.
    # Another app left in front by an earlier run can win the race with that launch for a few
    # seconds, so the front is asked for again before the launch counts as failed.
    launched = call("launch_app", {"bundle_id": opts.bundle})
    app = fields(call("get_frontmost_app", {}))
    for _ in range(10):
        if app.get("bundleId") == opts.bundle:
            break
        time.sleep(1)
        app = fields(call("get_frontmost_app", {}))
    if app.get("bundleId") != opts.bundle:
        print(f"{opts.bundle} did not come to the front: {fields(launched)}")
        return 1
    pid = app.get("pid")

    if opts.send:
        return send_message(opts, pid)

    if opts.launch_only:
        for second in range(1, opts.seconds + 1):
            time.sleep(1)
            now = fields(call("get_frontmost_app", {}))
            if now.get("pid") != pid:
                print(f"died {second}s after launch; {now.get('bundleId')} is in front now")
                shoot(opts.shot)
                return 1
        shoot(opts.shot)
        print(f"launched {opts.bundle}; in front {opts.seconds}s later")
        return 0

    # A relaunched app is still restoring its open tab for a few seconds, and a Home tap in that
    # transition is dropped: the library never came up and the run failed with the document open
    # on screen. So Home is tapped again for as long as the document view is all there is.
    # The first wait is long: right after a package install the daemon rebuilds the layer while the
    # app is held at launch, and a cold Goodnotes then took longer than 20 s to show anything.
    entry = None
    for attempt in range(4):
        if wait_for(lambda els: has_home(els) or library_entry(opts.doc)(els),
                    45 if attempt == 0 else 20) is not True:
            break
        call("tap_element", {"text": HOME, "match": "exact"})
        entry = wait_for(library_entry(opts.doc), 5)
        if entry is not None:
            break
    if entry is None:
        entry = wait_for(library_entry(opts.doc), 15)
    if entry is None:
        print(f"no document {opts.doc!r} in the library; import one under that name first")
        shoot(opts.shot)
        return 1
    call("tap_screen", entry["tap"])
    opened = wait_for(has_home, 10)

    for second in range(1, opts.seconds + 1):
        time.sleep(1)
        now = fields(call("get_frontmost_app", {}))
        if now.get("pid") != pid:
            print(f"died {second}s after opening {opts.doc!r}; "
                  f"{now.get('bundleId')} is in front now")
            shoot(opts.shot)
            return 1
    if not opened:
        shoot(opts.shot)
        print(f"still on the library {opts.seconds}s after tapping {opts.doc!r}")
        return 1
    if not opts.no_handwriting:
        with tempfile.TemporaryDirectory(prefix="opendoc_") as tmp:
            problem = handwriting(opts, tmp)
        now = fields(call("get_frontmost_app", {}))
        if now.get("pid") != pid:
            print(f"died while writing in {opts.doc!r}; {now.get('bundleId')} is in front now")
            shoot(opts.shot)
            return 1
        if problem:
            shoot(opts.shot)
            print(f"opened {opts.doc!r}, but {problem}")
            return 1
    if opts.export:
        problem = export_page(opts)
        now = fields(call("get_frontmost_app", {}))
        if now.get("pid") != pid:
            print(f"died while exporting {opts.doc!r}; {now.get('bundleId')} is in front now")
            shoot(opts.shot)
            return 1
        if problem:
            shoot(opts.shot)
            print(f"opened {opts.doc!r}, but {problem}")
            return 1
    shoot(opts.shot)
    print(f"opened {opts.doc!r}; alive {opts.seconds}s later")
    return 0


if __name__ == "__main__":
    sys.exit(main())

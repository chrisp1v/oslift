#!/usr/bin/env python3
"""Calls one ios-mcp tool on the device and prints the result.

    tools/iosmcp.py get_screen_info
    tools/iosmcp.py tap_element '{"text": "Import"}'
    tools/iosmcp.py screenshot --out shot.jpg

ios-mcp (github.com/witchan/ios-mcp) runs in SpringBoard and answers MCP over HTTP on port 8090;
`iproxy 8090:8090` puts it on this machine over USB, so nothing listens on the network for this.
It is what lets a run be judged by what is on the screen rather than by proxies -- a process still
alive, a count of log lines -- which is how a deep link the app does not have passed as "document
open" for weeks.

Each call opens its own session. The server is local and the handshake is one round trip, and a
script that never holds a session open cannot leave one stale.
"""
import argparse
import base64
import json
import os
import sys
import urllib.request

URL = os.environ.get("OSLIFT_IOSMCP", "http://127.0.0.1:8090/mcp")


def post(body, session=None, timeout=120):
    headers = {"Content-Type": "application/json",
               "Accept": "application/json, text/event-stream"}
    if session:
        headers["Mcp-Session-Id"] = session
    req = urllib.request.Request(URL, data=json.dumps(body).encode(), headers=headers)
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        return resp.headers.get("Mcp-Session-Id"), json.loads(resp.read())


def call(tool, args, timeout=120):
    session, _ = post({"jsonrpc": "2.0", "id": 1, "method": "initialize",
                       "params": {"protocolVersion": "2025-11-25", "capabilities": {},
                                  "clientInfo": {"name": "oslift", "version": "1"}}})
    _, reply = post({"jsonrpc": "2.0", "id": 2, "method": "tools/call",
                     "params": {"name": tool, "arguments": args}}, session, timeout)
    if "error" in reply:
        raise SystemExit(f"{tool}: {reply['error']}")
    return reply["result"]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("tool")
    ap.add_argument("args", nargs="?", default="{}", help="JSON object of arguments")
    ap.add_argument("--out", help="write the first image in the result here")
    ap.add_argument("--timeout", type=float, default=120)
    opts = ap.parse_args()

    result = call(opts.tool, json.loads(opts.args), opts.timeout)
    wrote = False
    for part in result.get("content", []):
        if part.get("type") == "image":
            if opts.out and not wrote:
                with open(opts.out, "wb") as f:
                    f.write(base64.b64decode(part["data"]))
                print(f"image {part.get('mimeType', '?')} -> {opts.out}")
                wrote = True
            else:
                print(f"image {part.get('mimeType', '?')}, {len(part['data'])} base64 bytes")
        elif part.get("type") == "text":
            print(part["text"])
    if opts.out and not wrote:
        print(f"{opts.tool} returned no image", file=sys.stderr)
        return 1
    return 1 if result.get("isError") else 0


if __name__ == "__main__":
    sys.exit(main())

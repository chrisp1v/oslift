#!/usr/bin/env python3
"""usage: selgap.py [App.app] [--sdk <path>] [--os 13.0] [--out <table>]

Every Objective-C method the SDK adds after a given iOS, as the table the shim installs from:
build/oslift/objc-standins.txt, which the package puts beside the pack and the shim reads at load
(shim/method_standins.h says how). Data rather than rows compiled into the pack, so the pack is the
same code whichever SDK the table was read from.

Without an app this is the whole SDK's worth, which is what ships: the table then says nothing
about any particular app or any particular device, so it is built once per SDK and neither a new
app nor a new OS version costs anything here. The shim does the two filters that used to be done
here -- it installs a row only if the running OS lacks the method, which it can see directly, and
only if the app names the selector, which it reads out of the app's own __objc_methname. Neither
needs a Mac or an extracted copy of the bundle.

Passing an app still filters the table to what that app names, which is what the counts below are
for when looking at one app on purpose.

The app is built against a newer SDK, and an `#available` check folds against its deployment target
rather than the running OS, so the newest entry point is the one taken. A method added after the
device's OS then reaches a class that has no such method and the app dies on an unrecognized
selector -- one per launch, which is no way to find them.

Both halves of the answer are already written down. The SDK says which methods were added when, in
the API_AVAILABLE annotation on each declaration, and the app's __objc_methname sections say which
selectors it has any use for. The methods added after this OS, that the app also names, are the
ones worth adding, and class_addMethod is how: forwarding is a net rather than a fix, because the
frame is laid out from a signature that cannot know the real one and a class that overrides
methodSignatureForSelector: or doesNotRecognizeSelector: never reaches a replacement on NSObject.

Nothing is guessed. A declaration whose type does not map to an encoding is reported and left out,
because a wrong encoding is worse than a missing method.

Where the SDK says the newer method replaces an older one -- API_DEPRECATED_WITH_REPLACEMENT on
the older declaration, naming the newer selector -- the row also carries the older selector, and
the shim installs the older method's own implementation under the newer selector instead of an
answer of zero. Only where the two declarations' encodings and declared types are identical here,
and the encoding again on the device against the older method's real one: iOS 26's
`-[UIToolbarAppearance prominentButtonAppearance]` and the `doneButtonAppearance` it replaces
both answer a UIBarButtonItemAppearance, while `-[AVAudioPlayerNode play]` and
`-playAndReturnError:` do not agree, and the second stays a zero.
"""
import argparse, os, re, struct, subprocess, sys

# A property or method carrying this, with a version past the device's, is the newer entry point.
# Balanced one level deep: `API_AVAILABLE(macos(14.0), ios(17.0))` lists macOS first in most of
# the SDK's headers, and a capture that stopped at the first `)` saw only `macos(14.0` -- no iOS
# version, so the declaration was left out (+[WKWebsiteDataStore dataStoreForIdentifier:] among
# them, which the Claude app sends and died on).
AVAILABLE = re.compile(r"API_AVAILABLE\s*\(((?:[^()]|\([^()]*\))*)\)")
# The older declaration, naming the newer one in its first argument. The text is free-form -- a
# selector, a property, `-[Class selector]`, a Swift name or a sentence -- and only a selector of
# the same class is used.
REPLACEMENT = re.compile(r'API_DEPRECATED_WITH_REPLACEMENT\s*\(\s*"([^"]*)"')
SELECTOR = re.compile(r"(?:[A-Za-z_]\w*:)+|[A-Za-z_]\w*")
IOS_VERSION = re.compile(r"\bios\s*\(\s*([0-9]+(?:\.[0-9]+)?)")
INTERFACE = re.compile(r"^\s*@interface\s+(\w+)")
PROTOCOL = re.compile(r"^\s*@(protocol|end)\b")
PROPERTY = re.compile(r"^\s*@property\s*(?:\(([^)]*)\))?\s*(.+?)\s*(?:API_|NS_|__|;)")
METHOD = re.compile(r"^\s*([-+])\s*\(([^)]*)\)\s*(.+?)\s*(?:API_|NS_|__|;)")
LABELLED = re.compile(r"(\w+)\s*:\s*\([^)]*\)\s*\w+")

ENCODINGS = {
    "void": "v", "BOOL": "B", "bool": "B", "char": "c",
    "NSInteger": "q", "long": "q", "long long": "q", "int64_t": "q",
    "NSUInteger": "Q", "unsigned long": "Q", "uint64_t": "Q",
    "int": "i", "int32_t": "i", "unsigned int": "I", "uint32_t": "I",
    "short": "s", "unsigned short": "S",
    "CGFloat": "d", "double": "d", "NSTimeInterval": "d", "float": "f",
    "SEL": ":", "Class": "#",
}


def encode(kind):
    """The ObjC type encoding for a declared type, or None when it is not one this can spell."""
    kind = re.sub(r"\b(?:__kindof|const|nullable|nonnull|_Nullable|_Nonnull|__weak|__strong)\b",
                  " ", kind)
    kind = re.sub(r"<[^>]*>", "", kind).strip()
    if kind.endswith("*") or kind in ("id", "instancetype"):
        return "@"
    if kind in ENCODINGS:
        return ENCODINGS[kind]
    # An NS_ENUM or NS_OPTIONS is an integer, and these are the names Apple gives them. Anything
    # else -- a struct, a block, a C function pointer -- is left alone.
    if re.fullmatch(r"(UI|NS|CA|CG|AV|WK|CL)\w+", kind):
        return "q"
    return None


def since(line):
    m = AVAILABLE.search(line)
    if not m:
        return None
    v = IOS_VERSION.search(m.group(1))
    return tuple(int(p) for p in v.group(1).split(".")) if v else None


def selector_of(declaration):
    labels = LABELLED.findall(declaration)
    if labels:
        return "".join(label + ":" for label in labels), len(labels)
    bare = re.match(r"(\w+)", declaration)
    return (bare.group(1), 0) if bare else (None, 0)


def declared(kind):
    """A declared type as written, less the qualifiers that do not change what it is."""
    kind = re.sub(r"\b(?:nullable|nonnull|_Nullable|_Nonnull|null_unspecified|_Null_unspecified|"
                  r"__kindof|__strong|__weak|__unsafe_unretained)\b", " ", kind)
    return re.sub(r"\s*([*<>,])\s*", r"\1", re.sub(r"\s+", " ", kind)).strip()


def parse(line, cls, unmapped):
    """[(selector, on the class, encoding, role, declared types)] for a method or property
    declaration, where role is "method", "getter" or "setter" -- a property is two selectors.
    The declared types are the spelled-out return and parameter types, which an encoding does not
    tell apart: every object is `@`. A type with no encoding here goes to `unmapped` and gives
    nothing."""
    prop = PROPERTY.match(line)
    if prop:
        attrs, rest = prop.group(1) or "", prop.group(2)
        name = re.findall(r"(\w+)", rest)
        if not name:
            return []
        name = name[-1]
        kind = rest[:rest.rfind(name)].strip()
        code = encode(kind)
        if not code:
            unmapped.append((cls, name, kind))
            return []
        on_class = 1 if re.search(r"\bclass\b", attrs) else 0
        getter = re.search(r"getter\s*=\s*(\w+)", attrs)
        out = [(getter.group(1) if getter else name, on_class, code + "@:", "getter",
                (declared(kind),))]
        if "readonly" not in attrs:
            setter = re.search(r"setter\s*=\s*(\w+:)", attrs)
            out.append((setter.group(1) if setter else "set" + name[0].upper() + name[1:] + ":",
                        on_class, "v@:" + code, "setter", ("void", declared(kind))))
        return out

    meth = METHOD.match(line)
    if meth:
        kind, declaration = meth.group(2), meth.group(3)
        selector, count = selector_of(declaration)
        if not selector:
            return []
        code = encode(kind)
        if not code:
            unmapped.append((cls, selector, kind))
            return []
        spelled = re.findall(r":\s*\(([^)]*)\)", declaration)
        types = [encode(t) for t in spelled]
        if any(t is None for t in types) or len(types) != count:
            unmapped.append((cls, selector, declaration[:60]))
            return []
        return [(selector, 1 if meth.group(1) == "+" else 0, code + "@:" + "".join(types),
                 "method", tuple(declared(t) for t in [kind] + spelled))]
    return []


def replaced_by(text, role):
    """The selector a deprecated declaration names as its replacement, for the given role, or
    None where the text is not a selector of the same class."""
    t = text.strip()
    m = re.fullmatch(r"[-+]\[\w+\s+([\w:]+)\]", t)
    if m:
        t = m.group(1)
    t = t.lstrip("-+")
    if not SELECTOR.fullmatch(t):
        return None
    if role == "setter":
        # A property replaced by a property: the setter of the one becomes the setter of the other.
        if ":" in t:
            return None
        return "set" + t[0].upper() + t[1:] + ":"
    return t


def declarations(path, floor):
    """([(class, selector, on class, encoding, since, declared types)] for each declaration newer
    than `floor`, [(class, selector, on class, encoding, replacement selector, declared types)]
    for each one the SDK deprecates in favour of another selector, [what could not be encoded])."""
    out, replaced, unmapped, cls = [], [], [], None
    with open(path, errors="replace") as f:
        for line in f:
            if PROTOCOL.match(line):
                cls = None
                continue
            m = INTERFACE.match(line)
            if m:
                cls = m.group(1)
                continue
            if not cls:
                continue
            if "API_AVAILABLE" in line:
                version = since(line)
                if version and version > floor:
                    for selector, on_class, types, _role, spelled in parse(line, cls, unmapped):
                        out.append((cls, selector, on_class, types, version, spelled))
            repl = REPLACEMENT.search(line)
            if repl:
                # Not added to `unmapped`: the newer declaration is what an app sends, and an older
                # one this cannot encode is only a row that stays an answer of zero.
                for selector, on_class, types, role, spelled in parse(line, cls, []):
                    target = replaced_by(repl.group(1), role)
                    if target and target != selector:
                        replaced.append((cls, selector, on_class, types, target, spelled))
    return out, replaced, unmapped


def sections(path):
    out = subprocess.run(["otool", "-l", path], capture_output=True, text=True).stdout
    found, cur = [], {}
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 2 and parts[0] == "sectname":
            cur = {"sect": parts[1]}
        elif len(parts) == 2 and parts[0] in ("offset", "size") and cur:
            cur[parts[0]] = int(parts[1], 0)
            if len(cur) == 3:
                found.append(cur)
                cur = {}
    return found


def selectors_used(path):
    """Every selector string the binary carries, which is every one it can send or implement."""
    names = set()
    try:
        data = open(path, "rb").read()
    except OSError:
        return names
    for s in sections(path):
        if s["sect"] != "__objc_methname":
            continue
        blob = data[s["offset"]:s["offset"] + s["size"]]
        names.update(n.decode("ascii", "replace") for n in blob.split(b"\0") if n)
    return names


def macho_files(app):
    for root, _, files in os.walk(app):
        for name in files:
            path = os.path.join(root, name)
            try:
                with open(path, "rb") as f:
                    magic = f.read(4)
            except OSError:
                continue
            if magic in (b"\xcf\xfa\xed\xfe", b"\xca\xfe\xba\xbe"):
                yield path


def main_executable(app):
    """The app's own binary, or None. Nearly every selector the app sends is named there rather
    than in the frameworks beside it, so a table built without it is nearly empty -- and an empty
    table is indistinguishable from an OS that needs no stand-ins at all."""
    name = ""
    plist = os.path.join(app, "Info.plist")
    if os.path.exists(plist):
        name = subprocess.run(["plutil", "-extract", "CFBundleExecutable", "raw", "-o", "-", plist],
                              capture_output=True, text=True).stdout.strip()
    if not name:
        name = os.path.basename(app.rstrip("/"))
        name = name[:-len(".app")] if name.endswith(".app") else ""
    if not name:
        return None
    path = os.path.join(app, name)
    return path if os.path.exists(path) else None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("app", nargs="?",
                    help="filter the table to the selectors this app names; omit for the whole "
                         "SDK, which is what ships")
    ap.add_argument("--sdk", default=None)
    # 13.0 rather than the device's version: a row for a method the running OS already has
    # installs nothing, so a floor below every OS worth lifting onto makes the table
    # OS-independent instead of per-device.
    ap.add_argument("--os", default="13.0")
    # Beside the pack mkshim.py builds, wherever this is run from: the package stages both from
    # there, and a table written relative to the working directory is one the package never sees.
    ap.add_argument("--out", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..",
                                                  "build", "oslift", "objc-standins.txt"))
    a = ap.parse_args()

    sdk = a.sdk or subprocess.run(["xcrun", "--show-sdk-path", "--sdk", "iphoneos"],
                                  capture_output=True, text=True).stdout.strip()
    if not sdk or not os.path.isdir(sdk):
        sys.exit("no iphoneos SDK found")
    floor = tuple(int(p) for p in a.os.split("."))

    # A stale or partial extraction is still a directory full of Mach-O frameworks, so the walk
    # below succeeds and writes a table a fraction of the real size. That is the worst shape of
    # failure here: the build goes green and the selectors left out are only missed when the app
    # sends one, as an unrecognized selector a long way from here.
    used = None
    if a.app:
        exe = main_executable(a.app)
        if not exe or os.path.getsize(exe) == 0:
            sys.exit(f"{a.app} has no readable main executable, so almost no selector would be "
                     f"seen and the table would be nearly empty; point it at a full extraction")
        used = set()
        binaries = 0
        for path in macho_files(a.app):
            before = len(used)
            used |= selectors_used(path)
            if len(used) != before:
                binaries += 1
        print(f"{len(used)} selector(s) named across {binaries} binary(ies) in the app")

    headers = []
    # followlinks: from the iOS 26 SDKs on, WebKit, JavaScriptCore, SafariServices,
    # AuthenticationServices and BrowserKit are symlinks into System/Cryptexes, and a walk that
    # does not follow them leaves out every method they add -- Goodnotes 7.1.36's text documents
    # died on -[WKWebViewConfiguration setWritingToolsBehavior:], which the table never had.
    for root, _, files in os.walk(os.path.join(sdk, "System", "Library", "Frameworks"),
                                  followlinks=True):
        headers += [os.path.join(root, n) for n in files if n.endswith(".h")]
    newer, replaced, unmapped = [], [], []
    for header in headers:
        got, older, bad = declarations(header, floor)
        newer += got
        replaced += older
        unmapped += bad
    print(f"{len(newer)} declaration(s) newer than iOS {a.os} across {len(headers)} header(s)")

    wanted, seen, spelled_as = [], set(), {}
    for cls, selector, on_class, types, version, spelled in newer:
        if (used is not None and selector not in used) or (cls, selector, on_class) in seen:
            continue
        seen.add((cls, selector, on_class))
        wanted.append((cls, selector, on_class, types, version))
        spelled_as[(cls, selector, on_class)] = spelled
    wanted.sort()
    missed = [u for u in unmapped if used is None or u[1] in used]

    # The older method a newer one replaces, where the SDK says so and the two encode the same.
    # The declared types have to agree as well, because an encoding says `@` for every object:
    # CPTrip's destinationWaypoint replaces destination and both encode as `@@:`, but one answers
    # a CPTripWaypoint and the other an MKMapItem, and 17.0 would have been handed the second.
    # One newer selector can be named by several deprecated ones -- headerConfiguration replaces
    # plainHeaderConfiguration, groupedHeaderConfiguration and sidebarHeaderConfiguration -- and
    # choosing among them is not this table's to do, so such a selector keeps its answer of zero.
    encoding = {(cls, sel, on): types for cls, sel, on, types, _v in wanted}
    candidates, mismatched = {}, 0
    for cls, old, on_class, types, new, spelled in replaced:
        key = (cls, new, on_class)
        if key not in encoding:
            continue
        if encoding[key] != types or spelled_as[key] != spelled:
            mismatched += 1
            continue
        candidates.setdefault(key, set()).add(old)
    previous = {key: olds.pop() for key, olds in candidates.items() if len(olds) == 1}
    ambiguous = sum(1 for olds in candidates.values() if len(olds) > 1)

    # One method to a line, tab-separated, in the order shim/method_standins.h reads: the class,
    # the selector, + for a class method or - for an instance one, the encoding, and the older
    # selector it replaces where there is one. Nothing the SDK spells can hold a tab or a newline,
    # and a row that did would be split wrongly on every device rather than failing here, so that
    # is checked.
    rows = []
    for cls, selector, on_class, types, _version in wanted:
        old = previous.get((cls, selector, on_class))
        fields = [cls, selector, "+" if on_class else "-", types] + ([old] if old else [])
        if any(not field or "\t" in field or "\n" in field for field in fields):
            sys.exit(f"{cls} {selector}: a field is empty or holds a tab or a newline: {fields!r}")
        rows.append("\t".join(fields) + "\n")
    os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
    with open(a.out, "w") as f:
        f.write("# Generated by tools/selgap.py -- do not edit.\n")
        f.write(f"# Methods {os.path.basename(os.path.normpath(sdk))} adds after iOS {a.os}"
                f"{' that this app also names' if used is not None else ''}.\n")
        if used is None:
            f.write("# Not filtered to an app or an OS: the shim installs a row only where the\n"
                    "# running OS lacks the method and the app names the selector.\n")
        f.write("# class, selector, + or -, encoding, and the older selector it replaces, whose\n"
                "# implementation the shim installs in its place where the encodings match.\n")
        f.write("".join(rows))
    print(f"{len(wanted)} stub(s) written to {a.out}, {len(previous)} of them in place of the "
          f"older method the SDK names ({mismatched} replacement(s) left out because the "
          f"types differ, {ambiguous} because more than one older method claims the selector)")
    if missed:
        print(f"{len(missed)} declaration(s) the app names but whose type does not map:",
              file=sys.stderr)
        for cls, selector, kind in sorted(set(missed))[:20]:
            print(f"  {cls} {selector}: {kind}", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())

"""Stand-ins for the nominal type descriptors an OS lacks, as Swift source for the pack.

plan_types decides which descriptors the pack answers and with what; emit writes the source, and
the linker publishes each missing name off the compiler's own descriptor. Only the types in
IMPLEMENTED are built here for the SDK-planned pack (mkshim.py --forwards-only): they have
storage and conformances an app depends on, which the empty stand-ins the phone writes
(shim/ondevice/mklayer_standin.c) cannot give. Every other nominal type descriptor is the phone's.
"""
import bisect
import os
import re
import subprocess
import sys

# A nominal type descriptor's symbol ends in the kind of thing it describes and then Mn.
DESCRIPTOR = re.compile(r"^_?\$s.*(?P<kind>[VOC])Mn$")
# `(extension in UIKit):__C.UIView.ReservedRegion` -- a use of the type elsewhere does not spell
# the extension, so it comes off before matching.
EXTENSION_IN = re.compile(r"^\(extension in [A-Za-z0-9_]+\):")
BODY = {"V": "{}", "O": "{ case a, b }", "C": "{}"}
# A conformance's symbol: the witness table the runtime reads, or the descriptor it builds one from.
CONFORMANCE = re.compile(r"^_?\$s.*(?:WP|Mc)$")
# `protocol witness table for Swift.UInt128 : Swift.Hashable in Swift`. Read off the full
# demangling, not the compact one, which drops the protocol.
CONFORMS = re.compile(r"\bfor (?:<.*?> )?(?P<type>.+?) : (?P<protocol>[\w.]+) in [\w.]+$")

# The types the app can reach, written out with the storage and conformances the real ones have.
# The layout is measured on a machine that has the type -- MemoryLayout<UInt128> is size 16,
# stride 16, align 16 -- because two UInt64 fields give that only once the alignment is stated.
#
# "protocols" is what the written-out body satisfies, which is what a plan from an SDK is limited
# to: the SDK lists every conformance the real type has -- UInt128 has twenty -- and an empty
# stand-in declared BinaryInteger does not compile. A plan from an app's gap is not limited by it,
# since the app imports only the conformances it uses; these lists are the ones the Goodnotes pack
# publishes, so the two plans agree there.
IMPLEMENTED = {
    "Swift.UInt128": {
        "params": 0,
        "protocols": ["Swift.Hashable"],
        "attributes": "@_alignment(16) @frozen ",
        "body": [
            "public var _low: Swift.UInt64",
            "public var _high: Swift.UInt64",
            "public init(_low: Swift.UInt64, _high: Swift.UInt64) {",
            "\tself._low = _low",
            "\tself._high = _high",
            "}",
        ],
    },
    # The two Liquid Glass button styles. Written out for their conformance rather than their
    # size: a zero conformance descriptor is not inert -- the app hands it to
    # swift_getWitnessTable itself, gets a null table back and the first protocol call through it
    # branches to a small address. A style's whole job is makeBody, so forwarding to a plain
    # Button is a real fallback and not a blank: the button still draws and still fires, without
    # the glass. Neither type has stored properties to get wrong.
    "SwiftUI.GlassButtonStyle": {
        "params": 0,
        "protocols": ["SwiftUI.PrimitiveButtonStyle"],
        "attributes": "",
        "imports": ["SwiftUI"],
        "body": [
            "public func makeBody(configuration: Configuration) -> some SwiftUI.View {",
            "\tSwiftUI.Button(action: configuration.trigger) { configuration.label }",
            "}",
        ],
    },
    # A modifier's whole job is body(content:), so handing the content straight back is the
    # fallback the app would have had on this OS: the view renders, the modifier does nothing.
    # _TaskModifier2 and _TaskValueModifier2 attach an async task, which is invisible when skipped,
    # and both are resilient, so an app sizes them from their metadata and needs no storage here.
    "SwiftUI._TaskModifier2": {
        "params": 0,
        "protocols": ["SwiftUI.ViewModifier"],
        "attributes": "",
        "imports": ["SwiftUI"],
        "body": ["public func body(content: Content) -> some SwiftUI.View { content }"],
    },
    "SwiftUI._TaskValueModifier2": {
        "params": 1,
        "protocols": ["SwiftUI.ViewModifier"],
        "attributes": "",
        "imports": ["SwiftUI"],
        "body": ["public func body(content: Content) -> some SwiftUI.View { content }"],
    },
    # Except this one: it is @frozen { tag: TagValue; includeOptional: Bool }, and the SDK's
    # tag(_:includeOptional:) is emitted into the app, which writes those fields inline. Empty, the
    # stand-in made every container of it shorter than the app's own layout -- a
    # ModifiedContent<_, _TagTraitWritingModifier<V>> laid out by SwiftUI ended before the app's
    # store did. So it has the SDK's fields and requirement, and tags the content with the tag
    # this OS has: the value itself, and its Optional too, which is what includeOptional asks for
    # -- the trait is keyed by the tag's type, so the two coexist.
    "SwiftUI._TagTraitWritingModifier": {
        "params": 1,
        "protocols": ["SwiftUI.ViewModifier"],
        "attributes": "",
        "generics": "<A0: Swift.Hashable>",
        "imports": ["SwiftUI"],
        "body": ["public let tag: A0",
                 "public let includeOptional: Swift.Bool",
                 "@SwiftUI.ViewBuilder",
                 "public func body(content: Content) -> some SwiftUI.View {",
                 "\tif includeOptional { content.tag(tag).tag(Swift.Optional(tag)) }",
                 "\telse { content.tag(tag) }",
                 "}"],
    },
    # A container holds content this stand-in has no storage for, so the honest body is empty.
    # Blank where there would have been glass, instead of a null witness table.
    "SwiftUI.GlassEffectContainer": {
        "params": 1,
        "protocols": ["SwiftUI.View"],
        "attributes": "",
        "imports": ["SwiftUI"],
        "body": ["public var body: some SwiftUI.View { SwiftUI.EmptyView() }"],
    },
    # Codable over a type with no stored properties: the synthesised witnesses encode and decode
    # nothing, which is what a report this OS never produced contains anyway.
    "MetricKit.MetricReport": {"params": 0, "protocols": ["Swift.Decodable", "Swift.Encodable"],
                               "attributes": "", "body": []},
    "MetricKit.DiagnosticReport": {"params": 0,
                                   "protocols": ["Swift.Decodable", "Swift.Encodable"],
                                   "attributes": "", "body": []},
    # Equatable over an empty struct is synthesised to "always equal", which is not a guess: two
    # values of a zero-byte type really are indistinguishable.
    "StoreKit.Transaction.Offer.PaymentMode": {"params": 0, "protocols": ["Swift.Equatable"],
                                               "attributes": "", "body": []},
    # These two are known to the app only by their metadata accessor and their conformance, never
    # by a nominal type descriptor, so plan_types synthesises the descriptor symbol to hang them
    # on and publishes the Ma and the Mc that are actually imported.
    "SwiftUI.GlassProminentButtonStyle": {
        "params": 0,
        "protocols": ["SwiftUI.PrimitiveButtonStyle"],
        "attributes": "",
        "imports": ["SwiftUI"],
        "body": [
            "public func makeBody(configuration: Configuration) -> some SwiftUI.View {",
            "\tSwiftUI.Button(action: configuration.trigger) { configuration.label }",
            "\t\t.buttonStyle(.borderedProminent)",
            "}",
        ],
    },
    "MetricKit.CallStackTree": {"params": 0, "protocols": ["Swift.Encodable"], "attributes": "",
                                "body": []},
    # Swift.DiscontiguousSlice and its Index were written out here as an empty collection, the
    # only valid one while the members that fill a slice were stubs. They are a hand-written
    # forward now, shim/forwards/range_set.swift, with RangeSet and real storage.
}
# Must stay the -module-name mkshim compiles the generated sources with: the stand-in's own symbol
# is computed from it.
MODULE = "osliftforwards"
# One word per declaration, so nothing in the symbol repeats and nothing is word-substituted.
NAME = "oslifttype{}"


def demangle(syms, compact=True):
    syms = list(syms)
    if not syms:
        return {}
    p = subprocess.run(["xcrun", "swift-demangle", *(["--compact"] if compact else [])],
                       input="\n".join(syms), capture_output=True, text=True)
    out = p.stdout.splitlines()
    return dict(zip(syms, out)) if len(out) == len(syms) else {}


def _global_symbols(obj):
    out = subprocess.run(["nm", "-gU", obj], capture_output=True, text=True).stdout
    return {l.split()[-1] for l in out.splitlines() if l.split()}


def components(demangled):
    m = re.match(r"^nominal type descriptor for (.*)$", demangled or "")
    if not m:
        return None
    return EXTENSION_IN.sub("", m.group(1)).split(".")


def _arguments(text, i):
    """text[i] is '<'; returns (the top-level arguments, the index past the matching '>')."""
    i += 1
    depth, start, args, in_where = 1, i, [], False
    while i < len(text):
        c = text[i]
        # A constrained extension prints its signature in the brackets -- `Bindable<A where
        # A: AnyObject, A: Observation.Observable>` -- and the commas after `where` separate
        # requirements, not arguments (mklayer_standin.c's count_args does the same).
        if depth == 1 and text.startswith(" where ", i):
            in_where = True
        if c == "," and depth == 1 and in_where:
            i += 1
            continue
        if c in "<{":
            depth += 1
        elif c == "}":
            depth -= 1
        elif c == ">":
            depth -= 1
            if depth == 0:
                args.append(text[start:i])
                return args, i + 1
        elif c == "," and depth == 1:
            args.append(text[start:i])
            start = i + 1
        i += 1
    return args, i


def shape_in(use, comps):
    """The arguments a spelled-out use gives each level of `comps`, or None if it is not in it.

    A nested type's parameters belong to the level that declared them, so every level is
    collected and the caller adds them up. Of the type's occurrences in the use, the one with the
    most: a member's owner is printed without its arguments, so in `X.init(A) -> X<A>` the first
    X says nothing and the second says one.
    """
    best = None
    for m in re.finditer(re.escape(comps[0]) + r"\b", use):
        i, levels = m.start(), []
        for k, c in enumerate(comps):
            if not use.startswith(c, i):
                break
            i += len(c)
            if i < len(use) and use[i] == "<":
                args, i = _arguments(use, i)
                levels.append(args)
            else:
                levels.append([])
            if k + 1 == len(comps):
                if best is None or sum(map(len, levels)) > sum(map(len, best)):
                    best = levels
                break
            if not use.startswith(".", i):
                break
            i += 1
    return best


def measure(sym, comps, names):
    """(parameters, is a pack) for a descriptor, or None.

    The largest argument list wins: a type can be named without its arguments -- as the owner of a
    member -- and that use says nothing about how many it has.
    """
    found, params, pack = False, 0, False
    for other, use in names.items():
        if other == sym:
            continue
        levels = shape_in(use, comps)
        if levels is None:
            continue
        found = True
        n = sum(len(a) for a in levels)
        if n >= params:
            params = n
            pack = any("Pack{" in a or a.startswith("each ") for lv in levels for a in lv)
    return (params, pack) if found else None


def bare(name):
    """`Charts.LinePlot<A>` -> `Charts.LinePlot`, `DiscontiguousSlice<A>.Index` -> ...Index.

    plan_types keys a type by its dotted name with no arguments, so a conformance keyed with them
    could never be found beside it. That is why only a non-generic type has ever been written out:
    the lookup silently missed every generic one.
    """
    out, depth = [], 0
    for ch in name:
        if ch == "<" or ch == "{":
            depth += 1
        elif ch == ">" or ch == "}":
            depth -= 1
        elif depth == 0:
            out.append(ch)
    return "".join(out)


def conformances(missing):
    """{the type's qualified name: [(protocol, the symbol to publish)]} for the missing ones."""
    out = {}
    candidates = sorted(s for s in missing if CONFORMANCE.match(s))
    for sym, text in demangle(candidates, compact=False).items():
        m = CONFORMS.search(text.strip())
        if m:
            out.setdefault(bare(m.group("type")), []).append((m.group("protocol"), sym))
    return out


def plan_types(missing, answered=(), names=None, arity=None, requirements=None, only=None):
    """({symbol: spec}, [symbols whose shape nothing in the app spells out]).

    `arity` is {descriptor: (generic parameters, whether one is a pack)} as an SDK's symbol graph
    states it. Given that, nothing is measured and only descriptors are demangled: measure()
    compares every descriptor with every other name, which over an SDK's few hundred thousand
    symbols does not finish, and a type's conformances are limited to the protocols its
    written-out body declares -- see IMPLEMENTED. `requirements` is {descriptor: [[parameter
    index, protocol descriptor]] or None} from the same graph: the requirements that add a key
    argument, which the stand-in has to declare too, and None where their order is not certain,
    which leaves the type unwritten rather than written with the wrong number of arguments.
    `only` limits the plan to these qualified type names.
    """
    missing = set(missing)
    # A type the app knows only by its metadata accessor can still be written out, as long as we
    # have a body for it. The descriptor is ours to emit and nothing imports it, so there is
    # nothing to publish it as -- but its Ma and its conformances are exactly what the app is
    # missing. Without this, an entry for such a type is never reached and reads as a fix that
    # does nothing.
    candidates = {s[:-2] + "Mn" for s in missing if s.endswith("Ma")}
    synthetic = {s for s in candidates if s not in missing and DESCRIPTOR.match(s)}
    if names is None:
        names = demangle(sorted(missing | synthetic) if arity is None else
                         sorted({s for s in missing if DESCRIPTOR.match(s)} | synthetic))
    synthetic = {s for s in synthetic
                 if components(names.get(s)) and ".".join(components(names[s])) in IMPLEMENTED}

    wanted = sorted({s for s in missing if DESCRIPTOR.match(s) and s not in answered} | synthetic)
    if only is not None:
        wanted = [s for s in wanted
                  if components(names.get(s)) and ".".join(components(names[s])) in only]
    if not wanted:
        return {}, []
    members = {}
    if arity is None:
        conforms = conformances(missing)
    else:
        # A conformance's symbol begins with its type's mangling, so the ones that can matter are
        # found by prefix rather than by demangling every conformance the SDK has.
        bases = tuple(s[:-2] for s in wanted)
        conforms = conformances(s for s in missing if s.startswith(bases) and CONFORMANCE.match(s))
        # A type the graphs do not declare -- an underscored one, which the extractor leaves out,
        # like SwiftUI._TaskModifier2 -- has no stated shape. Its own members spell it with its
        # arguments, so it is measured from those, as an app's gap would have measured it.
        unstated = [s for s in wanted if s not in arity]
        if unstated:
            ordered = sorted(missing)
            for sym in unstated:
                i = bisect.bisect_left(ordered, sym[:-2])
                while i < len(ordered) and ordered[i].startswith(sym[:-2]):
                    if ordered[i] != sym:
                        members.setdefault(sym, []).append(ordered[i])
                    i += 1
            spelled = demangle(sorted({m for ms in members.values() for m in ms}))
            members = {sym: {m: spelled[m] for m in ms if m in spelled}
                       for sym, ms in members.items()}
    plan, unmeasured = {}, []
    for sym in wanted:
        comps = components(names.get(sym))
        if not comps:
            unmeasured.append(sym)
            continue
        if arity is None:
            m = measure(sym, comps, names)
        else:
            m = arity.get(sym) or measure(sym, comps, members.get(sym, {}))
        if m is None:
            unmeasured.append(sym)
            continue
        params, pack = m
        base = sym[:-2]
        name = ".".join(comps)
        stated = (requirements or {}).get(sym, [])
        if stated is None and "generics" not in IMPLEMENTED.get(name, {}):
            unmeasured.append(sym)
            continue
        conform = sorted(conforms.get(name, [])) if name in IMPLEMENTED else []
        if arity is not None:
            conform = [(p, s) for p, s in conform if p in IMPLEMENTED[name]["protocols"]]
        if params:
            # A generic type's conformance is only ever imported as its descriptor: a client asks
            # swift_getWitnessTable for each instantiation's table, and swiftc emits no reference
            # to the table pattern (WP) of a generic type, frozen or not. The SDK exports the
            # pattern all the same, but no app can have a slot for it to bind a table into.
            conform = [(p, s) for p, s in conform if not s.endswith(WITNESS_TABLE)]
        plan[sym] = {"kind": DESCRIPTOR.match(sym).group("kind"), "params": params, "pack": pack,
                     "name": name, "requirements": stated or [],
                     # The accessor and the record itself, where the app imports them: every form
                     # is published off the one stand-in so they agree as the originals did.
                     "also": [base + suf for suf in ("Ma", "N") if base + suf in missing],
                     # Only for a type written out properly: a conformance declared on an empty
                     # stand-in would be a witness table over a type of the wrong size.
                     "conforms": conform}
        if name in IMPLEMENTED and IMPLEMENTED[name]["params"] != params:
            raise SystemExit(f"{name} is implemented for {IMPLEMENTED[name]['params']} generic "
                             f"parameter(s) but is planned with {params}")
    # A stand-in is planned off the nominal type descriptor, so an IMPLEMENTED entry for a type
    # whose Mn this app does not import is never reached. Said out loud, because the entry looks
    # like a fix and behaves like a comment.
    unreached = sorted(set(IMPLEMENTED) - {spec["name"] for spec in plan.values()})
    for name in unreached:
        print(f"  {name} is written out in typegen.IMPLEMENTED but no Mn for it is missing here, "
              f"so nothing uses that entry", file=sys.stderr)
    return plan, unmeasured


def emit(out_dir, plan):
    """([sources], [(symbol built, name to publish it as)], [conformances to resolve off the obj])."""
    if not plan:
        return [], [], []
    L = ["// Generated by tools/typegen.py -- a stand-in for each nominal type descriptor this OS",
         "// does not have. Do not edit.",
         "//",
         "// Each one has the generic shape the app's own names supply arguments for and nothing",
         "// else; the missing name is published off it by the linker. Measured, not assumed: see",
         "// tools/typegen.py for where each shape was read from.",
         ""]
    # The protocols a stand-in's parameters are constrained to, by name, and the modules that
    # declare them.
    protocol_names = {}
    for sym, text in demangle(sorted({p for spec in plan.values()
                                      for _i, p in spec["requirements"]})).items():
        m = re.match(r"^protocol descriptor for (.*)$", text)
        if not m:
            sys.exit(f"{sym} does not demangle as a protocol descriptor: {text}")
        protocol_names[sym] = m.group(1)
    # A type written out for its conformance needs the framework that declares the protocol.
    imports = sorted({m for spec in plan.values()
                      for m in IMPLEMENTED.get(spec["name"], {}).get("imports", ())} |
                     {n.split(".")[0] for n in protocol_names.values()} - {"Swift"})
    if imports:
        L += [f"import {m}" for m in imports] + [""]
    # A type the app imports as a member of another one -- DiscontiguousSlice.Index -- has to be
    # emitted inside it, not beside it. A flat stand-in would mangle as a member of this module
    # and the parent chain the app's symbol spells out would be wrong, so the alias would name a
    # symbol nothing imports.
    nested = {}
    for sym, spec in plan.items():
        parent = IMPLEMENTED.get(spec["name"], {}).get("nested_in")
        if parent:
            nested.setdefault(parent, []).append((sym, spec))
    nested_syms = {sym for kids in nested.values() for sym, _spec in kids}
    for parent in nested:
        if parent not in {spec["name"] for spec in plan.values()}:
            sys.exit(f"a stand-in is nested in {parent}, which this app does not import")

    aliases, wanted_conformances = [], []
    for i, (sym, spec) in enumerate(sorted(plan.items())):
        name = NAME.format(i)
        if sym in nested_syms:
            continue  # emitted inside its parent, below
        written = IMPLEMENTED.get(spec["name"]) or {}
        if "generics" in written:
            # Spelled out where the type carries a constraint of its own, which is what makes a
            # conformance to it unconditional: `struct S<A: P>: Q` is not the same shape as
            # `extension S: Q where A: P`.
            generics = written["generics"]
        elif spec["params"]:
            # Constrained as the real type is, so swiftc gives the descriptor the same key
            # arguments: each requirement adds a witness table the app passes after the metadata.
            each = "each " if spec["pack"] else ""
            bound = {i: f": {protocol_names[p]}" for i, p in spec["requirements"]}
            generics = "<" + ", ".join(f"{each}A{j}{bound.get(j, '')}"
                                       for j in range(spec["params"])) + ">"
        else:
            generics = ""
        decl = {"V": "struct", "O": "enum", "C": "class"}[spec["kind"]]
        # The declarations of any types the app imports as members of this one, placed in its
        # body so their manglings carry it as their parent.
        inner = []
        for child_sym, child_spec in sorted(nested.get(spec["name"], [])):
            child = IMPLEMENTED[child_spec["name"]]
            child_name = child_spec["name"].split(".")[-1]
            child_decl = {"V": "struct", "O": "enum", "C": "class"}[child_spec["kind"]]
            inner += [f'// {child_spec["name"]}, a member of the type below.',
                      f'{child["attributes"]}public {child_decl} {child_name}'
                      f'{child.get("inherits", "")} {{'.replace("  ", " "),
                      *[f"\t{line}" for line in child["body"]],
                      "}"]
        written = IMPLEMENTED.get(spec["name"])
        if written and written.get("conformances"):
            # A conditional conformance has to come from a constrained extension. Declaring the
            # constraint on the type instead -- `struct S<A: P>: Q` -- emits an *unconditional*
            # conformance, and the app asks for `<A where A: P> S<A> : Q`: it passes a witness
            # table as the instantiation argument for exactly that requirement, so a descriptor
            # that declares none is the wrong shape. Compiled both ways and demangled to be sure.
            L += [f'// {spec["name"]}, written out: the app can reach this one.',
                  f'{written["attributes"]}public {decl} {name}{generics} {{'.replace("  ", " "),
                  *[f"\t{line}" for line in inner],
                  *[f"\t{line}" for line in written["body"]],
                  "}"]
            # Once per protocol: the app can import both the descriptor and the table of one
            # conformance, and they come from the same declaration.
            for protocol in dict.fromkeys(p for p, _s in spec["conforms"]):
                rule = written["conformances"].get(protocol)
                if not rule:
                    sys.exit(f"{spec['name']} is written out but says nothing about conforming "
                             f"to {protocol}, which this app asks for")
                clause = f' where {rule["where"]}' if rule.get("where") else ""
                L += [f"extension {name}: {protocol}{clause} {{",
                      *[f"\t{line}" for line in rule["body"]],
                      "}"]
        elif written:
            # `inherits` is spelled out where the protocol the app imports a conformance to is
            # not the one the declaration has to name -- an Index has to be Comparable for
            # Collection to accept it, while the conformance the app reads is the Equatable one.
            protocols = list(dict.fromkeys(p for p, _s in spec["conforms"]))
            inherits = written.get("inherits", (": " + ", ".join(protocols)) if protocols else "")
            L += [f'// {spec["name"]}, written out: the app can reach this one.',
                  f'{written["attributes"]}public {decl} {name}{generics} {inherits} {{'.replace(
                      "  ", " "),
                  *[f"\t{line}" for line in inner],
                  *[f"\t{line}" for line in written["body"]],
                  "}"]
        else:
            L += [f'// {spec["name"]}',
                  f'public {decl} {name}{generics} {BODY[spec["kind"]]}']
        ours = f"_$s{len(MODULE)}{MODULE}{len(name)}{name}{spec['kind']}"
        # The parent first, then anything emitted inside it, whose own symbols hang off the
        # parent's prefix the way the app's do.
        shapes = [(sym, spec, ours, name)]
        for child_sym, child_spec in sorted(nested.get(spec["name"], [])):
            child_name = child_spec["name"].split(".")[-1]
            child_ours = f"{ours}{len(child_name)}{child_name}{child_spec['kind']}"
            shapes.append((child_sym, child_spec, child_ours, child_name))
        for a_sym, a_spec, a_ours, a_name in shapes:
            aliases.append((a_ours + "Mn", a_sym))
            for other in a_spec["also"]:
                aliases.append((a_ours + other[len(a_sym) - 2:], other))
            for protocol, target in a_spec["conforms"]:
                wanted_conformances.append({"standin": a_name, "type": a_spec["name"],
                                            "protocol": protocol, "target": target,
                                            "metadata": a_ours + "N"})
    L.append("")
    path = os.path.join(out_dir, "standin_types.swift")
    with open(path, "w") as f:
        f.write("\n".join(L))
    return [path], aliases, wanted_conformances


def resolve_conformances(obj, wanted):
    """([(the conformance built, the name to publish it as)], [the ones not built]).

    Matched by demangling, not by predicting the mangling, which substitutes repeated words.
    """
    ours = sorted(s for s in _global_symbols(obj) if CONFORMANCE.match(s))
    # Keyed by the kind as well as the pair: a conformance builds both a witness table and a
    # descriptor, they are different records, and the app imports whichever one it reads.
    built = {}
    for sym, text in demangle(ours, compact=False).items():
        m = CONFORMS.search(text.strip())
        if m:
            # bare() for the same reason as in conformances(): a generic conformance demangles as
            # `oslifttype3<A>` and the row that wants it says `oslifttype3`, so without this every
            # generic conformance is built and then silently never published.
            built[(bare(m.group("type")).split(".")[-1], m.group("protocol"), sym[-2:])] = sym
    found, unmatched = [], []
    for row in wanted:
        ours_sym = built.get((row["standin"], row["protocol"], row["target"][-2:]))
        if ours_sym:
            found.append((ours_sym, row["target"]))
        else:
            unmatched.append(row)
    return found, unmatched


def unpublished(row):
    return f"{row['type']} : {row['protocol']} ({row['target'][-2:]})  for {row['target']}"


# A conformance the app imports as the table itself, rather than as the descriptor to build one
# from. Only this kind can be answered by writing a word into the app's slot.
WITNESS_TABLE = "WP"


def emit_conformance_binds(out_dir, arch, rows, protocol_symbols):
    """([source], [why not]) -- the rows a witness table can be had for, as C the binder reads.

    swiftc emits no static witness table for a conformance to a resilient protocol, only the
    witnesses and a descriptor naming them, so a conformance cannot be published under the app's
    name by the linker. The runtime will build one from the stand-in's own conformance, though, and
    the app's reference is a __got slot like any other, so what it builds is written into that slot
    at load -- and built against this OS's protocol descriptor rather than the SDK's.
    """
    usable, why_not = [], []
    for row in rows:
        if not row["target"].endswith(WITNESS_TABLE):
            why_not.append(f"{unpublished(row)}: the app imports the descriptor, not the table")
        elif row["protocol"] not in protocol_symbols:
            why_not.append(f"{unpublished(row)}: this OS has no protocol {row['protocol']}")
        else:
            usable.append(row)
    if not usable:
        return [], why_not
    L = ["// Generated by tools/typegen.py -- do not edit.",
         "//",
         "// One row per conformance the app imports as a witness table that this OS has none of.",
         "// The name is a data stub in this shim, which is what makes the app's slot findable: dyld",
         "// binds the slot to an address of ours, and the binder replaces that word with the table",
         "// the runtime builds from the stand-in type's own conformance to the same protocol.",
         "",
         "typedef struct {",
         "\tvoid *anchor;",
         "\tconst char *name;",
         "\tconst char *metadata;",
         "\tconst char *protocol;",
         "} OsliftConformance;",
         "",
         "void oslift_bind_conformances(const OsliftConformance *table, unsigned count);",
         ""]
    for i, row in enumerate(usable):
        L.append(f'extern char oslift_conformance_anchor{i}[] __asm__("{row["target"]}");')
    L += ["", "static const OsliftConformance oslift_conformances[] = {"]
    for i, row in enumerate(usable):
        L += [f'\t{{oslift_conformance_anchor{i}, "{row["type"]} : {row["protocol"]}",',
              f'\t "{row["metadata"].lstrip("_")}", "{protocol_symbols[row["protocol"]].lstrip("_")}"}},']
    L += ["};", "",
          "__attribute__((constructor)) static void oslift_install_conformances(void) {",
          "\toslift_bind_conformances(oslift_conformances,",
          "\t    sizeof oslift_conformances / sizeof *oslift_conformances);",
          "}", ""]
    path = os.path.join(out_dir, f"conformance_binds.{arch}.c")
    with open(path, "w") as f:
        f.write("\n".join(L))
    return [path], why_not


def emit_alias_list(out_dir, aliases):
    """The linker's -alias_list file: one `built published` pair per line."""
    path = os.path.join(out_dir, "aliases.txt")
    with open(path, "w") as f:
        f.write("".join(f"{a} {b}\n" for a, b in aliases))
    return path


def check(obj, aliases):
    """The symbols an alias is built from that the object does not define."""
    have = _global_symbols(obj)
    return [a for a, _ in aliases if a not in have]

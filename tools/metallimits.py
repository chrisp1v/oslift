#!/usr/bin/env python3
"""usage: metallimits.py [--sdk <iPhoneOS.sdk>] [--floor 15.0] [--out shim/metal_limits.h]

The newest shader library each iOS version loads, as a table the shim and the on-device downgrade
both read, so neither carries one OS's numbers as constants.

A .metallib records, per function, an AIR deployment target and a Metal language version (the
VERS tag), and the AIR module behind it names its version again in its LLVM triple
(air64_v26-apple-ios17.0.0). The container header has a format version and the OS it was built
for. Every one of those is a property of the OS the library was compiled for, and a device answers
"incompatible with this OS" to anything newer.

Two sources, and neither is assumed from the other:

  * the language version comes from the SDK, which states it: each MTLLanguageVersion carries
    API_AVAILABLE(ios(X.Y)) in MTLLibrary.h;
  * the rest is measured, by compiling a one-line kernel with -mios-version-min at every iOS version
    the Metal headers name and reading the result back. Which AIR version an OS speaks is written
    nowhere -- 17.0 is AIR 2.6 only because that is what the compiler emits for it.

The compile is also the check on the first source: its default language for an OS has to be the
newest one the header makes available there, or one of the two is wrong and this stops rather than
writing a table that disagrees with itself.

Run once per SDK. The output is committed; nothing at build time regenerates it.
"""
import argparse, os, re, struct, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

LANGUAGE = re.compile(r"MTLLanguageVersion(\d+)_(\d+)\s+(API_AVAILABLE|API_DEPRECATED)\((.*?)\)\s*=",
                      re.S)
IOS = re.compile(r"\bios\(\s*(\d+)\.(\d+)")
TRIPLE = re.compile(rb"air64_v(\d+)-apple-ios(\d+)\.(\d+)\.(\d+)")
KERNEL = ("kernel void k(device float *a [[buffer(0)]], uint i [[thread_position_in_grid]]) "
          "{ a[i] += 1.0f; }\n")

# Header fields, as metal_language.x reads them: the container format at 8, the OS at 12 and 14.
CONTAINER_AT, OS_MAJOR_AT, OS_MINOR_AT = 8, 12, 14


def sdk_path(given):
    if given:
        return given
    return subprocess.run(["xcrun", "--show-sdk-path", "--sdk", "iphoneos"], capture_output=True,
                          text=True, check=True).stdout.strip()


def languages(sdk):
    """(major, minor) -> the iOS version that introduced it, for every language the SDK offers."""
    path = os.path.join(sdk, "System/Library/Frameworks/Metal.framework/Headers/MTLLibrary.h")
    out = {}
    for major, minor, kind, args in LANGUAGE.findall(open(path).read()):
        ios = IOS.search(args)
        # A deprecated version (1.0, removed in 16.0) is never the newest one anything offers.
        if ios and kind == "API_AVAILABLE":
            out[(int(major), int(minor))] = (int(ios.group(1)), int(ios.group(2)))
    if not out:
        sys.exit(f"no MTLLanguageVersion availability in {path}")
    return out


def candidate_versions(sdk, floor):
    """Every iOS version the Metal headers name, and the .0 of each major among them, from the
    floor up. Only majors that exist: iOS went from 18 to 26, and the compiler quietly reads
    -mios-version-min=19.0 as 26.0."""
    headers = os.path.join(sdk, "System/Library/Frameworks/Metal.framework/Headers")
    seen = set()
    for name in os.listdir(headers):
        if name.endswith(".h"):
            for m in IOS.finditer(open(os.path.join(headers, name), errors="replace").read()):
                seen.add((int(m.group(1)), int(m.group(2))))
    seen = {v for v in seen if v >= floor}
    seen |= {(major, 0) for major, _ in seen}
    return sorted(seen)


def newest_language(langs, version):
    return max(lang for lang, since in langs.items() if since <= version)


def measure(version, tmp):
    """What the compiler writes for a library deployed to `version`."""
    src = os.path.join(tmp, "k.metal")
    with open(src, "w") as f:
        f.write(KERNEL)
    out = os.path.join(tmp, f"k{version[0]}.{version[1]}.metallib")
    p = subprocess.run(["xcrun", "-sdk", "iphoneos", "metal",
                        f"-mios-version-min={version[0]}.{version[1]}", src, "-o", out],
                       capture_output=True, text=True)
    if p.returncode != 0:
        sys.exit(f"metal -mios-version-min={version[0]}.{version[1]} failed: {p.stderr[:400]}")
    buf = open(out, "rb").read()
    if buf[:4] != b"MTLB":
        sys.exit(f"{out}: not a metallib")
    container, os_major, os_minor = (struct.unpack_from("<H", buf, at)[0]
                                     for at in (CONTAINER_AT, OS_MAJOR_AT, OS_MINOR_AT))
    vers = set()
    i = buf.find(b"VERS")
    while i >= 0:
        if struct.unpack_from("<H", buf, i + 4)[0] == 8:
            vers.add(struct.unpack_from("<4H", buf, i + 6))
        i = buf.find(b"VERS", i + 4)
    triples = set(TRIPLE.findall(buf))
    if len(vers) != 1 or len(triples) != 1:
        sys.exit(f"{version}: expected one VERS and one triple, read {vers} and {triples}")
    (t_major, t_minor, l_major, l_minor), = vers
    (air, tri_major, tri_minor, _), = triples
    # The compiler raises the deployment target to what a language needs, silently: asking for
    # metal3.2 at 17.0 writes an 18.0 library. Measured at the default language that cannot
    # happen, but a library that says another OS than the one asked for is not this OS's.
    if (os_major, os_minor) != version or (int(tri_major), int(tri_minor)) != version:
        sys.exit(f"{version}: the compiler wrote OS {os_major}.{os_minor}, triple "
                 f"ios{int(tri_major)}.{int(tri_minor)}")
    if int(air) != t_major * 10 + t_minor:
        sys.exit(f"{version}: triple air64_v{int(air)} disagrees with VERS {t_major}.{t_minor}")
    return {"target": (t_major, t_minor), "language": (l_major, l_minor),
            "container": container}


def toolchain_identity():
    p = subprocess.run(["xcrun", "-sdk", "iphoneos", "metal", "--version"], capture_output=True,
                       text=True)
    first = (p.stdout or p.stderr).strip().splitlines()
    return first[0] if first else "unknown"


def emit(path, sdk, rows, folded, toolchain):
    L = ["// Generated by tools/metallimits.py; do not edit. Regenerate once per SDK.",
         "//",
         f"// SDK:       {os.path.basename(sdk)}",
         f"// Toolchain: {toolchain}",
         "//",
         "// The newest shader library each iOS version loads. The language column is the newest",
         "// MTLLanguageVersion the SDK makes available on that OS; the others were measured by",
         "// compiling a kernel at -mios-version-min and reading the library back. A version whose",
         "// numbers equal the row before it is folded into that row:"]
    for row, versions in folded:
        if versions:
            L.append(f"//   {row[0]}.{row[1]} also stands for "
                     + ", ".join(f"{v[0]}.{v[1]}" for v in versions))
    L += ["#ifndef OSLIFT_METAL_LIMITS_H",
          "#define OSLIFT_METAL_LIMITS_H",
          "",
          "#include <stddef.h>",
          "#include <stdint.h>",
          "",
          "struct oslift_metal_limits {",
          "\tuint16_t os_major, os_minor;",
          "\t// The VERS pair a function is deployed to, which is the AIR version.",
          "\tuint16_t target_major, target_minor;",
          "\tuint16_t language_major, language_minor;",
          "\t// The container format in the header, at offset 8.",
          "\tuint16_t container;",
          "\t// What the compiler writes into a module deployed to this row's OS.",
          "\tconst char *triple;",
          "};",
          "",
          "static const struct oslift_metal_limits oslift_metal_limits_table[] = {"]
    for (major, minor), m in rows:
        t, lang = m["target"], m["language"]
        triple = f"air64_v{t[0]}{t[1]}-apple-ios{major}.{minor}.0"
        L.append(f"\t{{{major}, {minor}, {t[0]}, {t[1]}, {lang[0]}, {lang[1]}, {m['container']}, "
                 f"\"{triple}\"}},")
    L += ["};",
          "",
          "// The row for a running OS: the newest one at or below it. NULL below the first row,",
          "// which this table does not describe -- answering with the oldest row there would let",
          "// through what that OS cannot load.",
          "static inline const struct oslift_metal_limits *oslift_metal_limits_for(unsigned major,",
          "                                                                       unsigned minor) {",
          "\tconst struct oslift_metal_limits *best = NULL;",
          "\tfor (size_t i = 0; i < sizeof oslift_metal_limits_table / sizeof *oslift_metal_limits_table;",
          "\t     i++) {",
          "\t\tconst struct oslift_metal_limits *row = &oslift_metal_limits_table[i];",
          "\t\tif (row->os_major < major || (row->os_major == major && row->os_minor <= minor)) {",
          "\t\t\tbest = row;",
          "\t\t}",
          "\t}",
          "\treturn best;",
          "}",
          "",
          "#endif",
          ""]
    with open(path, "w") as f:
        f.write("\n".join(L))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--sdk")
    # The tweak's own deployment target: no older OS runs the shim, so no row is needed for one.
    ap.add_argument("--floor", default="15.0")
    ap.add_argument("--out", default=os.path.join(ROOT, "shim", "metal_limits.h"))
    a = ap.parse_args()
    floor = tuple(int(x) for x in a.floor.split("."))
    sdk = sdk_path(a.sdk)
    langs = languages(sdk)

    rows, folded = [], []
    with tempfile.TemporaryDirectory(prefix="metallimits_") as tmp:
        for version in candidate_versions(sdk, floor):
            m = measure(version, tmp)
            want = newest_language(langs, version)
            if m["language"] != want:
                sys.exit(f"{version[0]}.{version[1]}: the compiler's default language is "
                         f"{m['language'][0]}.{m['language'][1]} but MTLLibrary.h makes "
                         f"{want[0]}.{want[1]} the newest there")
            if rows and rows[-1][1] == m:
                folded[-1][1].append(version)
                continue
            rows.append((version, m))
            folded.append((version, []))
            print(f"  iOS {version[0]}.{version[1]}: AIR {m['target'][0]}.{m['target'][1]}, "
                  f"language {m['language'][0]}.{m['language'][1]}, container {m['container']}")
    emit(a.out, sdk, rows, folded, toolchain_identity())
    print(f"{len(rows)} rows -> {os.path.relpath(a.out)}")


if __name__ == "__main__":
    main()

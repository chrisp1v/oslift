#!/usr/bin/env python3
"""usage: metaldowngrade.py <App.app> [--out build/oslift/metallibs]

Rebuilds every .metallib the device's Metal is too old to load, into one the shim serves in its
place. The app bundle is never written to.

The device does this itself now: shim/ondevice/metallib.c is this file in C, osliftmetal runs it
for every lifted app, and the shim looks for the result under a name taken from the input's bytes,
not at the path this writes. This stays as the reference the C port is checked against -- the two
write the same bytes for the same input and toolchain.

A .metallib records a deployment target and a language version per function, and the AIR module
behind them carries its own version in its LLVM triple. Rewriting those labels is not enough --
iOS 17 answers "image not loaded" -- because v27 AIR is a different bitcode, not a differently
labelled one. metal-opt has an --air-downgrade pass for exactly that, aimed by the undocumented
--downgrade-to-air-version at 2.6, which is air64-apple-ios17.0.0.

The downgraded modules will not go back into the original container. However self-consistent it was
made -- offsets, per-module sizes and sha256 hashes, labels and contiguous packing all agreed --
the compiler still answered "Compiler encountered an internal error". Linking them into a fresh
container works: on the device every pipeline builds.

What metallib cannot regenerate is reflection, which comes from the compiler frontend and is what
the app reads argument names out of. Nothing in a downgrade changes a signature, so the original's
reflection still describes these functions, and it is grafted back on in two pieces:

  * the per-function RFLT record, whose 8-byte payload is an offset relative to the blob, so it
    survives the blob moving as long as the blob is copied whole;
  * an RLST tag in the container's own tag list -- which follows the FUNCTION_LIST records, between
    them and PUBLIC_METADATA -- declaring the blob with an absolute offset and size.

The RLST is what makes the blob a section at all. Appending the bytes without it leaves a file
every tool reads as having no REFLECTION_LIST, and a library compiled for 17.0 by the host carries
one, so this is not a newer-OS-only field that could be left off.
"""
import argparse, os, struct, subprocess, sys, tempfile

BITCODE_WRAPPER_MAGIC = 0x0B17C0DE

FILE_SIZE_AT = 0x10
TABLE = {"function": (0x18, 0x20), "public": (0x28, 0x30), "private": (0x38, 0x40),
         "module": (0x48, 0x50)}

# What this OS will load. AGXMetalA13 reports the pair it wants when it refuses a function.
MAX_TARGET = (2, 6)
MAX_LANGUAGE = (3, 1)


def tool(name):
    path = subprocess.run(["xcrun", "--find", name], capture_output=True, text=True).stdout.strip()
    if not path:
        sys.exit(f"{name} not found; install the Metal toolchain")
    return path


def sections(buf):
    return {name: (struct.unpack_from("<Q", buf, off)[0], struct.unpack_from("<Q", buf, size)[0])
            for name, (off, size) in TABLE.items()}


def tags(buf, at, end):
    """(tag, offset, payload length) for each tag, and where the list ended. ENDT has no length."""
    out, i = [], at
    while i < end:
        tag = bytes(buf[i:i + 4])
        if tag == b"ENDT":
            out.append((tag, i, 0))
            return out, i + 4
        n = struct.unpack_from("<H", buf, i + 4)[0]
        out.append((tag, i, n))
        i += 6 + n
    return out, i


def records(buf, at):
    """(body offset, tags) per function, and where the records end. A record's length field
    counts from itself, so the record is [pos, pos + length) and its tags start at pos + 4."""
    count = struct.unpack_from("<I", buf, at)[0]
    pos, out = at + 4, []
    for _ in range(count):
        length = struct.unpack_from("<I", buf, pos)[0]
        out.append((pos + 4, tags(buf, pos + 4, pos + length)[0]))
        pos += length
    return count, out, pos


def name_of(buf, items):
    for tag, at, n in items:
        if tag == b"NAME":
            return bytes(buf[at + 6:at + 6 + n]).split(b"\0")[0].decode()
    return None


def tag_offsets(buf, tag, length):
    out, i = [], 0
    while True:
        i = buf.find(tag, i)
        if i < 0:
            return out
        if struct.unpack_from("<H", buf, i + 4)[0] == length:
            out.append(i + 6)
        i += 4


def too_new(data):
    for at in tag_offsets(data, b"VERS", 8):
        target = struct.unpack_from("<2H", data, at)
        language = struct.unpack_from("<2H", data, at + 4)
        if target[0] == MAX_TARGET[0] and target > MAX_TARGET:
            return True
        if language[0] == MAX_LANGUAGE[0] and language > MAX_LANGUAGE:
            return True
    return False


def reflection_of(buf):
    """The blob the container's RLST points at, falling back to whatever trails MODULE_LIST."""
    sec = sections(buf)
    _, _, end = records(buf, sec["function"][0])
    container, _ = tags(buf, end, sec["public"][0])
    for tag, at, n in container:
        if tag == b"RLST" and n == 16:
            off, size = struct.unpack_from("<2Q", buf, at + 6)
            return bytes(buf[off:off + size])
    at, size = sec["module"]
    return bytes(buf[at + size:])


# Where each function's module sits, from the OFFT record's third field. Scanning MODULE_LIST for
# the bitcode wrapper magic agrees, but only before the modules are replaced: downgraded bitcode
# contains those four bytes by chance, and a scan of the result finds twice as many as there are
# functions.
def module_offsets(buf):
    starts = [struct.unpack_from("<3Q", buf, at)[2] for at in tag_offsets(buf, b"OFFT", 24)]
    return starts if starts and starts == sorted(starts) else None


def extract_modules(buf, tmp):
    """Each function's AIR module, unwrapped out of its bitcode wrapper, as a file per module."""
    at, size = sections(buf)["module"]
    if at + size > len(buf):
        return None, "the module list runs past the end of the file"
    starts = module_offsets(buf)
    if not starts:
        return None, "could not read the module offsets out of the function list"
    paths = []
    for n, start in enumerate(starts):
        base = at + start
        magic, _, offset, bc_size, _ = struct.unpack_from("<5I", buf, base)
        if magic != BITCODE_WRAPPER_MAGIC:
            return None, f"module {n} has no bitcode wrapper"
        path = os.path.join(tmp, f"m{n:03d}.bc")
        with open(path, "wb") as f:
            f.write(buf[base + offset:base + offset + bc_size])
        paths.append(path)
    return paths, None


def graft(orig, new):
    """The original's reflection, declared, onto a relinked container that has none."""
    reflection = reflection_of(orig)
    if not reflection:
        return None, "the original has no reflection to graft"

    rflt = {}
    for _, items in records(orig, sections(orig)["function"][0])[1]:
        name = name_of(orig, items)
        for tag, at, n in items:
            if tag == b"RFLT":
                rflt[name] = bytes(orig[at:at + 6 + n])
    if not rflt:
        return None, "the original has no RFLT records"

    sec = sections(new)
    f_at, f_size = sec["function"]
    count, recs, rec_end = records(new, f_at)
    container, container_end = tags(new, rec_end, sec["public"][0])

    rebuilt, missing = bytearray(struct.pack("<I", count)), []
    for body, items in recs:
        endt = next(at for tag, at, _ in items if tag == b"ENDT")
        name = name_of(new, items)
        record = bytearray(new[body:endt])
        if name in rflt:
            record += rflt[name]
        else:
            missing.append(name or "?")
        record += b"ENDT"
        rebuilt += struct.pack("<I", len(record) + 4) + record
    if missing:
        return None, f"no reflection for {len(missing)} function(s): {', '.join(missing[:3])}"

    # The container's tag list, carrying over whatever it held and replacing its RLST with ours.
    kept = bytearray()
    for tag, at, n in container:
        if tag in (b"ENDT", b"RLST"):
            continue
        kept += new[at:at + 6 + n]
    rlst_at = len(kept) + 6
    kept += b"RLST" + struct.pack("<H", 16) + bytes(16) + b"ENDT"

    middle = rebuilt + kept
    shift = len(middle) - ((4 + f_size) + (container_end - rec_end))
    out = bytearray(new[:f_at]) + middle + bytearray(new[container_end:])

    struct.pack_into("<Q", out, TABLE["function"][1], len(rebuilt) - 4)
    for name in ("public", "private", "module"):
        struct.pack_into("<Q", out, TABLE[name][0], sec[name][0] + shift)
    end = sec["module"][0] + shift + sec["module"][1]
    if end != len(out):
        return None, f"the module list ends at 0x{end:x} but the file at 0x{len(out):x}"
    struct.pack_into("<2Q", out, f_at + len(rebuilt) + rlst_at, len(out), len(reflection))
    out += reflection
    struct.pack_into("<Q", out, FILE_SIZE_AT, len(out))
    return out, None


def downgrade(path, out_path, opt, linker):
    orig = bytearray(open(path, "rb").read())
    target = f"{MAX_TARGET[0]}.{MAX_TARGET[1]}"
    with tempfile.TemporaryDirectory(prefix="metaldown_") as tmp:
        modules, err = extract_modules(orig, tmp)
        if err:
            return err
        lowered = []
        for n, src in enumerate(modules):
            dst = f"{src[:-3]}.down.bc"
            p = subprocess.run([opt, "--air-downgrade", f"--downgrade-to-air-version={target}",
                                src, "-o", dst], capture_output=True, text=True)
            if p.returncode != 0 or not os.path.exists(dst) or not os.path.getsize(dst):
                return f"module {n} would not downgrade: {p.stderr.strip()[:120]}"
            lowered.append(dst)
        relinked = os.path.join(tmp, "relinked.metallib")
        p = subprocess.run([linker] + lowered + ["-o", relinked], capture_output=True, text=True)
        if p.returncode != 0:
            return f"the downgraded modules would not link: {p.stderr.strip()[:160]}"
        new = bytearray(open(relinked, "rb").read())

    out, err = graft(orig, new)
    if err:
        return err
    if too_new(out):
        return "the rebuilt library still records a version this OS will not take"
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(out)
    return None


def sections_of(objdump, path):
    out = subprocess.run([objdump, "--section-headers", path], capture_output=True,
                         text=True).stdout
    return {p[1] for p in (l.split() for l in out.splitlines()) if len(p) >= 4 and p[1].isupper()}


def function_names(nm, path):
    out = subprocess.run([nm, path], capture_output=True, text=True).stdout
    return sorted(line.split()[-1] for line in out.splitlines() if " T " in line)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("app")
    ap.add_argument("--out", default=os.path.join("build", "oslift", "metallibs"))
    a = ap.parse_args()

    objdump, opt, linker, nm = (tool("metal-objdump"), tool("metal-opt"), tool("metallib"),
                                tool("metal-nm"))
    rebuilt = skipped = failed = 0
    for root, _, files in os.walk(a.app):
        for name in sorted(files):
            if not name.endswith(".metallib"):
                continue
            path = os.path.join(root, name)
            rel = os.path.relpath(path, a.app)
            if not too_new(open(path, "rb").read()):
                print(f"  {rel}: already loadable, left alone")
                skipped += 1
                continue
            out_path = os.path.join(a.out, rel)
            err = downgrade(path, out_path, opt, linker)
            if err:
                print(f"  {rel}: {err}", file=sys.stderr)
                failed += 1
                continue
            # Reflection is what the app reads to find an argument by name, and a library missing
            # it fails only later, when something is drawn.
            lost = sections_of(objdump, path) - sections_of(objdump, out_path)
            before, after = function_names(nm, path), function_names(nm, out_path)
            if lost or before != after:
                detail = f"lost {sorted(lost)}" if lost else f"{len(before)} -> {len(after)}"
                print(f"  {rel}: rebuilt but {detail}", file=sys.stderr)
                failed += 1
                continue
            print(f"  {rel}: {len(after)} function(s) downgraded, relinked and reflection grafted")
            rebuilt += 1
    print(f"metallibs: {rebuilt} rebuilt, {skipped} already loadable, {failed} failed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())

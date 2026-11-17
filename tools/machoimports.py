#!/usr/bin/env python3
"""Read/rewrite the import table of a chained-fixups Mach-O.

  machoimports.py list      <macho>
  machoimports.py set       <macho> <ordinal> <symbol|@file>...  # repoint at a dylib ordinal
  machoimports.py weaken    <macho> <symbol|@file>...            # set weak_import
  machoimports.py weakdylib <macho> <name|@file>...              # -> LC_LOAD_WEAK_DYLIB
"""
import os
import struct
import sys

LC_DYLD_CHAINED_FIXUPS = 0x80000034
LC_LOAD_DYLIB, LC_LOAD_WEAK_DYLIB, LC_REEXPORT_DYLIB = 0xC, 0x80000018, 0x8000001F
LC_LOAD_UPWARD_DYLIB, LC_LAZY_LOAD_DYLIB = 0x80000023, 0x20
DYLIB_LCS = (LC_LOAD_DYLIB, LC_LOAD_WEAK_DYLIB, LC_REEXPORT_DYLIB,
             LC_LOAD_UPWARD_DYLIB, LC_LAZY_LOAD_DYLIB)
FAT_MAGIC, FAT_CIGAM = 0xCAFEBABE, 0xBEBAFECA
MACHO_MAGICS = (b"\xcf\xfa\xed\xfe", b"\xce\xfa\xed\xfe",
                b"\xca\xfe\xba\xbe", b"\xbe\xba\xfe\xca")

# imports_format -> (entry size, struct fmt, ordinal bits, name_offset shift)
# 1 DYLD_CHAINED_IMPORT:         u32  ord:8  weak:1 name:23
# 2 DYLD_CHAINED_IMPORT_ADDEND:  u32  ord:8  weak:1 name:23  + i32 addend
# 3 DYLD_CHAINED_IMPORT_ADDEND64:u64  ord:16 weak:1 res:15 name:32 + u64 addend
IMPORT_FORMATS = {1: (4, "<I", 8, 9), 2: (8, "<I", 8, 9), 3: (16, "<Q", 16, 32)}


def slices(buf):
    """[(slice_base, slice_size)] -- fat_arch is {cputype, cpusubtype, offset, size, align}."""
    if struct.unpack_from(">I", buf, 0)[0] in (FAT_MAGIC, FAT_CIGAM):
        n = struct.unpack_from(">I", buf, 4)[0]
        return [struct.unpack_from(">5I", buf, 8 + i * 20)[2:4] for i in range(n)]
    return [(0, len(buf))]


def is_macho(path):
    try:
        with open(path, "rb") as f:
            return f.read(4) in MACHO_MAGICS
    except OSError:
        return False


def bundle_machos(bundle):
    """The Mach-Os a bundle ships, its own executable first; a file yields just itself."""
    if os.path.isfile(bundle):
        yield bundle
        return
    exe = os.path.join(bundle, os.path.basename(bundle).rsplit(".", 1)[0])
    if os.path.isfile(exe):
        yield exe
    for sub in ("Frameworks", "PlugIns", "Extensions"):
        for dirpath, _, names in os.walk(os.path.join(bundle, sub)):
            for name in sorted(names):
                p = os.path.join(dirpath, name)
                if not os.path.islink(p) and os.path.isfile(p) and is_macho(p):
                    yield p


def load_cmds(buf, base):
    ncmds, = struct.unpack_from("<I", buf, base + 16)
    off = base + 32
    for _ in range(ncmds):
        cmd, size = struct.unpack_from("<II", buf, off)
        yield cmd, off, size
        off += size


def cstr(buf, at):
    return buf[at:buf.index(b"\0", at)].decode("utf-8", "replace")


def dylibs(buf, base):
    """1-based ordinal -> install name, in load-command order."""
    out, n = {}, 0
    for cmd, off, _size in load_cmds(buf, base):
        if cmd in DYLIB_LCS:
            n += 1
            noff, = struct.unpack_from("<I", buf, off + 8)
            out[n] = cstr(buf, off + noff)
    return out


def import_table(buf, base):
    """(fmt, [(index, entry_offset, ordinal, weak, name)])"""
    for cmd, off, _size in load_cmds(buf, base):
        if cmd != LC_DYLD_CHAINED_FIXUPS:
            continue
        # In a fat file each slice is a self-contained Mach-O, so dataoff is relative
        # to the slice base rather than the start of the file.
        dataoff, = struct.unpack_from("<I", buf, off + 8)
        cf = base + dataoff
        _, _, imp_off, sym_off, count, fmt, _ = struct.unpack_from("<7I", buf, cf)
        esize, efmt, obits, nshift = IMPORT_FORMATS[fmt]
        omask = (1 << obits) - 1
        out = []
        for i in range(count):
            eoff = cf + imp_off + i * esize
            raw, = struct.unpack_from(efmt, buf, eoff)
            ordinal = raw & omask
            weak = (raw >> obits) & 1
            name = cstr(buf, cf + sym_off + (raw >> nshift))
            # 0xFF/0xFFFF are dynamic-lookup/flat special ordinals, not real dylibs
            out.append((i, eoff, -1 if ordinal == omask else ordinal, weak, name))
        return fmt, out
    return None, []


def set_ordinal(buf, eoff, fmt, new):
    _esize, efmt, obits, _nshift = IMPORT_FORMATS[fmt]
    raw, = struct.unpack_from(efmt, buf, eoff)
    struct.pack_into(efmt, buf, eoff, (raw & ~((1 << obits) - 1)) | new)


def set_weak(buf, eoff, fmt):
    """weak_import sits just above the ordinal field, so its bit index is obits."""
    _esize, efmt, obits, _nshift = IMPORT_FORMATS[fmt]
    raw, = struct.unpack_from(efmt, buf, eoff)
    if raw & (1 << obits):
        return False
    struct.pack_into(efmt, buf, eoff, raw | (1 << obits))
    return True


def weaken_dylib(buf, off):
    cmd, = struct.unpack_from("<I", buf, off)
    if cmd != LC_LOAD_DYLIB:
        return False
    struct.pack_into("<I", buf, off, LC_LOAD_WEAK_DYLIB)
    return True


def argvals(args):
    """A literal list, except that @path reads one value per non-blank line."""
    out = []
    for a in args:
        if a.startswith("@"):
            with open(a[1:]) as f:
                out += [ln.strip() for ln in f if ln.strip() and not ln.startswith("#")]
        else:
            out.append(a)
    return out


def main():
    mode, path = sys.argv[1], sys.argv[2]
    buf = bytearray(open(path, "rb").read())
    dirty = False
    for base, _ in slices(buf):
        libs = dylibs(buf, base)
        if mode == "weakdylib":
            wanted, hit = set(argvals(sys.argv[3:])), []
            for cmd, off, _size in load_cmds(buf, base):
                if cmd not in DYLIB_LCS:
                    continue
                noff, = struct.unpack_from("<I", buf, off + 8)
                name = cstr(buf, off + noff)
                if name in wanted or name.rsplit("/", 1)[-1] in wanted:
                    hit.append(name)
                    dirty |= weaken_dylib(buf, off)
            print(f"slice @{base}: weak-linked {len(hit)}/{len(wanted)}")
            for n in sorted(wanted - set(hit)):
                print(f"  not a dependency: {n}")
            continue
        fmt, imps = import_table(buf, base)
        if fmt is None:
            print(f"slice @{base}: no LC_DYLD_CHAINED_FIXUPS")
            continue
        if mode == "weaken":
            wanted = set(argvals(sys.argv[3:]))
            hit = [x for x in imps if x[4] in wanted]
            n = sum(set_weak(buf, eoff, fmt) for _, eoff, _, _, _ in hit)
            dirty |= n > 0
            print(f"slice @{base}: weak_import set on {n}, already weak "
                  f"{len(hit) - n}, of {len(wanted)} requested")
            for s in sorted(wanted - {x[4] for x in hit}):
                print(f"  not imported: {s}")
        elif mode == "list":
            print(f"--- slice @{base}: imports_format={fmt} "
                  f"({len(libs)} dylibs, {len(imps)} imports) ---")
            for o, n in libs.items():
                print(f"  ordinal {o:3}: {n}")
            for i, _, o, w, n in imps:
                print(f"  import[{i}] ord={o}({libs.get(o, '?')}) weak={w} {n}")
        elif mode == "set":
            new, wanted = int(sys.argv[3]), set(argvals(sys.argv[4:]))
            if new not in libs:
                sys.exit(f"ordinal {new} is not a dylib in slice @{base}")
            hit = [x for x in imps if x[4] in wanted]
            for _i, eoff, _o, _w, _n in hit:
                set_ordinal(buf, eoff, fmt, new)
                dirty = True
            print(f"slice @{base}: repointed {len(hit)}/{len(wanted)} -> {new} ({libs[new]})")
            for n in sorted(wanted - {x[4] for x in hit}):
                print(f"  not imported: {n}")
    if dirty:
        open(path, "wb").write(buf)


if __name__ == "__main__":
    main()

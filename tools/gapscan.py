#!/usr/bin/env python3
"""gapscan.py <Foo.app> [out.json] -- every OS symbol the app imports that this device cannot bind.

Run it on the device: the only authority on what this OS can bind is this OS.
"""
import ctypes
import glob
import json
import os
import plistlib
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import machoimports as mi  # noqa: E402

RTLD_LAZY = 0x1
RTLD_DEFAULT = ctypes.c_void_p(-2)
OS_PREFIXES = ('/System/', '/usr/lib/')
INFO_KEYS = ('CFBundleIdentifier', 'CFBundleShortVersionString', 'MinimumOSVersion', 'DTSDKName')

libc = ctypes.CDLL(None, use_errno=True)
libc.dlopen.restype = ctypes.c_void_p
libc.dlopen.argtypes = [ctypes.c_char_p, ctypes.c_int]
libc.dlsym.restype = ctypes.c_void_p
libc.dlsym.argtypes = [ctypes.c_void_p, ctypes.c_char_p]


def os_imports(path):
    """(symbol, install name, weak) for every OS import in every slice of one Mach-O."""
    try:
        with open(path, 'rb') as f:
            buf = f.read()
    except OSError as e:
        print(f'  !! {path}: {e}', file=sys.stderr)
        return
    for base, _size in mi.slices(buf):
        try:
            names = mi.dylibs(buf, base)
            _fmt, imports = mi.import_table(buf, base)
        except Exception as e:                       # noqa: BLE001 - report and continue
            print(f'  !! {path} @{base}: {e}', file=sys.stderr)
            continue
        for _i, _eoff, ordinal, weak, sym in imports:
            lib = names.get(ordinal)
            # Anything resolved from @rpath is the app's own and resolves normally.
            if lib and lib.startswith(OS_PREFIXES):
                yield sym, lib, bool(weak)


def scan(bundle):
    """(files scanned, {symbol: (install names, weak for every importer)})."""
    wanted, scanned = {}, 0
    for path in mi.bundle_machos(bundle):
        for sym, lib, weak in os_imports(path):
            libs, all_weak = wanted.get(sym, (set(), True))
            libs.add(lib)
            # One importer that needs it strongly makes the symbol launch-fatal, whatever the
            # others asked for.
            wanted[sym] = (libs, all_weak and weak)
        scanned += 1
    return scanned, wanted


def bundle_info(bundle):
    try:
        with open(os.path.join(bundle, 'Info.plist'), 'rb') as f:
            pl = plistlib.load(f)
    except Exception:                                # noqa: BLE001
        return {}
    return {k: pl.get(k) for k in INFO_KEYS}


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    bundle = sys.argv[1]
    out_json = sys.argv[2] if len(sys.argv) > 2 else None

    scanned, wanted = scan(bundle)
    n_weak = sum(1 for _, weak in wanted.values() if weak)
    print(f'scanned {scanned} Mach-O files, {len(wanted)} distinct OS imports ({n_weak} weak)')

    # Every OS library named, so RTLD_DEFAULT can see its exports. The Swift overlays go in too:
    # a newer SDK merges some of them into the framework, so a symbol an app imports from
    # Foundation may live in libswiftFoundation here, and only a loaded overlay shows that.
    libs = {lib for libset, _ in wanted.values() for lib in libset}
    libs |= set(glob.glob('/usr/lib/swift/libswift*.dylib'))
    absent, opened = [], 0
    for lib in sorted(libs):
        if libc.dlopen(lib.encode(), RTLD_LAZY):
            opened += 1
        else:
            absent.append(lib)
    print(f'opened {opened}/{len(libs)} OS libraries')

    missing = []
    for sym, (libset, weak) in sorted(wanted.items()):
        lookup = sym[1:] if sym.startswith('_') else sym
        if not libc.dlsym(RTLD_DEFAULT, lookup.encode()):
            missing.append((sym, sorted(libset), weak))
    n_strong = sum(1 for _, _, weak in missing if not weak)
    print(f'MISSING: {len(missing)} ({n_strong} strong, {len(missing) - n_strong} weak)\n')
    for sym, libset, weak in missing:
        print(f'{"weak  " if weak else "strong"}\t{sym}\t'
              f'{",".join(os.path.basename(l) for l in libset)}')

    if not out_json:
        return
    by_lib = {}
    for sym, libset, weak in missing:
        by_lib.setdefault(libset[0], {'strong': [], 'weak': []})[
            'weak' if weak else 'strong'].append(sym)
    # A library this OS has no file for cannot be opened at all: that is fixed by placing a file,
    # not by a symbol stub.
    named = {lib for libset, _ in wanted.values() for lib in libset}
    report = {'info': bundle_info(bundle), 'missing': by_lib,
              'missing_dylibs': {l: 'strong' for l in sorted(set(absent) & named)}}
    with open(out_json, 'w') as f:
        json.dump(report, f, indent=1)
    print(f'\nwrote {out_json}: {n_strong} strong, {len(missing) - n_strong} weak, '
          f'{len(report["missing_dylibs"])} absent dylibs')


if __name__ == '__main__':
    main()

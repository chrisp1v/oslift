"""Every OS symbol the whole bundle imports, and every OS dylib it imports from -- gapscan's own
os_imports over gapscan's own bundle_machos, so a device-side gap compares against the offline one
on the same input rather than on the main binary alone."""
import importlib.util, os, sys

def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    m = importlib.util.module_from_spec(spec)
    sys.modules[name] = m
    spec.loader.exec_module(m)
    return m

TOOLS = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(
    os.path.abspath(__file__)))), "tools") + "/"
load("machoimports", TOOLS + "machoimports.py")
gs = load("gapscan", TOOLS + "gapscan.py")
mi = sys.modules["machoimports"]

bundle, symout, libout = sys.argv[1], sys.argv[2], sys.argv[3]
syms, libs, n = set(), set(), 0
for path in mi.bundle_machos(bundle):
    n += 1
    for sym, lib, _weak in gs.os_imports(path):
        syms.add(sym)
        libs.add(lib)

with open(symout, "w") as f:
    for s in sorted(syms):
        f.write(s + "\n")
with open(libout, "w") as f:
    for l in sorted(libs):
        f.write(l + "\n")
print("mach-os %d  os symbols %d  os dylibs %d" % (n, len(syms), len(libs)))

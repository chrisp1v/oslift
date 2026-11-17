#!/usr/bin/env python3
"""usage: build_baseline.py <dyld_shared_cache_arm64e> <out.json.gz> --os "iOS 17.0" --build 21A329"""
import argparse, gzip, json, os, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
import yaml

# The C loader when libyaml is present, the Python one when it is not: a .tbd is small and the
# difference is build time, where a missing attribute would be a build that does not run at all.
LOADER = getattr(yaml, "CSafeLoader", yaml.SafeLoader)

yaml.add_multi_constructor(
    "!", lambda loader, suffix, node: loader.construct_mapping(node, deep=True), Loader=LOADER
)

SYMBOL_KEYS = ("symbols", "weak-symbols", "thread-local-symbols")


def tbd_symbols(doc):
    out = set()
    for section in ("exports", "reexports"):
        for ent in doc.get(section) or []:
            for key in SYMBOL_KEYS:
                for s in ent.get(key) or []:
                    # tbd holds raw linker names, except ipsw drops the "_" on OBJC_ entries
                    out.add("_" + s if s.startswith("OBJC_") else s)
            for c in ent.get("objc-classes") or []:
                out |= {"_OBJC_CLASS_$_" + c, "_OBJC_METACLASS_$_" + c}
            for c in ent.get("objc-eh-types") or []:
                out.add("_OBJC_EHTYPE_$_" + c)
            for c in ent.get("objc-ivars") or []:
                out.add("_OBJC_IVAR_$_" + c)
    return out


def cache_dylibs(cache):
    p = subprocess.run(
        ["ipsw", "dyld", "info", cache, "--dylibs", "--json"], capture_output=True, text=True
    )
    if p.returncode != 0 or not p.stdout.strip():
        sys.exit(f"ipsw dyld info failed on {cache}: {p.stderr.strip()[:300]}")
    return [d["name"] for d in json.loads(p.stdout)["dylibs"]]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("cache")
    ap.add_argument("out")
    ap.add_argument("--os", required=True)
    ap.add_argument("--build", required=True)
    ap.add_argument("-j", type=int, default=8)
    a = ap.parse_args()

    names = cache_dylibs(a.cache)
    tmp = tempfile.mkdtemp(prefix="tbd_", dir=os.path.dirname(os.path.abspath(a.out)))

    def run(i_name):
        i, name = i_name
        d = os.path.join(tmp, str(i))
        os.makedirs(d, exist_ok=True)
        p = subprocess.run(
            ["ipsw", "dyld", "tbd", a.cache, name, "-o", d], capture_output=True, text=True
        )
        files = [os.path.join(d, f) for f in os.listdir(d) if f.endswith(".tbd")]
        if not files:
            return name, None, p.stderr[-300:]
        with open(files[0]) as f:
            docs = [x for x in yaml.load_all(f, Loader=LOADER) if x]
        os.remove(files[0])
        os.rmdir(d)
        return name, docs, None

    images, aliases, failed = {}, {}, []
    with ThreadPoolExecutor(a.j) as ex:
        for k, (name, docs, err) in enumerate(ex.map(run, enumerate(names))):
            if docs is None:
                failed.append((name, err))
                continue
            # A .tbd may inline the docs of libraries it re-exports, so only the first is this
            # image: aliasing off a later one would point a cache path at another library.
            if docs[0].get("install-name", name) != name:
                aliases[name] = docs[0]["install-name"]
            for doc in docs:
                inst = doc.get("install-name", name)
                reexp = [
                    l
                    for e in doc.get("reexported-libraries") or []
                    for l in e.get("libraries") or []
                ]
                prev = images.get(inst, {"exports": set(), "reexports": []})
                images[inst] = {
                    "exports": prev["exports"] | tbd_symbols(doc),
                    "reexports": sorted(set(prev["reexports"]) | set(reexp)),
                }
            if k % 250 == 0:
                print(f"{k}/{len(names)}", file=sys.stderr, flush=True)
    if not os.listdir(tmp):
        os.rmdir(tmp)

    out = {
        "meta": {
            "os": a.os,
            "build": a.build,
            "n_images": len(images),
            "failed": [f[0] for f in failed],
        },
        "aliases": aliases,
        "images": {
            k: {"exports": sorted(v["exports"]), "reexports": v["reexports"]}
            for k, v in images.items()
        },
    }
    with gzip.open(a.out, "wt") as f:
        json.dump(out, f)
    symbols = sum(len(v["exports"]) for v in images.values())
    print(f"images={len(images)} aliases={len(aliases)} failed={len(failed)} symbols={symbols}")
    for n, e in failed[:10]:
        print("FAIL", n, (e or "").strip()[:200])


if __name__ == "__main__":
    main()

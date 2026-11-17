"""swiftc's answers kept by what they were asked, so a build that asks again gets them back.

The pack's build asks swiftc the same questions every time: whether the fallback stand-ins
compile, what each half of them imports (fallbacks.drop_unbindable halves them until every one
that fails is alone, 78 compiles), where a member's Self arrives, and the forwards' objects. Most
of a build's five minutes was those, with nothing they read changed. An answer is kept under a
hash of the command line, the contents of every source it names and the compiler and SDKs it ran
with: anything that could make swiftc say something else makes a different key. Its exit status,
output, errors and the file it wrote with -o come back as they were the first time; swiftc's
output is the same for the same input, which is what makes the pack reproducible in the first
place.

    run(cmd)  in place of subprocess.run(cmd, capture_output=True, text=True)

OSLIFT_NO_SWIFT_CACHE=1 asks swiftc every time.
"""
import hashlib
import os
import pickle
import subprocess
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
CACHE = os.path.join(HERE, "..", "build", "cache", "swiftc")
# Kept to this many bytes, the least recently used going first once a build is over it.
LIMIT = 4 << 30

_identity = None
_pruned = False


def identity():
    """The compiler and SDKs every answer depends on, asked once."""
    global _identity
    if _identity is None:
        parts = []
        for cmd in (["xcrun", "swiftc", "--version"],
                    ["xcrun", "-sdk", "iphoneos", "swiftc", "--version"],
                    ["xcrun", "--sdk", "iphoneos", "--show-sdk-path"],
                    ["xcrun", "--sdk", "iphoneos", "--show-sdk-build-version"],
                    ["xcrun", "--show-sdk-build-version"]):
            p = subprocess.run(cmd, capture_output=True, text=True)
            parts.append(f"{' '.join(cmd)}\n{p.returncode}\n{p.stdout}{p.stderr}")
        _identity = "\n".join(parts)
    return _identity


def _output(cmd):
    """The file the command writes, by its -o, or None for one that writes only to stdout."""
    return cmd[cmd.index("-o") + 1] if "-o" in cmd[:-1] else None


def _key(cmd):
    h = hashlib.sha256(identity().encode())
    h.update(b"\0".join(a.encode() for a in cmd))
    # Every argument that is a file is read: the sources, and a file a flag names. The output is
    # not, since it is what the command makes.
    out = _output(cmd)
    for arg in cmd:
        if arg != out and os.path.isfile(arg):
            with open(arg, "rb") as f:
                h.update(b"\0file\0" + arg.encode() + b"\0" + hashlib.sha256(f.read()).digest())
    return h.hexdigest()


def _prune():
    global _pruned
    if _pruned:
        return
    _pruned = True
    try:
        entries = [os.path.join(CACHE, n) for n in os.listdir(CACHE)]
    except FileNotFoundError:
        return
    sized = []
    for path in entries:
        try:
            st = os.stat(path)
        except FileNotFoundError:
            continue
        sized.append((st.st_mtime, st.st_size, path))
    total = sum(size for _t, size, _p in sized)
    for _t, size, path in sorted(sized):
        if total <= LIMIT:
            break
        try:
            os.unlink(path)
            total -= size
        except FileNotFoundError:
            pass


def _put(path, data):
    fd, tmp = tempfile.mkstemp(dir=CACHE)
    with os.fdopen(fd, "wb") as f:
        f.write(data)
    os.replace(tmp, path)


def run(cmd):
    """subprocess.run(cmd, capture_output=True, text=True), answered from the cache where the same
    command was run on the same sources before."""
    cmd = list(cmd)
    if os.environ.get("OSLIFT_NO_SWIFT_CACHE"):
        return subprocess.run(cmd, capture_output=True, text=True)
    os.makedirs(CACHE, exist_ok=True)
    _prune()
    key = _key(cmd)
    base = os.path.join(CACHE, key)
    out = _output(cmd)
    try:
        with open(base + ".result", "rb") as f:
            status, stdout, stderr = pickle.load(f)
        if out and status == 0:
            with open(base + ".o", "rb") as f:
                data = f.read()
            with open(out, "wb") as f:
                f.write(data)
            os.utime(base + ".o")
        os.utime(base + ".result")
        return subprocess.CompletedProcess(cmd, status, stdout, stderr)
    except (FileNotFoundError, EOFError, pickle.UnpicklingError, ValueError):
        pass
    p = subprocess.run(cmd, capture_output=True, text=True)
    # The written file first, so that a result on file always has its output beside it.
    if out and p.returncode == 0:
        with open(out, "rb") as f:
            _put(base + ".o", f.read())
    _put(base + ".result", pickle.dumps((p.returncode, p.stdout, p.stderr)))
    return p

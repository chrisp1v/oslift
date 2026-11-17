"""Reading a Mach-O by link-time address, and the arm64 decoding the analysis tools share."""
import json
import os
import re
import struct
import subprocess
import tempfile

LC_SEGMENT_64 = 0x19
PAGE = 0x1000

CPU_TYPE_ARM64 = 0x0100000C
CPU_SUBTYPE_ARM64E = 2

ADRP_MASK, ADRP = 0x9F000000, 0x90000000
LDR_UIMM_MASK, LDR_UIMM = 0xFFC00000, 0xF9400000
BR_MASK, BR = 0xFFFFFC1F, 0xD61F0000
BRAAZ_MASK, BRAAZ = 0xFFFFF81F, 0xD61F081F
BL_MASK, BL = 0xFC000000, 0x94000000
B_MASK, B = 0xFC000000, 0x14000000
CBZ_MASK, CBZ = 0x7F000000, 0x34000000

VM_PROT_EXECUTE = 4


def rd(w):
    return w & 0x1F


def rn(w):
    return (w >> 5) & 0x1F


def is_adrp(w):
    return (w & ADRP_MASK) == ADRP


def is_ldr(w):
    return (w & LDR_UIMM_MASK) == LDR_UIMM


def is_br(w):
    return (w & BR_MASK) == BR or (w & BRAAZ_MASK) == BRAAZ


def is_bl(w):
    return (w & BL_MASK) == BL


def is_b(w):
    return (w & B_MASK) == B


def is_cbz(w):
    return (w & CBZ_MASK) == CBZ


def adrp_page(pc, w):
    imm = (((w >> 5) & 0x7FFFF) << 2) | ((w >> 29) & 3)
    if imm & (1 << 20):
        imm -= 1 << 21
    return (pc & ~0xFFF) + imm * PAGE


def ldr_offset(w):
    return ((w >> 10) & 0xFFF) * 8


def branch_target(pc, w):
    imm = w & 0x03FFFFFF
    if imm & (1 << 25):
        imm -= 1 << 26
    return pc + imm * 4


class Image:
    """One slice of a Mach-O, addressable by its link-time addresses."""

    def __init__(self, path, arch="arm64"):
        self.path = path
        with open(path, "rb") as f:
            self.buf = f.read()
        self.base = self._slice_for(arch)
        if self.base is None:
            raise ValueError(f"{path} has no {arch} slice")
        self.segments = self._segments()
        self.text_vmaddr = next((s[1] for s in self.segments if s[0] == "__TEXT"), 0)

    def _slice_for(self, arch):
        magic, = struct.unpack_from(">I", self.buf, 0)
        if magic in (0xCAFEBABE, 0xCAFEBABF):
            n, = struct.unpack_from(">I", self.buf, 4)
            for i in range(n):
                off, _size = struct.unpack_from(">5I", self.buf, 8 + i * 20)[2:4]
                if self._arch_at(off) == arch:
                    return off
            return None
        return 0 if self._arch_at(0) == arch else None

    def _arch_at(self, base):
        cputype, cpusub = struct.unpack_from("<ii", self.buf, base + 4)
        if cputype != CPU_TYPE_ARM64:
            return None
        return "arm64e" if (cpusub & ~0x80000000) == CPU_SUBTYPE_ARM64E else "arm64"

    def _segments(self):
        ncmds, = struct.unpack_from("<I", self.buf, self.base + 16)
        off = self.base + 32
        out = []
        for _ in range(ncmds):
            cmd, size = struct.unpack_from("<II", self.buf, off)
            if cmd == LC_SEGMENT_64:
                name = self.buf[off + 8:off + 24].rstrip(b"\0").decode()
                vmaddr, vmsize, fileoff, filesize = struct.unpack_from("<4Q", self.buf, off + 24)
                # maxprot then initprot follow filesize, at +56 and +60.
                initprot, = struct.unpack_from("<i", self.buf, off + 60)
                out.append((name, vmaddr, vmsize, fileoff, filesize, initprot))
            off += size
        return out

    def code_segments(self):
        """[(vmaddr, bytes)] for the segments holding instructions."""
        out = []
        for name, vmaddr, _vmsize, fileoff, filesize, initprot in self.segments:
            if initprot & VM_PROT_EXECUTE and name != "__PAGEZERO" and filesize:
                at = self.base + fileoff
                out.append((vmaddr, self.buf[at:at + filesize]))
        return out

    def file_offset(self, addr):
        for _name, vmaddr, vmsize, fileoff, filesize, _prot in self.segments:
            if vmaddr <= addr < vmaddr + vmsize and addr - vmaddr < filesize:
                return self.base + fileoff + (addr - vmaddr)
        return None

    def words(self, addr, count):
        at = self.file_offset(addr)
        if at is None or at + count * 4 > len(self.buf):
            return []
        return list(struct.unpack_from(f"<{count}I", self.buf, at))


FIXUP_LINE = re.compile(r"^\s+\S+\s+\S+\s+(0x[0-9A-Fa-f]+)\s+bind\s+(\S+)/(\S+)")


def fixup_map(path, arch="arm64", cache_dir=None):
    """{got slot link-time address: symbol}, cached by the binary's path and mtime.

    Link-time, not runtime: a caller holding a file offset adds the image's own base itself.
    """
    st = os.stat(path)
    cache_dir = cache_dir or os.path.join(tempfile.gettempdir(), "oslift-fixups")
    os.makedirs(cache_dir, exist_ok=True)
    cache = os.path.join(cache_dir, f"{os.path.basename(path)}.{arch}."
                                   f"{st.st_size}.{int(st.st_mtime)}.json")
    if os.path.exists(cache):
        with open(cache) as f:
            return {int(k): v for k, v in json.load(f).items()}
    try:
        out = subprocess.run(["dyld_info", "-arch", arch, "-fixups", path],
                             capture_output=True, text=True, timeout=3600).stdout
    except (OSError, subprocess.TimeoutExpired):
        return {}
    slots = {}
    for line in out.splitlines():
        m = FIXUP_LINE.match(line)
        if m:
            slots[int(m.group(1), 16)] = m.group(3)
    with open(cache, "w") as f:
        json.dump({str(k): v for k, v in slots.items()}, f)
    return slots


def resolve_call(image, slots, call_addr):
    """(symbol, slot) for the import a `bl` reaches, or (None, None) for a local target.

    Up to three hops: the stub table entry branches to a branch island, and the island loads a
    got slot and branches through it.
    """
    w = image.words(call_addr, 1)
    if not w or not is_bl(w[0]):
        return None, None
    at = branch_target(call_addr, w[0])
    for _hop in range(3):
        code = image.words(at, 3)
        if not code:
            return None, None
        if is_b(code[0]) and not is_bl(code[0]):
            at = branch_target(at, code[0])
            continue
        if is_adrp(code[0]) and is_ldr(code[1]) and is_br(code[2]):
            slot = adrp_page(at, code[0]) + ldr_offset(code[1])
            return slots.get(slot), slot
        return None, None
    return None, None


def disassemble(words, start):
    """[(addr, word, text)] -- no disassembler here takes raw bytes, so assemble an object first."""
    if not words:
        return []
    tmp = tempfile.mkdtemp()
    asm = os.path.join(tmp, "range.s")
    obj = os.path.join(tmp, "range.o")
    with open(asm, "w") as f:
        f.write(".section __TEXT,__text\n")
        f.writelines(".long 0x%08x\n" % w for w in words)
    if subprocess.run(["xcrun", "clang", "-c", "-arch", "arm64", "-o", obj, asm],
                      capture_output=True, text=True).returncode != 0:
        return [(start + i * 4, w, "") for i, w in enumerate(words)]
    p = subprocess.run(["otool", "-arch", "arm64", "-tV", obj], capture_output=True, text=True)
    text = []
    for line in p.stdout.splitlines():
        m = re.match(r"^[0-9a-f]+\t(.*)$", line)
        if m:
            text.append(m.group(1).strip())
    return [(start + i * 4, w, text[i] if i < len(text) else "")
            for i, w in enumerate(words)]

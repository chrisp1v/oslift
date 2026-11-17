# The stub library needs no compiler

Status: `mkstubdylib` is now the writer of the stand-in dylibs for libraries this OS lacks (empty,
or re-exporting an older library with `--reexport`). The layer's own code stubs come from
`shim/ondevice/mklayer_stubs.c`, which writes the same three instructions into the layer. The
figures below were measured on the first Goodnotes gap and show how the approach was proved.

`tools/mkshim.py`'s `emit_stubs_asm` writes assembly and the build assembles it, so the stub half
of the shim looks like it needs a toolchain. It does not. Every code stub is the same three
instructions:

    adrp x0, Lnm@PAGE
    add  x0, x0, Lnm@PAGEOFF
    b    _oslift_missing

Twelve bytes, differing only in which name they point at, which is arithmetic rather than
compilation. `shim/ondevice/mkstubdylib.c` writes the library directly -- header, load commands,
the stubs, the names, an export trie, a symbol table -- and on the phone it produced all 220 code
stubs of that gap in 39ms:

    220 symbols, 66552 bytes (trie 15897)
    dlopen ok
    symbols=220 dlsym_miss=0 wrong=0  => ALL OK

`shim/ondevice/trystubs.c` is what "ALL OK" means. The branch in the generated stubs lands on a
`ret` rather than on `oslift_missing`, so calling an exported stub hands back a pointer to its own
name. One call then proves three things at once: dyld resolved the symbol through the trie, the
adrp/add page arithmetic found the right page and offset, and the string is where the code says it
is. A wrong page would return a different string rather than merely crashing somewhere later.

## what it took

  * dyld resolves exports from the trie, not from `LC_SYMTAB`, so the trie is the part that has to
    be right. The one here is flat -- the root carries one child per symbol whose edge is the whole
    name -- which is valid but uncompressed. The child offsets live inside the root and their
    ULEB width changes the root's size, which moves them, so the sizes are iterated to a fixed
    point. `dyld_info -exports` reads it, which is Apple's own code agreeing.
  * `LC_UUID` is not optional: without it `dyld_info` refuses the file before looking at anything
    else.
  * A generated library needs a signature, which `shim/ondevice/codesign.c` writes (a CodeDirectory
    with SHA-256 page hashes) as part of producing the file. No trustcache entry is needed: a dylib
    under `/var/jb` loads on its ad-hoc signature, measured by launching an app on a layer whose
    cdhash was absent from the trustcache. Only a spawned executable needs one.
  * The UUID is derived from the symbol set, so the same gap gives the same library. That is what
    lets a generated layer be cached per app build instead of rebuilt at every launch.

## the trie has to branch

A node's child count is a single byte, so a flat trie stops at 255 exports -- and the gap is 508,
so it stopped. The writer now builds a real prefix trie: group the sorted names by their next
character, take each edge as far as every name in the run still agrees, recurse. Swift mangled
names share long prefixes, so branching also shrinks the section rather than merely permitting it:

    40 symbols    2618 bytes   (flat:  3013)
    220 symbols  11232 bytes   (flat: 15897)
    508 symbols  21828 bytes   (flat: refused)

Offsets still need the fixed-point pass, and for the same reason: a child's offset is written
inside its parent as a ULEB, so widening one moves everything after it.

## the whole chain, on the phone

`shim/ondevice/osliftgap.c` is the C of `machoimports.import_table` and `gapscan.os_imports`, so
the gap no longer has to be handed over either. Against the installed bundle, on the first run:

    osliftgap    59 mach-os, 12344 OS imports, 508 gap    0.801 s
    mkstubdylib  508 symbols, 111512 bytes                0.027 s
    trystubs     dlopen ok, dlsym_miss=0, wrong=0

The 508 was the same set the Mac computed, symbol for symbol. No Mac in any step. The chain the
daemon runs now is in [ondevice-layer.md](ondevice-layer.md).

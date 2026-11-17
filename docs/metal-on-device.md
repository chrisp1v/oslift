# The shader downgrade runs on the phone

Status: the phone does this. `osliftmetal` (`shim/ondevice/osliftmetal.c`, `metallib.c`,
`metaltoolchain.c`, `apfsimage.c`, `metaldownload.m`) rebuilds a bundle's shader libraries for this
OS and fetches the toolchain when the device has none; the daemon runs it for each lifted bundle
within a launch budget, and `shim/metal_language.x` serves the result. `tools/metaldowngrade.py`
stays as the reference the C is checked against. What follows is how that was established.

`tools/metaldowngrade.py` needs Apple's Metal toolchain, which is why the build once did it on the
Mac. The toolchain runs on the device, so that split is not forced: the same pipeline on the phone
produces the same bytes.

    device md5  dafdc6f5d39b4760a0614f67b5e9e304   13942 bytes
    Mac md5     dafdc6f5d39b4760a0614f67b5e9e304

That is `GN5App_GN5App.bundle/default.metallib`, end to end -- extract, `--air-downgrade` per
module, relink, graft the reflection back -- in 0.26s on the A13.

## what it takes

`usr/bin/metal-opt` and friends are 238 KB launcher stubs that `execv` the real tool; measuring
their imports says nothing. The real ones are in `usr/metal/<ver>/bin`: `air-opt` is 181 MB fat,
`air-lld` 42 MB. Thinned to arm64 they are 88.5 MB and 20.4 MB, and every symbol they import -- 322
and 288 -- is exported by iOS 17.0, as are all four libraries they link (`libSystem`, `libc++`,
`libarchive.2`, `libbz2.1.0`).

  * `vtool -set-build-version ios 14.0 17.0 -replace` turns `platform 1` into `platform 2`, then an
    ad-hoc signature and the sha256 cdhash into the jailbreak's trustcache.
  * They have to live under `/var/jb`. A binary in `/var/mobile` is SIGKILLed at exec however it was
    built or signed -- a natively compiled iOS hello-world dies there too, which is what separates
    this from anything about the port.
  * `air-lld` dispatches on argv[0]. As `air-lld` it links for `air64-apple-macosx10.11.0` and
    ignores iOS modules; as `metallib` it writes the container `graft` expects, with `OFFT` records
    and no reflection. Passing `--ios_version_min` instead gets a container with `MDSZ` and `RFLT`
    that is 1104 bytes larger, and the graft then fails on its own offset check. So the symlink
    name is the interface, not a flag.
  * It opens `../lib/clang/<ver>/lib/darwin/libmetal_rt_ios.a` relative to its own path. The iOS
    subset of that directory is 3.9 MB.

About 113 MB in all.

## what is left

`extract_modules` and `graft` are byte manipulation of the container, no toolchain; they are C in
`shim/ondevice/metallib.c` now. `metal-objdump` and `metal-nm` are only used for the
verification pass and are not on the path.

Shipping Apple's toolchain is fine on one's own device and is what stops this being distributable;
hence the fetch below, which downloads it onto the device that needs it.

## on the device, without a Mac

Both halves are C now. `shim/ondevice/metallib.c` is the downgrade; `osliftmetal prepare`, which the
daemon spawns for every lifted bundle, writes each rebuilt library to
`/var/jb/var/cache/oslift/metallibs/<sha256 of the input>.metallib`, and the shim serves it from
there. Named after the bytes, not the bundle path: two apps' `default.metallib` no longer share a
name, and an app update that changes a library is a new name rather than a stale file.

Checked on the Mac, `osliftmetal` built for macOS against `xcrun --find metal-opt` and `metallib`,
on Goodnotes 7.1.30's five libraries -- byte for byte what `metaldowngrade.py` writes:

    GN5App               dafdc6f5d39b4760a0614f67b5e9e304   13942 bytes
    GN6App               7644ed7034934a81b51a8357a94e259a   38966
    RendererV4           68b1fba0192a68a0ec625f3794cda6af  119186
    RendererV5           53488949e74b062ebe91b8d41253795a  246554
    whisper              already loadable, left alone

The toolchain no longer has to be copied over by hand. The asset is an AEA-encrypted
AppleArchive whose top level holds only metadata entries; the one that says `YOP=E` carries a
pbzx archive of the real files, among them `AssetData/Restore/022-20184-410.dmg` -- a zlib UDIF
image (3054 chunks) of a sealed APFS volume. `osliftmetal fetch` downloads it (Wi-Fi only,
resumed by Range, SHA-256 against the catalog's `_Measurement-SHA256`), decrypts it with
AppleArchive, and reads the three things it needs straight out of the image, without mounting it.

Two things about that volume were found by reading it, not from the reference:

  * its file-system tree's nodes have no object header -- the 32 bytes are zero and
    `BTNODE_NOHEADER` is set -- so they carry no checksum to check;
  * a hashed index node stores each child as an offset from the tree's root object id
    (`0x439` + `0x3f` = `0x478`), not as an object id. Relative to the root, not the parent: the
    parent-relative reading lands on leaves with the wrong keys.

What comes out, measured from the real download on the Mac (8 s to decrypt and extract, 2 s to
install):

    bin/air-opt   88573376 bytes arm64   cdhash 706e157aed1def54bb3a82b6b98ba4594dff40a1
    bin/air-lld   20398928 bytes arm64   cdhash 9141a20141865e0a97664d8f00eac4645e521abe
    bin/metallib  -> air-lld
    lib/clang/32023/lib/darwin   7 *_ios.* files, 568 KB, identical to the mounted toolchain's

Each slice is checked page by page against Apple's own signature before anything is changed, and
before its signature only three fields differ from `lipo -thin arm64` plus `vtool -set-build-version
ios 14.0 17.0 -replace`: `__LINKEDIT`'s filesize and vmsize and `LC_CODE_SIGNATURE`'s datasize.
`codesign -v` accepts both, with the cdhashes above. Every import of both slices is exported by
the 16.5 and the 17.0 baselines.

The fetch has since run on the phone (`docs/ondevice-records.md`, "The toolchain download ran on the
phone"): downloaded, decrypted and extracted, the same cdhashes as the Mac's build, and Goodnotes'
four shader libraries rebuilt by the fetched toolchain byte-identical to the Mac's. The executables
(unlike the layer's dylibs) need a trustcache entry, which `osliftmetal` adds itself when it finds
the toolchain killed at exec.

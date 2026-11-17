// The register forms of retain and release that the pack's own code calls. swift_retain_x19 retains
// the object in x19, so a caller compiled for iOS 16 or later leaves its argument where it is
// instead of moving it into x0 first, and the shim's Swift 6 forwards are compiled for 17.0:
// forwards6/av_load.swift calls these two. 15.0's libswiftCore exports none of the forms, so
// without them liboslift.dylib itself would not load there.
//
// Each is the base function with its argument taken from the register its name gives, and nothing
// else. Read off the caches rather than assumed:
//
//   swift_retain_x19        17.0: mov x0, x19, then swift_retain's own body; 16.5: mov x8, x19
//   swift_release_x19       mov x8, x19, then swift_release's body; the x8 form the same from x8
//
// and every one falls through to a slow path that is an ordinary C function entered with no register
// saved -- RefCounts::incrementSlow, the hooked _swift_retain. A caller therefore cannot rely on any
// register the standard convention does not keep, and moving the register into x0 and branching to
// the base function, which every supported OS has, is the same function.
//
// Private to the pack: an app's own imports of these, and of the other 150 forms, are the OS's where
// it has them and the layer's where it does not (shim/ondevice/mklayer_regform.c writes them on the
// phone). A forward that starts calling another form fails packcheck against 15.0 until it is added
// here.
	.text

	.private_extern _swift_retain_x19
	.p2align 2
_swift_retain_x19:
	mov	x0, x19
	b	_swift_retain

	.private_extern _swift_release_x8
	.p2align 2
_swift_release_x8:
	mov	x0, x8
	b	_swift_release

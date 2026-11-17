// AVPartialAsyncProperty.backDeployedKey is the key an async property load falls back to, read by
// the inlined AVFoundation code the app compiled from the newer SDK. This OS has the class -- its
// metadata and descriptor are in libswiftAVFoundation -- and keeps the same key in a field of its
// own, which the overlay reads directly because it is the same module. What it does not have is an
// accessor for it, so there is no way from here to say which property an instance stands for.
//
// So this answers with the empty string rather than a key it cannot know. That is not the right
// key and a load that reaches it will not find its property, but it is a String the caller can
// hold: a stub returns whatever the return buffer held, read as a String object, which faults on
// the first retain. The report is the point -- if an asset load ever reaches here,
// it says so by name instead of crashing somewhere unrelated.
// OSLIFT_PROVIDES: _$s12AVFoundation22AVPartialAsyncPropertyC15backDeployedKeySSvg
import Foundation

@_silgen_name("oslift_standin_reached")
func osliftAVStandinReached(_ name: UnsafePointer<UInt8>, _ length: Int, _ forwarded: Bool)

// A free function rather than an extension: the class is internal to the AVFoundation overlay and
// cannot be named here. Its getter takes self in the register this never reads.
@_silgen_name("$s12AVFoundation22AVPartialAsyncPropertyC15backDeployedKeySSvg")
public func osliftBackDeployedKey() -> String {
	let name: StaticString = "AVPartialAsyncProperty.backDeployedKey"
	osliftAVStandinReached(name.utf8Start, name.utf8CodeUnitCount, false)
	return ""
}

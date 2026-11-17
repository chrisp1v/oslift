// AVAsynchronousKeyValueLoading.load gained an isolation: parameter in SE-0420, and the newer SDK
// also replaced the eight fixed-arity overloads -- load of two properties through load of eight --
// with one that takes a parameter pack. The app calls both of those, and a stub cannot answer
// either: each returns the loaded value, or a tuple of them, and leaves the caller reading an
// asset's duration or track list out of a buffer nothing wrote.
//
// Both forward to the one entry point this OS has that neither arity nor isolation changes: load of
// a single property. The pack one awaits each property in turn and builds the tuple, which is the
// same sequence the fixed-arity overloads performed.
//
// This file is in forwards6 because a parameter pack needs a newer deployment target than
// shim/forwards is compiled at, which also means availability checking is off here -- so the older
// entry point is named by its symbol rather than called as load(), which would resolve back to the
// overload being forwarded.
// OSLIFT_PROVIDES: _$sSo29AVAsynchronousKeyValueLoadingP12AVFoundationE4load_9isolationqd__AC15AVAsyncPropertyCyxqd__G_ScA_pSgYitYaKlF
// OSLIFT_PROVIDES: _$sSo29AVAsynchronousKeyValueLoadingP12AVFoundationE4load_9isolationqd__AC15AVAsyncPropertyCyxqd__G_ScA_pSgYitYaKlFTu
// OSLIFT_PROVIDES: _$sSo29AVAsynchronousKeyValueLoadingP12AVFoundationE4load___9isolationqd___qd_0_qd_1_qd_1_QptAC15AVAsyncPropertyCyxqd__G_AGyxqd_0_GAGyxqd_1_Gqd_1_QpScA_pSgYitYaKRvd_1_r1_lF
// OSLIFT_PROVIDES: _$sSo29AVAsynchronousKeyValueLoadingP12AVFoundationE4load___9isolationqd___qd_0_qd_1_qd_1_QptAC15AVAsyncPropertyCyxqd__G_AGyxqd_0_GAGyxqd_1_Gqd_1_QpScA_pSgYitYaKRvd_1_r1_lFTu
import AVFoundation

extension AVAsynchronousKeyValueLoading {
	@_silgen_name(
	    "$sSo29AVAsynchronousKeyValueLoadingP12AVFoundationE4loadyqd__AC15AVAsyncPropertyCyxqd__GYaKlF")
	func os_load<T>(_ property: AVAsyncProperty<Self, T>) async throws -> T

	@_silgen_name(
	    "$sSo29AVAsynchronousKeyValueLoadingP12AVFoundationE4load_9isolationqd__AC15AVAsyncPropertyCyxqd__G_ScA_pSgYitYaKlF")
	public func osliftLoad<T>(_ property: AVAsyncProperty<Self, T>,
	                          isolation: isolated (any Actor)?) async throws -> T {
		try await os_load(property)
	}

	@_silgen_name(
	    "$sSo29AVAsynchronousKeyValueLoadingP12AVFoundationE4load___9isolationqd___qd_0_qd_1_qd_1_QptAC15AVAsyncPropertyCyxqd__G_AGyxqd_0_GAGyxqd_1_Gqd_1_QpScA_pSgYitYaKRvd_1_r1_lF")
	public func osliftLoad<T, U, each V>(
	    _ first: AVAsyncProperty<Self, T>,
	    _ second: AVAsyncProperty<Self, U>,
	    _ rest: repeat AVAsyncProperty<Self, each V>,
	    isolation: isolated (any Actor)?) async throws -> (T, U, repeat each V) {
		let a = try await os_load(first)
		let b = try await os_load(second)
		return (a, b, repeat try await os_load(each rest))
	}
}

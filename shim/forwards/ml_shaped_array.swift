// MLShapedArray(_ multiArray:) is a concrete initialiser on the struct in the newer SDK. This OS
// has the same thing one level up, as an initialiser on the MLShapedArrayProtocol extension every
// shaped array conforms to, so the conversion itself is here -- only the entry point the app was
// compiled against is not.
//
// A stub cannot answer: the initialiser returns the array by value, so the caller reads a buffer
// pointer and a shape out of whatever was in the return buffer and then indexes it.
// The shim does not link CoreML, so what this reaches is left undefined and bound at load: the
// initialiser itself, and -- because it is a generic one on a protocol extension -- the metadata and
// the conformance that have to be handed to it. All three are exported by this OS.
// OSLIFT_UNDEFINED: _$s6CoreML21MLShapedArrayProtocolPAAEyxSo07MLMultiD0CcfC
// OSLIFT_UNDEFINED: _$s6CoreML13MLShapedArrayVMa
// OSLIFT_UNDEFINED: _$s6CoreML13MLShapedArrayVyxGAA0cD8ProtocolAAMc
// OSLIFT_PROVIDES: _$s6CoreML13MLShapedArrayVyACyxGSo07MLMultiD0CcfC
import CoreML

extension MLShapedArray {
	// The label keeps this from resolving to itself; the body picks the initialiser this OS has,
	// which is the protocol extension's, because the concrete one is not available at this target.
	@_silgen_name("$s6CoreML13MLShapedArrayVyACyxGSo07MLMultiD0CcfC")
	public init(oslift multiArray: MLMultiArray) {
		self.init(multiArray)
	}
}

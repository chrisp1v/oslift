// iOS 18 respecialised String.data(using:allowLossyConversion:) from an extension on
// StringProtocol onto String itself, so an app built against that SDK imports
//
//     $sSS10FoundationE4data5using20allowLossyConversion...   SS = Swift.String
//
// while 17.0 exports only
//
//     $sSy10FoundationE4data5using20allowLossyConversion...   Sy = Swift.StringProtocol
//
// which an alias cannot bridge: the generic one also takes type metadata and a protocol witness
// table, so branching to it with the concrete convention would pass garbage in those registers.
// OSLIFT_PROVIDES: _$sSS10FoundationE4data5using20allowLossyConversionAA4DataVSgSSAAE8EncodingV_SbtF
import Foundation

// The forward has to go through a generic function: the SDK this builds against declares the
// method on String too, so calling it on a String directly resolves to the symbol defined below
// and recurses until the stack is gone. Inside a generic over StringProtocol only the protocol
// extension applies.
@inline(never)
private func forwardData<S: StringProtocol>(_ string: S, _ encoding: String.Encoding,
                                            _ allowLossyConversion: Bool) -> Data? {
	return string.data(using: encoding, allowLossyConversion: allowLossyConversion)
}

extension String {
	@_silgen_name(
		"$sSS10FoundationE4data5using20allowLossyConversionAA4DataVSgSSAAE8EncodingV_SbtF")
	public func osliftData(using encoding: String.Encoding,
	                       allowLossyConversion: Bool) -> Data? {
		return forwardData(self, encoding, allowLossyConversion)
	}
}

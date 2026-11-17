// MarketplaceKit's AppDistributor is iOS 17.4, and ChatGPT 1.2026.293 asks for it at launch: its
// analytics SDK awaits AppDistributor.current, unguarded. On 17.0 the getter would otherwise be the
// layer's async abort stub, which ends the launch seven seconds in. An app this OS lifts was
// installed from the App Store, so .appStore is the true answer, not a stand-in for one.
//
// The type is real rather than the layer's zero-size stand-in, because the app takes the answer
// apart: it switches over it through the enum's value witnesses and the case tags MarketplaceKit
// exports, which a struct-shaped stand-in has neither of. Same cases in the same order as the SDK
// declares them, built with library evolution so that the case tags are exported constants, as the
// app reads them, and published under MarketplaceKit's names.
// OSLIFT_SWIFTFLAGS: -enable-library-evolution
// OSLIFT_PROVIDES: _$s14MarketplaceKit14AppDistributorO7currentACvgZ
// OSLIFT_PROVIDES: _$s14MarketplaceKit14AppDistributorO7currentACvgZTu
// OSLIFT_ALIAS: _$s14osliftforwards20OsliftAppDistributorOMa _$s14MarketplaceKit14AppDistributorOMa
// OSLIFT_ALIAS: _$s14osliftforwards20OsliftAppDistributorOMn _$s14MarketplaceKit14AppDistributorOMn
// OSLIFT_ALIAS: _$s14osliftforwards20OsliftAppDistributorON _$s14MarketplaceKit14AppDistributorON
// OSLIFT_ALIAS: _$s14osliftforwards20OsliftAppDistributorO8appStoreyA2CmFWC _$s14MarketplaceKit14AppDistributorO8appStoreyA2CmFWC
// OSLIFT_ALIAS: _$s14osliftforwards20OsliftAppDistributorO10testFlightyA2CmFWC _$s14MarketplaceKit14AppDistributorO10testFlightyA2CmFWC
// OSLIFT_ALIAS: _$s14osliftforwards20OsliftAppDistributorO11marketplaceyACSScACmFWC _$s14MarketplaceKit14AppDistributorO11marketplaceyACSScACmFWC
// OSLIFT_ALIAS: _$s14osliftforwards20OsliftAppDistributorO3webyA2CmFWC _$s14MarketplaceKit14AppDistributorO3webyA2CmFWC
// OSLIFT_ALIAS: _$s14osliftforwards20OsliftAppDistributorO5otheryA2CmFWC _$s14MarketplaceKit14AppDistributorO5otheryA2CmFWC
public enum OsliftAppDistributor {
	case appStore
	case testFlight
	case marketplace(String)
	case web
	case other
}

extension OsliftAppDistributor {
	// `static var current: AppDistributor { get async throws }`, as a function since only a
	// function takes @_silgen_name; a static getter of a type that is not generic is called the
	// same way, with nothing in self.
	@_silgen_name("$s14MarketplaceKit14AppDistributorO7currentACvgZ")
	public static func osliftCurrent() async throws -> OsliftAppDistributor {
		.appStore
	}
}

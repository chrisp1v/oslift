// Win-back offers are iOS 18, and the app was compiled against them. None of these can be stubbed:
// each answers with a value the caller reads, and a stub leaves it holding an array whose count and
// buffer pointer were never written, or a struct of stack words it then compares against a real one.
//
// What makes these answerable is that the true answer on an OS without win-back offers is a value
// this OS can represent: there are none, so the collections are empty, and a reason or an offer
// type that names one is a value nothing here will ever equal. Returning the empty collections also
// puts the rest out of reach -- the app can only build a win-back purchase option out of an offer it
// found, and it now finds none.
// OSLIFT_PROVIDES: _$s8StoreKit7ProductV16SubscriptionInfoV13winBackOffersSayAC0D5OfferVGvg
// OSLIFT_PROVIDES: _$s8StoreKit7ProductV16SubscriptionInfoV07RenewalE0V23eligibleWinBackOfferIDsSaySSGvg
// OSLIFT_PROVIDES: _$s8StoreKit7ProductV17SubscriptionOfferV0E4TypeV7winBackAGvgZ
// OSLIFT_PROVIDES: _$s8StoreKit7MessageV6ReasonV12winBackOfferAEvgZ
import StoreKit

extension Product.SubscriptionInfo {
	// A stored property on the newer OS, so this OS has no field to read even in a layout that
	// otherwise matches: there is nothing behind it but the answer.
	@_silgen_name("$s8StoreKit7ProductV16SubscriptionInfoV13winBackOffersSayAC0D5OfferVGvg")
	public func osliftWinBackOffers() -> [Product.SubscriptionOffer] {
		[]
	}
}

extension Product.SubscriptionInfo.RenewalInfo {
	@_silgen_name("$s8StoreKit7ProductV16SubscriptionInfoV07RenewalE0V23eligibleWinBackOfferIDsSaySSGvg")
	public func osliftEligibleWinBackOfferIDs() -> [String] {
		[]
	}
}

extension Product.SubscriptionOffer.OfferType {
	// Raw-representable over a string, and this is the string the newer OS uses: the offer types
	// carry the names the signed payload uses, and no offer this OS produces is of this type, so
	// comparing one against it is false either way.
	@_silgen_name("$s8StoreKit7ProductV17SubscriptionOfferV0E4TypeV7winBackAGvgZ")
	public static func osliftWinBack() -> Product.SubscriptionOffer.OfferType {
		Product.SubscriptionOffer.OfferType(rawValue: "winBack")
	}
}

// StoreKit's Message is iOS 16; the pack is built for 15.0, so the initializer this calls is weak
// and 15.0, which has no messages to compare, loads the pack without it.
@available(iOS 16.0, *)
extension Message.Reason {
	// Raw-representable over an integer, where this OS names three reasons and does not name this
	// one. The value matters only in being equal to none of them: a message this OS delivers is
	// never a win-back message, so the comparison the app makes has to come out false. Int.min is
	// chosen for being a value no reason StoreKit assigns can collide with.
	@_silgen_name("$s8StoreKit7MessageV6ReasonV12winBackOfferAEvgZ")
	public static func osliftWinBackOffer() -> Message.Reason {
		Message.Reason(rawValue: Int.min)
	}
}

// UIListContentConfiguration.header() and footer() are iOS 18, and they are plainHeader() and
// plainFooter() renamed -- the SDK says so itself: each older name is marked
// "deprecated: 18.0, renamed: header". So the forward is the rename undone, and nothing is lost.
//
// A stub cannot stand in for either. They return a struct by value, so a stub that logs and
// returns leaves the caller holding whatever the result words happened to be; the app then sets
// .text on that and UIKit sends -copy to a receiver that was never an object. That crash lands in
// objc_msgSend with nothing of the app on the stack, a long way from the missing symbol.
// OSLIFT_PROVIDES: _$s5UIKit26UIListContentConfigurationV6headerACyFZ
// OSLIFT_PROVIDES: _$s5UIKit26UIListContentConfigurationV6footerACyFZ
import UIKit

extension UIListContentConfiguration {
	@_silgen_name("$s5UIKit26UIListContentConfigurationV6headerACyFZ")
	public static func osliftHeader() -> UIListContentConfiguration {
		return plainHeader()
	}

	@_silgen_name("$s5UIKit26UIListContentConfigurationV6footerACyFZ")
	public static func osliftFooter() -> UIListContentConfiguration {
		return plainFooter()
	}
}

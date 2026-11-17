// UIBackgroundConfiguration.listCell() is iOS 18, and it is the one configuration that replaced
// three: the SDK marks listPlainCell(), listGroupedCell() and listSidebarCell() all
// "deprecated: 18.0, renamed: listCell". The plain one is the forward, being the configuration for
// a list in the default style; a sidebar or grouped list asked for its own on this OS and still
// resolves to it.
//
// A stub cannot stand in. It answers with a struct by value, so the caller reads a background
// configuration out of whatever the return buffer held and hands it to UIKit.
// OSLIFT_PROVIDES: _$s5UIKit25UIBackgroundConfigurationV8listCellACyFZ
import UIKit

extension UIBackgroundConfiguration {
	@_silgen_name("$s5UIKit25UIBackgroundConfigurationV8listCellACyFZ")
	public static func osliftListCell() -> UIBackgroundConfiguration {
		listPlainCell()
	}
}

// Declarations that reproduce the mangled symbols iOS 18's ImagePlayground exports, so an
// app built against it can bind and launch on an OS that has no such framework.
//
// These are deliberately non-functional. ImagePlayground is backed by Apple Intelligence,
// which does not exist on this OS at all, so there is nothing to forward to -- an app can
// only reach these by ignoring its own availability check, and trapping is the honest
// behaviour. A strong import needs an address at load time, not an implementation.
//
// Dispatch thunks (Tj) are only emitted for class members under library evolution, which is
// how OS frameworks are built, so this must be compiled with -enable-library-evolution.
import UIKit

public struct ImagePlaygroundConcept {
	public static func text(_ text: String) -> ImagePlaygroundConcept {
		ImagePlaygroundConcept()
	}
}

open class ImagePlaygroundViewController {
	public protocol Delegate: AnyObject {}

	open var sourceImage: UIImage?
	open var concepts: [ImagePlaygroundConcept]
	open weak var delegate: (any Delegate)?

	public init() {
		fatalError("oslift: ImagePlayground is unavailable on this OS")
	}
}

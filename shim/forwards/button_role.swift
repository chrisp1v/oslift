// ButtonRole.close and .confirm are iOS 26. The struct is opaque -- no raw value, no initialiser --
// so the only roles this OS can produce are the two it declares, and a value has to be one of them.
//
// close is cancel in all but name: both dismiss without committing, and SwiftUI gives both the same
// placement and the same Escape binding. Nothing is lost there.
//
// confirm is an approximation and the lesser of two wrong answers. It is the affirmative action,
// which this OS expresses as a button with no role at all -- and a role is what the signature
// demands, so that cannot be said here. Standing in cancel for it keeps the button present and its
// action intact, at the cost of its prominence, and inside an alert or a confirmation dialog it
// takes the cancel button's placement. What it replaces is a struct read out of the return buffer:
// an arbitrary role on every call, which SwiftUI has no case for.
// OSLIFT_PROVIDES: _$s7SwiftUI10ButtonRoleV5closeACvgZ
// OSLIFT_PROVIDES: _$s7SwiftUI10ButtonRoleV7confirmACvgZ
import SwiftUI

extension ButtonRole {
	@_silgen_name("$s7SwiftUI10ButtonRoleV5closeACvgZ")
	public static func osliftClose() -> ButtonRole {
		.cancel
	}

	@_silgen_name("$s7SwiftUI10ButtonRoleV7confirmACvgZ")
	public static func osliftConfirm() -> ButtonRole {
		.cancel
	}
}

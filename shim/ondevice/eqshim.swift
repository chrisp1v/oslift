// A generic call through a witness table, so the convention of a hand-written witness can be
// measured rather than assumed. Compiled into tryconvention only; nothing ships this.
@inline(never)
@_silgen_name("oslift_generic_eq")
public func osliftGenericEq<T: Equatable>(_ a: T, _ b: T) -> Bool {
	return a == b
}

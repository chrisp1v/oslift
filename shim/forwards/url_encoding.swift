// URL(string:encodingInvalidCharacters:), iOS 17's initialiser, which also became what URL(string:)
// means for an app built for iOS 17 or later: a string with characters a URL cannot hold -- a
// space, a quote, a non-ASCII letter -- is percent-encoded rather than refused. 16.5's Foundation
// has neither, so the stub said nil, and Goodnotes 7.1.36 hit its own fatalError building an API
// request URL whose query it had not encoded itself.
//
// Here: the string as it stands where the older parser takes it, and otherwise, when asked to,
// with every character outside a URL's character set percent-encoded. The set kept is RFC 3986's
// unreserved and reserved characters and `%`, so delimiters keep their meaning and an escape
// already in the string is not encoded twice -- what iOS 17 does for a string that is a URL apart
// from its invalid characters. The string arrives borrowed (__shared) and the URL? is returned
// through x8, URL being resilient; where the OS has the initialiser the layer re-exports its own.
//
// OSLIFT_PROVIDES: _$s10Foundation3URLV6string25encodingInvalidCharactersACSgSSh_SbtcfC
// OSLIFT_PROVIDES: _$s10Foundation13URLComponentsV6string25encodingInvalidCharactersACSgSSh_SbtcfC
import Foundation

private let osliftURLCharacters: CharacterSet = {
	var allowed = CharacterSet(charactersIn: "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ")
	allowed.insert(charactersIn: "0123456789-._~:/?#[]@!$&'()*+,;=%")
	return allowed
}()

@_silgen_name("$s10Foundation3URLV6string25encodingInvalidCharactersACSgSSh_SbtcfC")
public func osliftURL(string: __shared String, encodingInvalidCharacters: Bool) -> URL? {
	if let url = URL(string: string) {
		return url
	}
	guard encodingInvalidCharacters,
	      let encoded = string.addingPercentEncoding(withAllowedCharacters: osliftURLCharacters)
	else {
		return nil
	}
	return URL(string: encoded)
}

// URLComponents(string:encodingInvalidCharacters:), the same initialiser on URLComponents (iOS 17),
// answered the same way; the Claude app reached it through the stub.
@_silgen_name("$s10Foundation13URLComponentsV6string25encodingInvalidCharactersACSgSSh_SbtcfC")
public func osliftURLComponents(string: __shared String, encodingInvalidCharacters: Bool)
    -> URLComponents? {
	if let components = URLComponents(string: string) {
		return components
	}
	guard encodingInvalidCharacters,
	      let encoded = string.addingPercentEncoding(withAllowedCharacters: osliftURLCharacters)
	else {
		return nil
	}
	return URLComponents(string: encoded)
}

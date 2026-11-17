// IntentParameter's IntentFile initialiser in the newer SDK's spelling, which names the accepted
// content types as UTTypes. ChatGPT 1.2026.293 declares an intent's file parameter with it, and
// AppIntents builds every intent's parameters at launch: a stub's null comes back as the
// parameter, and AppIntents faults at 0x0 reading the intent's `_image`.
//
// This OS has the same initialiser taking the types' identifiers, which is what a UTType hands
// AppIntents in the end, so the newer one is answered with that.
//
// That one is called by its symbol rather than its name, because its default value and type
// identifiers are declared _const: the compiler accepts only literals there, for the metadata it
// extracts from an app's own intents. At run time they are ordinary arguments.
//
// Static rather than an init because that is what @_silgen_name can be put on. The two lower the
// same: IntentParameter is a class, so both take its metatype in self and read Value from it. What
// differs is ownership -- an initialiser consumes its arguments -- so the parameters say __owned.
// OSLIFT_PROVIDES: _$s10AppIntents15IntentParameterCA2A0C4FileV9ValueTypeRtzrlE5title11description7default21supportedContentTypes07requestF6Dialog23inputConnectionBehaviorACyxG10Foundation23LocalizedStringResourceV_AQSg09UnwrappedG0QzSgSay07UniformG11Identifiers6UTTypeVGAA0cO0VSgAA05InputqR0OYttcfC
import AppIntents
import UniformTypeIdentifiers

// AppIntents is iOS 16 and the pack is built for 15.0, which has no such framework. The reference
// to this OS's initialiser is one swiftc cannot mark weak, so mkshim links AppIntents weak.
@available(iOS 16.0, *)
extension IntentParameter where Value.ValueType == IntentFile {
	@_silgen_name("$s10AppIntents15IntentParameterCA2A0C4FileV9ValueTypeRtzrlE5title11description7default09supportedG11Identifiers07requestF6Dialog23inputConnectionBehaviorACyxG10Foundation23LocalizedStringResourceV_AQSg09UnwrappedG0QzSgYtSaySSGYtAA0cN0VSgAA05InputpQ0OYttcfC")
	static func osliftFileParameter(title: __owned LocalizedStringResource,
	                                description: __owned LocalizedStringResource?,
	                                default defaultValue: __owned Value.UnwrappedType?,
	                                supportedTypeIdentifiers: __owned [String],
	                                requestValueDialog: __owned IntentDialog?,
	                                inputConnectionBehavior: InputConnectionBehavior)
	    -> IntentParameter<Value>

	@_silgen_name("$s10AppIntents15IntentParameterCA2A0C4FileV9ValueTypeRtzrlE5title11description7default21supportedContentTypes07requestF6Dialog23inputConnectionBehaviorACyxG10Foundation23LocalizedStringResourceV_AQSg09UnwrappedG0QzSgSay07UniformG11Identifiers6UTTypeVGAA0cO0VSgAA05InputqR0OYttcfC")
	public static func osliftFileParameter(title: __owned LocalizedStringResource,
	                                       description: __owned LocalizedStringResource?,
	                                       default defaultValue: __owned Value.UnwrappedType?,
	                                       supportedContentTypes: __owned [UTType],
	                                       requestValueDialog: __owned IntentDialog?,
	                                       inputConnectionBehavior: InputConnectionBehavior)
	    -> IntentParameter<Value> {
		osliftFileParameter(title: title, description: description, default: defaultValue,
		                    supportedTypeIdentifiers: supportedContentTypes.map(\.identifier),
		                    requestValueDialog: requestValueDialog,
		                    inputConnectionBehavior: inputConnectionBehavior)
	}
}

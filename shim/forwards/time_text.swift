// iOS 18's time text: Text(_:format:) over a TimeDataSource, the format style protocol it takes --
// DiscreteFormatStyle -- with Date.AnchoredRelativeFormatStyle and Duration's two format styles as
// conformers, and the data sources TimeDataSource.currentDate, durationOffset(to:) and
// dateRange(startingAt:)/dateRange(endingAt:). Claude says how long ago each artifact was edited
// with them, and ChatGPT how long a call has run. With the layer's stand-ins the text was empty:
// the initialiser was a stub that gave back Text(verbatim: ""), the style's format(_:) gave back
// "", and Duration.UnitsFormatStyle's conformance was a zero word the app built a witness table
// from.
//
// iOS 18 keeps such a text current as time passes, drawing it again each time the format's output
// changes, which DiscreteFormatStyle's discreteInput(before:)/(after:) tell it. 17.0 has no such
// text, so this one is the value when the view is built: the same words, which change when the view
// is next updated rather than on their own. durationOffset(to:) is the time since the date, as an
// elapsed-time clock counts it -- negative for a date still to come, as on iOS 18. An anchored
// relative style formats its anchor relative to the date it is handed, which 17.0's
// RelativeDateTimeFormatter does with the same presentation, units, locale, calendar and
// capitalisation; its allowed fields have no counterpart there and are kept but not applied.
//
// DiscreteFormatStyle is declared here as Foundation's, its requirements in the SDK's order, so an
// app's own conformance to it is built against the same table the pack reads; the defaults the SDK
// gives an input of Date, Duration, a FloatingPoint or a FixedWidthInteger are here too. The
// module is built for library evolution, so the protocol's dispatch thunks and method descriptors
// are exported as an app calls them. TimeDataSource is SwiftUI's by its declaration (subviews.swift
// says why the version is the deployment target). What lives in another module's type -- Date's
// AnchoredRelativeFormatStyle, which @_originallyDefinedIn cannot name, Text's initialiser and
// the conformances of Duration's styles -- is this module's under a name of its own and published
// under the SDK's.
// OSLIFT_SWIFTFLAGS: -enable-library-evolution
// OSLIFT_PROVIDES: _$s10Foundation19DiscreteFormatStyleMp
// OSLIFT_PROVIDES: _$s10Foundation19DiscreteFormatStyleP13discreteInput5after0cF0QzSgAG_tFTj
// OSLIFT_PROVIDES: _$s10Foundation19DiscreteFormatStyleP13discreteInput5after0cF0QzSgAG_tFTq
// OSLIFT_PROVIDES: _$s10Foundation19DiscreteFormatStyleP13discreteInput6before0cF0QzSgAG_tFTj
// OSLIFT_PROVIDES: _$s10Foundation19DiscreteFormatStyleP13discreteInput6before0cF0QzSgAG_tFTq
// OSLIFT_PROVIDES: _$s10Foundation19DiscreteFormatStyleP5input5after0C5InputQzSgAG_tFTj
// OSLIFT_PROVIDES: _$s10Foundation19DiscreteFormatStyleP5input5after0C5InputQzSgAG_tFTq
// OSLIFT_PROVIDES: _$s10Foundation19DiscreteFormatStyleP5input6before0C5InputQzSgAG_tFTj
// OSLIFT_PROVIDES: _$s10Foundation19DiscreteFormatStyleP5input6before0C5InputQzSgAG_tFTq
// OSLIFT_PROVIDES: _$s10Foundation19DiscreteFormatStylePAA0cD0Tb
// OSLIFT_PROVIDES: _$s10Foundation19DiscreteFormatStyleTL
// OSLIFT_PROVIDES: _$s7SwiftUI14TimeDataSourceVMa
// OSLIFT_PROVIDES: _$s7SwiftUI14TimeDataSourceVMn
// OSLIFT_ALIAS: _$s10Foundation19DiscreteFormatStyleP14osliftforwardsAA4DateV0C5InputRtzrlE5input5afterAFSgAF_tF _$s10Foundation19DiscreteFormatStylePA2A4DateV0C5InputRtzrlE5input5afterAESgAE_tF
// OSLIFT_ALIAS: _$s10Foundation19DiscreteFormatStyleP14osliftforwardsAA4DateV0C5InputRtzrlE5input6beforeAFSgAF_tF _$s10Foundation19DiscreteFormatStylePA2A4DateV0C5InputRtzrlE5input6beforeAESgAE_tF
// OSLIFT_ALIAS: _$s10Foundation19DiscreteFormatStyleP14osliftforwardsSF0C5InputRpzrlE5input5afterAFSgAF_tF _$s10Foundation19DiscreteFormatStylePAASF0C5InputRpzrlE5input5afterAESgAE_tF
// OSLIFT_ALIAS: _$s10Foundation19DiscreteFormatStyleP14osliftforwardsSF0C5InputRpzrlE5input6beforeAFSgAF_tF _$s10Foundation19DiscreteFormatStylePAASF0C5InputRpzrlE5input6beforeAESgAE_tF
// OSLIFT_ALIAS: _$s10Foundation19DiscreteFormatStyleP14osliftforwardss17FixedWidthInteger0C5InputRpzrlE5input5afterAGSgAG_tF _$s10Foundation19DiscreteFormatStylePAAs17FixedWidthInteger0C5InputRpzrlE5input5afterAFSgAF_tF
// OSLIFT_ALIAS: _$s10Foundation19DiscreteFormatStyleP14osliftforwardss17FixedWidthInteger0C5InputRpzrlE5input6beforeAGSgAG_tF _$s10Foundation19DiscreteFormatStylePAAs17FixedWidthInteger0C5InputRpzrlE5input6beforeAFSgAF_tF
// OSLIFT_ALIAS: _$s10Foundation19DiscreteFormatStyleP14osliftforwardss8DurationV0C5InputRtzrlE5input5afterAFSgAF_tF _$s10Foundation19DiscreteFormatStylePAAs8DurationV0C5InputRtzrlE5input5afterAESgAE_tF
// OSLIFT_ALIAS: _$s10Foundation19DiscreteFormatStyleP14osliftforwardss8DurationV0C5InputRtzrlE5input6beforeAFSgAF_tF _$s10Foundation19DiscreteFormatStylePAAs8DurationV0C5InputRtzrlE5input6beforeAESgAE_tF
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV05unitsF010Foundation4DateV0deF0V05UnitsF0VvM _$s10Foundation4DateV27AnchoredRelativeFormatStyleV05unitsF0AC0deF0V05UnitsF0VvM
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV05unitsF010Foundation4DateV0deF0V05UnitsF0Vvg _$s10Foundation4DateV27AnchoredRelativeFormatStyleV05unitsF0AC0deF0V05UnitsF0Vvg
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV05unitsF010Foundation4DateV0deF0V05UnitsF0VvpMV _$s10Foundation4DateV27AnchoredRelativeFormatStyleV05unitsF0AC0deF0V05UnitsF0VvpMV
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV05unitsF010Foundation4DateV0deF0V05UnitsF0Vvs _$s10Foundation4DateV27AnchoredRelativeFormatStyleV05unitsF0AC0deF0V05UnitsF0Vvs
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV12presentation10Foundation4DateV0deF0V12PresentationVvM _$s10Foundation4DateV27AnchoredRelativeFormatStyleV12presentationAC0deF0V12PresentationVvM
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV12presentation10Foundation4DateV0deF0V12PresentationVvg _$s10Foundation4DateV27AnchoredRelativeFormatStyleV12presentationAC0deF0V12PresentationVvg
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV12presentation10Foundation4DateV0deF0V12PresentationVvpMV _$s10Foundation4DateV27AnchoredRelativeFormatStyleV12presentationAC0deF0V12PresentationVvpMV
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV12presentation10Foundation4DateV0deF0V12PresentationVvs _$s10Foundation4DateV27AnchoredRelativeFormatStyleV12presentationAC0deF0V12PresentationVvs
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV13allowedFieldsShy10Foundation4DateV010ComponentseF0V5FieldVGvM _$s10Foundation4DateV27AnchoredRelativeFormatStyleV13allowedFieldsShyAC010ComponentseF0V5FieldVGvM
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV13allowedFieldsShy10Foundation4DateV010ComponentseF0V5FieldVGvg _$s10Foundation4DateV27AnchoredRelativeFormatStyleV13allowedFieldsShyAC010ComponentseF0V5FieldVGvg
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV13allowedFieldsShy10Foundation4DateV010ComponentseF0V5FieldVGvpMV _$s10Foundation4DateV27AnchoredRelativeFormatStyleV13allowedFieldsShyAC010ComponentseF0V5FieldVGvpMV
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV13allowedFieldsShy10Foundation4DateV010ComponentseF0V5FieldVGvs _$s10Foundation4DateV27AnchoredRelativeFormatStyleV13allowedFieldsShyAC010ComponentseF0V5FieldVGvs
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV13discreteInput5after10Foundation4DateVSgAH_tF _$s10Foundation4DateV27AnchoredRelativeFormatStyleV13discreteInput5afterACSgAC_tF
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV13discreteInput6before10Foundation4DateVSgAH_tF _$s10Foundation4DateV27AnchoredRelativeFormatStyleV13discreteInput6beforeACSgAC_tF
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV21capitalizationContext10Foundation0ef14CapitalizationH0VvM _$s10Foundation4DateV27AnchoredRelativeFormatStyleV21capitalizationContextAA0ef14CapitalizationH0VvM
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV21capitalizationContext10Foundation0ef14CapitalizationH0Vvg _$s10Foundation4DateV27AnchoredRelativeFormatStyleV21capitalizationContextAA0ef14CapitalizationH0Vvg
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV21capitalizationContext10Foundation0ef14CapitalizationH0VvpMV _$s10Foundation4DateV27AnchoredRelativeFormatStyleV21capitalizationContextAA0ef14CapitalizationH0VvpMV
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV21capitalizationContext10Foundation0ef14CapitalizationH0Vvs _$s10Foundation4DateV27AnchoredRelativeFormatStyleV21capitalizationContextAA0ef14CapitalizationH0Vvs
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV2eeoiySbAC_ACtFZ _$s10Foundation4DateV27AnchoredRelativeFormatStyleV2eeoiySbAE_AEtFZ
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV4fromACs7Decoder_p_tKcfC _$s10Foundation4DateV27AnchoredRelativeFormatStyleV4fromAEs7Decoder_p_tKcfC
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV4hash4intoys6HasherVz_tF _$s10Foundation4DateV27AnchoredRelativeFormatStyleV4hash4intoys6HasherVz_tF
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV12osliftAnchor12presentation05unitsF06locale8calendar21capitalizationContextAC10Foundation4DateV_AL0deF0V12PresentationVAN05UnitsF0VAJ6LocaleVAJ8CalendarVAJ0ef14CapitalizationN0VtcfC _$s10Foundation4DateV27AnchoredRelativeFormatStyleV6anchor12presentation05unitsF06locale8calendar21capitalizationContextAeC_AC0deF0V12PresentationVAM05UnitsF0VAA6LocaleVAA8CalendarVAA0ef14CapitalizationM0VtcfC
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV12osliftAnchor13allowedFields12presentation05unitsF06locale8calendar21capitalizationContextAC10Foundation4DateV_ShyAM010ComponentseF0V5FieldVGAM0deF0V12PresentationVAT05UnitsF0VAK6LocaleVAK8CalendarVAK0ef14CapitalizationP0VtcfC _$s10Foundation4DateV27AnchoredRelativeFormatStyleV6anchor13allowedFields12presentation05unitsF06locale8calendar21capitalizationContextAeC_ShyAC010ComponentseF0V5FieldVGAC0deF0V12PresentationVAS05UnitsF0VAA6LocaleVAA8CalendarVAA0ef14CapitalizationO0VtcfC
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV6anchor10Foundation4DateVvM _$s10Foundation4DateV27AnchoredRelativeFormatStyleV6anchorACvM
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV6anchor10Foundation4DateVvg _$s10Foundation4DateV27AnchoredRelativeFormatStyleV6anchorACvg
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV6anchor10Foundation4DateVvpMV _$s10Foundation4DateV27AnchoredRelativeFormatStyleV6anchorACvpMV
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV6anchor10Foundation4DateVvs _$s10Foundation4DateV27AnchoredRelativeFormatStyleV6anchorACvs
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV6encode2toys7Encoder_p_tKF _$s10Foundation4DateV27AnchoredRelativeFormatStyleV6encode2toys7Encoder_p_tKF
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV6formatySS10Foundation4DateVF _$s10Foundation4DateV27AnchoredRelativeFormatStyleV6formatySSACF
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV6locale10Foundation6LocaleVvM _$s10Foundation4DateV27AnchoredRelativeFormatStyleV6localeAA6LocaleVvM
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV6locale10Foundation6LocaleVvg _$s10Foundation4DateV27AnchoredRelativeFormatStyleV6localeAA6LocaleVvg
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV6locale10Foundation6LocaleVvpMV _$s10Foundation4DateV27AnchoredRelativeFormatStyleV6localeAA6LocaleVvpMV
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV6locale10Foundation6LocaleVvs _$s10Foundation4DateV27AnchoredRelativeFormatStyleV6localeAA6LocaleVvs
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV6localeyAC10Foundation6LocaleVF _$s10Foundation4DateV27AnchoredRelativeFormatStyleV6localeyAeA6LocaleVF
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV8calendar10Foundation8CalendarVvM _$s10Foundation4DateV27AnchoredRelativeFormatStyleV8calendarAA8CalendarVvM
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV8calendar10Foundation8CalendarVvg _$s10Foundation4DateV27AnchoredRelativeFormatStyleV8calendarAA8CalendarVvg
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV8calendar10Foundation8CalendarVvpMV _$s10Foundation4DateV27AnchoredRelativeFormatStyleV8calendarAA8CalendarVvpMV
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV8calendar10Foundation8CalendarVvs _$s10Foundation4DateV27AnchoredRelativeFormatStyleV8calendarAA8CalendarVvs
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV9hashValueSivg _$s10Foundation4DateV27AnchoredRelativeFormatStyleV9hashValueSivg
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV9hashValueSivpMV _$s10Foundation4DateV27AnchoredRelativeFormatStyleV9hashValueSivpMV
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV10Foundation08DiscreteeF0AAMc _$s10Foundation4DateV27AnchoredRelativeFormatStyleVAA08DiscreteeF0AAMc
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV10Foundation08DiscreteeF0AAWP _$s10Foundation4DateV27AnchoredRelativeFormatStyleVAA08DiscreteeF0AAWP
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleV10Foundation0eF0AAMc _$s10Foundation4DateV27AnchoredRelativeFormatStyleVAA0eF0AAMc
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleVMa _$s10Foundation4DateV27AnchoredRelativeFormatStyleVMa
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleVMn _$s10Foundation4DateV27AnchoredRelativeFormatStyleVMn
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleVN _$s10Foundation4DateV27AnchoredRelativeFormatStyleVN
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleVSEAAMc _$s10Foundation4DateV27AnchoredRelativeFormatStyleVSEAAMc
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleVSHAAMc _$s10Foundation4DateV27AnchoredRelativeFormatStyleVSHAAMc
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleVSQAAMc _$s10Foundation4DateV27AnchoredRelativeFormatStyleVSQAAMc
// OSLIFT_ALIAS: _$s14osliftforwards33OsliftAnchoredRelativeFormatStyleVSeAAMc _$s10Foundation4DateV27AnchoredRelativeFormatStyleVSeAAMc
// OSLIFT_ALIAS: _$s7SwiftUI14TimeDataSourceV14osliftforwardsE11currentDateACy10Foundation0H0VGvgZ _$s7SwiftUI14TimeDataSourceV11currentDateACy10Foundation0G0VGvgZ
// OSLIFT_ALIAS: _$s7SwiftUI14TimeDataSourceV14osliftforwardsE11currentDateACy10Foundation0H0VGvpZMV _$s7SwiftUI14TimeDataSourceV11currentDateACy10Foundation0G0VGvpZMV
// OSLIFT_ALIAS: _$s7SwiftUI14TimeDataSourceV14osliftforwardsE14durationOffset2toACys8DurationVG10Foundation4DateV_tFZ _$s7SwiftUI14TimeDataSourceV14durationOffset2toACys8DurationVG10Foundation4DateV_tFZ
// OSLIFT_ALIAS: _$s7SwiftUI14TimeDataSourceV14osliftforwardsE9dateRange10startingAtACySny10Foundation4DateVGGAI_tFZ _$s7SwiftUI14TimeDataSourceV9dateRange10startingAtACySny10Foundation4DateVGGAH_tFZ
// OSLIFT_ALIAS: _$s7SwiftUI14TimeDataSourceV14osliftforwardsE9dateRange8endingAtACySny10Foundation4DateVGGAI_tFZ _$s7SwiftUI14TimeDataSourceV9dateRange8endingAtACySny10Foundation4DateVGGAH_tFZ
// OSLIFT_ALIAS: _$s7SwiftUI4TextV14osliftforwardsE16osliftTimeSource6formatAcA0f4DataG0VyxG_q_tc11FormatInputQy_Rsz10Foundation08DiscreteJ5StyleR_AL16AttributedStringV0J6OutputRt_r0_lufC _$s7SwiftUI4TextVAAE_6formatAcA14TimeDataSourceVyxG_q_tc11FormatInputQy_Rsz10Foundation08DiscreteH5StyleR_AJ16AttributedStringV0H6OutputRt_r0_lufC
// OSLIFT_ALIAS: _$s7SwiftUI4TextV14osliftforwardsE16osliftTimeSource6formatAcA0f4DataG0VyxG_q_tc11FormatInputQy_Rsz10Foundation08DiscreteJ5StyleR_SS0J6OutputRt_r0_lufC _$s7SwiftUI4TextVAAE_6formatAcA14TimeDataSourceVyxG_q_tc11FormatInputQy_Rsz10Foundation08DiscreteH5StyleR_SS0H6OutputRt_r0_lufC
// OSLIFT_ALIAS: _$ss8DurationV10FoundationE15TimeFormatStyleV14osliftforwardsE13discreteInput5afterABSgAB_tF _$ss8DurationV10FoundationE15TimeFormatStyleV13discreteInput5afterABSgAB_tF
// OSLIFT_ALIAS: _$ss8DurationV10FoundationE15TimeFormatStyleV14osliftforwardsE13discreteInput6beforeABSgAB_tF _$ss8DurationV10FoundationE15TimeFormatStyleV13discreteInput6beforeABSgAB_tF
// OSLIFT_ALIAS: _$ss8DurationV10FoundationE15TimeFormatStyleVAC08DiscretedE014osliftforwardsMc _$ss8DurationV10FoundationE15TimeFormatStyleVAC08DiscretedE0ACMc
// OSLIFT_ALIAS: _$ss8DurationV10FoundationE15TimeFormatStyleVAC08DiscretedE014osliftforwardsWP _$ss8DurationV10FoundationE15TimeFormatStyleVAC08DiscretedE0ACWP
// OSLIFT_ALIAS: _$ss8DurationV10FoundationE16UnitsFormatStyleV14osliftforwardsE13discreteInput5afterABSgAB_tF _$ss8DurationV10FoundationE16UnitsFormatStyleV13discreteInput5afterABSgAB_tF
// OSLIFT_ALIAS: _$ss8DurationV10FoundationE16UnitsFormatStyleV14osliftforwardsE13discreteInput6beforeABSgAB_tF _$ss8DurationV10FoundationE16UnitsFormatStyleV13discreteInput6beforeABSgAB_tF
// OSLIFT_ALIAS: _$ss8DurationV10FoundationE16UnitsFormatStyleVAC08DiscretedE014osliftforwardsMc _$ss8DurationV10FoundationE16UnitsFormatStyleVAC08DiscretedE0ACMc
// OSLIFT_ALIAS: _$ss8DurationV10FoundationE16UnitsFormatStyleVAC08DiscretedE014osliftforwardsWP _$ss8DurationV10FoundationE16UnitsFormatStyleVAC08DiscretedE0ACWP
import Foundation
import SwiftUI

// ---- DiscreteFormatStyle ----

@available(iOS 15.0, *)
@_originallyDefinedIn(module: "Foundation", iOS 15.0)
public protocol DiscreteFormatStyle<FormatInput, FormatOutput>: FormatStyle {
	func discreteInput(before input: FormatInput) -> FormatInput?
	func discreteInput(after input: FormatInput) -> FormatInput?
	func input(before input: FormatInput) -> FormatInput?
	func input(after input: FormatInput) -> FormatInput?
}

// The input next to `input`, below or above it: what iOS 18's defaults give for the input types it
// gives one for.
@available(iOS 15.0, *)
extension DiscreteFormatStyle where FormatInput == Date {
	public func input(before input: Date) -> Date? {
		Date(timeIntervalSinceReferenceDate: input.timeIntervalSinceReferenceDate.nextDown)
	}

	public func input(after input: Date) -> Date? {
		Date(timeIntervalSinceReferenceDate: input.timeIntervalSinceReferenceDate.nextUp)
	}
}

@available(iOS 16.0, *)
extension DiscreteFormatStyle where FormatInput == Duration {
	public func input(before input: Duration) -> Duration? {
		input - oneAttosecond
	}

	public func input(after input: Duration) -> Duration? {
		input + oneAttosecond
	}
}

@available(iOS 16.0, *)
private let oneAttosecond = Duration(secondsComponent: 0, attosecondsComponent: 1)

@available(iOS 15.0, *)
extension DiscreteFormatStyle where FormatInput: FloatingPoint {
	public func input(before input: FormatInput) -> FormatInput? {
		input.isFinite ? input.nextDown : nil
	}

	public func input(after input: FormatInput) -> FormatInput? {
		input.isFinite ? input.nextUp : nil
	}
}

@available(iOS 15.0, *)
extension DiscreteFormatStyle where FormatInput: FixedWidthInteger {
	public func input(before input: FormatInput) -> FormatInput? {
		input == .min ? nil : input - 1
	}

	public func input(after input: FormatInput) -> FormatInput? {
		input == .max ? nil : input + 1
	}
}

// ---- Date.AnchoredRelativeFormatStyle ----

@available(iOS 15.0, *)
public struct OsliftAnchoredRelativeFormatStyle: Codable, Hashable, Sendable {
	public var anchor: Date
	public var presentation: Date.RelativeFormatStyle.Presentation
	public var unitsStyle: Date.RelativeFormatStyle.UnitsStyle
	public var capitalizationContext: FormatStyleCapitalizationContext
	public var locale: Locale
	public var calendar: Calendar
	public var allowedFields: Set<Date.ComponentsFormatStyle.Field>

	public init(osliftAnchor anchor: Date, allowedFields: Set<Date.ComponentsFormatStyle.Field>,
	            presentation: Date.RelativeFormatStyle.Presentation,
	            unitsStyle: Date.RelativeFormatStyle.UnitsStyle, locale: Locale,
	            calendar: Calendar, capitalizationContext: FormatStyleCapitalizationContext) {
		self.anchor = anchor
		self.allowedFields = allowedFields
		self.presentation = presentation
		self.unitsStyle = unitsStyle
		self.locale = locale
		self.calendar = calendar
		self.capitalizationContext = capitalizationContext
	}

	// iOS 18's init without allowedFields: every field, as its own default says.
	public init(osliftAnchor anchor: Date, presentation: Date.RelativeFormatStyle.Presentation,
	            unitsStyle: Date.RelativeFormatStyle.UnitsStyle, locale: Locale,
	            calendar: Calendar, capitalizationContext: FormatStyleCapitalizationContext) {
		self.init(osliftAnchor: anchor,
		          allowedFields: [.year, .month, .week, .day, .hour, .minute, .second],
		          presentation: presentation, unitsStyle: unitsStyle, locale: locale,
		          calendar: calendar, capitalizationContext: capitalizationContext)
	}

	// The anchor relative to `input`: "2 days ago" for an anchor two days before it.
	public func format(_ input: Date) -> String {
		let formatter = RelativeDateTimeFormatter()
		formatter.locale = locale
		formatter.calendar = calendar
		formatter.dateTimeStyle = presentation == .named ? .named : .numeric
		switch unitsStyle {
		case .abbreviated: formatter.unitsStyle = .abbreviated
		case .narrow: formatter.unitsStyle = .short
		case .spellOut: formatter.unitsStyle = .spellOut
		default: formatter.unitsStyle = .full
		}
		switch capitalizationContext {
		case .beginningOfSentence: formatter.formattingContext = .beginningOfSentence
		case .middleOfSentence: formatter.formattingContext = .middleOfSentence
		case .standalone: formatter.formattingContext = .standalone
		case .listItem: formatter.formattingContext = .listItem
		default: formatter.formattingContext = .unknown
		}
		return formatter.localizedString(for: anchor, relativeTo: input)
	}

	public func locale(_ locale: Locale) -> OsliftAnchoredRelativeFormatStyle {
		var style = self
		style.locale = locale
		return style
	}
}

// The output changes at most once a second, the finest unit a relative date names.
@available(iOS 15.0, *)
extension OsliftAnchoredRelativeFormatStyle: DiscreteFormatStyle {
	public func discreteInput(before input: Date) -> Date? {
		input.addingTimeInterval(-1)
	}

	public func discreteInput(after input: Date) -> Date? {
		input.addingTimeInterval(1)
	}
}

// ---- Duration's styles ----

// Each changes at most once a second at the precision an app shows a running time in.
@available(iOS 16.0, *)
extension Duration.UnitsFormatStyle: DiscreteFormatStyle {
	public func discreteInput(before input: Duration) -> Duration? {
		input - .seconds(1)
	}

	public func discreteInput(after input: Duration) -> Duration? {
		input + .seconds(1)
	}
}

@available(iOS 16.0, *)
extension Duration.TimeFormatStyle: DiscreteFormatStyle {
	public func discreteInput(before input: Duration) -> Duration? {
		input - .seconds(1)
	}

	public func discreteInput(after input: Duration) -> Duration? {
		input + .seconds(1)
	}
}

// ---- TimeDataSource ----

@available(iOS 15.0, *)
@_originallyDefinedIn(module: "SwiftUI", iOS 15.0)
public struct TimeDataSource<Value> {
	// The value now. A data source of iOS 18's is a description SwiftUI reads the value of as
	// time passes; this one is read once, when the text is made.
	let now: () -> Value
}

@available(iOS 15.0, *)
extension TimeDataSource: @unchecked Sendable where Value: Sendable {}

@available(iOS 15.0, *)
extension TimeDataSource {
	public static var currentDate: TimeDataSource<Date> {
		TimeDataSource<Date> { Date() }
	}

	@available(iOS 16.0, *)
	public static func durationOffset(to date: Date) -> TimeDataSource<Duration> {
		TimeDataSource<Duration> {
			let seconds = -date.timeIntervalSinceNow
			let whole = seconds.rounded(.towardZero)
			return Duration(secondsComponent: Int64(whole),
			                attosecondsComponent: Int64((seconds - whole) * 1e18))
		}
	}

	// From the date to now, or from now to the date, whichever way round they are.
	public static func dateRange(startingAt date: Date) -> TimeDataSource<Range<Date>> {
		TimeDataSource<Range<Date>> {
			let now = Date()
			return min(date, now) ..< max(date, now)
		}
	}

	public static func dateRange(endingAt date: Date) -> TimeDataSource<Range<Date>> {
		TimeDataSource<Range<Date>> {
			let now = Date()
			return min(now, date) ..< max(now, date)
		}
	}
}

// ---- Text ----

@available(iOS 15.0, *)
extension Text {
	public init<V, F>(osliftTimeSource source: TimeDataSource<V>, format: F)
		where V == F.FormatInput, F: DiscreteFormatStyle, F.FormatOutput == String {
		self.init(verbatim: format.format(source.now()))
	}

	public init<V, F>(osliftTimeSource source: TimeDataSource<V>, format: F)
		where V == F.FormatInput, F: DiscreteFormatStyle, F.FormatOutput == AttributedString {
		self.init(format.format(source.now()))
	}
}

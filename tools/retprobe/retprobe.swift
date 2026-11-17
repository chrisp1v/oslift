// Calls API this OS does not have, the way an app built against the newer SDK calls it, and uses
// what comes back: one check per shape of typed default the layer gives a stub
// (shim/ondevice/mklayer_stubs.c). Each check prints one line, "<check>: <what the caller saw>",
// which tools/retprobe/run.py compares with what the default is.
//
//   retprobe <check>
//
// Built at a 17.0 deployment target with availability checking off, so nothing here asks whether
// the OS has the API: every call goes to the layer's stub, as an app's call does once its own
// availability check is behind it -- or in code an app built for a newer OS never guards.
import ActivityKit
import AppIntents
import CoreMedia
import CoreText
import DeclaredAgeRange
import Foundation
import FoundationModels
import HealthKit
import Metal
import MetricKit
import Network
import RealityKit
import Speech
import StoreKit
import SwiftUI
import UIKit
import Vision
import WidgetKit

// A key whose protocol requires a static defaultValue, as a @SessionPropertyEntry declaration
// makes one. The protocol is iOS 27's, so the layer writes its descriptor, and the stub below reads
// defaultValue's getter where that descriptor puts it.
struct ProbeKey: SessionPropertyKey {
	static var defaultValue: Int { 42 }
}

// SessionPropertyValues' subscript getter, iOS 27's, by its symbol, so a value of the class is not
// needed to call it: the layer's stub for a lookup by key reads no self, and a free function is
// passed the result's address, the key's metatype, the key and its witness table in the
// registers the subscript is (x8, x0, x1, x2). ContainerValues' was the one called here until the
// pack answered it with container values of its own, whose lookup reads self.
@_silgen_name("$s16FoundationModels21SessionPropertyValuesCy5ValueQzxmcAA0cD3KeyRzluig")
func probeKeyDefault<K: SessionPropertyKey>(_ key: K.Type) -> K.Value

// The iOS 18 default of UnkeyedDecodingContainer's Int128 requirement, by its symbol: what an app's
// own container's witness table holds for it, and what the apps' gaps name. swiftc here calls the
// generic overload for `decodeIfPresent(Int128.self)`, which 17.0 has.
extension UnkeyedDecodingContainer {
	@_silgen_name("$ss24UnkeyedDecodingContainerPsE15decodeIfPresentys6Int128VSgAEmKF")
	mutating func probeDecodeIfPresent(_ type: Int128.Type) throws -> Int128?
}

struct DecodesInt128: Decodable {
	let value: Int128?

	init(from decoder: any Decoder) throws {
		var c = try decoder.unkeyedContainer()
		value = try c.probeDecodeIfPresent(Int128.self)
	}
}

// A Live Activity's attributes, for the iOS 17.2 push-to-start token Goodnotes reads.
struct ProbeAttributes: ActivityAttributes {
	struct ContentState: Codable, Hashable {}
}

// Results of types 17.0 has that the SDK keeps resilient, which come back through x8 and which the
// pack builds from the type's metadata. Each is called by its symbol where the SDK does not make it
// public: a getter of a struct or enum reads no register for self that the stub reads either, and
// the result is passed as the real one is.
//
// PurchaseIntent.offer, which Goodnotes, ChatGPT and Ice Cubes read: Product.SubscriptionOffer?.
@_silgen_name("$s8StoreKit14PurchaseIntentV5offerAA7ProductV17SubscriptionOfferVSgvg")
func probePurchaseIntentOffer() -> Product.SubscriptionOffer?

// Product.PurchaseOption.winBackOffer(_:), which Goodnotes and Ice Cubes call: a struct of an enum
// with payloads, built field by field. Its offer is passed by address, which the stub does not read.
@_silgen_name("$s8StoreKit7ProductV14PurchaseOptionV12winBackOfferyAeC012SubscriptionH0VFZ")
func probeWinBackOption() -> Product.PurchaseOption

// SwiftUI's CoordinateSpace.scrollView: a resilient enum with a payload case and two without.
@_silgen_name("$s7SwiftUI15CoordinateSpaceOAAE10scrollViewACvgZ")
func probeScrollViewSpace() -> CoordinateSpace

extension Date {
	// Date.nextUp, which Foundation exports and does not declare: a Date, eight bytes of plain data.
	@_silgen_name("$s10Foundation4DateV6nextUpACvg")
	func probeNextUp() -> Date
}

// Results whose shape the layer reads off the result's text or this OS's metadata for it, each
// called by its symbol: a getter or a method reads no self or argument that the stub reads either,
// and the result comes back as the real one's does.
//
// SpinAction.localAxis: SIMD3<Float>, one vector in v0.
@_silgen_name("$s17RealityFoundation10SpinActionV9localAxiss5SIMD3VySfGvg")
func probeLocalAxis() -> SIMD3<Float>

// VisionObservation.timeRange, a requirement's dispatch thunk: CMTimeRange?, 48 bytes of C data
// and a tag through x8.
@_silgen_name("$s6Vision0A11ObservationP9timeRangeSo06CMTimeD0aSgvgTj")
func probeTimeRange() -> CMTimeRange?

// ScrollPosition.point and .edge: CGPoint? in x0-x2; Edge?, a frozen enum of four cases this OS
// has, in w0.
@_silgen_name("$s7SwiftUI14ScrollPositionV5pointSo7CGPointVSgvg")
func probeScrollPoint() -> CGPoint?
@_silgen_name("$s7SwiftUI14ScrollPositionV4edgeAA4EdgeOSgvg")
func probeScrollEdge() -> Edge?

// LowLevelTexture.Descriptor.pixelFormat: MTLPixelFormat, an imported C enum of eight bytes.
@_silgen_name("$s17RealityFoundation15LowLevelTextureC10DescriptorV11pixelFormatSo08MTLPixelH0Vvg")
func probePixelFormat() -> MTLPixelFormat

// FormPresentationSizing.proposedSize(for:context:): ProposedViewSize, {i64, i8, i64, i8}.
@_silgen_name("$s7SwiftUI22FormPresentationSizingV12proposedSize3for7contextAA012ProposedViewG0VAA0dE4RootV_AA0dE7ContextVtF")
func probeProposedSize() -> ProposedViewSize

// SleepAverageProviding.average(for:), iOS 27's: Duration?, x0 = x1 = 0, w2 = 1. The stub reads
// no argument, so none is passed. DiscreteFormatStyle's input(after:) for a Duration was the one
// called here until the pack answered it (time_text.swift).
@_silgen_name("$s9HealthKit21SleepAverageProvidingPAAE7average3fors8DurationVSgAA0C14ClassificationO_tF")
func probeDurationAfter() -> Duration?

// TextComponent.backgroundColor and LowLevelTexture.tryReplace(using:): CGColor?, a CF type, and
// (any MTLTexture)?, an Objective-C protocol's reference, each one word in x0, nil by its witnesses.
@_silgen_name("$s17RealityFoundation13TextComponentV15backgroundColorSo10CGColorRefaSgvg")
func probeTextBackground() -> CGColor?
@_silgen_name("$s17RealityFoundation15LowLevelTextureC10tryReplace5usingSo10MTLTexture_pSgSo16MTLCommandBuffer_p_tFTj")
func probeTryReplace() -> (any MTLTexture)?

// SpeechTranscriber.Result.text, which ChatGPT reads: AttributedString, resilient and holding a
// reference, answered with 17.0's own AttributedString() through x8.
@_silgen_name("$s6Speech0A11TranscriberC6ResultV4text10Foundation16AttributedStringVvg")
func probeTranscriberText() -> AttributedString

// What a modify coroutine yields, read through an inout access as an app's in-place mutation
// makes one.
@inline(never)
func peek<T>(_ value: inout T) -> T {
	value
}

// The heap in use, for whether what a modify coroutine's caller left in its buffer is released.
func heapInUse() -> Int {
	var stats = malloc_statistics_t()
	malloc_zone_statistics(nil, &stats)
	return stats.size_in_use
}

// Which case a value is: a whole switch, which swiftc tests in declaration order, and a test of
// one case, which with every case symbol a zero word matched whatever case was asked about.
// Unoptimised, so neither is folded away.
@_optimize(none)
func linkQualityName(_ quality: NWPath.LinkQuality) -> String {
	switch quality {
	case .minimal: return "minimal"
	case .moderate: return "moderate"
	case .good: return "good"
	case .unknown: return "unknown"
	@unknown default: return "another"
	}
}

// A format style's output through its DiscreteFormatStyle conformance, as Text(_:format:) is
// handed it.
func discreteFormat<F: DiscreteFormatStyle>(_ style: F, _ input: F.FormatInput) -> F.FormatOutput {
	style.format(input)
}

// What a Text holds, read off its stored properties: 17.0's Text keeps a verbatim string in its
// storage enum's `verbatim` case.
func textContent(_ text: Text) -> String {
	let storage = Mirror(reflecting: text).descendant("storage")
	return storage.map { String(describing: $0) } ?? "no storage"
}

// RealityKit's EnvironmentResource.defaultObjectFillOnly(), iOS 26's, by its symbol: an async
// function whose result -- a class instance -- the layer has no default of. Its stub reads no
// argument, so a free function's call is the static one's.
@_silgen_name("$s10RealityKit19EnvironmentResourceC21defaultObjectFillOnlyACyYaFZ")
func probeDefaultObjectFillOnly() async -> AnyObject

// A widget timeline provider with nothing in it, whose relevance() is iOS 18's default: an async
// function whose result the layer cannot give.
struct ProbeEntry: TimelineEntry {
	let date: Date
}

struct ProbeProvider: TimelineProvider {
	func placeholder(in context: Context) -> ProbeEntry { ProbeEntry(date: Date()) }
	func getSnapshot(in context: Context, completion: @escaping (ProbeEntry) -> Void) {
		completion(ProbeEntry(date: Date()))
	}
	func getTimeline(in context: Context, completion: @escaping (Timeline<ProbeEntry>) -> Void) {
		completion(Timeline(entries: [], policy: .never))
	}
}

// A URL put where an inout URL? points: through a modify coroutine where that is a property.
@inline(never)
func putURL(_ url: inout URL?, _ k: Int) {
	url = URL(fileURLWithPath: "/tmp/oslift-probe-\(k)")
}

// A transform put where an inout Transform points: through a modify coroutine where that is a
// property.
@inline(never)
func putTransform(_ transform: inout Transform, _ k: Int) {
	transform.translation = SIMD3<Float>(Float(k), 1, 2)
}

// An AttributedStringKey's name through its conformance, as AttributedString's storage reads it to
// key the attribute's value.
@inline(never)
func keyName<K: AttributedStringKey>(_ key: K.Type) -> String {
	K.name
}

@_optimize(none)
func isMinimal(_ quality: NWPath.LinkQuality) -> Bool {
	if case .minimal = quality { return true }
	return false
}

func say(_ check: String, _ what: String) {
	print("\(check): \(what)")
}

// What an iteration of a stream saw, set from the task iterating it and read once the probe has
// waited: a stream that never yields leaves its task suspended, and the probe ends without it.
final class Seen: @unchecked Sendable {
	private let lock = NSLock()
	private var seen: [String] = []

	func note(_ what: String) {
		lock.lock()
		seen.append(what)
		lock.unlock()
	}

	var all: [String] {
		lock.lock()
		defer { lock.unlock() }
		return seen
	}
}

@main
struct RetProbe {
	@MainActor
	static func main() async {
		let check = CommandLine.arguments.dropFirst().first ?? ""
		switch check {
		case "setter":
			let item = UIBarButtonItem()
			item.badge = nil
			say(check, "returned")
		case "optional-class":
			let badge = UIBarButtonItem.Badge.count(3)
			say(check, badge.backgroundColor == nil ? "nil" : "a colour")
		case "no-storage":
			let badge = UIBarButtonItem.Badge.count(3)
			withExtendedLifetime(badge) { say(check, "returned") }
		case "optional-standin":
			say(check, UIBarButtonItem().badge == nil ? "nil" : "a badge")
		case "frozen-scalars":
			let text = "abc"
			say(check, "\(text.utf8.span.count)")
		case "nil-pair":
			do {
				let d = try JSONDecoder().decode(DecodesInt128.self, from: Data("[5]".utf8))
				say(check, d.value.map { "\($0)" } ?? "nil")
			} catch {
				say(check, "threw \(error)")
			}
		case "nil-words":
			let token = Activity<ProbeAttributes>.pushToStartToken
			say(check, token == nil ? "nil" : "\(token!.count) bytes")
		case "key-default":
			say(check, "\(probeKeyDefault(ProbeKey.self))")
		case "push-to-start-updates":
			// The Claude app's `for await` over the push-to-start tokens, twice over, from tasks of
			// their own: each starts iterating 17.0's own PushTokenUpdates, and in two seconds
			// neither has a token nor an end.
			let updates = Activity<ProbeAttributes>.pushToStartTokenUpdates
			let seen = Seen()
			for n in 1 ... 2 {
				Task.detached {
					seen.note("started \(n)")
					for await token in Activity<ProbeAttributes>.pushToStartTokenUpdates {
						seen.note("a token of \(token.count) bytes")
					}
					seen.note("the end")
				}
			}
			try? await Task.sleep(nanoseconds: 2_000_000_000)
			let what = seen.all
			say(check, "\(type(of: updates)) " +
			    (what.sorted() == ["started 1", "started 2"] ? "silent for 2 s" : "\(what)"))
		case "async-optional-standin":
			do {
				let token = try await ExternalPurchaseCustomLink.token(for: "ACQUISITION")
				say(check, token == nil ? "nil" : "a token")
			} catch {
				say(check, "threw \(error)")
			}
		case "async-no-storage":
			do {
				let response = try await AgeRangeService.shared.requestAgeRange(ageGates: 13,
				                                                                 in: UIViewController())
				withExtendedLifetime(response) { say(check, "returned") }
			} catch {
				say(check, "threw \(error)")
			}
		case "built-nil":
			let next = Date.FormatStyle().input(after: Date(timeIntervalSinceReferenceDate: 7))
			say(check, next.map { "\($0.timeIntervalSinceReferenceDate)" } ?? "nil")
		case "built-nil-storekit":
			let offer = probePurchaseIntentOffer()
			say(check, offer.map { "an offer \($0.displayPrice)" } ?? "nil")
		case "built-date":
			// Compared with, and hashed beside, the Date 17.0's own initialiser makes of the same bits.
			let date = Date(timeIntervalSinceReferenceDate: 7).probeNextUp()
			let zero = Date(timeIntervalSinceReferenceDate: 0)
			say(check, "\(date.timeIntervalSinceReferenceDate) \(date == zero) \(Set([date, zero]).count)")
		case "built-uuid":
			var generator = SystemRandomNumberGenerator()
			let uuid = UUID.random(using: &generator)
			let zero = UUID(uuid: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0))
			say(check, "\(uuid.uuidString) \(uuid == zero) \(Set([uuid, zero]).count)")
		case "built-case":
			let space = probeScrollViewSpace()
			say(check, "\(space) \(space == .global) \(space.isGlobal) \(Set([space, .global]).count)")
		case "built-fields":
			// A struct of an enum with payloads, built field by field: compared, hashed and printed,
			// which reads every field through the type's own witnesses.
			let option = probeWinBackOption()
			say(check, "\(option == option) \(Set([option, option]).count) " +
			    "\(String(describing: option).isEmpty ? "undescribed" : "described")")
		case "built-instance":
			// The class 17.0 lacks, as the layer's stand-in: an instance whose type has a name, that
			// has an identity and goes into an Objective-C array, and is released when this ends.
			let manager = MetricManager()
			say(check, "\(type(of: manager)) \(ObjectIdentifier(manager) == ObjectIdentifier(manager)) " +
			    "\(([manager] as NSArray).count)")
		case "simd":
			let axis = probeLocalAxis()
			say(check, "\(axis.x) \(axis.y) \(axis.z) \(axis == .zero)")
		case "c-optional-x8":
			let range = probeTimeRange()
			say(check, range.map { "a range of \($0.duration.value)" } ?? "nil")
		case "optional-registers":
			let point = probeScrollPoint()
			say(check, point.map { "\($0)" } ?? "nil")
		case "laid-out-optional":
			let edge = probeScrollEdge()
			say(check, edge.map { "\($0)" } ?? "nil")
		case "laid-out-enum":
			let visibility = EnvironmentValues().labelsVisibility
			say(check, "\(visibility) \(visibility == .automatic)")
		case "c-enum":
			let format = probePixelFormat()
			say(check, "\(format.rawValue) \(format == .invalid)")
		case "proposed-size":
			let size = probeProposedSize()
			say(check, "\(size.width ?? -1) \(size.height ?? -1) \(size == .zero)")
		case "duration-nil":
			let after = probeDurationAfter()
			say(check, after.map { "\($0)" } ?? "nil")
		case "c-reference-optional":
			let color = probeTextBackground()
			let texture = probeTryReplace()
			say(check, "\(color == nil ? "nil" : "a colour") \(texture == nil ? "nil" : "a texture")")
		case "init":
			// Compared with, and appended to like, the one 17.0 makes itself.
			var text = probeTranscriberText()
			let empty = text == AttributedString()
			text += AttributedString("ok")
			say(check, "\(empty) \(String(text.characters))")
		case "async-empty-data":
			// AppIntents' IntentFile, which 17.0 has, read with the iOS 18 overload: Data() back,
			// resumed, and then used.
			do {
				let file = IntentFile(data: Data([1, 2]), filename: "probe")
				let data = try await file.data(contentType: .data)
				say(check, "\(data.count) \(data.isEmpty) \(data + Data([7]) == Data([7]))")
			} catch {
				say(check, "threw \(error)")
			}
		case "async-built":
			// Speech's iOS 26 SpeechTranscriber: Locale? through the buffer an async call is handed
			// in x0, built nil by the pack, and the caller resumed.
			let locale = await SpeechTranscriber.supportedLocale(equivalentTo: Locale(identifier: "en_US"))
			say(check, locale.map { $0.identifier } ?? "nil")
		case "modify-bool":
			var environment = EnvironmentValues()
			let yielded = peek(&environment.appearsActive)
			environment.appearsActive.toggle()
			say(check, "\(yielded) toggled")
		case "modify-laid-out":
			var environment = EnvironmentValues()
			let yielded = peek(&environment.labelsVisibility)
			environment.labelsVisibility = .hidden
			say(check, "\(yielded)")
		case "modify-string":
			// A String the caller grows in the buffer, released by the continuation: the heap is
			// where it was after 200 of them, 100 kB each.
			var criteria = StringSearchCriteria(term: "probe")
			let yielded = peek(&criteria.term)
			let before = heapInUse()
			for _ in 0..<200 { criteria.term += String(repeating: "x", count: 100_000) }
			let grown = heapInUse() - before
			say(check, "\"\(yielded)\" \(grown < 4_000_000 ? "released" : "kept \(grown)")")
		case "modify-array":
			// An Array the caller appends to in the buffer, released by the continuation.
			var request = RecognizeTextRequest()
			let yielded = peek(&request.customWords)
			let words = Array(repeating: "probe", count: 10_000)
			let before = heapInUse()
			for _ in 0..<200 { request.customWords.append(contentsOf: words) }
			let grown = heapInUse() - before
			say(check, "\(yielded) \(grown < 4_000_000 ? "released" : "kept \(grown)")")
		case "receiver":
			// iOS 18's notation(_:) on a currency style, a method returning its own generic type:
			// the style unchanged, so the amount is formatted as a currency without the notation.
			let style = FloatingPointFormatStyle<Double>.Currency(code: "USD",
			                                                       locale: Locale(identifier: "en_US"))
			say(check, style.notation(.compactName).format(1234.5))
		case "receiver-accessor":
			// The same for a type that is not generic, whose metadata the stub has from its
			// accessor: iOS 26's filter(inheritedByAddedText:) on an AttributeContainer, handed
			// back whole, its link kept.
			var container = AttributeContainer()
			container.link = URL(string: "https://example.com/oslift")
			let kept = container.filter(inheritedByAddedText: true)
			say(check, kept.link?.host ?? "no link")
		case "modify-built":
			// A URL? iOS 26's URLDocumentConfiguration yields from a modify coroutine, which the
			// pack builds from URL's metadata in the caller's buffer: nil, then a URL put there
			// 2,000 times, each released by the continuation. The class is a stand-in the stub
			// never reads, so any object stands for one.
			let config = unsafeBitCast(NSObject(), to: URLDocumentConfiguration.self)
			let yielded = peek(&config.fileURL)
			let before = heapInUse()
			for k in 0..<2_000 { putURL(&config.fileURL, k) }
			let grown = heapInUse() - before
			say(check, "\(yielded.map { $0.path } ?? "nil") \(grown < 200_000 ? "released" : "kept \(grown)")")
		case "drop-float":
			// iOS 18's accessibilityDragPoint(_:description:isEnabled:) on a view and on a
			// ModifiedContent: forwarded to 17.0's without isEnabled:, the UnitPoint in d0 and d1
			// left alone, the Text's four registers and Self's after them moved down past the Bool.
			let dragged = Color.red.accessibilityDragPoint(.center, description: Text("drag"),
			                                               isEnabled: true)
			let dropped = Color.red.accessibilityLabel("probe")
				.accessibilityDropPoint(.bottom, description: Text("drop"), isEnabled: true)
			say(check, "\(type(of: dragged)) \(type(of: dropped))")
		case "async-suspend":
			// An async stub with no result to give -- iOS 26's
			// EnvironmentResource.defaultObjectFillOnly(), a class instance no default makes --
			// awaited in a task of its own: the task stays suspended and the process carries on,
			// where it used to abort.
			let seen = Seen()
			Task.detached {
				let resource = await probeDefaultObjectFillOnly()
				withExtendedLifetime(resource) { seen.note("resumed") }
			}
			try? await Task.sleep(nanoseconds: 1_000_000_000)
			say(check, seen.all.isEmpty ? "suspended, still running" : "resumed")
		case "own-name":
			// iOS 26's SystemClockDidChangeMessage.name, a notification name: observed, and another
			// notification posted. A null name is every notification's; its own name is none's.
			let name = Date.SystemClockDidChangeMessage.name
			let center = NotificationCenter()
			var fired = 0
			let token = center.addObserver(forName: name, object: nil, queue: nil) { _ in fired += 1 }
			center.post(name: Notification.Name("oslift.probe.other"), object: nil)
			center.removeObserver(token)
			say(check, "\(name.rawValue.hasPrefix("_$s") ? "own name" : name.rawValue) \(fired) fired")
		case "modify-heap":
			// A Transform -- 48 bytes, past the caller's 32-byte buffer -- that iOS 18's
			// Skeleton.Joint yields from a modify coroutine: built by the pack from 17.0's own
			// Transform metadata, in memory of the stub's own whose address the buffer keeps, and
			// freed by the continuation. Joint is a stand-in with no storage, so any address is one.
			let storage = UnsafeMutableRawPointer.allocate(byteCount: 64, alignment: 16)
			let joint = storage.assumingMemoryBound(to: MeshResource.Skeleton.Joint.self)
			let yielded = peek(&joint.pointee.restPoseTransform)
			let before = heapInUse()
			for k in 0..<2_000 { putTransform(&joint.pointee.restPoseTransform, k) }
			let grown = heapInUse() - before
			say(check, "\(yielded.translation.x) \(yielded.scale.x) \(grown < 50_000 ? "freed" : "kept \(grown)")")
		case "anchored-relative":
			let now = Date()
			let style = Date.AnchoredRelativeFormatStyle(anchor: now.addingTimeInterval(-300),
			                                             presentation: .numeric, unitsStyle: .wide,
			                                             locale: Locale(identifier: "en_US"),
			                                             calendar: Calendar(identifier: .gregorian),
			                                             capitalizationContext: .unknown)
			say(check, style.format(now))
		case "discrete-duration":
			let style = Duration.UnitsFormatStyle(allowedUnits: [.minutes, .seconds], width: .wide)
				.locale(Locale(identifier: "en_US"))
			say(check, discreteFormat(style, .seconds(65)))
		case "time-text":
			let style = Duration.UnitsFormatStyle(allowedUnits: [.minutes], width: .wide)
				.locale(Locale(identifier: "en_US"))
			let text = Text(.durationOffset(to: Date().addingTimeInterval(-125)), format: style)
			say(check, textContent(text))
		case "enum-tag-default":
			// What the stub of iOS 26's NWPath.linkQuality gives back, a resilient enum this OS
			// lacks: switched over, and tested for one case its value is not.
			let quality = NWPathMonitor().currentPath.linkQuality
			say(check, "\(linkQualityName(quality)) \(isMinimal(quality) ? "minimal" : "not minimal")")
		case "key-names":
			// Two of iOS 26's attribute keys, stand-ins here, whose conformances the layer writes:
			// a static String requirement's witness gives its own label, so they are two keys.
			let a = keyName(AttributeScopes.SpeechAttributes.ConfidenceAttribute.self)
			let b = keyName(AttributeScopes.CoreTextAttributes.LineHeightAttribute.self)
			say(check, "\(a.isEmpty || b.isEmpty ? "empty" : "named") \(a == b ? "same" : "distinct") "
			    + "\(a.utf8.count == a.count && a.hasSuffix("Swift.String") ? "literal" : "not literal")")
		default:
			say("usage", "retprobe <check>")
		}
	}
}

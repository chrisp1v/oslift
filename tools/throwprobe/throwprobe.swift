// Calls API this OS does not have that throws, the way an app built against the newer SDK calls it
// -- in a do/catch, with try?, sync and async -- and says what its catch saw: one check per shape of
// throwing stub the layer writes (shim/ondevice/mklayer_throw.c). Each check prints one line,
// "<check>: <what the caller saw>", which tools/throwprobe/run.py compares with what it should be.
//
//   throwprobe <check>
//
// Built at a 17.0 deployment target with availability checking off, so nothing here asks whether
// the OS has the API: every call goes to the layer's stub, as an app's call does once its own
// availability check is behind it -- or in code an app built for a newer OS never guards.
import CoreTransferable
import Foundation
import RealityKit
import UniformTypeIdentifiers
import WidgetKit

// PhotogrammetrySample's iOS 18 initialiser from a file, the synchronous one: an async context would
// choose its async overload.
func sample(contentsOf url: URL) throws -> PhotogrammetrySample {
	try PhotogrammetrySample(contentsOf: url)
}

func say(_ check: String, _ what: String) {
	print("\(check): \(what)")
}

// What a catch saw: the error's type, whether it is the CancellationError an app's catch most often
// passes over, and whether it bridges to an NSError with a description, as a catch that shows or
// logs it reads it.
func caught(_ error: Error) -> String {
	let ns = error as NSError
	return "caught \(type(of: error)) \(error is CancellationError) " +
	       "\(ns.localizedDescription.isEmpty ? "undescribed" : "described")"
}

@main
struct ThrowProbe {
	static func main() async {
		let check = CommandLine.arguments.dropFirst().first ?? ""
		let nowhere = URL(fileURLWithPath: "/var/empty/oslift-throwprobe.heic")
		switch check {
		case "sync-register":
			// A class of this OS's in x0: AudioFileGroupResource's iOS 18 load(named:from:in:).
			do {
				let resource = try AudioFileGroupResource.load(named: "oslift", from: "oslift.usda",
				                                               in: nil)
				say(check, "returned \(ObjectIdentifier(resource))")
			} catch {
				say(check, caught(error))
			}
		case "sync-indirect":
			// A struct of this OS's through x8, which nothing builds.
			do {
				let made = try sample(contentsOf: nowhere)
				say(check, "returned sample \(made.id)")
			} catch {
				say(check, caught(error))
			}
		case "try-optional":
			let made = try? sample(contentsOf: nowhere)
			say(check, made == nil ? "nil" : "a sample")
		case "async-register":
			// An async entry with its result in registers: Transferable's iOS 18 export as Data.
			do {
				let data = try await "oslift".exported(as: .plainText)
				say(check, "returned \(data.count) bytes")
			} catch {
				say(check, caught(error))
			}
		case "async-indirect":
			// An async entry whose result is written through the pointer in x0: Self.
			do {
				let text = try await String(importing: Data("oslift".utf8), contentType: .plainText)
				say(check, "returned \(text)")
			} catch {
				say(check, caught(error))
			}
		case "orphan":
			// An async dispatch thunk the caller reaches only through its async function pointer,
			// as the Claude app reaches it: the record is an orphan in the gap.
			do {
				let configurations = try await WidgetCenter.shared.currentConfigurations()
				say(check, "returned \(configurations.count) configurations")
			} catch {
				say(check, caught(error))
			}
		default:
			say("usage", "throwprobe <check>")
		}
	}
}

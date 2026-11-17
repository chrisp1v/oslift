// Stand-in for the Observation module, which iOS 16.5 and 15.x have no library for (iOS 17 added
// /usr/lib/swift/libswiftObservation.dylib).
//
// Unlike most libraries an OS lacks, this one cannot be left empty for the layer to answer. Every
// @Observable class conforms to `Observable`, so its conformance record names the protocol
// descriptor ($s11Observation10ObservableMp); a layer that answers it with zero bytes leaves the
// runtime unable to build any type whose generic requirements mention Observable, and the first
// such lookup hands the app a null metadata (seen on 16.5: Goodnotes 7.1.36, `no type for` an
// opaque type over AsyncPublishedSequence<GNAccountSession?>, then a fault at 0xfff...f8). And
// every stored property of such a class goes through ObservationRegistrar on each get and set, so
// a stub there is on the hottest path the app has.
//
// So this is a real implementation of the module's public ABI as the iOS 27 SDK declares it
// (usr/lib/swift/Observation.swiftmodule): the protocol, the registrar with its Codable and
// Hashable conformances, and withObservationTracking. The semantics are the open-source
// implementation's (swiftlang/swift, stdlib/public/Observation), rewritten small:
//
// - access(_:keyPath:) records (registrar, key path) in the access list of the innermost
//   withObservationTracking on this thread, if there is one;
// - withObservationTracking runs `apply` with a fresh list, merges it into the enclosing one, and,
//   if anything was accessed, registers a one-shot observer with each registrar touched;
// - the first willSet of any recorded key path fires `onChange` once and cancels every
//   registration that tracking made.
//
// Not here: the SPI that SwiftUI 17 uses (ObservationTracking, the willSet:/didSet: forms of
// withObservationTracking) -- nothing on 16.5 calls it, and an app does not import it. The iOS 26
// Observations sequence is here (below): the Claude app waits on one to leave its launch screen.
// SwiftUI 17 re-renders a view when an @Observable it read changes; 16.5's SwiftUI does not know
// the protocol, so that is done here (see _OsliftViewInvalidation below): a read during a SwiftUI
// body records the AttributeGraph attribute being evaluated, and the property's next willSet
// invalidates it, which is what SwiftUI 17's own observation of a body does.
//
// ObservationRegistrar is resilient (not @frozen), so an app reaches its size and copies only
// through this library's metadata and value witnesses: the layout below is ours to choose.
import Darwin
import Dispatch

@available(iOS 13.0, macOS 10.15, *)
public protocol Observable {
}

// The registrations one registrar holds, behind an unfair lock. Observers are one-shot by design:
// a willSet hands back the closures of every registration naming its key path, and running them
// cancels the tracking that made them (which removes those registrations, here and elsewhere).
@available(iOS 13.0, macOS 10.15, *)
internal final class _ObservationContext: @unchecked Sendable {
	private struct Registration {
		var properties: Set<AnyKeyPath>
		var willSet: @Sendable () -> Void
	}

	private let lock: UnsafeMutablePointer<os_unfair_lock>
	private var registrations: [Int: Registration] = [:]
	private var nextID = 0
	// The SwiftUI attributes that read each key path since its last willSet.
	private var views: [AnyKeyPath: [UInt32: _OsliftViewInvalidation.Subgraph]] = [:]

	func addView(_ attribute: UInt32, _ subgraph: _OsliftViewInvalidation.Subgraph,
	             for keyPath: AnyKeyPath) {
		os_unfair_lock_lock(lock)
		if views[keyPath]?[attribute] == nil {
			views[keyPath, default: [:]][attribute] = subgraph
		}
		os_unfair_lock_unlock(lock)
	}

	func takeViews(_ keyPath: AnyKeyPath) -> [UInt32: _OsliftViewInvalidation.Subgraph] {
		os_unfair_lock_lock(lock)
		let taken = views.removeValue(forKey: keyPath) ?? [:]
		os_unfair_lock_unlock(lock)
		return taken
	}

	init() {
		lock = .allocate(capacity: 1)
		lock.initialize(to: os_unfair_lock())
	}

	deinit {
		lock.deinitialize(count: 1)
		lock.deallocate()
	}

	private func locked<R>(_ body: () -> R) -> R {
		os_unfair_lock_lock(lock)
		defer { os_unfair_lock_unlock(lock) }
		return body()
	}

	func register(_ properties: Set<AnyKeyPath>, willSet: @escaping @Sendable () -> Void) -> Int {
		locked {
			let id = nextID
			nextID += 1
			registrations[id] = Registration(properties: properties, willSet: willSet)
			return id
		}
	}

	func cancel(_ id: Int) {
		locked { _ = registrations.removeValue(forKey: id) }
	}

	// The closures to run for a change to `keyPath`, collected under the lock and run outside it:
	// running one cancels registrations, which takes this lock again.
	func willSet(_ keyPath: AnyKeyPath) -> [@Sendable () -> Void] {
		locked {
			registrations.values.compactMap { $0.properties.contains(keyPath) ? $0.willSet : nil }
		}
	}
}

// What one withObservationTracking saw: for each registrar touched, the key paths read through it.
@available(iOS 13.0, macOS 10.15, *)
internal struct _ObservationAccessList {
	var entries: [ObjectIdentifier: (context: _ObservationContext, properties: Set<AnyKeyPath>)] = [:]

	mutating func add(_ keyPath: AnyKeyPath, _ context: _ObservationContext) {
		let key = ObjectIdentifier(context)
		if entries[key] == nil {
			entries[key] = (context, [keyPath])
		} else {
			entries[key]!.properties.insert(keyPath)
		}
	}

	mutating func merge(_ other: _ObservationAccessList) {
		for (key, entry) in other.entries {
			if entries[key] == nil {
				entries[key] = entry
			} else {
				entries[key]!.properties.formUnion(entry.properties)
			}
		}
	}
}

// The innermost withObservationTracking's list on this thread: a pointer to its
// `_ObservationAccessList?`, which lives on that call's stack for exactly as long as the key holds
// it. A pthread key rather than @TaskLocal: the real module uses a raw thread-local too, and
// apply() is synchronous, so the list never has to follow a task across threads.
@available(iOS 13.0, macOS 10.15, *)
internal enum _ObservationThreadLocal {
	static let key: pthread_key_t = {
		var key = pthread_key_t()
		pthread_key_create(&key, nil)
		return key
	}()

	static var value: UnsafeMutablePointer<_ObservationAccessList?>? {
		get { pthread_getspecific(key)?.assumingMemoryBound(to: _ObservationAccessList?.self) }
		set { pthread_setspecific(key, newValue.map { UnsafeRawPointer($0) }) }
	}
}

// The one-shot shared by every registration a single tracking made: the first willSet to reach it
// cancels them all and calls onChange; any later one finds it already fired.
@available(iOS 13.0, macOS 10.15, *)
internal final class _ObservationInstalled: @unchecked Sendable {
	private let lock: UnsafeMutablePointer<os_unfair_lock>
	private var cancelled = false
	private var ids: [(context: _ObservationContext, id: Int)] = []

	init() {
		lock = .allocate(capacity: 1)
		lock.initialize(to: os_unfair_lock())
	}

	deinit {
		lock.deinitialize(count: 1)
		lock.deallocate()
	}

	static func install(_ list: _ObservationAccessList, onChange: @escaping @Sendable () -> Void) {
		let installed = _ObservationInstalled()
		var made: [(context: _ObservationContext, id: Int)] = []
		for entry in list.entries.values {
			let id = entry.context.register(entry.properties) { [installed] in
				if installed.cancel() { onChange() }
			}
			made.append((entry.context, id))
		}
		os_unfair_lock_lock(installed.lock)
		let already = installed.cancelled
		installed.ids = made
		os_unfair_lock_unlock(installed.lock)
		// A change on another thread between registering and recording the ids fired already:
		// what it could not cancel then is cancelled now.
		if already {
			for (context, id) in made { context.cancel(id) }
		}
	}

	// True for the call that fired it.
	func cancel() -> Bool {
		os_unfair_lock_lock(lock)
		if cancelled {
			os_unfair_lock_unlock(lock)
			return false
		}
		cancelled = true
		let toCancel = ids
		ids = []
		os_unfair_lock_unlock(lock)
		for (context, id) in toCancel { context.cancel(id) }
		return true
	}
}

@available(iOS 13.0, macOS 10.15, *)
public struct ObservationRegistrar: Sendable {
	internal let context = _ObservationContext()

	public init() {
	}

	public func access<Subject, Member>(_ subject: Subject, keyPath: KeyPath<Subject, Member>)
	where Subject: Observable {
		_OsliftViewInvalidation.record(keyPath, context)
		_ObservationsCollector.current?.add(keyPath, context)
		guard let list = _ObservationThreadLocal.value else { return }
		if list.pointee == nil { list.pointee = _ObservationAccessList() }
		list.pointee!.add(keyPath, context)
	}

	public func willSet<Subject, Member>(_ subject: Subject, keyPath: KeyPath<Subject, Member>)
	where Subject: Observable {
		for action in context.willSet(keyPath) { action() }
		_OsliftViewInvalidation.invalidate(context.takeViews(keyPath))
	}

	public func didSet<Subject, Member>(_ subject: Subject, keyPath: KeyPath<Subject, Member>)
	where Subject: Observable {
		// Only the SPI registers didSet observers, and this module does not carry the SPI.
	}

	public func withMutation<Subject, Member, T>(
		of subject: Subject, keyPath: KeyPath<Subject, Member>, _ mutation: () throws -> T
	) rethrows -> T where Subject: Observable {
		willSet(subject, keyPath: keyPath)
		defer { didSet(subject, keyPath: keyPath) }
		return try mutation()
	}
}

// As the real module: a registrar carries no state worth encoding, comparing or hashing -- it is a
// stored property of every @Observable class, so the class's own synthesized conformances must be
// able to pass over it.
@available(iOS 13.0, macOS 10.15, *)
extension ObservationRegistrar: Codable {
	public init(from decoder: any Decoder) throws {
		self.init()
	}

	public func encode(to encoder: any Encoder) {
	}
}

@available(iOS 13.0, macOS 10.15, *)
extension ObservationRegistrar: Hashable {
	public static func == (lhs: ObservationRegistrar, rhs: ObservationRegistrar) -> Bool {
		true
	}

	public func hash(into hasher: inout Hasher) {
	}
}

@available(iOS 13.0, macOS 10.15, *)
public func withObservationTracking<T>(
	_ apply: () -> T, onChange: @autoclosure () -> @Sendable () -> Void
) -> T {
	var list: _ObservationAccessList? = nil
	let result = withUnsafeMutablePointer(to: &list) { scoped -> T in
		let previous = _ObservationThreadLocal.value
		_ObservationThreadLocal.value = scoped
		defer {
			// What this tracking saw is also what any tracking around it saw.
			if let seen = scoped.pointee, let previous {
				if previous.pointee == nil {
					previous.pointee = seen
				} else {
					previous.pointee!.merge(seen)
				}
			}
			_ObservationThreadLocal.value = previous
		}
		return apply()
	}
	if let list, !list.entries.isEmpty {
		_ObservationInstalled.install(list, onChange: onChange())
	}
	return result
}

// SwiftUI's half of observation, for a SwiftUI without it. A body is evaluated as an AttributeGraph
// attribute on the main thread, and AGGraphGetCurrentAttribute names it while it runs; a read made
// then is a dependency of that body. The property's next willSet invalidates each such attribute
// on the main queue, as SwiftUI 17's observation of a body does, and SwiftUI updates it with the
// rest of the graph. An attribute is kept with its subgraph (retained), and invalidated only while
// that subgraph is valid: a view that went away since has nothing left to invalidate. Each
// registration is one-shot, like the module's own: the next evaluation records it again.
// OSLIFT_TRACE_OBSERVATION=1 logs each attribute recorded and invalidated.
@available(iOS 13.0, macOS 10.15, *)
internal enum _OsliftViewInvalidation {
	internal final class Subgraph: @unchecked Sendable {
		let ref: UnsafeRawPointer
		init(_ ref: UnsafeRawPointer) {
			self.ref = ref
			_ = Unmanaged<AnyObject>.fromOpaque(ref).retain()
		}
		deinit {
			Unmanaged<AnyObject>.fromOpaque(ref).release()
		}
	}

	private typealias GetCurrent = @convention(c) () -> UInt32
	private typealias GetSubgraph = @convention(c) (UInt32) -> UnsafeRawPointer?
	private typealias IsValid = @convention(c) (UnsafeRawPointer) -> Bool
	private typealias Invalidate = @convention(c) (UInt32) -> Void

	private typealias GraphOf = @convention(c) (UnsafeRawPointer) -> UnsafeRawPointer?
	private typealias InvalidateAll = @convention(c) (UnsafeRawPointer) -> Void

	private struct Graph {
		let current: GetCurrent
		let subgraph: GetSubgraph
		let isValid: IsValid
		let invalidate: Invalidate
		let graphOf: GraphOf
		let invalidateAll: InvalidateAll
	}

	private static let graph: Graph? = {
		guard let ag = dlopen("/System/Library/PrivateFrameworks/AttributeGraph.framework/AttributeGraph",
		                      RTLD_NOLOAD | RTLD_LAZY),
		      let current = dlsym(ag, "AGGraphGetCurrentAttribute"),
		      let subgraph = dlsym(ag, "AGGraphGetAttributeSubgraph"),
		      let isValid = dlsym(ag, "AGSubgraphIsValid"),
		      let invalidate = dlsym(ag, "AGGraphInvalidateValue"),
		      let graphOf = dlsym(ag, "AGSubgraphGetGraph"),
		      let invalidateAll = dlsym(ag, "AGGraphInvalidateAllValues") else { return nil }
		return Graph(current: unsafeBitCast(current, to: GetCurrent.self),
		             subgraph: unsafeBitCast(subgraph, to: GetSubgraph.self),
		             isValid: unsafeBitCast(isValid, to: IsValid.self),
		             invalidate: unsafeBitCast(invalidate, to: Invalidate.self),
		             graphOf: unsafeBitCast(graphOf, to: GraphOf.self),
		             invalidateAll: unsafeBitCast(invalidateAll, to: InvalidateAll.self))
	}()

	private typealias NeedsUpdate = @convention(c) () -> Void
	private static let needsUpdate: NeedsUpdate? = {
		dlsym(UnsafeMutableRawPointer(bitPattern: -2), "oslift_observation_needs_update")
		    .map { unsafeBitCast($0, to: NeedsUpdate.self) }
	}()

	private typealias Outer = @convention(c) () -> UInt32
	private static let outerAttribute: Outer? = {
		dlsym(UnsafeMutableRawPointer(bitPattern: -2), "oslift_observed_body_attribute")
		    .map { unsafeBitCast($0, to: Outer.self) }
	}()

	private static let tracing: Bool = {
		guard let v = getenv("OSLIFT_TRACE_OBSERVATION") else { return false }
		return v.pointee == 0x31
	}()

	// AttributeGraph's nil attribute, which the current attribute is outside an update.
	private static let none: UInt32 = 2

	nonisolated(unsafe) private static var probes = 0
	nonisolated(unsafe) private static var inUpdate = 0
	nonisolated(unsafe) private static var appModelStacks = 0

	static func record(_ keyPath: AnyKeyPath, _ context: _ObservationContext) {
		if tracing {
			probes += 1
			let current = graph.map { $0.current() } ?? 0
			if current != none { inUpdate += 1 }
			if probes <= 8 || probes % 50 == 0 || (current != none && inUpdate <= 20) {
				fputs("[oslift] observation: access #\(probes) \(keyPath) on \(pthread_main_np() != 0 ? "main" : "a background thread"), attribute \(current); \(inUpdate) so far inside an update\n", stderr)
			}
			if probes < 3000 && appModelStacks < 4 {
				// The images on the stack, innermost first: inside a body evaluation they include
				// AttributeGraph and SwiftUI's update.
				var frames = [UnsafeMutableRawPointer?](repeating: nil, count: 48)
				let n = backtrace(&frames, 48)
				var images: [String] = []
				for i in 0..<Int(n) {
					var info = Dl_info()
					if let f = frames[i], dladdr(f, &info) != 0, let name = info.dli_fname {
						let image = String(cString: name).split(separator: "/").last.map(String.init) ?? "?"
						let offset = UInt(bitPattern: f) &- UInt(bitPattern: info.dli_fbase)
						images.append("\(image)+0x\(String(offset, radix: 16))")
					}
				}
				let joined = images.joined(separator: " ")
				if strstr(joined, "AttributeGraph") != nil {
					appModelStacks += 1
					typealias Subgraph = @convention(c) () -> UnsafeRawPointer?
					let ag = dlopen("/System/Library/PrivateFrameworks/AttributeGraph.framework/AttributeGraph", RTLD_NOLOAD | RTLD_LAZY)
					let sub = ag.flatMap { dlsym($0, "AGSubgraphGetCurrent") }.flatMap { unsafeBitCast($0, to: Subgraph.self)() }
					fputs("[oslift] observation: in-graph read \(keyPath), attribute \(current), subgraph \(String(describing: sub)): \(joined)\n", stderr)
				}
			}
		}
		guard pthread_main_np() != 0, let graph else { return }
		var attribute = graph.current()
		// SwiftUI 16.5 evaluates a body with the update cleared; the pack's bridge
		// (shim/observation_bridge.c) keeps the attribute that was current before.
		if attribute == none, let outer = outerAttribute {
			attribute = outer()
		}
		guard attribute != none, attribute != 0, let sub = graph.subgraph(attribute) else { return }
		context.addView(attribute, Subgraph(sub), for: keyPath)
		if tracing {
			fputs("[oslift] observation: attribute \(attribute) read \(keyPath)\n", stderr)
		}
	}

	static func invalidate(_ views: [UInt32: Subgraph]) {
		guard !views.isEmpty, let graph else { return }
		DispatchQueue.main.async {
			// The whole graph each view belongs to: an attribute invalidated alone is not
			// recomputed by 16.5's update, the graph's values all invalidated are.
			var graphs = Set<UnsafeRawPointer>()
			for (attribute, subgraph) in views where graph.isValid(subgraph.ref) {
				if let g = graph.graphOf(subgraph.ref) { graphs.insert(g) }
				if tracing {
					fputs("[oslift] observation: invalidated attribute \(attribute)\n", stderr)
				}
			}
			for g in graphs { graph.invalidateAll(g) }
			if !graphs.isEmpty { needsUpdate?() }
		}
	}
}

// ---- Observations (iOS 26) ----
//
// An async sequence of a closure's value: the first next() returns it as it is, and each next()
// after suspends until a property the last evaluation read is about to change, then evaluates the
// closure again and returns that. The closure is @isolated(any) and runs where it is isolated, so
// what it reads is collected through a task-local rather than this module's thread-local list: the
// task follows it onto its actor's thread. A change is caught by the module's own one-shot willSet
// registrations, as withObservationTracking's are. Declared as the real module declares it, so the
// app's calls -- typed throws, the isolation parameter, the async function pointer -- line up.

@available(iOS 13.0, macOS 10.15, *)
internal final class _ObservationsCollector: @unchecked Sendable {
	@TaskLocal static var current: _ObservationsCollector?

	private let lock: UnsafeMutablePointer<os_unfair_lock>
	private var list = _ObservationAccessList()

	init() {
		lock = .allocate(capacity: 1)
		lock.initialize(to: os_unfair_lock())
	}

	deinit {
		lock.deinitialize(count: 1)
		lock.deallocate()
	}

	func add(_ keyPath: AnyKeyPath, _ context: _ObservationContext) {
		os_unfair_lock_lock(lock)
		list.add(keyPath, context)
		os_unfair_lock_unlock(lock)
	}

	var count: Int {
		os_unfair_lock_lock(lock)
		defer { os_unfair_lock_unlock(lock) }
		return list.entries.count
	}

	// One-shot observers on everything read; the first willSet of any of them wakes the waiter
	// and cancels the rest.
	func arm() -> _ObservationsWaiter {
		os_unfair_lock_lock(lock)
		let entries = list.entries
		os_unfair_lock_unlock(lock)
		let waiter = _ObservationsWaiter()
		for (_, entry) in entries {
			let id = entry.context.register(entry.properties, willSet: { [waiter] in waiter.signal() })
			waiter.track(entry.context, id)
		}
		return waiter
	}
}

@available(iOS 13.0, macOS 10.15, *)
internal final class _ObservationsWaiter: @unchecked Sendable {
	private let lock: UnsafeMutablePointer<os_unfair_lock>
	private var changed = false
	private var finished = false
	private var continuation: CheckedContinuation<Void, Never>?
	private var registrations: [(_ObservationContext, Int)] = []

	init() {
		lock = .allocate(capacity: 1)
		lock.initialize(to: os_unfair_lock())
	}

	deinit {
		cancelRegistrations()
		lock.deinitialize(count: 1)
		lock.deallocate()
	}

	func track(_ context: _ObservationContext, _ id: Int) {
		os_unfair_lock_lock(lock)
		registrations.append((context, id))
		os_unfair_lock_unlock(lock)
	}

	private func cancelRegistrations() {
		os_unfair_lock_lock(lock)
		let toCancel = registrations
		registrations = []
		os_unfair_lock_unlock(lock)
		for (context, id) in toCancel { context.cancel(id) }
	}

	func signal() {
		os_unfair_lock_lock(lock)
		let waiting = continuation
		continuation = nil
		if waiting == nil { changed = true }
		os_unfair_lock_unlock(lock)
		cancelRegistrations()
		waiting?.resume()
	}

	// False when the task was cancelled instead.
	func wait() async -> Bool {
		await withTaskCancellationHandler {
			await withCheckedContinuation { (c: CheckedContinuation<Void, Never>) in
				os_unfair_lock_lock(lock)
				if changed || finished {
					os_unfair_lock_unlock(lock)
					c.resume()
				} else {
					continuation = c
					os_unfair_lock_unlock(lock)
				}
			}
		} onCancel: {
			os_unfair_lock_lock(lock)
			finished = true
			let waiting = continuation
			continuation = nil
			os_unfair_lock_unlock(lock)
			waiting?.resume()
		}
		return !Task.isCancelled
	}
}

@available(iOS 13.0, macOS 10.15, *)
public struct Observations<Element: Sendable, Failure: Error>: AsyncSequence, Sendable {
	let emit: @isolated(any) @Sendable () throws(Failure) -> Element

	public init(@_inheritActorContext _ emit: @escaping @isolated(any) @Sendable () throws(Failure) -> Element) {
		self.emit = emit
		_ObservationsTrace.say("made, of \(Element.self)")
	}

	public struct Iterator: AsyncIteratorProtocol {
		let emit: @isolated(any) @Sendable () throws(Failure) -> Element
		var waiter: _ObservationsWaiter?
		var done = false

		init(emit: @escaping @isolated(any) @Sendable () throws(Failure) -> Element) {
			self.emit = emit
		}

		public mutating func next(
			isolation iterationIsolation: isolated (any Actor)? = #isolation
		) async throws(Failure) -> Element? {
			if done { return nil }
			_ObservationsTrace.say("next() \(waiter == nil ? "first" : "waiting for a change")")
			if let waiter {
				self.waiter = nil
				if !(await waiter.wait()) {
					done = true
					return nil
				}
			}
			let collector = _ObservationsCollector()
			let emit = self.emit
			let result: Result<Element, Failure> = await _ObservationsCollector.$current.withValue(collector) {
				do throws(Failure) {
					return .success(try await emit())
				} catch {
					return .failure(error)
				}
			}
			waiter = collector.arm()
			_ObservationsTrace.say("next() evaluated, \(collector.count) object(s) read")
			switch result {
			case .success(let value):
				return value
			case .failure(let error):
				done = true
				throw error
			}
		}
	}

	public func makeAsyncIterator() -> Iterator {
		Iterator(emit: emit)
	}
}

@available(iOS 13.0, macOS 10.15, *)
extension Observations.Iterator {
	// The requirement as the older AsyncIteratorProtocol states it, for the deployment target.
	public mutating func next() async throws -> Element? {
		try await next(isolation: nil)
	}
}

@available(iOS 13.0, macOS 10.15, *)
internal enum _ObservationsTrace {
	static let on: Bool = getenv("OSLIFT_TRACE_OBSERVATION").map { $0.pointee == 0x31 } ?? false
	static func say(_ what: @autoclosure () -> String) {
		if on { fputs("[oslift] Observations: \(what())\n", stderr) }
	}
}

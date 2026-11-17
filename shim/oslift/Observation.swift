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
// withObservationTracking) -- nothing on 16.5 calls it, and an app does not import it -- and the
// iOS 26 Observations sequence, which the layer answers as a stand-in type until an app needs it.
// That also means 16.5's SwiftUI does not re-render a view when an @Observable it reads changes:
// that integration is SwiftUI's, not this module's.
//
// ObservationRegistrar is resilient (not @frozen), so an app reaches its size and copies only
// through this library's metadata and value witnesses: the layout below is ours to choose.
import Darwin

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
		guard let list = _ObservationThreadLocal.value else { return }
		if list.pointee == nil { list.pointee = _ObservationAccessList() }
		list.pointee!.add(keyPath, context)
	}

	public func willSet<Subject, Member>(_ subject: Subject, keyPath: KeyPath<Subject, Member>)
	where Subject: Observable {
		for action in context.willSet(keyPath) { action() }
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

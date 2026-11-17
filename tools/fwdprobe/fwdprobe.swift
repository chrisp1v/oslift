// Calls every isolation: overload family Goodnotes needs, the way an app built against the new SDK
// calls it, and prints one line per family: what came back, and whether the caller was on the
// main thread after each await. Run once against a layer whose own forwarders answer and once
// against the hand-written pack; tools/fwdprobe/run.sh compares the lines.
//
//   fwdprobe <family> [<family> ...]
//
// Every call passes MainActor.shared as the isolation from MainActor code, which is what
// #isolation passes there, so a caller that did not hop back after a forwarder returned would show
// it as main=false.
//
// The overloads that are @backDeployed (TaskGroup.next, withChecked*Continuation,
// withTaskCancellationHandler, TaskLocal.withValue, AVAsynchronousKeyValueLoading.load) are called
// by their symbol: built at a 17.0 deployment target, the source spelling goes through a thunk that
// checks the OS version and runs the copy it carries, so it would never reach the symbol -- which
// an app whose deployment target is past the back-deployment version calls directly. Each
// declaration below has the SDK's signature, so the call is the one the app's compiler emits. The
// iOS 18 ones that are not back-deployed are called as written, with availability checking off.
import AVFoundation
import Foundation

// MARK: - The newer entry points, by symbol

extension TaskGroup {
	@_silgen_name("$sScG4next9isolationxSgScA_pSgYi_tYaF")
	mutating func probeNext(isolation: isolated (any Actor)?) async -> ChildTaskResult?

	@_silgen_name("$sScG22awaitAllRemainingTasks9isolationyScA_pSgYi_tYaF")
	mutating func probeAwaitAllRemainingTasks(isolation: isolated (any Actor)?) async
}

extension ThrowingTaskGroup {
	@_silgen_name("$sScg4next9isolationxSgScA_pSgYi_tYaKF")
	mutating func probeNext(isolation: isolated (any Actor)?) async throws -> ChildTaskResult?
}

@_silgen_name("$ss23withCheckedContinuation9isolation8function_xScA_pSgYi_SSyScCyxs5NeverOGXEtYalF")
func probeWithCheckedContinuation<T>(isolation: isolated (any Actor)?, function: String,
                                     _ body: (CheckedContinuation<T, Never>) -> Void)
	async -> sending T

@_silgen_name("$ss31withCheckedThrowingContinuation9isolation8function_xScA_pSgYi_SSyScCyxs5Error_pGXEtYaKlF")
func probeWithCheckedThrowingContinuation<T>(
	isolation: isolated (any Actor)?, function: String,
	_ body: (CheckedContinuation<T, any Error>) -> Void) async throws -> sending T

@_silgen_name("$ss27withTaskCancellationHandler9operation8onCancel9isolationxxyYaKXE_yyYbXEScA_pSgYitYaKlF")
func probeWithTaskCancellationHandler<T>(operation: () async throws -> T,
                                         onCancel handler: @Sendable () -> Void,
                                         isolation: isolated (any Actor)?) async throws -> T

// @inlinable in the SDK, so a source call would carry its own copy rather than reach the symbol,
// which an app calls where its optimizer did not inline it.
@_silgen_name("$ss23withDiscardingTaskGroup9returning9isolation4bodyxxm_ScA_pSgYixs0bcD0VzYaXEtYalF")
func probeWithDiscardingTaskGroup<GroupResult>(
	returning returnType: GroupResult.Type, isolation: isolated (any Actor)?,
	body: (inout DiscardingTaskGroup) async -> GroupResult) async -> GroupResult

@_silgen_name("$ss31withThrowingDiscardingTaskGroup9returning9isolation4bodyxxm_ScA_pSgYixs0bcdE0Vys5Error_pGzYaKXEtYaKlF")
func probeWithThrowingDiscardingTaskGroup<GroupResult>(
	returning returnType: GroupResult.Type, isolation: isolated (any Actor)?,
	body: (inout ThrowingDiscardingTaskGroup<any Error>) async throws -> GroupResult)
	async throws -> GroupResult

extension TaskLocal {
	@_silgen_name("$ss9TaskLocalC9withValue_9operation9isolation4file4lineqd__x_qd__yYaKXEScA_pSgYiSSSutYaKlF")
	func probeWithValue<R>(_ valueDuringOperation: Value, operation: () async throws -> R,
	                       isolation: isolated (any Actor)?, file: String, line: UInt)
		async throws -> R
}

extension AVAsynchronousKeyValueLoading {
	@_silgen_name("$sSo29AVAsynchronousKeyValueLoadingP12AVFoundationE4load_9isolationqd__AC15AVAsyncPropertyCyxqd__G_ScA_pSgYitYaKlF")
	func probeLoad<T>(_ property: AVAsyncProperty<Self, T>, isolation: isolated (any Actor)?)
		async throws -> T
}

extension AsyncIteratorProtocol {
	// The protocol extension's default, which an app calls on a concrete iterator that has no
	// next(isolation:) of its own. @inlinable in the SDK, so named here to keep it a call.
	@_silgen_name("$sScIsE4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF")
	mutating func probeNextDefault(isolation: isolated (any Actor)?) async throws(Failure)
		-> Element?
}

// The standard library's async sequences, whose next(isolation:) throws Base.Failure. Each is
// @inlinable in the SDK, so named here to keep it a call.
extension AsyncMapSequence.Iterator {
	@_silgen_name("$ss16AsyncMapSequenceV8IteratorV4next9isolationq_SgScA_pSgYi_tYa7FailureQzYKF")
	mutating func probeNext(isolation: isolated (any Actor)?) async throws(Base.Failure)
		-> Transformed?
}

extension AsyncFilterSequence.Iterator {
	@_silgen_name("$ss19AsyncFilterSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF")
	mutating func probeNext(isolation: isolated (any Actor)?) async throws(Base.Failure)
		-> Base.Element?
}

extension AsyncPrefixSequence.Iterator {
	@_silgen_name("$ss19AsyncPrefixSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF")
	mutating func probeNext(isolation: isolated (any Actor)?) async throws(Base.Failure)
		-> Base.Element?
}

extension AsyncFlatMapSequence.Iterator {
	@_silgen_name("$ss20AsyncFlatMapSequenceV8IteratorV4next9isolation7ElementQy_SgScA_pSgYi_tYa7FailureQzYKF")
	mutating func probeNext(isolation: isolated (any Actor)?) async throws(Base.Failure)
		-> SegmentOfResult.Element?
}

extension AsyncDropFirstSequence.Iterator {
	@_silgen_name("$ss22AsyncDropFirstSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF")
	mutating func probeNext(isolation: isolated (any Actor)?) async throws(Base.Failure)
		-> Base.Element?
}

extension AsyncDropWhileSequence.Iterator {
	@_silgen_name("$ss22AsyncDropWhileSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF")
	mutating func probeNext(isolation: isolated (any Actor)?) async throws(Base.Failure)
		-> Base.Element?
}

extension AsyncCompactMapSequence.Iterator {
	@_silgen_name("$ss23AsyncCompactMapSequenceV8IteratorV4next9isolationq_SgScA_pSgYi_tYa7FailureQzYKF")
	mutating func probeNext(isolation: isolated (any Actor)?) async throws(Base.Failure)
		-> ElementOfResult?
}

extension AsyncPrefixWhileSequence.Iterator {
	@_silgen_name("$ss24AsyncPrefixWhileSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF")
	mutating func probeNext(isolation: isolated (any Actor)?) async throws(Base.Failure)
		-> Base.Element?
}

extension AsyncSequence {
	// prefix(while:) rethrows through the base's conformance, though it calls nothing that throws.
	// Over a base whose conformance types that as a concrete error, swiftc 6.4 asserts in SILGen
	// building the conversion from what the call throws (concurrency_isolation.swift), so it is
	// called by its symbol, as plain `throws`.
	@_silgen_name("$sScisE6prefix5whiles24AsyncPrefixWhileSequenceVyxGSb7ElementQzYac_tKF")
	__consuming func probePrefix(while predicate: @escaping @Sendable (Element) async -> Bool) throws
		-> AsyncPrefixWhileSequence<Self>
}

// tools/fwdprobe/spy.S
@_silgen_name("fwdprobe_spy")
func fwdprobeSpy<T>(isolation: isolated (any Actor)?, _ a: Int, _ s: String, _ t: T) async -> T?

@_silgen_name("fwdprobe_spy_void")
func fwdprobeSpyVoid(isolation: isolated (any Actor)?, _ u: UInt, _ b: Bool, _ c: Flag) async

@_silgen_name("fwdprobe_spy_registers")
func fwdprobeSpyRegisters() -> UnsafePointer<UInt>

// MARK: - Helpers

struct ProbeError: Error, Equatable {
	let code: Int
}

// Wider than a word, so an error written as `any Error` where the caller allotted one of these
// would read back wrong rather than right by chance.
struct WideError: Error {
	let code: Int
	let note: String
}

// A sequence of the app's own with a typed failure, which its conformance names: 1, 2, then
// WideError.
struct WideFailing: AsyncSequence {
	typealias Element = Int
	typealias Failure = WideError

	struct AsyncIterator: AsyncIteratorProtocol {
		typealias Failure = WideError
		var at = 0
		mutating func next() async throws(WideError) -> Int? {
			at += 1
			if at == 3 {
				throw WideError(code: 5, note: "a note long enough to be stored out of line")
			}
			return at
		}
	}

	func makeAsyncIterator() -> AsyncIterator {
		AsyncIterator()
	}
}

final class Flag: @unchecked Sendable {
	private let lock = NSLock()
	private var value = 0
	func add() { lock.lock(); value += 1; lock.unlock() }
	var count: Int { lock.lock(); defer { lock.unlock() }; return value }
}

// An iterator with nothing but next(), as an app's own conformances are: what the protocol
// extension's next(isolation:) default and the requirement's dispatch thunk are for.
struct Counting: AsyncIteratorProtocol {
	typealias Failure = Never
	var at = 0
	mutating func next() async -> Int? {
		at += 1
		return at <= 3 ? at * 7 : nil
	}
}

struct Failing: AsyncIteratorProtocol {
	typealias Failure = ProbeError
	var at = 0
	mutating func next() async throws(ProbeError) -> Int? {
		at += 1
		if at == 3 { throw ProbeError(code: 33) }
		return at
	}
}

@MainActor var mainAll = true

@MainActor func onMain() {
	mainAll = mainAll && Thread.isMainThread
}

// Through the requirement, so the call goes through its dispatch thunk.
@MainActor func viaRequirement<I: AsyncIteratorProtocol>(_ it: inout I) async throws(I.Failure)
	-> I.Element? {
	try await it.next(isolation: MainActor.shared)
}

enum Probe {
	@TaskLocal static var value = 0

	// MARK: - Families

	// Where the caller puts each argument, and the result buffer above all: every parameter type
	// mklayer's allow-list counts, with an indirect result and with none.
	@MainActor static func spy() async -> String {
		let r: Int? = await fwdprobeSpy(isolation: MainActor.shared, 0x1111, "probe", 0x2222)
		onMain()
		let regs = fwdprobeSpyRegisters()
		let actor = UInt(bitPattern: ObjectIdentifier(MainActor.shared))
		let string = unsafeBitCast("probe", to: (UInt, UInt).self)
		let meta = unsafeBitCast(Int.self as Any.Type, to: UInt.self)
		var roles: [String] = []
		roles.append(r == 0x5150 ? "x0 result buffer" : "x0 NOT the result (got \(String(describing: r)))")
		roles.append(regs[1] == actor ? "x1-x2 isolation" : "x1 NOT the actor")
		roles.append(regs[3] == 0x1111 ? "x3 Int" : "x3 NOT the Int")
		roles.append(regs[4] == string.0 && regs[5] == string.1 ? "x4-x5 String" : "x4-x5 NOT the String")
		roles.append(regs[11] == 0x2222 ? "x6 T by address" : "x6 NOT the address of T")
		roles.append(regs[7] == meta ? "x7 T's metadata" : "x7 NOT T's metadata")
		let flag = Flag()
		await fwdprobeSpyVoid(isolation: MainActor.shared, 0xF00D, true, flag)
		onMain()
		let v = fwdprobeSpyRegisters()
		roles.append(v[0] == actor ? "void: x0-x1 isolation" : "void: x0 NOT the actor")
		roles.append(v[2] == 0xF00D ? "x2 UInt" : "x2 NOT the UInt")
		roles.append(v[3] & 0xff == 1 ? "x3 Bool" : "x3 NOT the Bool")
		roles.append(v[4] == UInt(bitPattern: ObjectIdentifier(flag)) ? "x4 class reference"
		                                                               : "x4 NOT the reference")
		return roles.joined(separator: ", ")
	}

	@MainActor static func drainNext(_ g: inout TaskGroup<Int>) async -> [Int] {
		var got: [Int] = []
		while let v = await g.probeNext(isolation: MainActor.shared) {
			onMain()
			got.append(v)
		}
		onMain()
		return got.sorted()
	}

	@MainActor static func taskGroupNext() async -> String {
		let got = await withTaskGroup(of: Int.self, returning: [Int].self) { group in
			for i in 1...5 { group.addTask { i * 10 } }
			return await drainNext(&group)
		}
		// A String element, so the result buffer is two words and a tag rather than one and one.
		let words = await withTaskGroup(of: String.self, returning: [String].self) { group in
			for w in ["alpha", "a longer string than fifteen bytes"] { group.addTask { w } }
			return await drainWords(&group)
		}
		return "\(got) \(words)"
	}

	@MainActor static func drainWords(_ g: inout TaskGroup<String>) async -> [String] {
		var got: [String] = []
		while let v = await g.probeNext(isolation: MainActor.shared) {
			onMain()
			got.append(v)
		}
		return got.sorted()
	}

	@MainActor static func drainIterator(_ g: inout TaskGroup<Int>) async -> [Int] {
		var it = g.makeAsyncIterator()
		var got: [Int] = []
		while let v = await it.next(isolation: MainActor.shared) {
			onMain()
			got.append(v)
		}
		onMain()
		return got.sorted()
	}

	@MainActor static func taskGroupIterator() async -> String {
		let got = await withTaskGroup(of: Int.self, returning: [Int].self) { group in
			for i in 1...4 { group.addTask { i + 100 } }
			return await drainIterator(&group)
		}
		return "\(got)"
	}

	@MainActor static func awaitAll(_ g: inout TaskGroup<Void>) async -> Bool {
		await g.probeAwaitAllRemainingTasks(isolation: MainActor.shared)
		onMain()
		return g.isEmpty
	}

	@MainActor static func taskGroupAwaitAll() async -> String {
		let flag = Flag()
		let empty = await withTaskGroup(of: Void.self, returning: Bool.self) { group in
			for _ in 1...6 {
				group.addTask {
					try? await Task.sleep(nanoseconds: 20_000_000)
					flag.add()
				}
			}
			return await awaitAll(&group)
		}
		return "ran \(flag.count) empty \(empty)"
	}

	@MainActor static func drainThrowing(_ g: inout ThrowingTaskGroup<Int, any Error>) async
		-> String {
		var got: [Int] = []
		do {
			while let v = try await g.probeNext(isolation: MainActor.shared) {
				onMain()
				got.append(v)
			}
			onMain()
			return "\(got.sorted())"
		} catch {
			onMain()
			return "threw \(error) after \(got.count)"
		}
	}

	@MainActor static func throwingGroupNext() async -> String {
		let values = await withThrowingTaskGroup(of: Int.self, returning: String.self) { group in
			for i in 1...3 { group.addTask { i } }
			return await drainThrowing(&group)
		}
		let failure = await withThrowingTaskGroup(of: Int.self, returning: String.self) { group in
			group.addTask { throw ProbeError(code: 7) }
			return await drainThrowing(&group)
		}
		return "\(values) / \(failure)"
	}

	@MainActor static func drainThrowingIterator(_ g: inout ThrowingTaskGroup<Int, any Error>)
		async -> String {
		var it = g.makeAsyncIterator()
		var got: [Int] = []
		do {
			while let v = try await it.next(isolation: MainActor.shared) {
				onMain()
				got.append(v)
			}
			onMain()
			return "\(got.sorted())"
		} catch {
			onMain()
			return "threw \(error) after \(got.count)"
		}
	}

	@MainActor static func throwingGroupIterator() async -> String {
		let values = await withThrowingTaskGroup(of: Int.self, returning: String.self) { group in
			for i in 4...6 { group.addTask { i } }
			return await drainThrowingIterator(&group)
		}
		let failure = await withThrowingTaskGroup(of: Int.self, returning: String.self) { group in
			group.addTask { throw ProbeError(code: 8) }
			return await drainThrowingIterator(&group)
		}
		return "\(values) / \(failure)"
	}

	@MainActor static func streamIterator() async -> String {
		let ints = AsyncStream<Int> { c in
			for i in 1...4 { c.yield(i * 3) }
			c.finish()
		}
		var it = ints.makeAsyncIterator()
		var got: [Int] = []
		while let v = await it.next(isolation: MainActor.shared) {
			onMain()
			got.append(v)
		}
		let words = AsyncStream<String> { c in
			c.yield("first")
			c.yield("a second string, long enough to be stored out of line")
			c.finish()
		}
		var wit = words.makeAsyncIterator()
		var said: [String] = []
		while let w = await wit.next(isolation: MainActor.shared) {
			onMain()
			said.append(w)
		}
		onMain()
		return "\(got) \(said)"
	}

	@MainActor static func throwingStreamIterator() async -> String {
		let s = AsyncThrowingStream<Int, any Error> { c in
			c.yield(5)
			c.yield(6)
			c.finish(throwing: ProbeError(code: 9))
		}
		var it = s.makeAsyncIterator()
		var got: [Int] = []
		do {
			while let v = try await it.next(isolation: MainActor.shared) {
				onMain()
				got.append(v)
			}
			return "\(got)"
		} catch {
			onMain()
			return "\(got) threw \(error)"
		}
	}

	@MainActor static func continuation() async -> String {
		var bodyOnMain = false
		let word: String = await probeWithCheckedContinuation(isolation: MainActor.shared,
		                                                      function: "probe") { c in
			bodyOnMain = Thread.isMainThread
			DispatchQueue.global().async { c.resume(returning: "resumed elsewhere") }
		}
		onMain()
		let number: Int = await probeWithCheckedContinuation(isolation: MainActor.shared,
		                                                     function: "probe") { c in
			c.resume(returning: 42)
		}
		onMain()
		return "\(word) \(number) body-on-main \(bodyOnMain)"
	}

	@MainActor static func throwingContinuation() async -> String {
		let value: Int
		do {
			value = try await probeWithCheckedThrowingContinuation(isolation: MainActor.shared,
			                                                       function: "probe") { c in
				DispatchQueue.global().async { c.resume(returning: 9) }
			}
		} catch {
			return "threw \(error) where a value was expected"
		}
		onMain()
		do {
			let _: Int = try await probeWithCheckedThrowingContinuation(
				isolation: MainActor.shared, function: "probe") { c in
				c.resume(throwing: ProbeError(code: 3))
			}
			return "\(value), then no error"
		} catch {
			onMain()
			return "\(value), then threw \(error)"
		}
	}

	@MainActor static func cancellation() async -> String {
		let cancelled = Flag()
		let plain: Int
		do {
			plain = try await probeWithTaskCancellationHandler(operation: { 77 },
			                                                   onCancel: { cancelled.add() },
			                                                   isolation: MainActor.shared)
		} catch {
			return "threw \(error) where a value was expected"
		}
		onMain()
		let handled = Flag()
		let task = Task { @MainActor () -> String in
			do {
				let v: Int = try await probeWithTaskCancellationHandler(operation: {
					try await Task.sleep(nanoseconds: 10_000_000_000)
					return 1
				}, onCancel: { handled.add() }, isolation: MainActor.shared)
				return "finished with \(v)"
			} catch {
				onMain()
				return "threw \(type(of: error))"
			}
		}
		try? await Task.sleep(nanoseconds: 50_000_000)
		task.cancel()
		let outcome = await task.value
		onMain()
		return "\(plain) handler-calls \(cancelled.count); cancelled: \(outcome), handler-calls "
			+ "\(handled.count)"
	}

	// The body runs on the caller's actor, which the newer OS gives it by running it inside the
	// isolated entry point, and the group returns only once every child it added has finished.
	@MainActor static func discardingGroup() async -> String {
		let done = Flag()
		var bodyOnMain = false
		let word = await probeWithDiscardingTaskGroup(returning: String.self,
		                                              isolation: MainActor.shared) { group in
			bodyOnMain = Thread.isMainThread
			for _ in 1...5 {
				group.addTask {
					try? await Task.sleep(nanoseconds: 20_000_000)
					done.add()
				}
			}
			return "a result longer than fifteen bytes"
		}
		onMain()
		let number = await probeWithDiscardingTaskGroup(returning: Int.self,
		                                                isolation: MainActor.shared) { group in
			group.addTask { done.add() }
			return 42
		}
		onMain()
		return "\(word) \(number) children \(done.count) body-on-main \(bodyOnMain)"
	}

	// The same, and a child's error: it cancels the group's other children and is what the call
	// throws.
	@MainActor static func throwingDiscardingGroup() async -> String {
		let done = Flag()
		var bodyOnMain = false
		let value: String
		do {
			value = try await probeWithThrowingDiscardingTaskGroup(
				returning: String.self, isolation: MainActor.shared) { group in
				bodyOnMain = Thread.isMainThread
				for _ in 1...3 {
					group.addTask {
						try await Task.sleep(nanoseconds: 20_000_000)
						done.add()
					}
				}
				return "no child threw"
			}
		} catch {
			return "threw \(error) where a value was expected"
		}
		onMain()
		let cancelled = Flag()
		do {
			let _: Int = try await probeWithThrowingDiscardingTaskGroup(
				returning: Int.self, isolation: MainActor.shared) { group in
				group.addTask {
					do {
						try await Task.sleep(nanoseconds: 10_000_000_000)
					} catch {
						cancelled.add()
					}
				}
				group.addTask {
					try await Task.sleep(nanoseconds: 20_000_000)
					throw ProbeError(code: 11)
				}
				return 1
			}
			return "\(value) children \(done.count), then no error"
		} catch {
			onMain()
			return "\(value) children \(done.count) body-on-main \(bodyOnMain), then threw \(error) "
				+ "cancelled \(cancelled.count)"
		}
	}

	// Calls `next` to the end and once past it, and says what each call gave, or where one threw,
	// the error type the caller was compiled against and the error as it reads it.
	@MainActor static func drain<T, E: Error>(_ next: () async throws(E) -> T?) async -> String {
		var got: [String] = []
		do {
			while let v = try await next() {
				onMain()
				got.append("\(v)")
			}
			onMain()
			let again = try await next()
			return "\(got.joined(separator: " ")) then \(again.map { "\($0)" } ?? "nil")"
		} catch {
			onMain()
			return "\(got.joined(separator: " ")) threw \(E.self) \(error)"
		}
	}

	// One operator's next(isolation:) over four sources: a stream that ends after 1...4, the app's
	// own sequence failing with a typed error, a throwing stream failing with `any Error`, and a
	// stream nothing finishes, iterated in a task that is cancelled after its first element.
	@MainActor static func sequenceCases(
		_ values: @escaping @MainActor (AsyncStream<Int>) async -> String,
		_ typed: @MainActor (WideFailing) async -> String,
		_ untyped: @MainActor (AsyncThrowingStream<Int, any Error>) async -> String
	) async -> String {
		let (ended, endedContinuation) = AsyncStream<Int>.makeStream()
		for i in 1...4 {
			endedContinuation.yield(i)
		}
		endedContinuation.finish()
		let a = await values(ended)
		let b = await typed(WideFailing())
		let thrown = AsyncThrowingStream<Int, any Error> { c in
			c.yield(1)
			c.yield(2)
			c.finish(throwing: ProbeError(code: 9))
		}
		let c = await untyped(thrown)
		let (open, openContinuation) = AsyncStream<Int>.makeStream()
		let task = Task { @MainActor in await values(open) }
		openContinuation.yield(1)
		try? await Task.sleep(nanoseconds: 50_000_000)
		task.cancel()
		let d = await task.value
		openContinuation.finish()
		onMain()
		return "values \(a) | typed \(b) | untyped \(c) | cancelled \(d)"
	}

	static func segment(_ v: Int) -> AsyncStream<Int> {
		AsyncStream { c in
			c.yield(v)
			c.yield(v * 100)
			c.finish()
		}
	}

	@MainActor static func asyncMap() async -> String {
		await sequenceCases({ s in
			var it = s.map { $0 * 10 }.makeAsyncIterator()
			return await drain { await it.probeNext(isolation: MainActor.shared) }
		}, { s in
			var it = s.map { $0 * 10 }.makeAsyncIterator()
			return await drain { () async throws(WideError) -> Int? in
				try await it.probeNext(isolation: MainActor.shared)
			}
		}, { s in
			var it = s.map { $0 * 10 }.makeAsyncIterator()
			return await drain { () async throws(any Error) -> Int? in
				try await it.probeNext(isolation: MainActor.shared)
			}
		})
	}

	@MainActor static func asyncFilter() async -> String {
		await sequenceCases({ s in
			var it = s.filter { $0 % 2 == 0 }.makeAsyncIterator()
			return await drain { await it.probeNext(isolation: MainActor.shared) }
		}, { s in
			var it = s.filter { $0 % 2 == 0 }.makeAsyncIterator()
			return await drain { () async throws(WideError) -> Int? in
				try await it.probeNext(isolation: MainActor.shared)
			}
		}, { s in
			var it = s.filter { $0 % 2 == 0 }.makeAsyncIterator()
			return await drain { () async throws(any Error) -> Int? in
				try await it.probeNext(isolation: MainActor.shared)
			}
		})
	}

	@MainActor static func asyncPrefix() async -> String {
		await sequenceCases({ s in
			var it = s.prefix(3).makeAsyncIterator()
			return await drain { await it.probeNext(isolation: MainActor.shared) }
		}, { s in
			var it = s.prefix(3).makeAsyncIterator()
			return await drain { () async throws(WideError) -> Int? in
				try await it.probeNext(isolation: MainActor.shared)
			}
		}, { s in
			var it = s.prefix(3).makeAsyncIterator()
			return await drain { () async throws(any Error) -> Int? in
				try await it.probeNext(isolation: MainActor.shared)
			}
		})
	}

	@MainActor static func asyncFlatMap() async -> String {
		await sequenceCases({ s in
			var it = s.flatMap { segment($0) }.makeAsyncIterator()
			return await drain { await it.probeNext(isolation: MainActor.shared) }
		}, { s in
			var it = s.flatMap { segment($0) }.makeAsyncIterator()
			return await drain { () async throws(WideError) -> Int? in
				try await it.probeNext(isolation: MainActor.shared)
			}
		}, { s in
			var it = s.flatMap { segment($0) }.makeAsyncIterator()
			return await drain { () async throws(any Error) -> Int? in
				try await it.probeNext(isolation: MainActor.shared)
			}
		})
	}

	@MainActor static func asyncDropFirst() async -> String {
		await sequenceCases({ s in
			var it = s.dropFirst().makeAsyncIterator()
			return await drain { await it.probeNext(isolation: MainActor.shared) }
		}, { s in
			var it = s.dropFirst().makeAsyncIterator()
			return await drain { () async throws(WideError) -> Int? in
				try await it.probeNext(isolation: MainActor.shared)
			}
		}, { s in
			var it = s.dropFirst().makeAsyncIterator()
			return await drain { () async throws(any Error) -> Int? in
				try await it.probeNext(isolation: MainActor.shared)
			}
		})
	}

	@MainActor static func asyncDropWhile() async -> String {
		await sequenceCases({ s in
			var it = s.drop { $0 < 2 }.makeAsyncIterator()
			return await drain { await it.probeNext(isolation: MainActor.shared) }
		}, { s in
			var it = s.drop { $0 < 2 }.makeAsyncIterator()
			return await drain { () async throws(WideError) -> Int? in
				try await it.probeNext(isolation: MainActor.shared)
			}
		}, { s in
			var it = s.drop { $0 < 2 }.makeAsyncIterator()
			return await drain { () async throws(any Error) -> Int? in
				try await it.probeNext(isolation: MainActor.shared)
			}
		})
	}

	@MainActor static func asyncCompactMap() async -> String {
		await sequenceCases({ s in
			var it = s.compactMap { $0 % 2 == 0 ? nil : "<\($0)>" }.makeAsyncIterator()
			return await drain { await it.probeNext(isolation: MainActor.shared) }
		}, { s in
			var it = s.compactMap { $0 % 2 == 0 ? nil : "<\($0)>" }.makeAsyncIterator()
			return await drain { () async throws(WideError) -> String? in
				try await it.probeNext(isolation: MainActor.shared)
			}
		}, { s in
			var it = s.compactMap { $0 % 2 == 0 ? nil : "<\($0)>" }.makeAsyncIterator()
			return await drain { () async throws(any Error) -> String? in
				try await it.probeNext(isolation: MainActor.shared)
			}
		})
	}

	@MainActor static func asyncPrefixWhile() async -> String {
		await sequenceCases({ s in
			var it = s.prefix { $0 < 3 }.makeAsyncIterator()
			return await drain { await it.probeNext(isolation: MainActor.shared) }
		}, { s in
			var it = try! s.probePrefix { $0 < 3 }.makeAsyncIterator()
			return await drain { () async throws(WideError) -> Int? in
				try await it.probeNext(isolation: MainActor.shared)
			}
		}, { s in
			var it = try! s.prefix { $0 < 3 }.makeAsyncIterator()
			return await drain { () async throws(any Error) -> Int? in
				try await it.probeNext(isolation: MainActor.shared)
			}
		})
	}

	// The operators over one another, the app's own sequence failing at the bottom: each one's
	// Base.Failure is the Failure of a sequence of this OS's, which has to say WideError for the
	// error to arrive as one.
	@MainActor static func asyncNested() async -> String {
		var a = WideFailing().map { $0 * 10 }.filter { _ in true }.makeAsyncIterator()
		let filtered = await drain { () async throws(WideError) -> Int? in
			try await a.probeNext(isolation: MainActor.shared)
		}
		var b = WideFailing().prefix(5).dropFirst(0).map { "<\($0)>" }.makeAsyncIterator()
		let mapped = await drain { () async throws(WideError) -> String? in
			try await b.probeNext(isolation: MainActor.shared)
		}
		var c = WideFailing().map { $0 }.flatMap { segment($0) }.makeAsyncIterator()
		let flattened = await drain { () async throws(WideError) -> Int? in
			try await c.probeNext(isolation: MainActor.shared)
		}
		return "filter(map) \(filtered) | map(dropFirst(prefix)) \(mapped) | flatMap(map) \(flattened)"
	}

	@MainActor static func taskLocal() async -> String {
		do {
			let seen = try await Probe.$value.probeWithValue(5, operation: { Probe.value * 2 },
			                                                 isolation: MainActor.shared,
			                                                 file: #fileID, line: #line)
			onMain()
			return "\(seen) outside \(Probe.value)"
		} catch {
			return "threw \(error)"
		}
	}

	@MainActor static func iteratorDefault() async -> String {
		var c = Counting()
		var got: [Int] = []
		while let v = await c.probeNextDefault(isolation: MainActor.shared) {
			onMain()
			got.append(v)
		}
		var f = Failing()
		var more: [Int] = []
		do {
			while let v = try await f.probeNextDefault(isolation: MainActor.shared) {
				onMain()
				more.append(v)
			}
			return "\(got) \(more) and no error"
		} catch {
			onMain()
			return "\(got) \(more) threw \(error)"
		}
	}

	@MainActor static func iteratorRequirement() async -> String {
		var c = Counting()
		var got: [Int] = []
		while let v = await viaRequirement(&c) {
			onMain()
			got.append(v)
		}
		var f = Failing()
		var more: [Int] = []
		do {
			while let v = try await viaRequirement(&f) {
				onMain()
				more.append(v)
			}
			return "\(got) \(more) and no error"
		} catch {
			onMain()
			return "\(got) \(more) threw \(error)"
		}
	}

	// What the protocol extension member is handed when called directly, which is method
	// convention, and when reached through the requirement's dispatch thunk, which the caller enters
	// in witness_method convention and the layer's rotation turns into method convention. Only run
	// with tools/fwdprobe/rotatespy.S's stand-in for the member loaded ahead of the pack; it is
	// looked up rather than linked, since every other run goes without it.
	@MainActor static func rotateSpy() async -> String {
		guard let found = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "fwdprobe_member_registers")
		else { return "rotatespy is not loaded" }
		let registers = unsafeBitCast(found, to: (@convention(c) () -> UnsafePointer<UInt>).self)
		var c = Counting()
		let direct = await c.probeNextDefault(isolation: MainActor.shared)
		onMain()
		let d = Array(UnsafeBufferPointer(start: registers(), count: 12))
		let rotated = await viaRequirement(&c)
		onMain()
		let r = Array(UnsafeBufferPointer(start: registers(), count: 12))
		let me = unsafeBitCast(Counting.self as Any.Type, to: UInt.self)
		let actor = UInt(bitPattern: ObjectIdentifier(MainActor.shared))
		func roles(_ x: [UInt], _ result: Int?) -> String {
			[result == 0x5150 ? "x0 result" : "x0 NOT the result",
			 x[1] == actor ? "x1-x2 isolation" : "x1 NOT the actor",
			 x[3] == me ? "x3 Self" : "x3 NOT Self",
			 x[4] != 0 && x[4] == d[4] && x[4] != me ? "x4 witness table" : "x4 NOT the witness table",
			 x[5] != 0 && x[5] != me && x[5] != d[4] ? "x5 error buffer" : "x5 NOT an error buffer"]
				.joined(separator: ", ")
		}
		return "direct: \(roles(d, direct)); through the thunk: \(roles(r, rotated))"
	}

	// A WAV of known length beside the probe, loaded through AVFoundation's load(_:isolation:).
	@MainActor static func avLoad() async -> String {
		let dir = (CommandLine.arguments[0] as NSString).deletingLastPathComponent
		let url = URL(fileURLWithPath: dir).appendingPathComponent("fwdprobe.wav")
		let rate = 8000, samples = 16000
		var wav = Data()
		func le32(_ v: Int) { withUnsafeBytes(of: UInt32(v).littleEndian) { wav.append(contentsOf: $0) } }
		func le16(_ v: Int) { withUnsafeBytes(of: UInt16(v).littleEndian) { wav.append(contentsOf: $0) } }
		wav.append(contentsOf: Array("RIFF".utf8)); le32(36 + samples * 2)
		wav.append(contentsOf: Array("WAVEfmt ".utf8)); le32(16); le16(1); le16(1)
		le32(rate); le32(rate * 2); le16(2); le16(16)
		wav.append(contentsOf: Array("data".utf8)); le32(samples * 2)
		wav.append(Data(count: samples * 2))
		do { try wav.write(to: url) } catch { return "cannot write \(url.path): \(error)" }
		defer { try? FileManager.default.removeItem(at: url) }
		let asset: AVAsset = AVURLAsset(url: url)
		do {
			let duration = try await asset.probeLoad(.duration, isolation: MainActor.shared)
			onMain()
			let playable = try await asset.probeLoad(.isPlayable, isolation: MainActor.shared)
			onMain()
			let tracks = try await asset.probeLoad(.tracks, isolation: MainActor.shared)
			onMain()
			return "duration \(CMTimeGetSeconds(duration)) s playable \(playable) tracks "
				+ "\(tracks.count)"
		} catch {
			return "threw \(error)"
		}
	}

	@MainActor static func run(_ family: String) async -> String {
		mainAll = true
		let out: String
		switch family {
		case "spy": out = await spy()
		case "taskgroup.next": out = await taskGroupNext()
		case "taskgroup.iterator": out = await taskGroupIterator()
		case "taskgroup.awaitall": out = await taskGroupAwaitAll()
		case "throwinggroup.next": out = await throwingGroupNext()
		case "throwinggroup.iterator": out = await throwingGroupIterator()
		case "stream.iterator": out = await streamIterator()
		case "throwingstream.iterator": out = await throwingStreamIterator()
		case "continuation": out = await continuation()
		case "throwingcontinuation": out = await throwingContinuation()
		case "cancellation": out = await cancellation()
		case "tasklocal": out = await taskLocal()
		case "discardinggroup": out = await discardingGroup()
		case "throwingdiscardinggroup": out = await throwingDiscardingGroup()
		case "asyncmap": out = await asyncMap()
		case "asyncfilter": out = await asyncFilter()
		case "asyncprefix": out = await asyncPrefix()
		case "asyncflatmap": out = await asyncFlatMap()
		case "asyncdropfirst": out = await asyncDropFirst()
		case "asyncdropwhile": out = await asyncDropWhile()
		case "asynccompactmap": out = await asyncCompactMap()
		case "asyncprefixwhile": out = await asyncPrefixWhile()
		case "asyncnested": out = await asyncNested()
		case "iterator.default": out = await iteratorDefault()
		case "iterator.requirement": out = await iteratorRequirement()
		case "rotate.spy": out = await rotateSpy()
		case "avload": out = await avLoad()
		default: return "no such family"
		}
		return "\(out); main \(mainAll)"
	}
}

@main
struct FwdProbe {
	@MainActor static func main() async {
		for family in CommandLine.arguments.dropFirst() {
			let line = await Probe.run(family)
			print("\(family): \(line)")
			fflush(stdout)
		}
		exit(0)
	}
}

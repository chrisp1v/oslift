// Swift 6's isolation: overloads from SE-0420, forwarded to the entry points this OS already has.
// They cannot be stubbed: each is async, and a stub returning zero hands the task a null
// continuation to resume through. Each forward drops the isolation argument, giving up the
// isolation inheritance -- the work runs on the generic executor, as it did before SE-0420.
//
// A forward must not come back here. The newer SDK forwards some of its own originals to the
// isolation: overload, so TaskGroup.next() and ThrowingTaskGroup.next() go through the group's
// iterator, whose next() this SDK still calls directly; the rest resolve to the original symbol.
import Darwin

// MARK: - AsyncIteratorProtocol

extension AsyncIteratorProtocol {
	// A conformance's own next(isolation:) witness cannot be reached on this OS -- the requirement
	// descriptor it is keyed by does not exist here and witness table instantiation skips it -- so
	// dispatching to next() is both what the default does and all that is available. The
	// requirement's dispatch thunk is this body too, but swiftc emits only the extension member,
	// so thunkgen.py generates the adapter between the two abstractions.
	// OSLIFT_PROVIDES: _$sScIsE4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF
	// OSLIFT_PROVIDES: _$sScIsE4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKFTu
	@_silgen_name("$sScIsE4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF")
	public mutating func oslift_next_default(isolation: isolated (any Actor)?)
	    async throws(Failure) -> Element? {
		do {
			return try await next()
		} catch {
			throw error as! Failure
		}
	}
}

// MARK: - Task groups

extension TaskGroup {
	// OSLIFT_PROVIDES: _$sScG4next9isolationxSgScA_pSgYi_tYaF
	// OSLIFT_PROVIDES: _$sScG4next9isolationxSgScA_pSgYi_tYaFTu
	@_silgen_name("$sScG4next9isolationxSgScA_pSgYi_tYaF")
	public mutating func oslift_next(isolation: isolated (any Actor)?) async -> ChildTaskResult? {
		var iterator = makeAsyncIterator()
		return await iterator.next()
	}

	// The original is not API this can call by name, and draining through the iterator awaits
	// every remaining child, which is what it does on the newer OS.
	// OSLIFT_PROVIDES: _$sScG22awaitAllRemainingTasks9isolationyScA_pSgYi_tYaF
	// OSLIFT_PROVIDES: _$sScG22awaitAllRemainingTasks9isolationyScA_pSgYi_tYaFTu
	@_silgen_name("$sScG22awaitAllRemainingTasks9isolationyScA_pSgYi_tYaF")
	public mutating func oslift_awaitAllRemainingTasks(isolation: isolated (any Actor)?) async {
		var iterator = makeAsyncIterator()
		while await iterator.next() != nil {}
	}
}

extension TaskGroup.Iterator {
	// OSLIFT_PROVIDES: _$sScG8IteratorV4next9isolationxSgScA_pSgYi_tYaF
	// OSLIFT_PROVIDES: _$sScG8IteratorV4next9isolationxSgScA_pSgYi_tYaFTu
	@_silgen_name("$sScG8IteratorV4next9isolationxSgScA_pSgYi_tYaF")
	public mutating func oslift_next(isolation: isolated (any Actor)?) async -> Element? {
		await next()
	}
}

extension ThrowingTaskGroup {
	// OSLIFT_PROVIDES: _$sScg4next9isolationxSgScA_pSgYi_tYaKF
	// OSLIFT_PROVIDES: _$sScg4next9isolationxSgScA_pSgYi_tYaKFTu
	@_silgen_name("$sScg4next9isolationxSgScA_pSgYi_tYaKF")
	public mutating func oslift_next(isolation: isolated (any Actor)?) async throws
	    -> ChildTaskResult? {
		var iterator = makeAsyncIterator()
		return try await iterator.next()
	}
}

extension ThrowingTaskGroup.Iterator {
	// OSLIFT_PROVIDES: _$sScg8IteratorV4next9isolationxSgScA_pSgYi_tYaq_YKF
	// OSLIFT_PROVIDES: _$sScg8IteratorV4next9isolationxSgScA_pSgYi_tYaq_YKFTu
	@_silgen_name("$sScg8IteratorV4next9isolationxSgScA_pSgYi_tYaq_YKF")
	public mutating func oslift_next(isolation: isolated (any Actor)?)
	    async throws(Failure) -> Element? {
		do {
			return try await next()
		} catch {
			throw error as! Failure
		}
	}
}

// MARK: - Streams

extension AsyncStream.Iterator {
	// OSLIFT_PROVIDES: _$sScS8IteratorV4next9isolationxSgScA_pSgYi_tYaF
	// OSLIFT_PROVIDES: _$sScS8IteratorV4next9isolationxSgScA_pSgYi_tYaFTu
	@_silgen_name("$sScS8IteratorV4next9isolationxSgScA_pSgYi_tYaF")
	public mutating func oslift_next(isolation: isolated (any Actor)?) async -> Element? {
		await next()
	}
}

extension AsyncThrowingStream.Iterator {
	// OSLIFT_PROVIDES: _$sScs8IteratorV4next9isolationxSgScA_pSgYi_tYaq_YKF
	// OSLIFT_PROVIDES: _$sScs8IteratorV4next9isolationxSgScA_pSgYi_tYaq_YKFTu
	@_silgen_name("$sScs8IteratorV4next9isolationxSgScA_pSgYi_tYaq_YKF")
	public mutating func oslift_next(isolation: isolated (any Actor)?)
	    async throws(Failure) -> Element? {
		do {
			return try await next()
		} catch {
			throw error as! Failure
		}
	}
}

// MARK: - The standard library's async sequences
//
// map, filter, prefix, flatMap, dropFirst, drop(while:), compactMap and prefix(while:) throw
// Base.Failure from next(isolation:), the error type of the sequence they wrap. Each forward calls
// this OS's next() by its symbol and casts what it throws to that type, which is what the newer
// OS's own body does with an error it cannot type (flatMap's segments): the cast writes the error
// into the caller's buffer as the type the caller allotted it. On this OS AsyncSequence declares no
// Failure, so Base.Failure is the shim's answer (self_interpose.c, swift_assoc_witness.c): the
// type the app's own conformance names, or `any Error` for a sequence of this OS's, which is what
// those throw.
//
// Calling next() by its source name is what swiftc cannot compile. Its `rethrows` is typed by the
// conformance as Base.Failure, so the catch is handed an archetype it then has to unwrap from the
// `any Error` the call actually throws, and SILGen asserts building that conversion
// (createInitExistentialRef, swiftc 6.4). Declared by its symbol, the call throws `any Error` and
// the cast is an ordinary one.

extension AsyncMapSequence.Iterator {
	@_silgen_name("$ss16AsyncMapSequenceV8IteratorV4nextq_SgyYaKF")
	mutating func os_next() async throws -> Transformed?

	// OSLIFT_PROVIDES: _$ss16AsyncMapSequenceV8IteratorV4next9isolationq_SgScA_pSgYi_tYa7FailureQzYKF
	// OSLIFT_PROVIDES: _$ss16AsyncMapSequenceV8IteratorV4next9isolationq_SgScA_pSgYi_tYa7FailureQzYKFTu
	@_silgen_name("$ss16AsyncMapSequenceV8IteratorV4next9isolationq_SgScA_pSgYi_tYa7FailureQzYKF")
	public mutating func oslift_next(isolation: isolated (any Actor)?)
	    async throws(Base.Failure) -> Transformed? {
		do {
			return try await os_next()
		} catch {
			throw error as! Base.Failure
		}
	}
}

extension AsyncFilterSequence.Iterator {
	@_silgen_name("$ss19AsyncFilterSequenceV8IteratorV4next7ElementQzSgyYaKF")
	mutating func os_next() async throws -> Base.Element?

	// OSLIFT_PROVIDES: _$ss19AsyncFilterSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF
	// OSLIFT_PROVIDES: _$ss19AsyncFilterSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKFTu
	@_silgen_name("$ss19AsyncFilterSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF")
	public mutating func oslift_next(isolation: isolated (any Actor)?)
	    async throws(Base.Failure) -> Base.Element? {
		do {
			return try await os_next()
		} catch {
			throw error as! Base.Failure
		}
	}
}

extension AsyncPrefixSequence.Iterator {
	@_silgen_name("$ss19AsyncPrefixSequenceV8IteratorV4next7ElementQzSgyYaKF")
	mutating func os_next() async throws -> Base.Element?

	// OSLIFT_PROVIDES: _$ss19AsyncPrefixSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF
	// OSLIFT_PROVIDES: _$ss19AsyncPrefixSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKFTu
	@_silgen_name("$ss19AsyncPrefixSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF")
	public mutating func oslift_next(isolation: isolated (any Actor)?)
	    async throws(Base.Failure) -> Base.Element? {
		do {
			return try await os_next()
		} catch {
			throw error as! Base.Failure
		}
	}
}

extension AsyncFlatMapSequence.Iterator {
	@_silgen_name("$ss20AsyncFlatMapSequenceV8IteratorV4next7ElementQy_SgyYaKF")
	mutating func os_next() async throws -> SegmentOfResult.Element?

	// OSLIFT_PROVIDES: _$ss20AsyncFlatMapSequenceV8IteratorV4next9isolation7ElementQy_SgScA_pSgYi_tYa7FailureQzYKF
	// OSLIFT_PROVIDES: _$ss20AsyncFlatMapSequenceV8IteratorV4next9isolation7ElementQy_SgScA_pSgYi_tYa7FailureQzYKFTu
	@_silgen_name("$ss20AsyncFlatMapSequenceV8IteratorV4next9isolation7ElementQy_SgScA_pSgYi_tYa7FailureQzYKF")
	public mutating func oslift_next(isolation: isolated (any Actor)?)
	    async throws(Base.Failure) -> SegmentOfResult.Element? {
		do {
			return try await os_next()
		} catch {
			throw error as! Base.Failure
		}
	}
}

extension AsyncDropFirstSequence.Iterator {
	@_silgen_name("$ss22AsyncDropFirstSequenceV8IteratorV4next7ElementQzSgyYaKF")
	mutating func os_next() async throws -> Base.Element?

	// OSLIFT_PROVIDES: _$ss22AsyncDropFirstSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF
	// OSLIFT_PROVIDES: _$ss22AsyncDropFirstSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKFTu
	@_silgen_name("$ss22AsyncDropFirstSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF")
	public mutating func oslift_next(isolation: isolated (any Actor)?)
	    async throws(Base.Failure) -> Base.Element? {
		do {
			return try await os_next()
		} catch {
			throw error as! Base.Failure
		}
	}
}

extension AsyncDropWhileSequence.Iterator {
	@_silgen_name("$ss22AsyncDropWhileSequenceV8IteratorV4next7ElementQzSgyYaKF")
	mutating func os_next() async throws -> Base.Element?

	// OSLIFT_PROVIDES: _$ss22AsyncDropWhileSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF
	// OSLIFT_PROVIDES: _$ss22AsyncDropWhileSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKFTu
	@_silgen_name("$ss22AsyncDropWhileSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF")
	public mutating func oslift_next(isolation: isolated (any Actor)?)
	    async throws(Base.Failure) -> Base.Element? {
		do {
			return try await os_next()
		} catch {
			throw error as! Base.Failure
		}
	}
}

extension AsyncCompactMapSequence.Iterator {
	@_silgen_name("$ss23AsyncCompactMapSequenceV8IteratorV4nextq_SgyYaKF")
	mutating func os_next() async throws -> ElementOfResult?

	// OSLIFT_PROVIDES: _$ss23AsyncCompactMapSequenceV8IteratorV4next9isolationq_SgScA_pSgYi_tYa7FailureQzYKF
	// OSLIFT_PROVIDES: _$ss23AsyncCompactMapSequenceV8IteratorV4next9isolationq_SgScA_pSgYi_tYa7FailureQzYKFTu
	@_silgen_name("$ss23AsyncCompactMapSequenceV8IteratorV4next9isolationq_SgScA_pSgYi_tYa7FailureQzYKF")
	public mutating func oslift_next(isolation: isolated (any Actor)?)
	    async throws(Base.Failure) -> ElementOfResult? {
		do {
			return try await os_next()
		} catch {
			throw error as! Base.Failure
		}
	}
}

extension AsyncPrefixWhileSequence.Iterator {
	@_silgen_name("$ss24AsyncPrefixWhileSequenceV8IteratorV4next7ElementQzSgyYaKF")
	mutating func os_next() async throws -> Base.Element?

	// OSLIFT_PROVIDES: _$ss24AsyncPrefixWhileSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF
	// OSLIFT_PROVIDES: _$ss24AsyncPrefixWhileSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKFTu
	@_silgen_name("$ss24AsyncPrefixWhileSequenceV8IteratorV4next9isolation7ElementQzSgScA_pSgYi_tYa7FailureQzYKF")
	public mutating func oslift_next(isolation: isolated (any Actor)?)
	    async throws(Base.Failure) -> Base.Element? {
		do {
			return try await os_next()
		} catch {
			throw error as! Base.Failure
		}
	}
}

// MARK: - Group entry points

// Runs a group body on the actor the caller was isolated to. The compiler takes the body of
// withTaskGroup(isolation:) to be running on that actor -- the argument defaults to #isolation at
// every call site -- and lets it touch the actor's state without synchronising, while this OS's
// withTaskGroup is nonisolated and would run the body wherever the group runs.
//
// An async function taking an isolated parameter hops to it on entry, so passing the body through
// one puts it back. The group is passed as a copy because it is a one-word handle to the group the
// original owns, so a copy drives the same group without holding an inout access across the hop.
private func oslift_onActor<Group, Result>(
	isolation: isolated (any Actor)?,
	_ group: inout Group,
	_ body: (inout Group) async throws -> Result
) async rethrows -> Result {
	try await body(&group)
}

// Each original is named by mangling: the current SDK's spelling of these resolves to the
// isolation: overload defined here, which would call itself.
@_silgen_name("$ss13withTaskGroup2of9returning4bodyq_xm_q_mq_ScGyxGzYaXEtYar0_lF")
func os_withTaskGroup<ChildTaskResult, GroupResult>(
	of childTaskResultType: ChildTaskResult.Type,
	returning returnType: GroupResult.Type,
	body: (inout TaskGroup<ChildTaskResult>) async -> GroupResult
) async -> GroupResult

// OSLIFT_PROVIDES: _$ss13withTaskGroup2of9returning9isolation4bodyq_xm_q_mScA_pSgYiq_ScGyxGzYaXEtYas8SendableRzr0_lF
// OSLIFT_PROVIDES: _$ss13withTaskGroup2of9returning9isolation4bodyq_xm_q_mScA_pSgYiq_ScGyxGzYaXEtYas8SendableRzr0_lFTu
@_silgen_name("$ss13withTaskGroup2of9returning9isolation4bodyq_xm_q_mScA_pSgYiq_ScGyxGzYaXEtYas8SendableRzr0_lF")
public func oslift_withTaskGroup<ChildTaskResult: Sendable, GroupResult>(
	of childTaskResultType: ChildTaskResult.Type,
	returning returnType: GroupResult.Type,
	isolation: isolated (any Actor)?,
	body: (inout TaskGroup<ChildTaskResult>) async -> GroupResult
) async -> GroupResult {
	await os_withTaskGroup(of: childTaskResultType, returning: returnType) { group in
		var g = group
		return await oslift_onActor(isolation: isolation, &g, body)
	}
}

@_silgen_name("$ss21withThrowingTaskGroup2of9returning4bodyq_xm_q_mq_Scgyxs5Error_pGzYaKXEtYaKr0_lF")
func os_withThrowingTaskGroup<ChildTaskResult, GroupResult>(
	of childTaskResultType: ChildTaskResult.Type,
	returning returnType: GroupResult.Type,
	body: (inout ThrowingTaskGroup<ChildTaskResult, Error>) async throws -> GroupResult
) async throws -> GroupResult

// OSLIFT_PROVIDES: _$ss21withThrowingTaskGroup2of9returning9isolation4bodyq_xm_q_mScA_pSgYiq_Scgyxs5Error_pGzYaKXEtYaKs8SendableRzr0_lF
// OSLIFT_PROVIDES: _$ss21withThrowingTaskGroup2of9returning9isolation4bodyq_xm_q_mScA_pSgYiq_Scgyxs5Error_pGzYaKXEtYaKs8SendableRzr0_lFTu
@_silgen_name("$ss21withThrowingTaskGroup2of9returning9isolation4bodyq_xm_q_mScA_pSgYiq_Scgyxs5Error_pGzYaKXEtYaKs8SendableRzr0_lF")
public func oslift_withThrowingTaskGroup<ChildTaskResult: Sendable, GroupResult>(
	of childTaskResultType: ChildTaskResult.Type,
	returning returnType: GroupResult.Type,
	isolation: isolated (any Actor)?,
	body: (inout ThrowingTaskGroup<ChildTaskResult, Error>) async throws -> GroupResult
) async throws -> GroupResult {
	try await os_withThrowingTaskGroup(of: childTaskResultType, returning: returnType) { group in
		var g = group
		return try await oslift_onActor(isolation: isolation, &g, body)
	}
}

// Its original is iOS 17 API, so the older SDK this links against does not declare it.
// OSLIFT_UNDEFINED: _$ss31withThrowingDiscardingTaskGroup9returning4bodyxxm_xs0bcdE0Vys5Error_pGzYaKXEtYaKlF
// OSLIFT_UNDEFINED: _$ss31withThrowingDiscardingTaskGroup9returning4bodyxxm_xs0bcdE0Vys5Error_pGzYaKXEtYaKlFTu
//
// It is also an import in the pack that iOS 16.5 does not have -- DiscardingTaskGroup is 17.0
// API, type and all -- and a non-weak flat import missing from the OS makes dyld refuse the whole
// pack, so on 16.5 every app would lose its forwards over an API none of them could use there.
// Weak instead: the pack loads, and only this forward is unusable. packcheck.py measures it.
// OSLIFT_MAY_BE_ABSENT: _$ss31withThrowingDiscardingTaskGroup9returning4bodyxxm_xs0bcdE0Vys5Error_pGzYaKXEtYaKlF
// OSLIFT_MAY_BE_ABSENT: _$ss31withThrowingDiscardingTaskGroup9returning4bodyxxm_xs0bcdE0Vys5Error_pGzYaKXEtYaKlFTu
@_silgen_name("$ss31withThrowingDiscardingTaskGroup9returning4bodyxxm_xs0bcdE0Vys5Error_pGzYaKXEtYaKlF")
func os_withThrowingDiscardingTaskGroup<GroupResult>(
	returning returnType: GroupResult.Type,
	body: (inout ThrowingDiscardingTaskGroup<Error>) async throws -> GroupResult
) async throws -> GroupResult

// OSLIFT_PROVIDES: _$ss31withThrowingDiscardingTaskGroup9returning9isolation4bodyxxm_ScA_pSgYixs0bcdE0Vys5Error_pGzYaKXEtYaKlF
// OSLIFT_PROVIDES: _$ss31withThrowingDiscardingTaskGroup9returning9isolation4bodyxxm_ScA_pSgYixs0bcdE0Vys5Error_pGzYaKXEtYaKlFTu
@_silgen_name("$ss31withThrowingDiscardingTaskGroup9returning9isolation4bodyxxm_ScA_pSgYixs0bcdE0Vys5Error_pGzYaKXEtYaKlF")
public func oslift_withThrowingDiscardingTaskGroup<GroupResult>(
	returning returnType: GroupResult.Type,
	isolation: isolated (any Actor)?,
	body: (inout ThrowingDiscardingTaskGroup<Error>) async throws -> GroupResult
) async throws -> GroupResult {
	if osliftOSHasDiscardingTaskGroups {
		return try await os_withThrowingDiscardingTaskGroup(returning: returnType) { group in
			var g = group
			return try await oslift_onActor(isolation: isolation, &g, body)
		}
	}
	return try await oslift_emulatedWithThrowingDiscardingTaskGroup(returning: returnType) { group in
		var g = group
		return try await oslift_onActor(isolation: isolation, &g, body)
	}
}

// The non-throwing one is the same: its original is iOS 17 API, which the older SDK does not
// declare and 16.5 and 15.0 do not have, so it is weak for the same reason.
// OSLIFT_UNDEFINED: _$ss23withDiscardingTaskGroup9returning4bodyxxm_xs0bcD0VzYaXEtYalF
// OSLIFT_UNDEFINED: _$ss23withDiscardingTaskGroup9returning4bodyxxm_xs0bcD0VzYaXEtYalFTu
// OSLIFT_MAY_BE_ABSENT: _$ss23withDiscardingTaskGroup9returning4bodyxxm_xs0bcD0VzYaXEtYalF
// OSLIFT_MAY_BE_ABSENT: _$ss23withDiscardingTaskGroup9returning4bodyxxm_xs0bcD0VzYaXEtYalFTu
@_silgen_name("$ss23withDiscardingTaskGroup9returning4bodyxxm_xs0bcD0VzYaXEtYalF")
func os_withDiscardingTaskGroup<GroupResult>(
	returning returnType: GroupResult.Type,
	body: (inout DiscardingTaskGroup) async -> GroupResult
) async -> GroupResult

// OSLIFT_PROVIDES: _$ss23withDiscardingTaskGroup9returning9isolation4bodyxxm_ScA_pSgYixs0bcD0VzYaXEtYalF
// OSLIFT_PROVIDES: _$ss23withDiscardingTaskGroup9returning9isolation4bodyxxm_ScA_pSgYixs0bcD0VzYaXEtYalFTu
@_silgen_name("$ss23withDiscardingTaskGroup9returning9isolation4bodyxxm_ScA_pSgYixs0bcD0VzYaXEtYalF")
public func oslift_withDiscardingTaskGroup<GroupResult>(
	returning returnType: GroupResult.Type,
	isolation: isolated (any Actor)?,
	body: (inout DiscardingTaskGroup) async -> GroupResult
) async -> GroupResult {
	if osliftOSHasDiscardingTaskGroups {
		return await os_withDiscardingTaskGroup(returning: returnType) { group in
			var g = group
			return await oslift_onActor(isolation: isolation, &g, body)
		}
	}
	return await oslift_emulatedWithDiscardingTaskGroup(returning: returnType) { group in
		var g = group
		return await oslift_onActor(isolation: isolation, &g, body)
	}
}

// Whether this OS's Concurrency runtime has discarding task groups (iOS 17 and later). Where it
// does not, the originals above are weak and null, and the groups are emulated over ordinary task
// groups by shim/forwards/discarding_task_group.swift, declared here by name as the originals are;
// their body takes the group by address, which is what an inout group is.
private let osliftOSHasDiscardingTaskGroups: Bool = {
	guard let runtime = dlopen("/usr/lib/swift/libswift_Concurrency.dylib",
	                           RTLD_NOLOAD | RTLD_LAZY) else { return false }
	return dlsym(runtime, "$ss31withThrowingDiscardingTaskGroup9returning4bodyxxm_xs0bcdE0Vys5Error_pGzYaKXEtYaKlF") != nil
}()

@_silgen_name("oslift_emulatedWithDiscardingTaskGroup")
func oslift_emulatedWithDiscardingTaskGroup<GroupResult>(
	returning returnType: GroupResult.Type,
	body: (inout DiscardingTaskGroup) async -> GroupResult
) async -> GroupResult

@_silgen_name("oslift_emulatedWithThrowingDiscardingTaskGroup")
func oslift_emulatedWithThrowingDiscardingTaskGroup<GroupResult>(
	returning returnType: GroupResult.Type,
	body: (inout ThrowingDiscardingTaskGroup<Error>) async throws -> GroupResult
) async throws -> GroupResult

// MARK: - Executor preference

// This OS has no task executor preference to set, so the operation runs where it would anyway.
// OSLIFT_PROVIDES: _$ss26withTaskExecutorPreference_9isolation9operationxSch_pSg_ScA_pSgYixyYaq_YKXEtYaq_YKs5ErrorR_r0_lF
// OSLIFT_PROVIDES: _$ss26withTaskExecutorPreference_9isolation9operationxSch_pSg_ScA_pSgYixyYaq_YKXEtYaq_YKs5ErrorR_r0_lFTu
@_silgen_name("$ss26withTaskExecutorPreference_9isolation9operationxSch_pSg_ScA_pSgYixyYaq_YKXEtYaq_YKs5ErrorR_r0_lF")
public func oslift_withTaskExecutorPreference<T, Failure: Error>(
	_ executor: (any TaskExecutor)?,
	isolation: isolated (any Actor)?,
	operation: () async throws(Failure) -> T
) async throws(Failure) -> T {
	try await operation()
}

// MARK: - Checked continuations

// These are how a callback-based API becomes an async one, so they sit under a great deal of
// ordinary code rather than behind an availability check. A stub cannot stand in for one: the
// result is the awaiting task's value, and a stub leaves the caller resuming with whatever was in
// the return buffer. Dropping the isolation argument gives up the isolation inheritance SE-0420
// added, which is what calling the older entry point meant before it existed.

@_silgen_name("$ss23withCheckedContinuation8function_xSS_yScCyxs5NeverOGXEtYalF")
func os_withCheckedContinuation<T>(
	function: String,
	_ body: (CheckedContinuation<T, Never>) -> Void
) async -> T

// OSLIFT_PROVIDES: _$ss23withCheckedContinuation9isolation8function_xScA_pSgYi_SSyScCyxs5NeverOGXEtYalF
// OSLIFT_PROVIDES: _$ss23withCheckedContinuation9isolation8function_xScA_pSgYi_SSyScCyxs5NeverOGXEtYalFTu
@_silgen_name("$ss23withCheckedContinuation9isolation8function_xScA_pSgYi_SSyScCyxs5NeverOGXEtYalF")
public func oslift_withCheckedContinuation<T>(
	isolation: isolated (any Actor)?,
	function: String,
	_ body: (CheckedContinuation<T, Never>) -> Void
) async -> T {
	await os_withCheckedContinuation(function: function, body)
}

@_silgen_name("$ss31withCheckedThrowingContinuation8function_xSS_yScCyxs5Error_pGXEtYaKlF")
func os_withCheckedThrowingContinuation<T>(
	function: String,
	_ body: (CheckedContinuation<T, Error>) -> Void
) async throws -> T

// OSLIFT_PROVIDES: _$ss31withCheckedThrowingContinuation9isolation8function_xScA_pSgYi_SSyScCyxs5Error_pGXEtYaKlF
// OSLIFT_PROVIDES: _$ss31withCheckedThrowingContinuation9isolation8function_xScA_pSgYi_SSyScCyxs5Error_pGXEtYaKlFTu
@_silgen_name("$ss31withCheckedThrowingContinuation9isolation8function_xScA_pSgYi_SSyScCyxs5Error_pGXEtYaKlF")
public func oslift_withCheckedThrowingContinuation<T>(
	isolation: isolated (any Actor)?,
	function: String,
	_ body: (CheckedContinuation<T, Error>) -> Void
) async throws -> T {
	try await os_withCheckedThrowingContinuation(function: function, body)
}

// MARK: - Cancellation

@_silgen_name("$ss27withTaskCancellationHandler9operation8onCancelxxyYaKXE_yyYbXEtYaKlF")
func os_withTaskCancellationHandler<T>(
	operation: () async throws -> T,
	onCancel handler: @Sendable () -> Void
) async throws -> T

// OSLIFT_PROVIDES: _$ss27withTaskCancellationHandler9operation8onCancel9isolationxxyYaKXE_yyYbXEScA_pSgYitYaKlF
// OSLIFT_PROVIDES: _$ss27withTaskCancellationHandler9operation8onCancel9isolationxxyYaKXE_yyYbXEScA_pSgYitYaKlFTu
@_silgen_name("$ss27withTaskCancellationHandler9operation8onCancel9isolationxxyYaKXE_yyYbXEScA_pSgYitYaKlF")
public func oslift_withTaskCancellationHandler<T>(
	operation: () async throws -> T,
	onCancel handler: @Sendable () -> Void,
	isolation: isolated (any Actor)?
) async throws -> T {
	try await os_withTaskCancellationHandler(operation: operation, onCancel: handler)
}

// MARK: - SerialExecutor

extension SerialExecutor {
	// Nothing on this OS asserts it is already on an executor, and an assertion that cannot be
	// checked is better not made.
	// OSLIFT_PROVIDES: _$sScfsE13checkIsolatedyyF
	@_silgen_name("$sScfsE13checkIsolatedyyF")
	public func oslift_checkIsolated() {}
}

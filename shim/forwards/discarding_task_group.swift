// Discarding task groups (SE-0381) on an OS whose runtime has none: 16.5 and 15.x export nothing
// of DiscardingTaskGroup, ThrowingDiscardingTaskGroup or the with...DiscardingTaskGroup functions,
// which arrived with iOS 17. The isolation: forwards in forwards6/concurrency_isolation.swift call
// these where the OS lacks its own; Goodnotes 7.1.36 faulted at 0x4 calling the absent original.
//
// A discarding group is an ordinary task group whose children's results are thrown away, and its
// layout is an ordinary group's -- one word, the runtime's group pointer -- so the body is handed a
// TaskGroup<Void>'s word to use as its discarding group: the app's inlined addTask creates its
// children in that group (the runtime takes a child of either kind). Once the body returns, the
// children are drained: a non-throwing group waits for them, a throwing one rethrows the first
// error a child threw, as a discarding group does. What is not the same: a child's error cancels
// its siblings only once the body has returned, not at once, and finished children's (Void)
// results are kept until the drain.
//
// Compiled at the pack's older target with availability checked, so `next()` and the task group
// functions are the entry points every supported OS has. The body is passed as it comes: its inout
// group is the address of one word, which is what it gets.

@_silgen_name("oslift_emulatedWithDiscardingTaskGroup")
public func osliftEmulatedWithDiscardingTaskGroup<GroupResult>(
    returning returnType: GroupResult.Type,
    body: (UnsafeMutableRawPointer) async -> GroupResult
) async -> GroupResult {
	await withTaskGroup(of: Void.self, returning: GroupResult.self) { group in
		let word = UnsafeMutablePointer<UnsafeRawPointer>.allocate(capacity: 1)
		defer { word.deallocate() }
		word.initialize(to: unsafeBitCast(group, to: UnsafeRawPointer.self))
		let result = await body(UnsafeMutableRawPointer(word))
		while await group.next() != nil {}
		return result
	}
}

@_silgen_name("oslift_emulatedWithThrowingDiscardingTaskGroup")
public func osliftEmulatedWithThrowingDiscardingTaskGroup<GroupResult>(
    returning returnType: GroupResult.Type,
    body: (UnsafeMutableRawPointer) async throws -> GroupResult
) async throws -> GroupResult {
	try await withThrowingTaskGroup(of: Void.self, returning: GroupResult.self) { group in
		let word = UnsafeMutablePointer<UnsafeRawPointer>.allocate(capacity: 1)
		defer { word.deallocate() }
		word.initialize(to: unsafeBitCast(group, to: UnsafeRawPointer.self))
		let result: GroupResult
		do {
			result = try await body(UnsafeMutableRawPointer(word))
		} catch {
			group.cancelAll()
			throw error
		}
		while try await group.next() != nil {}
		return result
	}
}

# The isolation: overloads whose error is Base.Failure

Most of SE-0420's `isolation:` overloads forward cleanly to the entry point this OS already has --
`shim/forwards6/concurrency_isolation.swift` does a dozen of them, and the checked continuations,
`TaskLocal.withValue` and `AVAsynchronousKeyValueLoading.load` beside it (`shim/forwards/task_local.swift`,
`shim/forwards6/av_load.swift`). The standard library's async sequence operators were the exception
for a while: map, filter, prefix, flatMap, dropFirst, drop(while:), compactMap and prefix(while:)
declare

    mutating func next(isolation actor: isolated (any Actor)?) async throws(Base.Failure) -> T?

-- typed throws whose error is an associated type of a generic parameter -- and each stayed an
aborting async stub (`stub-abort`, `asyncptr`) until 2026-11-05. Goodnotes reaches
`AsyncMapSequence.Iterator.next(isolation:)` in practice; the phone's log named it.

## What swiftc 6.4 could not compile, and why

The one-line forward, `do { return try await next() } catch { throw error as! Base.Failure }`,
crashes swift-frontend in SILGen:

    Assertion failed: (FormalConcreteType->isBridgeableObjectType()),
    function createInitExistentialRef at SILBuilder.h:2244.

The compiler's own warning on that line says where: "forced cast of 'Base.Failure' to same type has
no effect". `next()` is `rethrows`, and since SE-0421 a `rethrows` that goes through an
AsyncIteratorProtocol conformance is typed by that conformance's Failure, so the catch is handed
`Base.Failure` -- an archetype SILGen then has to unwrap from the `any Error` the call actually
throws, which is the conversion it asserts building. The isolation parameter and `@_silgen_name`
have nothing to do with it, and an app hits the same assertion: in `tools/fwdprobe`,
`WideFailing().prefix(while:)` with a `try!` crashes swiftc the same way, and `do throws(WideError)`
does not help.

## The forward

Each forward calls this OS's `next()` by its symbol, declared as plain `throws`:

    extension AsyncMapSequence.Iterator {
        @_silgen_name("$ss16AsyncMapSequenceV8IteratorV4nextq_SgyYaKF")
        mutating func os_next() async throws -> Transformed?
        ...
            do { return try await os_next() } catch { throw error as! Base.Failure }

The catch is handed `any Error` and the cast is an ordinary `swift_dynamicCast` straight into the
caller's error buffer, as the type the caller allotted. All eight `next()` entry points are on 15.0,
16.5 and 17.0.

That cast is only as right as the type it is told: on this OS AsyncSequence has no Failure, so
`Base.Failure` is the shim's answer (`swift_assoc_witness.c`, through `self_interpose.c` for the
pack's own calls). For the app's own sequence it reads the app's conformance; for one of this OS's
own sequences (`assoc_recover.c`) it now answers what iOS 18 declares -- Base.Failure for the eight
operators, Never for AsyncStream and TaskGroup, the Failure parameter for AsyncThrowingStream and
ThrowingTaskGroup -- where it used to say `any Error`. Without that, an operator over an operator
over the app's typed sequence wrote an `any Error` into a WideError's buffer and the probe died.

## Checked

`tools/fwdprobe/run.py --pack` on the phone, against the same probe built for macOS 27 and run on
the Mac: for each operator, a stream of 1...4 to its end and once past it, the app's own sequence
failing with a 24-byte typed error, a throwing stream failing with `any Error`, and a stream nothing
finishes whose task is cancelled; and three nestings over the typed sequence. Every line is the
Mac's. With the installed pack the layer's stub aborts with the symbol's name.

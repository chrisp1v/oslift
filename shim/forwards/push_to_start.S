// Activity<A>.pushToStartTokenUpdates, which iOS 17.2 added, on an OS without push-to-start: a value
// of the OS's own Activity<A>.PushTokenUpdates over a publisher that never sends a token and never
// finishes (push_to_start.swift), which is what the stream is where no token will ever come. The
// Claude app iterates it at launch; the stub that answered it left its buffer as it was, and
// ActivityKit's makeAsyncIterator retained whatever word it found there.
//
// PushTokenUpdates<A> has one stored property, `innerSequence`, a SessionFoundation
// BufferedAsyncSequence<Data>, whose one property is an AnyPublisher<Data, Never> -- the field
// records of 16.5's and 17.0's ActivityKit and SessionFoundation say so alike. Neither depends on A,
// so a PushTokenUpdates<A> is a BufferedAsyncSequence<Data> at offset 0 whatever A is. ActivityKit
// exports no initialiser for it, and its own instance getter, pushTokenUpdates, builds one this way:
// 17.0's makes the publisher and tail-calls BufferedAsyncSequence<Data>(publisher:) with the
// publisher in x0, Data's metadata in x1 and its own caller's result buffer in x8. SessionFoundation,
// a private framework, exports that initialiser on 16.5 and 17.0.
//
// The getter's convention: the result through x8, the type being resilient and generic, and the
// metatype Activity<A>.Type in x20, which nothing here needs and the C convention keeps. Written here
// rather than in Swift because the result is a type Swift cannot name without A, and a generic
// function of its would take A's metadata in a register this getter's caller does not set.
//
// Where SessionFoundation is not loaded the initialiser's import is null: 15.x has no ActivityKit,
// so PushTokenUpdates is a stand-in of the layer's there, with no storage, and nothing is written.
//
// OSLIFT_PROVIDES: _$s11ActivityKit0A0C23pushToStartTokenUpdatesAC04PushfG0Vyx_GvgZ
// OSLIFT_UNDEFINED: _$s17SessionFoundation21BufferedAsyncSequenceV9publisherACyxG7Combine12AnyPublisherVyxs5NeverOG_tcfC
// OSLIFT_MAY_BE_ABSENT: _$s17SessionFoundation21BufferedAsyncSequenceV9publisherACyxG7Combine12AnyPublisherVyxs5NeverOG_tcfC

#if __arm64e__
#error "the pack is arm64 alone (ARCHS in tools/mkshim.py); arm64e would branch through a signed GOT"
#endif

	.text
	.p2align 2

	.globl "_$s11ActivityKit0A0C23pushToStartTokenUpdatesAC04PushfG0Vyx_GvgZ"
"_$s11ActivityKit0A0C23pushToStartTokenUpdatesAC04PushfG0Vyx_GvgZ":
	stp	x29, x30, [sp, #-32]!
	mov	x29, sp
	str	x8, [sp, #16]
	bl	_oslift_push_to_start_publisher             // x0: AnyPublisher<Data, Never>, owned
	ldr	x8, [sp, #16]
	adrp	x16, "_$s17SessionFoundation21BufferedAsyncSequenceV9publisherACyxG7Combine12AnyPublisherVyxs5NeverOG_tcfC"@GOTPAGE
	ldr	x16, [x16, "_$s17SessionFoundation21BufferedAsyncSequenceV9publisherACyxG7Combine12AnyPublisherVyxs5NeverOG_tcfC"@GOTPAGEOFF]
	cbz	x16, 1f
	adrp	x1, "_$s10Foundation4DataVN"@GOTPAGE
	ldr	x1, [x1, "_$s10Foundation4DataVN"@GOTPAGEOFF]
	ldp	x29, x30, [sp], #32
	br	x16                                         // the value, into the caller's buffer
1:	bl	_swift_release                              // the publisher nothing will take
	ldp	x29, x30, [sp], #32
	ret

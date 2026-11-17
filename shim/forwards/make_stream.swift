// AsyncStream.makeStream(of:bufferingPolicy:) and AsyncThrowingStream.makeStream(of:throwing:
// bufferingPolicy:) (SE-0388) arrived in iOS 17. They are @backDeployed, but only for an app whose
// deployment target is older than that: one built for iOS 18 calls the OS's entry point directly,
// which 17.0 has and 16.5 does not. So on 16.5 the layer stubbed them, and Goodnotes 7.1.36 took a
// (stream, continuation) tuple out of a buffer nothing wrote and faulted at 0xb in the runtime's
// release of it.
//
// The bodies are what the standard library's own are: build the stream with the initialiser every
// supported OS has and hand its continuation out of the closure, which runs before init returns.
// Where an OS has them (17.0 and later) the layer re-exports the OS's own ahead of these
// (mklayer_alias.c, "this OS before the pack").
// OSLIFT_PROVIDES: _$sScS10makeStream2of15bufferingPolicyScSyxG6stream_ScS12ContinuationVyx_G12continuationtxm_AG09BufferingE0Oyx__GtFZ
// OSLIFT_PROVIDES: _$sScs10makeStream2of8throwing15bufferingPolicyScsyxs5Error_pG6stream_Scs12ContinuationVyxsAE_p_G12continuationtxm_sAE_pmAI09BufferingF0OyxsAE_p__GtsAE_pRs_rlFZ

extension AsyncStream {
	@_silgen_name(
	    "$sScS10makeStream2of15bufferingPolicyScSyxG6stream_ScS12ContinuationVyx_G12continuationtxm_AG09BufferingE0Oyx__GtFZ")
	public static func osliftMakeStream(
	    of elementType: Element.Type,
	    bufferingPolicy limit: Continuation.BufferingPolicy
	) -> (stream: AsyncStream<Element>, continuation: AsyncStream<Element>.Continuation) {
		var continuation: AsyncStream<Element>.Continuation!
		let stream = AsyncStream<Element>(bufferingPolicy: limit) { continuation = $0 }
		return (stream: stream, continuation: continuation!)
	}
}

extension AsyncThrowingStream where Failure == Error {
	@_silgen_name(
	    "$sScs10makeStream2of8throwing15bufferingPolicyScsyxs5Error_pG6stream_Scs12ContinuationVyxsAE_p_G12continuationtxm_sAE_pmAI09BufferingF0OyxsAE_p__GtsAE_pRs_rlFZ")
	public static func osliftMakeStream(
	    of elementType: Element.Type,
	    throwing failureType: Failure.Type,
	    bufferingPolicy limit: Continuation.BufferingPolicy
	) -> (stream: AsyncThrowingStream<Element, Failure>,
	      continuation: AsyncThrowingStream<Element, Failure>.Continuation) {
		var continuation: AsyncThrowingStream<Element, Failure>.Continuation!
		let stream = AsyncThrowingStream<Element, Failure>(bufferingPolicy: limit) {
			continuation = $0
		}
		return (stream: stream, continuation: continuation!)
	}
}

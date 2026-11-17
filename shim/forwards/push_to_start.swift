// The publisher behind Activity<A>.pushToStartTokenUpdates where the OS has no push-to-start
// (iOS 17.2 added it): one that never sends a token and never finishes, which is what the stream
// is on an OS that will never issue one. push_to_start.S builds the OS's own PushTokenUpdates
// around it, so iterating it is ActivityKit's own code, waiting on a token that does not come.
import Combine
import Foundation

@_silgen_name("oslift_standin_reached")
func osliftPushToStartReached(_ name: UnsafePointer<UInt8>, _ length: Int, _ forwarded: Bool)

// Called from push_to_start.S, which hands the result to SessionFoundation's
// BufferedAsyncSequence(publisher:) as the value it takes: AnyPublisher is frozen, one reference,
// so it comes back in x0, owned.
@_silgen_name("oslift_push_to_start_publisher")
public func osliftPushToStartPublisher() -> AnyPublisher<Data, Never> {
	let name: StaticString = "Activity.pushToStartTokenUpdates"
	osliftPushToStartReached(name.utf8Start, name.utf8CodeUnitCount, true)
	return Empty(completeImmediately: false).eraseToAnyPublisher()
}

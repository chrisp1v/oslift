// iOS 17's DispatchSerialQueue -- OS_dispatch_queue_serial.Attributes,
// init(label:qos:attributes:autoreleaseFrequency:target:) and asUnownedSerialExecutor() -- where
// the Dispatch overlay has none of them (16.5). Apps built for 17 and later create serial queues
// this way and give actors one as their executor: the Claude app and Pages' AppAnalytics both died
// building `[] as DispatchSerialQueue.Attributes`, whose layer stand-in had no real SetAlgebra
// conformance, and Pages then on the stubbed initialiser.
//
// Attributes is a real option set here (an UInt64 raw value, as Dispatch declares it), published
// under Dispatch's names with its conformances, so `[]`, `.initiallyInactive` and contains() are
// the standard library's own. Library evolution, so it moves by address as the resilient original
// does. The initialiser makes a DispatchQueue without .concurrent, which is a serial queue -- an
// OS_dispatch_queue_serial, the class the app asked for. The executor is the queue, with a
// SerialExecutor conformance (the one 17 gives _DispatchSerialExecutorQueue) whose enqueue runs the
// job on the queue: the 16.5 concurrency runtime already enqueues on a custom executor through that
// witness. Where the OS has these the layer re-exports its own.
//
// OSLIFT_SWIFTFLAGS: -enable-library-evolution -sdk {OLDEST_SDK}
// OSLIFT_PROVIDES: _$sSo24OS_dispatch_queue_serialC8DispatchE5label3qos10attributes20autoreleaseFrequency6targetABSS_AC0E3QoSVAbCE10AttributesVSo0a1_b1_C0CACE011AutoreleaseJ0OANSgtcfC
// OSLIFT_PROVIDES: _$sSo33OS_dispatch_queue_serial_executorC8DispatchE23asUnownedSerialExecutorSceyF
// OSLIFT_ALIAS: _$s14osliftforwards27OsliftSerialQueueAttributesVMn _$sSo24OS_dispatch_queue_serialC8DispatchE10AttributesVMn
// OSLIFT_ALIAS: _$s14osliftforwards27OsliftSerialQueueAttributesVMa _$sSo24OS_dispatch_queue_serialC8DispatchE10AttributesVMa
// OSLIFT_ALIAS: _$s14osliftforwards27OsliftSerialQueueAttributesVN _$sSo24OS_dispatch_queue_serialC8DispatchE10AttributesVN
// OSLIFT_ALIAS: _$s14osliftforwards27OsliftSerialQueueAttributesVSQAAMc _$sSo24OS_dispatch_queue_serialC8DispatchE10AttributesVSQACMc
// OSLIFT_ALIAS: _$s14osliftforwards27OsliftSerialQueueAttributesVSYAAMc _$sSo24OS_dispatch_queue_serialC8DispatchE10AttributesVSYACMc
// OSLIFT_ALIAS: _$s14osliftforwards27OsliftSerialQueueAttributesVs10SetAlgebraAAMc _$sSo24OS_dispatch_queue_serialC8DispatchE10AttributesVs10SetAlgebraACMc
// OSLIFT_ALIAS: _$s14osliftforwards27OsliftSerialQueueAttributesVs25ExpressibleByArrayLiteralAAMc _$sSo24OS_dispatch_queue_serialC8DispatchE10AttributesVs25ExpressibleByArrayLiteralACMc
// OSLIFT_ALIAS: _$s14osliftforwards27OsliftSerialQueueAttributesVs9OptionSetAAMc _$sSo24OS_dispatch_queue_serialC8DispatchE10AttributesVs9OptionSetACMc
// OSLIFT_ALIAS: _$s14osliftforwards27OsliftSerialQueueAttributesV17initiallyInactiveACvgZ _$sSo24OS_dispatch_queue_serialC8DispatchE10AttributesV17initiallyInactiveAEvgZ
// OSLIFT_ALIAS: _$s14osliftforwards27OsliftSerialQueueAttributesV8rawValueACs6UInt64V_tcfC _$sSo24OS_dispatch_queue_serialC8DispatchE10AttributesV8rawValueAEs6UInt64V_tcfC
// OSLIFT_ALIAS: _$s14osliftforwards27OsliftSerialQueueAttributesV8rawValues6UInt64Vvg _$sSo24OS_dispatch_queue_serialC8DispatchE10AttributesV8rawValues6UInt64Vvg
import Darwin
import Dispatch

public struct OsliftSerialQueueAttributes: OptionSet, Sendable {
	public let rawValue: UInt64
	public init(rawValue: UInt64) {
		self.rawValue = rawValue
	}
	// Dispatch's value for it, DISPATCH_QUEUE_INACTIVE's bit in the overlay's encoding.
	public static let initiallyInactive = OsliftSerialQueueAttributes(rawValue: 1 << 2)
}

// The allocating convenience initialiser: the arguments, then the class's metatype in x20, which a
// free function leaves alone; the new queue back at +1.
@_silgen_name("$sSo24OS_dispatch_queue_serialC8DispatchE5label3qos10attributes20autoreleaseFrequency6targetABSS_AC0E3QoSVAbCE10AttributesVSo0a1_b1_C0CACE011AutoreleaseJ0OANSgtcfC")
public func osliftMakeSerialQueue(label: __owned String, qos: __owned DispatchQoS,
                                  attributes: __owned OsliftSerialQueueAttributes,
                                  autoreleaseFrequency: __owned DispatchQueue.AutoreleaseFrequency,
                                  target: __owned DispatchQueue?) -> DispatchQueue {
	var older: DispatchQueue.Attributes = []
	if attributes.contains(.initiallyInactive) {
		older.insert(.initiallyInactive)
	}
	return DispatchQueue(label: label, qos: qos, attributes: older,
	                     autoreleaseFrequency: autoreleaseFrequency, target: target)
}

// OSLIFT_TRACE_EXECUTOR=1 logs the first jobs enqueued on and run by a queue.
private let osliftTraceExecutor: Bool = getenv("OSLIFT_TRACE_EXECUTOR").map { $0.pointee == 0x31 } ?? false
nonisolated(unsafe) private var osliftExecutorTraced = 0

extension DispatchQueue: SerialExecutor {
	public func enqueue(_ job: UnownedJob) {
		let executor = asUnownedSerialExecutor()
		let traced = osliftTraceExecutor && osliftExecutorTraced < 20
		if traced {
			osliftExecutorTraced += 1
			fputs("[oslift] executor: job enqueued on \(label)\n", stderr)
		}
		async {
			job._runSynchronously(on: executor)
			if traced {
				fputs("[oslift] executor: job ran on \(self.label)\n", stderr)
			}
		}
	}

	public func asUnownedSerialExecutor() -> UnownedSerialExecutor {
		UnownedSerialExecutor(ordinary: self)
	}

	@_silgen_name("$sSo33OS_dispatch_queue_serial_executorC8DispatchE23asUnownedSerialExecutorSceyF")
	public func osliftAsUnownedSerialExecutor() -> UnownedSerialExecutor {
		UnownedSerialExecutor(ordinary: self)
	}
}

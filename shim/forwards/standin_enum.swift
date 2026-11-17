// The value witnesses an enum stand-in of the layer's needs (shim/ondevice/mklayer_standin.c), which
// standin_enum.c publishes. A stand-in has no storage, and a struct's is the empty tuple's table;
// but an enum's metadata is used through three witnesses more, past the end of that table: an app
// makes a case of a resilient enum by loading its tag from the case's WC symbol and calling
// destructiveInjectEnumTag, at 0x68, and switches over one with getEnumTag, at 0x58. Making
// ActivityStyle.standard on the empty tuple's took a SIGBUS there.
//
// swiftc writes exactly the table a stand-in enum wants for an enum of one case without a
// payload: no bytes, stride 1, no extra inhabitants, and the enum witnesses -- getEnumTag answers
// the one case, injecting and projecting write nothing. Every WC word of the layer is zero, so
// every case an app names reads as that one, and a switch takes the first branch that names one.
public enum OsliftStandInEnum {
	case only
}

// __swiftImmortalRefCount, the reference count the compiler gives every object it lays out
// statically, which 15.0's libswiftCore does not export. It is an absolute symbol: the app's fixups
// write its *value* into the refcount word of each such object, and Goodnotes' executable alone
// binds it 16378 times, all in __DATA_CONST. Unanswered, the dyld hook binds every one of them to
// 0: the count of an ordinary object holding one reference, which a release can take to zero and
// hand to the deallocator although the object was never allocated.
//
// 0x80000004ffffffff is what 16.5 and 17.0 export, and 15.0's runtime already reads it as immortal:
// its swift_retain adds 1 << 33, finds the result negative (UseSlowRC, bit 63) and returns without
// storing because the low 32 bits are all ones (`cmn w1, #1`), and its swift_release does the same
// after subtracting. So this is the value the newer runtimes give the same objects, and one the
// older runtime already treats as they do.
//
// On 16.5 and 17.0 this replaces libswiftCore's for the app, the dyld hook searching the shim
// first, with the same number.
// OSLIFT_PROVIDES: __swiftImmortalRefCount
	.globl __swiftImmortalRefCount
	.set __swiftImmortalRefCount, 0x80000004ffffffff

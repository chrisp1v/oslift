// Holding a lifted app extension in dyld until the daemon has hooked it.
//
// An app is launched suspended for the daemon: runningboardd puts WaitForDebugger in its launchd
// job (envhook.x). An app extension's launch has no such switch. runningboardd submits it to launchd
// as a bundle with an overlay (-[RBLaunchdJobManager _createAndSubmitExtensionJob:UUID:error:], the
// same on 15.0, 16.5 and 17.0), never reads the launch context's executionOptions for it, and
// launchd builds an extension's job from the bundle and that overlay's XPCService dictionary, whose
// parser knows no WaitForDebugger. What the overlay can carry is environment: 17.0's launchd takes
// XPCService.EnvironmentVariables, DYLD_ variables included, for an extension whose bundle
// identifier is not Apple's. (Read in /sbin/launchd from the phone. launchd is not in the shared
// cache, and the 15.0 and 16.5 ones have not been read.)
//
// So the wait is built from the environment. DYLD_PRINT_TO_FILE names a file dyld opens for writing
// while it reads its configuration, before it has mapped any library (dyld4::ProcessConfig::Logging,
// open(path, O_WRONLY | O_CREAT | O_APPEND) in the 15.0 and 17.0 dyld alike), and only because the
// jailbreak's dyld allows every DYLD_ variable. Named at a FIFO that nothing opens for reading, that
// open blocks. The daemon finds the process there, hooks it exactly as it hooks a suspended app, and
// lets it go by aborting the wait: the open fails with EINTR, dyld logs to stderr as it would have
// without the variable, and carries on into a dyld that is already patched.
//
// Releasing by aborting rather than by opening the FIFO is deliberate. Opening it would release
// every extension waiting there, hooked or not, and leave each holding a FIFO with no reader as its
// log descriptor, where dyld's first write would kill it with SIGPIPE.
#ifndef OSLIFT_GATE_H
#define OSLIFT_GATE_H

#include <mach/mach.h>
#include <stdbool.h>

// Makes `gate` a FIFO any user may open for writing, in a directory made for it, replacing whatever
// else is at that path. False if it could not.
bool oslift_gate_prepare(const char *gate);

// The thread of `task` -- which the caller has suspended -- that is blocked opening `gate`, or
// MACH_PORT_NULL. Only a process with that one thread qualifies: dyld starts no thread before it
// opens its log, so a second one means the process has run past the gate, or never came to it.
// Waiting at the gate means: the thread's saved pc follows an svc #0x80, x16 holds open's or
// openat's system call number (either cancellation variant), and the path argument is `gate`. The
// caller owns the returned port.
thread_act_t oslift_gate_waiter(task_t task, const char *gate);

// Lets a thread oslift_gate_waiter returned out of the gate: the open it is blocked in fails with
// EINTR once the task is resumed. The caller resumes it.
bool oslift_gate_release(thread_act_t thread);

#endif

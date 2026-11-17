// The FIFO gate that holds a lifted app extension in dyld. oslift_gate.h is the why; this is the
// how. Only the daemon links it: it makes the FIFO, finds the thread an extension is blocked on it
// in, and interrupts that thread's open so the extension goes on into a dyld the daemon has patched.
#include "oslift_gate.h"

#include <errno.h>
#include <fcntl.h>
#include <mach/arm/thread_status.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syslimits.h>
#include <unistd.h>

// mach_vm_read_overwrite reads another task's memory; the iOS SDK declares it in libSystem, not in
// a header it ships.
extern kern_return_t mach_vm_read_overwrite(vm_map_t, mach_vm_address_t, mach_vm_size_t,
                                            mach_vm_address_t, mach_vm_size_t *);

// svc #0x80 -- the one instruction that enters a system call on this ABI. A thread stopped in the
// kernel for a syscall has its saved pc at the instruction after it, so the word before pc is this.
#define SVC_0x80 0xd4001001u

static bool mkdir_p(const char *path) {
	char tmp[PATH_MAX];
	if ((size_t)snprintf(tmp, sizeof tmp, "%s", path) >= sizeof tmp) {
		return false;
	}
	for (char *p = tmp + 1; *p; p++) {
		if (*p != '/') {
			continue;
		}
		*p = 0;
		if (mkdir(tmp, 0755) && errno != EEXIST) {
			return false;
		}
		*p = '/';
	}
	return !mkdir(tmp, 0755) || errno == EEXIST;
}

bool oslift_gate_prepare(const char *gate) {
	char dir[PATH_MAX];
	if ((size_t)snprintf(dir, sizeof dir, "%s", gate) >= sizeof dir) {
		return false;
	}
	char *slash = strrchr(dir, '/');
	if (!slash) {
		return false;
	}
	*slash = 0;
	if (!mkdir_p(dir)) {
		return false;
	}
	// Any already there -- a FIFO from a previous run, or a stray regular file -- is replaced, so the
	// mode and type are known. A plain file here would let the extension's open succeed at once and
	// the process would run past the gate before the daemon ever saw it.
	unlink(gate);
	// World-writable: the extension opens it for writing, and it runs as mobile. Its directory is
	// under the jailbreak's var/mobile, which a checked-in process is granted write to, so the open
	// is not blocked by the sandbox.
	if (mkfifo(gate, 0666) != 0 && errno != EEXIST) {
		return false;
	}
	chmod(gate, 0666);
	return true;
}

// The string in the target task at `addr` equals `want`.
static bool remote_string_equals(task_t task, uint64_t addr, const char *want) {
	if (addr == 0) {
		return false;
	}
	size_t n = strlen(want);
	char buf[PATH_MAX];
	if (n + 1 > sizeof buf) {
		return false;
	}
	mach_vm_size_t got = 0;
	if (mach_vm_read_overwrite(task, addr, n + 1, (mach_vm_address_t)buf, &got) != KERN_SUCCESS ||
	    got < n + 1) {
		return false;
	}
	return buf[n] == '\0' && memcmp(buf, want, n) == 0;
}

thread_act_t oslift_gate_waiter(task_t task, const char *gate) {
	thread_act_array_t threads = NULL;
	mach_msg_type_number_t count = 0;
	if (task_threads(task, &threads, &count) != KERN_SUCCESS) {
		return MACH_PORT_NULL;
	}
	thread_act_t found = MACH_PORT_NULL;
	// Exactly one thread: dyld reads its configuration, and opens the log in it, before it has
	// started any other thread. More than one means the process is past that point -- already
	// running, or never gated -- so it is not ours to touch.
	if (count == 1) {
		arm_thread_state64_t state;
		mach_msg_type_number_t state_count = ARM_THREAD_STATE64_COUNT;
		if (thread_get_state(threads[0], ARM_THREAD_STATE64, (thread_state_t)&state,
		                     &state_count) == KERN_SUCCESS) {
			uint64_t pc = (uint64_t)arm_thread_state64_get_pc(state);
			uint32_t insn = 0;
			mach_vm_size_t got = 0;
			bool at_syscall =
			    pc >= 4 &&
			    mach_vm_read_overwrite(task, pc - 4, sizeof insn, (mach_vm_address_t)&insn,
			                           &got) == KERN_SUCCESS &&
			    got == sizeof insn && insn == SVC_0x80;
			// open(path, ...) carries the path in x0; openat(fd, path, ...) in x1. Either spelling,
			// and either the plain or the cancellable variant, leaves the path in one of the two, so
			// the syscall number is not relied on -- the gate's own path in an argument register,
			// behind an svc, is the whole signature.
			if (at_syscall && (remote_string_equals(task, state.__x[0], gate) ||
			                   remote_string_equals(task, state.__x[1], gate))) {
				found = threads[0];
			}
		}
	}
	for (mach_msg_type_number_t i = 0; i < count; i++) {
		if (threads[i] != found) {
			mach_port_deallocate(mach_task_self(), threads[i]);
		}
	}
	vm_deallocate(mach_task_self(), (vm_address_t)threads, count * sizeof(thread_act_t));
	return found;
}

bool oslift_gate_release(thread_act_t thread) {
	// Aborts the thread's wait, so the open it is blocked in returns -1/EINTR rather than a value: no
	// file descriptor is opened, nothing is left for dyld to write a log to, and dyld carries on past
	// its configuration into the patched loader. thread_abort, not thread_abort_safely: the safe form
	// only aborts a syscall that can be restarted without side effects and then has the kernel
	// restart it (the open would simply block again), whereas this forces the interrupted return. The
	// thread is parked in the kernel on the open, a safe point for the abort, and thread_resume is the
	// caller's, with the rest of the task.
	return thread_abort(thread) == KERN_SUCCESS;
}

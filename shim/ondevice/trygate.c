// Proves the extension gate on the device without launching anything: a child blocks opening the
// gate FIFO the way a lifted extension's dyld does (open(path, O_WRONLY|O_CREAT|O_APPEND)), and the
// parent -- standing in for the daemon -- finds the child's thread on the gate with
// oslift_gate_waiter, then releases it with oslift_gate_release and watches the open return EINTR.
//
// It uses the real oslift_gate.c, so what passes here is what the daemon runs. The child's open is
// an ordinary libSystem open, the same svc #0x80 syscall dyld makes, so the waiter's instruction
// and path-argument test is exercised exactly as in a real launch.
//
// Build (on the Mac): clang -arch arm64e -I../../dyldhook trygate.c ../../dyldhook/oslift_gate.c -o trygate
// Run (needs task_for_pid): OSLIFT_PROBE_DIR=/var/jb/var/mobile/agent-appex \
//     tools/runprobe.sh shim/ondevice/trygate
#include "oslift_gate.h"
#include "oslift_layer.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern kern_return_t mach_vm_read_overwrite(vm_map_t, mach_vm_address_t, mach_vm_size_t,
                                            mach_vm_address_t, mach_vm_size_t *);

int main(int argc, char **argv) {
	const char *gate = OSLIFT_GATE;
	if (argc > 1) {
		gate = argv[1];
	}

	// The child half: block opening the gate exactly as a gated extension's dyld does.
	if (argc > 2 && strcmp(argv[2], "--child") == 0) {
		int fd = open(gate, O_WRONLY | O_CREAT | O_APPEND, 0644);
		if (fd < 0) {
			fprintf(stderr, "child: open(%s) = -1 errno %d (%s)\n", gate, errno, strerror(errno));
			return errno == EINTR ? 0 : 2;  // EINTR is the release; anything else is a failure
		}
		fprintf(stderr, "child: open unexpectedly succeeded fd=%d (gate had a reader)\n", fd);
		close(fd);
		return 3;
	}

	if (!oslift_gate_prepare(gate)) {
		fprintf(stderr, "could not prepare the gate at %s (errno %d)\n", gate, errno);
		return 1;
	}
	fprintf(stderr, "gate ready at %s\n", gate);

	char *child_argv[] = {argv[0], (char *)gate, "--child", NULL};
	pid_t child = 0;
	if (posix_spawn(&child, argv[0], NULL, NULL, child_argv, NULL) != 0) {
		perror("posix_spawn");
		return 1;
	}

	// Give the child time to reach the blocking open. A real daemon polls; here one wait is enough.
	usleep(300 * 1000);

	task_t task = MACH_PORT_NULL;
	kern_return_t kr = task_for_pid(mach_task_self(), child, &task);
	if (kr != KERN_SUCCESS) {
		fprintf(stderr, "task_for_pid(%d) failed: %d -- run me trust-cached and as root\n", child,
		        kr);
		kill(child, SIGKILL);
		waitpid(child, NULL, 0);
		return 1;
	}

	thread_act_t waiter = oslift_gate_waiter(task, gate);
	if (waiter == MACH_PORT_NULL) {
		fprintf(stderr, "FAIL: child is not detected on the gate\n");
		kill(child, SIGKILL);
		waitpid(child, NULL, 0);
		return 1;
	}
	fprintf(stderr, "waiter found: the child's one thread is blocked on the gate open\n");

	task_suspend(task);
	bool released = oslift_gate_release(waiter);
	task_resume(task);
	fprintf(stderr, "release %s\n", released ? "requested" : "FAILED");
	mach_port_deallocate(mach_task_self(), waiter);
	mach_port_deallocate(mach_task_self(), task);

	int status = 0;
	for (int i = 0; i < 100; i++) {
		if (waitpid(child, &status, WNOHANG) == child) {
			if (WIFEXITED(status) && WEXITSTATUS(status) == 0) {
				fprintf(stderr, "PASS: the child's open returned EINTR and it exited cleanly\n");
				return 0;
			}
			fprintf(stderr, "FAIL: child exited with status %d (signalled=%d)\n",
			        WIFEXITED(status) ? WEXITSTATUS(status) : -1, WIFSIGNALED(status));
			return 1;
		}
		usleep(20 * 1000);
	}
	fprintf(stderr, "FAIL: child did not leave the gate after release\n");
	kill(child, SIGKILL);
	waitpid(child, NULL, 0);
	return 1;
}

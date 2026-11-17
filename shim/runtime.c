// Landing pad for symbols oslift could not map to anything real on the running OS. Reached by a
// tail call with x0 = the mangled symbol name, from the pack's stubs in stubs.S and from the
// on-device layer's stubs through the slots shim/layer_binds.c fills; the log is the point,
// because it names which newer-OS symbols the app actually reaches.
#include <dlfcn.h>
#include <fcntl.h>
#include <os/log.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "oslift_layer.h"

#define OSLIFT_LOG "/var/mobile/Library/Logs/oslift.log"
#define SEEN_MAX 512

static const char *seen[SEEN_MAX];
static int seen_n;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int abort_on_miss = -1;

// Once the table is full, a name it has not seen cannot be told from one it has, and reporting it
// anyway would report it on every call: a loop over a missing API would write a line per
// iteration to a file on the device's disk. So the overflow is said once and the rest go quiet.
static int first_time(const char *sym) {
	for (int i = 0; i < seen_n; i++) {
		if (seen[i] == sym || strcmp(seen[i], sym) == 0) {
			return 0;
		}
	}
	if (seen_n == SEEN_MAX) {
		static int overflow_said;
		if (!overflow_said) {
			overflow_said = 1;
			fprintf(stderr, "[oslift] %d missing symbols reported; further ones are not\n",
			        SEEN_MAX);
		}
		return 0;
	}
	seen[seen_n++] = sym;
	return 1;
}

// The Swift runtime reports metadata problems as bare addresses, so the load address is what turns
// one into an offset that nm can name a stub from. stderr is readable because the launch hook
// points an app's launchd job's StandardErrorPath at a file; the app's own sandbox would deny one.
// An extension's job has none, so envhook names a file in OSLIFT_STDERR_ENV instead, which the
// daemon made for it (oslift_layer.h), and stderr is pointed there first.
__attribute__((constructor)) static void oslift_banner(void) {
	const char *stderr_path = getenv(OSLIFT_STDERR_ENV);
	if (stderr_path && *stderr_path) {
		int fd = open(stderr_path, O_WRONLY | O_APPEND);
		if (fd >= 0) {
			dup2(fd, STDERR_FILENO);
			if (fd != STDERR_FILENO) close(fd);
		}
	}
	Dl_info info;
	if (dladdr((const void *)&oslift_banner, &info) && info.dli_fbase) {
		fprintf(stderr, "[oslift] shim loaded at %p\n", info.dli_fbase);
	}
}

long oslift_missing(const char *sym) {
	if (abort_on_miss < 0) {
		abort_on_miss = getenv("OSLIFT_ABORT_ON_MISSING") != NULL;
	}

	pthread_mutex_lock(&lock);
	int fresh = first_time(sym);
	pthread_mutex_unlock(&lock);

	if (fresh) {
		os_log_error(OS_LOG_DEFAULT, "[oslift] missing symbol used: %{public}s", sym);
		fprintf(stderr, "[oslift] missing symbol used: %s\n", sym);
		FILE *f = fopen(OSLIFT_LOG, "a");
		if (f) {
			fprintf(f, "%d missing %s\n", getpid(), sym);
			fclose(f);
		}
	}
	if (abort_on_miss) {
		os_log_fault(OS_LOG_DEFAULT, "[oslift] aborting on %{public}s", sym);
		abort();
	}
	return 0;
}

// An async function whose result the layer cannot give. Its caller jumped here with its own resume
// function in the context it handed over, and every call between async functions is such a jump,
// so the link register is still the executor's that ran the task's current job: returning ends
// that job with nothing resumed, and the task stays suspended for good while the process carries
// on -- what was awaited never comes, as when it is awaited on a continuation nobody resumes.
// Measured on the phone (tools/retprobe, async-suspend): the task stays suspended and the probe
// goes on, where aborting lost the whole launch. The name is reported once, as every stub's is.
void oslift_missing_async(const char *sym) {
	oslift_missing(sym);
	static _Atomic int said;
	if (atomic_exchange(&said, 1)) return;
	os_log_fault(OS_LOG_DEFAULT, "[oslift] no async result for %{public}s: its task stays "
	             "suspended", sym);
	fprintf(stderr, "[oslift] no async result for %s: its task stays suspended\n", sym);
}

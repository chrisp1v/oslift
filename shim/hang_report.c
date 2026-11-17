// OSLIFT_HANG_REPORT=<seconds> (1 means the default, 4): when the main thread stops answering for
// that long, the backtrace it is stuck in goes to the log -- once at the threshold and once more at
// three times it, so a loop shows where it moves and a deadlock shows where it waits -- and a line
// when it answers again. A hang leaves no crash report until the system's watchdog kills the app,
// and then only the system's frames, so this is the only account of where a lifted app froze.
//
// A thread here posts to the main queue every second and watches for the answer. To read the
// main thread it suspends it, takes its registers and walks its frame chain (arm64 keeps [fp] =
// the caller's fp and [fp+8] = the return address), and resumes it before describing anything:
// naming an address takes locks the stuck thread may hold.
#include <dispatch/dispatch.h>
#include <mach/mach.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include "oslift_shim.h"

#define DEFAULT_SECONDS 4
#define MAX_FRAMES 64
#define MAX_FRAME_SPAN (8u << 20)
#define ADDRESS_MASK 0x0000007FFFFFFFFFull

static mach_port_t main_thread;
static volatile double answered_at;
static volatile int waiting;

static double now(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

static void answer(void *context) {
	(void)context;
	answered_at = now();
	waiting = 0;
}

static int main_thread_frames(uint64_t *frames, int max) {
	if (thread_suspend(main_thread) != KERN_SUCCESS) {
		return 0;
	}
	arm_thread_state64_t state;
	mach_msg_type_number_t count = ARM_THREAD_STATE64_COUNT;
	int n = 0;
	if (thread_get_state(main_thread, ARM_THREAD_STATE64, (thread_state_t)&state, &count) ==
	    KERN_SUCCESS) {
		frames[n++] = (uint64_t)arm_thread_state64_get_pc(state) & ADDRESS_MASK;
		frames[n++] = (uint64_t)arm_thread_state64_get_lr(state) & ADDRESS_MASK;
		uint64_t fp = (uint64_t)arm_thread_state64_get_fp(state);
		while (fp && !(fp & 7) && n < max) {
			uint64_t next = 0, ret = 0;
			if (!oslift_read_word(fp, &next) || !oslift_read_word(fp + 8, &ret)) {
				break;
			}
			if (ret) {
				frames[n++] = ret & ADDRESS_MASK;
			}
			if (next <= fp || next - fp > MAX_FRAME_SPAN) {
				break;
			}
			fp = next;
		}
	}
	thread_resume(main_thread);
	return n;
}

static void report(double stuck) {
	uint64_t frames[MAX_FRAMES];
	int n = main_thread_frames(frames, MAX_FRAMES);
	fprintf(stderr, "[oslift] hang: the main thread has not answered for %.1f s; it is in:\n", stuck);
	for (int i = 0; i < n; i++) {
		char where[256];
		oslift_describe_address(frames[i], where, sizeof(where));
		fprintf(stderr, "[oslift] hang:   %2d 0x%llx  %s\n", i, (unsigned long long)frames[i],
		        where);
	}
}

static void *watch(void *arg) {
	double threshold = *(double *)arg;
	double posted = 0;
	int reports = 0;
	for (;;) {
		sleep(1);
		if (!waiting) {
			if (reports) {
				fprintf(stderr, "[oslift] hang: the main thread answers again after %.1f s\n",
				        answered_at - posted);
				reports = 0;
			}
			waiting = 1;
			posted = now();
			dispatch_async_f(dispatch_get_main_queue(), NULL, answer);
			continue;
		}
		double stuck = now() - posted;
		if ((reports == 0 && stuck >= threshold) || (reports == 1 && stuck >= 3 * threshold)) {
			report(stuck);
			reports++;
		}
	}
	return NULL;
}

__attribute__((constructor)) static void oslift_hang_report_start(void) {
	const char *v = getenv("OSLIFT_HANG_REPORT");
	if (!v || !*v || !pthread_main_np()) {
		return;
	}
	static double threshold;
	threshold = atof(v);
	if (threshold <= 1) {
		threshold = DEFAULT_SECONDS;
	}
	main_thread = pthread_mach_thread_np(pthread_self());
	pthread_t thread;
	if (pthread_create(&thread, NULL, watch, &threshold) == 0) {
		pthread_detach(thread);
	}
}

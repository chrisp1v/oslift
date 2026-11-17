// oslift_liftd: hooks dyld in app processes the SpringBoard half launched suspended, then
// resumes them; and in app extensions, which wait for it on a FIFO in dyld (oslift_gate.h).
//
// Three things must hold before this daemon touches an app: the executable lives in an installed
// app bundle, the bundle needs lifting, and the task is suspended having burned essentially no CPU
// time. An extension instead has to be blocked on the gate. The daemon asks
// oslift_launch_needs_lift for itself rather than being told, because the notification carries no
// identity and the idle sweep runs precisely when no notification arrived at all.
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <mach/mach.h>
#include <notify.h>
#include <poll.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syslimits.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "oslift_hookcore.h"
#include "oslift_build.h"
#include "oslift_gate.h"
#include "oslift_needslift.h"

static double now_seconds(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

// libproc.h is not shipped in the iOS SDK, but these live in libSystem. proc_listallpids returns
// how many pids it wrote, not how many bytes (unlike proc_listpids, which it wraps), newest first.
extern int proc_listallpids(void *buffer, int buffersize);
extern int proc_pidpath(int pid, void *buffer, uint32_t buffersize);
#define PROC_PIDPATHINFO_MAXSIZE 4096

// A notification arrives before the process it announces exists, so it opens a burst of fast
// polling. The idle timeout is a safety net: a notification missed while this daemon restarts
// would otherwise leave an app suspended forever.
#define BURST_POLL_MS 20
#define IDLE_POLL_MS 2000
#define BURST_DURATION_MS 8000
// installd's hook posts the prebuild notification from its OS-version check, which runs before the
// bundle reaches its final container: a walk at that moment finds a new install not there yet, or
// hashes an update's executable while it is still being written, and the first launch then
// rebuilds the layer. The walk is repeated this long after the notification, by when an install
// has landed; a walk with nothing left to do costs two stats a bundle.
static const uint64_t PREBUILD_FOLLOWUPS_MS[] = { 3000, 15000, 60000 };
#define N_PREBUILD_FOLLOWUPS (sizeof PREBUILD_FOLLOWUPS_MS / sizeof *PREBUILD_FOLLOWUPS_MS)

// What the launch window may spend rebuilding shader libraries, and on everything before the
// resume together. The watchdog extension is 20 s, a cold layer build was measured at 3-4 s and
// one library at 0.26 s on the A13, so 6 s covers some twenty libraries and the app is still
// resumed by 12 s. What does not fit is finished in the background (oslift_build.c).
#define METAL_LAUNCH_BUDGET_S 6.0
#define LAUNCH_SPEND_S 12.0

// CPU time a process may have used and still count as not yet started. Loose rather than zero:
// exec accounting may charge a new task a little system time before it runs, and rejecting a
// real launch hangs the app on its splash screen.
#define CPU_BUDGET_US 20000

#define MAX_PIDS 4096
#define SEEN_SLOTS 256

struct dyld_offsets {
	uint64_t resolve_symbol;
	uint64_t make_segments_read_only;
};

static void logf_(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void logf_(const char *fmt, ...) {
	FILE *f = fopen(OSLIFT_LIFTD_LOG, "a");
	if (!f) {
		return;
	}
	va_list ap;
	va_start(ap, fmt);
	vfprintf(f, fmt, ap);
	va_end(ap);
	fputc('\n', f);
	fclose(f);
}

// What oslift_layer_log is pointed at, so the layer builder's stage timings land in this log.
static void log_line(const char *line) {
	logf_("%s", line);
}

static uint64_t now_ms(void) {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000 + (uint64_t)ts.tv_nsec / 1000000;
}

static bool is_app_bundle(const char *path) {
	return strstr(path, "/var/containers/Bundle/Application/") != NULL ||
	       strstr(path, "/private/var/containers/Bundle/Application/") != NULL;
}

static bool is_suspended(task_t task) {
	struct task_basic_info info;
	mach_msg_type_number_t count = TASK_BASIC_INFO_COUNT;
	if (task_info(task, TASK_BASIC_INFO, (task_info_t)&info, &count) != KERN_SUCCESS) {
		return false;
	}
	return info.suspend_count > 0;
}

// task_basic_info's times cover only terminated threads, so the live ones have to be added:
// in the launch window the only thread is the one stopped at dyld's entry, and it is live.
static bool task_cpu_time_us(task_t task, uint64_t *out) {
	struct task_basic_info info;
	mach_msg_type_number_t count = TASK_BASIC_INFO_COUNT;
	if (task_info(task, TASK_BASIC_INFO, (task_info_t)&info, &count) != KERN_SUCCESS) {
		return false;
	}
	uint64_t total = (uint64_t)info.user_time.seconds * 1000000 +
	                 (uint64_t)info.user_time.microseconds +
	                 (uint64_t)info.system_time.seconds * 1000000 +
	                 (uint64_t)info.system_time.microseconds;

	thread_act_array_t threads = NULL;
	mach_msg_type_number_t thread_count = 0;
	if (task_threads(task, &threads, &thread_count) != KERN_SUCCESS) {
		return false;
	}
	for (mach_msg_type_number_t i = 0; i < thread_count; i++) {
		struct thread_basic_info tinfo;
		mach_msg_type_number_t tcount = THREAD_BASIC_INFO_COUNT;
		if (thread_info(threads[i], THREAD_BASIC_INFO, (thread_info_t)&tinfo, &tcount) ==
		    KERN_SUCCESS) {
			total += (uint64_t)tinfo.user_time.seconds * 1000000 +
			         (uint64_t)tinfo.user_time.microseconds +
			         (uint64_t)tinfo.system_time.seconds * 1000000 +
			         (uint64_t)tinfo.system_time.microseconds;
		}
		mach_port_deallocate(mach_task_self(), threads[i]);
	}
	vm_deallocate(mach_task_self(), (vm_address_t)threads,
	              thread_count * sizeof(thread_act_t));
	*out = total;
	return true;
}

// Ring of pids already handled. A recycled pid cannot pass the gates, so a stale entry costs
// nothing worse than one skipped check.
static pid_t g_seen[SEEN_SLOTS];
static size_t g_seen_next;

static bool already_seen(pid_t pid) {
	for (size_t i = 0; i < SEEN_SLOTS; i++) {
		if (g_seen[i] == pid) {
			return true;
		}
	}
	return false;
}

static void mark_seen(pid_t pid) {
	g_seen[g_seen_next] = pid;
	g_seen_next = (g_seen_next + 1) % SEEN_SLOTS;
}

// The two dyld patches, into a task the caller has stopped (a suspended app, or a gate-blocked
// extension frozen with task_suspend): resolveSymbol forced to a flat search, and
// makeSegmentsReadOnly neutralised. Logs each outcome and returns whether resolveSymbol was hooked.
static bool install_dyld_hooks(pid_t pid, task_t task, const struct dyld_offsets *offsets,
                               char **envp) {
	bool hooked = false;
	bool writable = false;
	if (!oslift_set_debugged(pid, envp)) {
		logf_("pid %d: proc_set_debugged failed, launching unhooked", pid);
		return false;
	}
	uint64_t dyld = oslift_find_dyld(task);
	if (dyld == 0) {
		logf_("pid %d: dyld not found, launching unhooked", pid);
		return false;
	}
	hooked = oslift_install_hook(task, dyld, offsets->resolve_symbol);
	if (!hooked) {
		logf_("pid %d: hook install failed at dyld 0x%llx", pid, dyld);
	}
	writable = oslift_keep_data_const_writable(task, dyld, offsets->make_segments_read_only);
	if (!writable) {
		logf_("pid %d: could not keep __DATA_CONST writable", pid);
	}
	return hooked;
}

// A suspended app launched by the SpringBoard half: build its layer and shaders, hook its dyld,
// resume. The task is already suspended by WaitForDebugger.
static void handle_app(pid_t pid, const char *path, const char *bundle, const char *minimum,
                       task_t task, const struct dyld_offsets *offsets, char **envp) {
	// Suspended and needs lifting is not enough: an app the user backgrounded fits that
	// description too, and resuming one the OS suspended on purpose would wake it behind the
	// system's back. Only a process that has never run is in the launch window, and a process
	// that has run can never become one that has not, so a decline here is final.
	uint64_t cpu_us = 0;
	if (!task_cpu_time_us(task, &cpu_us) || cpu_us > CPU_BUDGET_US) {
		logf_("pid %d %s: suspended but has already run (%llu us cpu), left alone", pid, path,
		      cpu_us);
		mark_seen(pid);
		return;
	}
	mark_seen(pid);
	// Never run, but hooked: an earlier run of this daemon resumed it, and the system suspended it
	// again before it ran, as RunningBoard does with an app launched in the background. That
	// suspension is the system's to lift, not this daemon's.
	uint64_t dyld = oslift_find_dyld(task);
	if (dyld != 0 && oslift_hook_installed(task, dyld, offsets->resolve_symbol)) {
		logf_("pid %d %s: suspended, but hooked already by an earlier run of this daemon; left to "
		      "the system", pid, path);
		return;
	}
	logf_("pid %d %s: MinimumOSVersion %s, in the launch window (%llu us cpu)", pid, path,
	      minimum, cpu_us);

	// The layer has to exist, and the link in its DYLD_INSERT_LIBRARIES point at it, before this
	// process is resumed, because dyld has not opened anything yet. Built here rather than in
	// SpringBoard: this is root, and the suspension already carries a watchdog extension, so a
	// cold build costs the launch a second or two instead of risking the launching process.
	double t0 = now_seconds();
	const char *stage = "?";
	if (!oslift_ensure_layer(bundle, &stage)) {
		logf_("pid %d: no layer for %s (failed at %s), launching with the shim alone", pid, bundle,
		      stage);
	} else {
		double took = now_seconds() - t0;
		if (took > 0.05) {
			logf_("pid %d: layer built in %.2f s", pid, took);
		}
	}

	// The shader libraries, so the shim has them when the app first asks Metal for one. Bounded,
	// because the app stays suspended until this returns.
	double spent = now_seconds() - t0;
	double budget = LAUNCH_SPEND_S - spent < METAL_LAUNCH_BUDGET_S ? LAUNCH_SPEND_S - spent
	                                                              : METAL_LAUNCH_BUDGET_S;
	double m0 = now_seconds();
	if (!oslift_ensure_metallibs(bundle, budget, &stage)) {
		logf_("pid %d: shader libraries not all rebuilt (%s); the shim clamps the rest", pid,
		      stage);
	} else if (now_seconds() - m0 > 0.05) {
		logf_("pid %d: shader libraries ready in %.2f s", pid, now_seconds() - m0);
	}

	bool hooked = install_dyld_hooks(pid, task, offsets, envp);

	// Always resume, hooked or not: this process was launched suspended for us, and leaving it
	// suspended hangs the app indefinitely. Unhooked gets the ordinary "Symbol not found".
	task_resume(task);
	logf_("pid %d %s: %s, resumed", pid, path, hooked ? "hooked" : "NOT hooked");
}

// The file the extension's stderr goes to (oslift_extension_stderr), made here because the
// extension cannot make it, with a line that starts this launch's part of it.
static void open_extension_stderr(pid_t pid, const char *bundle) {
	char path[PATH_MAX];
	if (!oslift_extension_stderr(bundle, path, sizeof path)) {
		return;
	}
	int fd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0666);
	if (fd < 0) {
		logf_("pid %d: cannot make %s (%s); its stderr is lost", pid, path, strerror(errno));
		return;
	}
	fchmod(fd, 0666);
	char line[64];
	int n = snprintf(line, sizeof line, "--- pid %d\n", pid);
	if (n > 0) {
		(void)write(fd, line, (size_t)n);
	}
	close(fd);
}

// An app extension, held in dyld on the gate (oslift_gate.h) rather than suspended. Its layer is
// the containing app's. When it is not yet blocked on the gate -- the daemon saw it mid-startup --
// it is left for the next sweep; the burst poll envhook's notify starts keeps that short. Once it
// is at the gate: freeze it, hook its dyld, then abort the blocked open so it goes on, and thaw it.
static void handle_extension(pid_t pid, const char *path, const char *bundle, const char *app,
                             const char *minimum, task_t task,
                             const struct dyld_offsets *offsets, char **envp) {
	thread_act_t waiter = oslift_gate_waiter(task, OSLIFT_GATE);
	if (waiter == MACH_PORT_NULL) {
		return;  // not at the gate yet (or never will be); try again next sweep
	}
	mark_seen(pid);
	logf_("pid %d %s: extension of %s, MinimumOSVersion %s, waiting on the gate", pid, path, app,
	      minimum);

	// Frozen while the dyld text is rewritten. The gate thread is the only one, and it is parked in
	// the kernel on the open, so this only makes the stop explicit for the writes.
	bool frozen = task_suspend(task) == KERN_SUCCESS;

	open_extension_stderr(pid, bundle);

	double t0 = now_seconds();
	const char *stage = "?";
	if (!oslift_ensure_extension_layer(bundle, app, &stage)) {
		logf_("pid %d: no layer for extension %s (failed at %s), launching with the shim alone", pid,
		      bundle, stage);
	} else if (now_seconds() - t0 > 0.05) {
		logf_("pid %d: layer ready in %.2f s", pid, now_seconds() - t0);
	}

	bool hooked = install_dyld_hooks(pid, task, offsets, envp);

	// Let the open return EINTR so dyld leaves its configuration and binds through the patched
	// loader. Always released, hooked or not: an extension left on the gate hangs forever, which is
	// worse than the ordinary unhooked crash. The abort takes effect once the task runs again.
	if (!oslift_gate_release(waiter)) {
		logf_("pid %d: could not release the gate; the extension may hang", pid);
	}
	if (frozen) {
		task_resume(task);
	}
	mach_port_deallocate(mach_task_self(), waiter);
	logf_("pid %d %s: %s, released from the gate", pid, path, hooked ? "hooked" : "NOT hooked");
}

static void handle(pid_t pid, const char *path, const struct dyld_offsets *offsets,
                   char **envp) {
	char bundle[PATH_MAX];
	char app[PATH_MAX];
	char minimum[64];
	// The launch -- app or extension -- and, for an extension, the app whose layer it shares. An
	// extension is lifted when it or its app asks for a newer OS (oslift_launch_needs_lift).
	if (!oslift_bundle_of_executable(path, bundle, sizeof(bundle)) ||
	    !oslift_launch_needs_lift(bundle, app, sizeof(app), minimum, sizeof(minimum))) {
		return;
	}

	task_t task = MACH_PORT_NULL;
	if (task_for_pid(mach_task_self(), pid, &task) != KERN_SUCCESS) {
		return; // not ours to look at, or already gone
	}

	if (oslift_extension_app(bundle, NULL, 0)) {
		handle_extension(pid, path, bundle, app, minimum, task, offsets, envp);
	} else if (is_suspended(task)) {
		handle_app(pid, path, bundle, minimum, task, offsets, envp);
	}
	mach_port_deallocate(mach_task_self(), task);
}

// Building a layer during the launch window works but costs the launch three or four seconds, and
// the information needed to build it is available as soon as the app is installed. installd cannot
// do it -- it runs as _installd, so it can neither write the cache nor reach the trustcache -- so
// its hook only posts, and the work happens here, where it is already root.
//
// The same walk covers apps installed before the tweak, for which no notification will ever
// arrive. It is cheap to repeat: a bundle whose layer is already there costs two stats.

// Calls `each` with every installed app bundle that needs lifting.
static void for_each_lifted_bundle(void (*each)(const char *bundle)) {
	static const char *const roots[] = { "/var/containers/Bundle/Application",
	                                     "/private/var/containers/Bundle/Application" };
	for (size_t r = 0; r < sizeof roots / sizeof *roots; r++) {
		DIR *d = opendir(roots[r]);
		if (!d) {
			continue;
		}
		struct dirent *container;
		while ((container = readdir(d)) != NULL) {
			if (container->d_name[0] == '.') {
				continue;
			}
			char dir[PATH_MAX];
			if ((size_t)snprintf(dir, sizeof dir, "%s/%s", roots[r], container->d_name) >=
			    sizeof dir) {
				continue;
			}
			DIR *c = opendir(dir);
			if (!c) {
				continue;
			}
			struct dirent *entry;
			while ((entry = readdir(c)) != NULL) {
				size_t n = strlen(entry->d_name);
				if (n <= 4 || strcmp(entry->d_name + n - 4, ".app")) {
					continue;
				}
				char bundle[PATH_MAX];
				if ((size_t)snprintf(bundle, sizeof bundle, "%s/%s", dir, entry->d_name) >=
				        sizeof bundle ||
				    !oslift_bundle_needs_lift(bundle, NULL, 0)) {
					continue;
				}
				each(bundle);
			}
			closedir(c);
		}
		closedir(d);
		break;  // the two roots are the same directory under different names
	}
}

static void prebuild_one(const char *bundle) {
	double t0 = now_seconds();
	const char *stage = "?";
	if (!oslift_ensure_layer(bundle, &stage)) {
		logf_("prebuild: no layer for %s (failed at %s)", bundle, stage);
	} else if (now_seconds() - t0 > 0.05) {
		logf_("prebuild: %s in %.2f s", bundle, now_seconds() - t0);
	}
}

// In the background and unbounded, so the next launch does not wait for it. After the layer,
// because the record of what was rebuilt is kept beside it.
static void queue_metallibs_one(const char *bundle) {
	oslift_queue_metallibs(bundle);
}

// The walk runs in a child -- this binary again, with OSLIFT_LIFTD_PREBUILD -- and not on the
// daemon's own thread, which is the one that releases launches. A cold walk after an update or a
// boot rebuilds every app's layer, which took over a minute on the A13 (40 s for one app's gap
// alone), and an app launched meanwhile sat suspended past its watchdog and was killed. A launch of
// an app the child is building at that moment meets it on the layer's build lock (oslift_build.c)
// and waits for it, bounded, rather than building the same layer twice.
static pid_t g_prebuild_child;
// A request that came in while a walk was running: walked again once it is done, since the walk
// already under way may have passed the bundle the request was for.
static bool g_prebuild_again;

static void prebuild_start(void) {
	if (g_prebuild_child > 0) {
		g_prebuild_again = true;
		return;
	}
	g_prebuild_again = false;
	posix_spawnattr_t attr;
	posix_spawn_file_actions_t acts;
	posix_spawnattr_init(&attr);
	// Nothing of this daemon's -- its notification descriptor above all -- is inherited.
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_CLOEXEC_DEFAULT);
	posix_spawn_file_actions_init(&acts);
	posix_spawn_file_actions_addopen(&acts, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
	posix_spawn_file_actions_addopen(&acts, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
	posix_spawn_file_actions_addopen(&acts, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
	char *const argv[] = { OSLIFT_LIFTD, OSLIFT_LIFTD_PREBUILD, NULL };
	char *const envp[] = { NULL };
	pid_t pid = 0;
	int rc = posix_spawn(&pid, OSLIFT_LIFTD, &acts, &attr, argv, envp);
	posix_spawn_file_actions_destroy(&acts);
	posix_spawnattr_destroy(&attr);
	if (rc == 0) {
		g_prebuild_child = pid;
		return;
	}
	// Building here is slower for a launch that arrives meanwhile, but leaves no app without a
	// prebuilt layer.
	logf_("prebuild: cannot start %s (%s), building in the daemon", OSLIFT_LIFTD, strerror(rc));
	for_each_lifted_bundle(prebuild_one);
	for_each_lifted_bundle(queue_metallibs_one);
}

// Reaps a finished walk, queues the shader libraries of what it built, and starts the walk asked
// for meanwhile.
static void prebuild_tick(void) {
	if (g_prebuild_child <= 0) {
		return;
	}
	int status = 0;
	pid_t r = waitpid(g_prebuild_child, &status, WNOHANG);
	if (r == 0 || (r < 0 && errno == EINTR)) {
		return;
	}
	if (r == g_prebuild_child && !(WIFEXITED(status) && WEXITSTATUS(status) == 0)) {
		logf_("prebuild: the walk %s", WIFSIGNALED(status) ? "was killed" : "failed");
	}
	g_prebuild_child = 0;
	for_each_lifted_bundle(queue_metallibs_one);
	if (g_prebuild_again) {
		prebuild_start();
	}
}

// The Settings pane's Rebuild: discard the layers of the app whose oslift_layer_key the
// notification carries, then build again through the same walk an install triggers, so the next
// launch does not pay for it. An app that is no longer installed is only discarded, which is how
// its entry leaves the pane.
static void rebuild(uint64_t key) {
	DIR *d = opendir(OSLIFT_CACHE);
	if (!d) {
		return;
	}
	bool matched = false;
	struct dirent *e;
	while ((e = readdir(d)) != NULL) {
		if (e->d_name[0] == '.' || oslift_layer_key(e->d_name) != key) {
			continue;
		}
		unsigned removed = 0, busy = 0;
		if (oslift_discard_layers(e->d_name, &removed, &busy)) {
			matched = true;
			logf_("rebuild %s: discarded %u layer%s, left %u still building", e->d_name, removed,
			      removed == 1 ? "" : "s", busy);
		}
	}
	closedir(d);
	if (!matched) {
		logf_("rebuild: no layer directory matches %016llx", (unsigned long long)key);
		return;
	}
	prebuild_start();
}

static void sweep(pid_t *pids, const struct dyld_offsets *offsets, char **envp) {
	int count = proc_listallpids(pids, (int)(MAX_PIDS * sizeof(pid_t)));
	if (count < 0) {
		count = 0;
	} else if (count > MAX_PIDS) {
		count = MAX_PIDS;
	}
	for (int i = 0; i < count; i++) {
		pid_t pid = pids[i];
		if (pid <= 1 || already_seen(pid)) {
			continue;
		}
		char path[PROC_PIDPATHINFO_MAXSIZE];
		if (proc_pidpath(pid, path, sizeof(path)) <= 0 || !is_app_bundle(path)) {
			continue;
		}
		handle(pid, path, offsets, envp);
	}
}

int main(int argc, char **argv, char **envp) {
	// The prebuild walk, run by the daemon as a child of its own (prebuild_start).
	if (argc == 2 && strcmp(argv[1], OSLIFT_LIFTD_PREBUILD) == 0) {
		oslift_layer_log = log_line;
		for_each_lifted_bundle(prebuild_one);
		return 0;
	}

	struct dyld_offsets offsets = {
	    .resolve_symbol = oslift_symbol_offset(OSLIFT_DYLD_PATH, OSLIFT_SYM_RESOLVE_SYMBOL),
	    .make_segments_read_only =
	        oslift_symbol_offset(OSLIFT_DYLD_PATH, OSLIFT_SYM_MAKE_SEGMENTS_READ_ONLY),
	};
	if (offsets.resolve_symbol == 0 || offsets.make_segments_read_only == 0) {
		logf_("fatal: resolveSymbol=+0x%llx makeSegmentsReadOnly=+0x%llx in %s",
		      offsets.resolve_symbol, offsets.make_segments_read_only, OSLIFT_DYLD_PATH);
		return 1;
	}
	if (!*oslift_system_version()) {
		logf_("fatal: cannot read this device's ProductVersion");
		return 1;
	}

	int notify_fd = -1;
	int notify_token = 0;
	int prebuild_token = -1;
	if (notify_register_file_descriptor(OSLIFT_LAUNCH_NOTIFICATION, &notify_fd, 0,
	                                    &notify_token) != NOTIFY_STATUS_OK) {
		notify_fd = -1;
		logf_("warning: cannot register %s, falling back to the idle sweep",
		      OSLIFT_LAUNCH_NOTIFICATION);
	} else if (notify_register_file_descriptor(OSLIFT_PREBUILD_NOTIFICATION, &notify_fd,
	                                          NOTIFY_REUSE,
	                                          &prebuild_token) != NOTIFY_STATUS_OK) {
		// Both names share the fd, so a read says which one fired rather than only that one did.
		prebuild_token = -1;
		logf_("warning: cannot register %s, prebuilding only at startup",
		      OSLIFT_PREBUILD_NOTIFICATION);
	}
	int rebuild_token = -1;
	if (notify_fd >= 0 &&
	    notify_register_file_descriptor(OSLIFT_REBUILD_NOTIFICATION, &notify_fd, NOTIFY_REUSE,
	                                    &rebuild_token) != NOTIFY_STATUS_OK) {
		rebuild_token = -1;
		logf_("warning: cannot register %s, Settings cannot ask for a rebuild",
		      OSLIFT_REBUILD_NOTIFICATION);
	}

	logf_("started, on iOS %s, resolveSymbol +0x%llx, makeSegmentsReadOnly +0x%llx, %s",
	      oslift_system_version(), offsets.resolve_symbol, offsets.make_segments_read_only,
	      notify_fd >= 0 ? "notification-driven" : "polling only");
	// This daemon has no StandardErrorPath, so the layer builder's own notes go nowhere unless
	// they are routed here.
	oslift_layer_log = log_line;

	// The FIFO a lifted app extension's dyld blocks opening, so it waits here for the daemon rather
	// than running on past its imports. Made once, at startup: it has to be there before any
	// extension is launched, and a restarted daemon finds the extensions a crash left on the old one
	// still blocked and handles them.
	if (!oslift_gate_prepare(OSLIFT_GATE)) {
		logf_("warning: could not make the extension gate at %s; extensions will not be lifted",
		      OSLIFT_GATE);
	}

	pid_t *pids = calloc(MAX_PIDS, sizeof(pid_t));
	if (!pids) {
		return 1;
	}

	// Before the loop, so an app installed while this daemon was not running still gets a layer
	// without paying for it at launch. In a child, so the loop is already releasing launches while
	// it runs.
	prebuild_start();

	uint64_t burst_until = 0;
	uint64_t prebuild_due[N_PREBUILD_FOLLOWUPS] = {0};
	for (;;) {
		sweep(pids, &offsets, envp);
		prebuild_tick();
		// After the sweep, so a launch that stopped a background rebuild has had its turn.
		oslift_metal_tick();

		uint64_t now = now_ms();
		int timeout = now < burst_until ? BURST_POLL_MS : IDLE_POLL_MS;
		for (size_t k = 0; k < N_PREBUILD_FOLLOWUPS; k++) {
			if (!prebuild_due[k]) {
				continue;
			}
			if (prebuild_due[k] <= now) {
				prebuild_due[k] = 0;
				prebuild_start();
			} else if (prebuild_due[k] - now < (uint64_t)timeout) {
				timeout = (int)(prebuild_due[k] - now);
			}
		}
		if (notify_fd < 0) {
			usleep((useconds_t)timeout * 1000);
			continue;
		}
		struct pollfd descriptor = {.fd = notify_fd, .events = POLLIN};
		if (poll(&descriptor, 1, timeout) > 0 && (descriptor.revents & POLLIN)) {
			int token = 0;
			if (read(notify_fd, &token, sizeof(token)) == sizeof(token)) {
				// libnotify writes the token big-endian whatever the host is.
				token = (int)ntohl((uint32_t)token);
				uint64_t key = 0;
				if (token == prebuild_token) {
					prebuild_start();
					for (size_t k = 0; k < N_PREBUILD_FOLLOWUPS; k++) {
						prebuild_due[k] = now_ms() + PREBUILD_FOLLOWUPS_MS[k];
					}
				} else if (token == rebuild_token &&
				           notify_get_state(rebuild_token, &key) == NOTIFY_STATUS_OK) {
					rebuild(key);
				} else {
					burst_until = now_ms() + BURST_DURATION_MS;
				}
			}
		}
	}
}

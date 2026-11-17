// Posts a notification name. The device has no notifyutil, and the daemon now tells its two
// notifications apart by token, which is worth being able to exercise without reinstalling an app
// through installd to make the real poster fire.
//
//   tools/runprobe.sh build/oslift_notify com.oslift.prebuild
#include <notify.h>
#include <stdio.h>

int main(int argc, char **argv) {
	if (argc < 2) {
		fprintf(stderr, "usage: oslift_notify <name>\n");
		return 2;
	}
	uint32_t rc = notify_post(argv[1]);
	printf("notify_post(%s) = %u\n", argv[1], rc);
	return rc == NOTIFY_STATUS_OK ? 0 : 1;
}

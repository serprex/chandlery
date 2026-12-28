#include <time.h>
#include <port/bsd.h>
int gettimeofday(struct timeval *restrict t, void *restrict zone) {
	struct timespec now;
	if (clock_gettime(CLOCK_REALTIME, &now)) return -1;
	*t = (struct timeval){ now.tv_sec, now.tv_nsec / 1000 };
	return 0;
}

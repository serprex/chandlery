#include <errno.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <port/bsd.h>
static timer_t timer;
static pid_t made;	// whose timer it is, as fork's child has none
static struct timeval val(struct timespec t) { return (struct timeval){ t.tv_sec, t.tv_nsec / 1000 }; }
static struct timespec spec(struct timeval t) { return (struct timespec){ t.tv_sec, t.tv_usec * 1000 }; }

int getitimer(int which, struct itimerval *t) {
	struct itimerspec s = { 0 };
	if (which != ITIMER_REAL) return errno = EINVAL, -1;
	if (made == getpid() && timer_gettime(timer, &s)) return -1;
	*t = (struct itimerval){ val(s.it_interval), val(s.it_value) };
	return 0;
}
int setitimer(int which, const struct itimerval *restrict new, struct itimerval *restrict old) {
	struct itimerspec s = { spec(new->it_interval), spec(new->it_value) }, was;
	if (which != ITIMER_REAL) return errno = EINVAL, -1;
	if (made != getpid()) {
		if (timer_create(CLOCK_MONOTONIC, NULL, &timer)) return -1;
		made = getpid();
	}
	if (timer_settime(timer, 0, &s, &was)) return -1;
	if (old) *old = (struct itimerval){ val(was.it_interval), val(was.it_value) };
	return 0;
}

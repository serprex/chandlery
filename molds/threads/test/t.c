#include <pthread.h>
#include <stdio.h>
#include <time.h>
#include <errno.h>
#include <stdatomic.h>
static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t c = PTHREAD_COND_INITIALIZER;
static int n, ready; static atomic_int a; static _Thread_local int tl = 7; static int bare;
static void *run(void *x) {
	int bad = tl != 7; tl = (int)x;
	for (int i = 0; i < 20000; i++) { pthread_mutex_lock(&m); n++; pthread_mutex_unlock(&m); a++; bare++; }
	pthread_mutex_lock(&m); while (!ready) pthread_cond_wait(&c, &m); pthread_mutex_unlock(&m);
	return (void *)(tl * 10 + bad);
}
static void *shorty(void *x) { return x; }
int main(void) {
	pthread_t t[8]; int sum = 0, bad = 0;
	struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts);
	ts.tv_nsec += 50000000; if (ts.tv_nsec >= 1000000000) ts.tv_sec++, ts.tv_nsec -= 1000000000;
	pthread_mutex_lock(&m);
	int e = pthread_cond_timedwait(&c, &m, &ts); pthread_mutex_unlock(&m);
	printf("timedwait %s\n", e == ETIMEDOUT ? "ok" : "bad");
	for (int i = 0; i < 8; i++) if ((e = pthread_create(&t[i], 0, run, (void *)i))) printf("create %d\n", e);
	pthread_mutex_lock(&m); ready = 1; pthread_cond_broadcast(&c); pthread_mutex_unlock(&m);
	for (int i = 0; i < 8; i++) { void *r; pthread_join(t[i], &r); sum += (int)r; }
	printf("n %d a %d sum %d tl %d\n", n, a, sum, tl);
	fprintf(stderr, "bare %d\n", bare);
	for (int i = 0; i < 2000; i++) { pthread_t q; void *r; if (pthread_create(&q, 0, shorty, (void *)i)) { bad++; continue; } pthread_join(q, &r); bad += (int)r != i; }
	printf("joins bad %d\n", bad);
}

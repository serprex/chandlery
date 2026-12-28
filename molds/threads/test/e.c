#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
static void *spin(void *x) { for (;;) sched_yield(); }
static void *bad(void *x) { if (x) exit(5); __builtin_trap(); }
static void *nop(void *x) { pthread_mutex_t *m = x; pthread_mutex_lock(m); pthread_mutex_unlock(m); return 0; }
int main(int c, char **v) {
	pthread_t t[300];
	if (c > 2) { static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER; int n = 0; pthread_mutex_lock(&m);
		while (n < 300 && !pthread_create(&t[n], 0, nop, &m)) n++;
		pthread_mutex_unlock(&m); for (int i = 0; i < n; i++) pthread_join(t[i], 0); printf("%d at once\n", n); return 0; }
	pthread_create(t, 0, spin, 0); pthread_create(t, 0, bad, (void *)(c - 1)); pthread_join(t[0], 0); puts("no");
}

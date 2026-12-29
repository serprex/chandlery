// jq goes 10000 deep in what it reads & prints. A program's stack is 1 MB, which is too little for that, but a thread's can be larger
#include <pthread.h>
#include <stdio.h>
int jq_main(int, char **);
struct args { int n; char **v; int status; };
static void *run(void *p) {
	struct args *a = p;
	a->status = jq_main(a->n, a->v);
	return 0;
}
int main(int argc, char **argv) {
	struct args a = { argc, argv, 0 };
	pthread_attr_t attr;
	pthread_t t;
	pthread_attr_init(&attr);
	if (pthread_attr_setstacksize(&attr, 16 << 20) || pthread_create(&t, &attr, run, &a) || pthread_join(t, 0)) {
		fputs("jq: no memory for its stack\n", stderr);
		return 5;
	}
	return a.status;
}

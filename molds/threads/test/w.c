// wait64: two threads wake each other in turn, & only the high half changes
#include <pthread.h>
#include <stdio.h>
static _Alignas(8) long long w;
static void *run(void *x) {
	for (int n = 0; n < 2000; n++) {
		long long v;
		while (((v = __atomic_load_n(&w, 5)) >> 32 & 1) != (int)x) __builtin_wasm_memory_atomic_wait64(&w, v, -1);
		__atomic_store_n(&w, v + (1LL << 32), 5);
		__builtin_wasm_memory_atomic_notify((int *)&w, 1);
	}
	return 0;
}
int main(void) {
	pthread_t t[2];
	w = 5;
	int a = __builtin_wasm_memory_atomic_wait64(&w, 5 | 1LL << 32, -1), b = __builtin_wasm_memory_atomic_wait64(&w, 5, 1000000);
	for (int i = 0; i < 2; i++) pthread_create(&t[i], 0, run, (void *)i);
	for (int i = 0; i < 2; i++) pthread_join(t[i], 0);
	printf("%d %d turns %d\n", a, b, (int)(w >> 32));
}

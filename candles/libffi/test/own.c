// What libffi's tests don't look at: threads, closures that are freed & made again, & what's refused
#include <ffi.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int bad;
#define T(e) do if (!(e)) { printf("line %d: %s\n", __LINE__, #e); bad = 1; } while (0)

static void add(ffi_cif *c, void *r, void **a, void *data) { (void)c; *(ffi_arg *)r = *(int *)a[0] + *(int *)data; }
static void twice(ffi_cif *c, void *r, void **a, void *data) { (void)c; (void)data; *(double *)r = *(double *)a[0] * 2; }
static ffi_type *ints[] = { &ffi_type_sint }, *doubles[] = { &ffi_type_double };
static ffi_cif ci, cd;

typedef int (*Int)(int);
static Int _Atomic shared;
static int _Atomic stage;
static void *thread(void *p) {
	(void)p;
	while (stage < 1) sched_yield();
	// made by the other thread, after this one started
	T(shared(5) == 12);
	int seven = 70;
	void *code;
	ffi_closure *o = ffi_closure_alloc(sizeof *o, &code);
	T(o && ffi_prep_closure_loc(o, &ci, add, &seven, code) == FFI_OK && ((Int)code)(1) == 71);
	stage = 2;
	while (stage < 3) sched_yield();
	// the same place, with something else in it
	T(shared(5) == 105);
	ffi_closure_free(o);
	return NULL;
}
// each has some at once, so none may get the place another has
enum { SOME = 10 };
static void *many(void *p) {
	int n = (int)(size_t)p;
	for (int i = 0; i < 40; i++) {
		void *code[SOME];
		int k[SOME], x = 3;
		ffi_closure *o[SOME];
		for (int j = 0; j < SOME; j++) {
			k[j] = n * 10000 + i * 100 + j;
			o[j] = ffi_closure_alloc(sizeof **o, &code[j]);
			T(o[j] && ffi_prep_closure_loc(o[j], &ci, add, &k[j], code[j]) == FFI_OK);
		}
		for (int j = 0; j < SOME; j++) {
			ffi_arg r;
			ffi_call(&ci, FFI_FN(code[j]), &r, (void *[]){ &x });
			T((int)r == k[j] + 3 && ((Int)code[j])(4) == k[j] + 4);
			ffi_closure_free(o[j]);
		}
	}
	return NULL;
}

int main(void) {
	void *code;
	T(ffi_prep_cif(&ci, FFI_DEFAULT_ABI, 1, &ffi_type_sint, ints) == FFI_OK);
	T(ffi_prep_cif(&cd, FFI_DEFAULT_ABI, 1, &ffi_type_double, doubles) == FFI_OK);
	// first, so all places in the table are new
	pthread_t u[8];
	for (int i = 0; i < 8; i++) T(!pthread_create(&u[i], NULL, many, (void *)(size_t)i));
	for (int i = 0; i < 8; i++) pthread_join(u[i], NULL);
	// more in all than there's room for functions, but few at once. Types take turns
	for (int i = 0; i < 5000; i++) {
		ffi_closure *o = ffi_closure_alloc(sizeof *o, &code);
		if (!o || ffi_prep_closure_loc(o, i & 1 ? &cd : &ci, i & 1 ? twice : add, &i, code) != FFI_OK) { T(!"5000"); break; }
		if (i & 1 ? ((double (*)(double))code)(i) != i * 2 : ((Int)code)(1) != i + 1) { T(!"result"); break; }
		ffi_closure_free(o);
	}
	// 300 at once
	static ffi_closure *all[300];
	static Int codes[300];
	static int nums[300];
	for (int i = 0; i < 300; i++) {
		all[i] = ffi_closure_alloc(sizeof(ffi_closure), &code);
		codes[i] = (Int)code;
		nums[i] = i * 10;
		T(all[i] && ffi_prep_closure_loc(all[i], &ci, add, &nums[i], code) == FFI_OK);
	}
	for (int i = 0; i < 300; i++) T(codes[i](1) == i * 10 + 1);
	for (int i = 0; i < 300; i++) ffi_closure_free(all[i]);

	pthread_t t;
	int seven = 7, hundred = 100;
	T(!pthread_create(&t, NULL, thread, NULL));
	ffi_closure *o = ffi_closure_alloc(sizeof *o, &code);
	T(o && ffi_prep_closure_loc(o, &ci, add, &seven, code) == FFI_OK);
	shared = (Int)code;
	stage = 1;
	while (stage < 2) sched_yield();
	T(ffi_prep_closure_loc(o, &ci, add, &hundred, code) == FFI_OK);
	stage = 3;
	pthread_join(t, NULL);

	// not from ffi_closure_alloc, or with another's address
	ffi_closure own = {0};
	T(ffi_prep_closure_loc(&own, &ci, add, &seven, &own) == FFI_BAD_ABI);
	T(ffi_prep_closure_loc(o, &ci, add, &seven, (void *)1) == FFI_BAD_ABI);
	// wasm has 1000 params at most
	static ffi_type *lots[1001];
	for (int i = 0; i < 1001; i++) lots[i] = &ffi_type_sint;
	ffi_cif c;
	T(ffi_prep_cif(&c, FFI_DEFAULT_ABI, 1001, &ffi_type_sint, lots) == FFI_BAD_TYPEDEF);
	T(ffi_prep_cif(&c, FFI_DEFAULT_ABI, 1000, &ffi_type_sint, lots) == FFI_OK);
	// varargs of a function in libc
	char s[50], *p = s;
	const char *f = "%d %.1f %s %lld", *w = "word";
	size_t n = sizeof s;
	int i = -3;
	double d = 2.5;
	long long l = 1LL << 40;
	ffi_arg r;
	ffi_type *v[] = { &ffi_type_pointer, &ffi_type_ulong, &ffi_type_pointer, &ffi_type_sint, &ffi_type_double, &ffi_type_pointer, &ffi_type_sint64 };
	T(ffi_prep_cif_var(&c, FFI_DEFAULT_ABI, 3, 7, &ffi_type_sint, v) == FFI_OK);
	ffi_call(&c, FFI_FN(snprintf), &r, (void *[]){ &p, &n, &f, &i, &d, &w, &l });
	T(!strcmp(s, "-3 2.5 word 1099511627776") && r == strlen(s));
	// wrong types only fail, & what isn't a function does too
	int one = 1;
	void *arg[] = { &one };
	r = 5;
	T(ffi_try_call(&ci, FFI_FN(abs), &r, arg) == FFI_OK && r == 1);
	r = 5;
	T(ffi_try_call(&ci, FFI_FN(free), &r, arg) == FFI_BAD_ARGTYPE && ffi_try_call(&ci, FFI_FN(strcmp), &r, arg) == FFI_BAD_ARGTYPE && r == 5);
	T(ffi_try_call(&ci, NULL, &r, arg) == FFI_BAD_ARGTYPE && ffi_try_call(&ci, FFI_FN(s), &r, arg) == FFI_BAD_ARGTYPE);
	puts(bad ? "bad" : "all right");
	return bad;
}

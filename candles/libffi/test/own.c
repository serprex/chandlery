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

// structs of one or two numbers are passed as those, unions as their largest member, & larger ones aren't
typedef struct { signed char c; double d; } Small;
typedef struct { float f[2]; } Two;
typedef struct { Two t; int i; } Big;
typedef union { short s; int i; float f; } Uni;
typedef struct { int kind; union { float f; double d; } u; } Tagged;
typedef union { Small s; long long l[2]; } Gap;
static Small small(int n, Small s, Two t) { return (Small){ s.c - n, s.d + t.f[0] * 10 + t.f[1] * 100 }; }
static Two two(Big b) { return (Two){ { b.t.f[1], b.t.f[0] + b.i } }; }
static Uni uni(Uni u) { u.i++; return u; }
static Tagged tagged(Tagged t, Uni u) { t.u.d += t.kind + u.i; return t; }
static int gap(Gap g) { return g.l[1] == 5 && g.l[0] == 1ll << 40; }
typedef struct { double d[4]; } Long;
static double four(Long l) { return l.d[0] + l.d[1] + l.d[2] + l.d[3]; }
static ffi_type *tsmall[] = { &ffi_type_sint8, &ffi_type_double, NULL }, *ttwo[] = { &ffi_type_float, &ffi_type_float, NULL };
static ffi_type fsmall = { 0, 0, FFI_TYPE_STRUCT, tsmall }, ftwo = { 0, 0, FFI_TYPE_STRUCT, ttwo };
static ffi_type *tbig[] = { &ftwo, &ffi_type_sint, NULL }, fbig = { 0, 0, FFI_TYPE_STRUCT, tbig };
static void onuni(ffi_cif *c, void *r, void **a, void *data) { (void)c; (void)data; *(Uni *)r = uni(*(Uni *)a[0]); }
static void ontagged(ffi_cif *c, void *r, void **a, void *data) { (void)c; (void)data; *(Tagged *)r = tagged(*(Tagged *)a[0], *(Uni *)a[1]); }
static void onsmall(ffi_cif *c, void *r, void **a, void *data) { (void)c; (void)data; *(Small *)r = small(*(int *)a[0], *(Small *)a[1], *(Two *)a[2]); }
static void ontwo(ffi_cif *c, void *r, void **a, void *data) { (void)c; (void)data; *(Two *)r = two(*(Big *)a[0]); }
// with only the largest member, as libffi's docs have it, or all, as ctypes does
static void unions(int all) {
	ffi_type *of[] = { &ffi_type_sint, NULL }, *od[] = { &ffi_type_double, NULL };
	ffi_type *ofs[] = { &ffi_type_sint16, &ffi_type_sint, &ffi_type_float, NULL }, *ods[] = { &ffi_type_float, &ffi_type_double, NULL };
	ffi_type fu = { 4, 4, FFI_TYPE_STRUCT, all ? ofs : of }, fd = { 8, 8, FFI_TYPE_STRUCT, all ? ods : od };
	ffi_type *ot[] = { &ffi_type_sint, &fd, NULL }, ft = { 0, 0, FFI_TYPE_STRUCT, ot };
	ffi_type *au[] = { &fu }, *at[] = { &ft, &fu };
	ffi_cif cu, ct;
	Uni u = { .i = 7 };
	Tagged t = { 1, { .d = 0.5 } };
	T(ffi_prep_cif(&cu, FFI_DEFAULT_ABI, 1, &fu, au) == FFI_OK && ffi_prep_cif(&ct, FFI_DEFAULT_ABI, 2, &ft, at) == FFI_OK);
	void *code[2];
	ffi_closure *o[2];
	for (int i = 0; i < 2; i++) T((o[i] = ffi_closure_alloc(sizeof **o, &code[i])));
	T(ffi_prep_closure_loc(o[0], &cu, onuni, NULL, code[0]) == FFI_OK && ffi_prep_closure_loc(o[1], &ct, ontagged, NULL, code[1]) == FFI_OK);
	for (int i = 0; i < 2; i++) {
		Uni ru = { 0 };
		Tagged rt = { 0 };
		T(ffi_try_call(&cu, i ? FFI_FN(code[0]) : FFI_FN(uni), &ru, (void *[]){ &u }) == FFI_OK && ru.i == 8);
		T(ffi_try_call(&ct, i ? FFI_FN(code[1]) : FFI_FN(tagged), &rt, (void *[]){ &t, &u }) == FFI_OK && rt.kind == 1 && rt.u.d == 8.5);
	}
	T(((Uni (*)(Uni))code[0])(u).i == 8 && ((Tagged (*)(Tagged, Uni))code[1])(t, u).u.d == 8.5);
	for (int i = 0; i < 2; i++) ffi_closure_free(o[i]);
	if (!all) return;
	// its largest member has a gap, so it's an address
	ffi_type *ol[] = { &ffi_type_sint64, &ffi_type_sint64, NULL }, fl = { 16, 8, FFI_TYPE_STRUCT, ol };
	ffi_type *og[] = { &fsmall, &fl, NULL }, fg = { 16, 8, FFI_TYPE_STRUCT, og }, *ag[] = { &fg };
	Gap g = { .l = { 1ll << 40, 5 } };
	ffi_arg r = 0;
	T(ffi_prep_cif(&cu, FFI_DEFAULT_ABI, 1, &ffi_type_sint, ag) == FFI_OK && ffi_try_call(&cu, FFI_FN(gap), &r, (void *[]){ &g }) == FFI_OK && r == 1);
}
static void structs(void) {
	ffi_cif cs, ct, cu;
	int n = 3;
	Small s = { -100, 0.5 }, rs = {0};
	Two t = { { 1, 2 } }, rt = {0};
	Big b = { { { 4, 5 } }, 6 };
	static ffi_type *as[] = { &ffi_type_sint, &fsmall, &ftwo }, *at[] = { &fbig };
	T(ffi_prep_cif(&cs, FFI_DEFAULT_ABI, 3, &fsmall, as) == FFI_OK && ffi_prep_cif(&ct, FFI_DEFAULT_ABI, 1, &ftwo, at) == FFI_OK);
	void *code[2];
	ffi_closure *o[2];
	for (int i = 0; i < 2; i++) T((o[i] = ffi_closure_alloc(sizeof **o, &code[i])));
	T(ffi_prep_closure_loc(o[0], &cs, onsmall, NULL, code[0]) == FFI_OK && ffi_prep_closure_loc(o[1], &ct, ontwo, NULL, code[1]) == FFI_OK);
	// C's own, then closures
	for (int i = 0; i < 2; i++) {
		memset(&rs, 0, sizeof rs);
		memset(&rt, 0, sizeof rt);
		ffi_call(&cs, i ? FFI_FN(code[0]) : FFI_FN(small), &rs, (void *[]){ &n, &s, &t });
		ffi_call(&ct, i ? FFI_FN(code[1]) : FFI_FN(two), &rt, (void *[]){ &b });
		T(rs.c == -103 && rs.d == 210.5 && rt.f[0] == 5 && rt.f[1] == 10);
	}
	rs = ((Small (*)(int, Small, Two))code[0])(n, s, t);
	rt = ((Two (*)(Big))code[1])(b);
	T(rs.c == -103 && rs.d == 210.5 && rt.f[0] == 5 && rt.f[1] == 10);
	// nothing takes the result
	ffi_call(&cs, FFI_FN(small), NULL, (void *[]){ &n, &s, &t });
	for (int i = 0; i < 2; i++) ffi_closure_free(o[i]);
	// ctypes says this of a struct with a long array: a pointer, but its real size
	static ffi_type *tl[] = { &ffi_type_pointer, NULL }, fl = { sizeof(Long), 8, FFI_TYPE_STRUCT, tl }, *al[] = { &fl };
	Long l = { { 1, 2, 3, 4 } };
	double sum;
	T(ffi_prep_cif(&cu, FFI_DEFAULT_ABI, 1, &ffi_type_double, al) == FFI_OK);
	ffi_call(&cu, FFI_FN(four), &sum, (void *[]){ &l });
	T(sum == 10);
}

int main(void) {
	void *code;
	structs();
	for (int i = 0; i < 2; i++) unions(i);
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

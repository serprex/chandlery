#include <u.h>
#include <libc.h>
typedef struct P P; struct P { int x, y; };
typedef struct Q Q; struct Q { int z; Lock; P; int x; };
int sum(P *p) { return p->x + p->y; }
int byval(P p) { return p.x * p.y; }
enum { Big = 0x80000000, Next, Small = 3, V = 1LL<<40 };
enum { Day = (vlong)24*3600 };
char *names[] = { ['%'] "percent", [3] = "three" };
P pts[] = { {.y 2, .x 1}, {3, 4} };
void unnamed(int, char *s) { print("%s\n", s); }
int n;
void h(void*, char *s) { print("note %s\n", s); n++; if(n == 2) noted(NDFLT); noted(NCONT); }
void pr(void *a) { print("shared %d\n", *(int*)a); *(int*)a = 9; rendezvous(a, 0); exits("child"); }
static two = 2, *ptwo = &two;
static twice(int a) { static calls; calls++; return a*two+calls; }
less(a, b) { return a-b; }
#define Show(n) print("n=%d\n", n)
#define By(op, n) i op= n
int nlab; jmp_buf lab[2];
void main(int argc, char **argv) {
	Q q; int i; Waitmsg *w; jmp_buf j; Rune *r;
	USED(argc); quotefmtinstall();
	q.x = 1; q.P.x = 5; q.y = 7; q.z = 0;
	print("%d %d %d\n", sum(&q), byval(q), q.x);
	print("%ux %ux %d %llx\n", Big, Next, 0xE+1, V);
	print("%d %lld\n", (int)sizeof(Day), 2440588*Day);
	print("%s %s %d %d\n", names['%'], names[3], pts[0].x, pts[1].y);
	unnamed(1, "un");
	Show(twice(5)+*ptwo); Show(less(9, 4)); Show(*"a");
	r = L"héλ";
	print("%S %d %C %g %e %.3f %q\n", r, runestrlen(r), L'λ', 1.5, 1e100, 3.14159, "a b");
	for(i = 1; i < argc; i++) print("[%s]", argv[i]);
	print("\n");
	if(open("/nope", OREAD) < 0) print("%r\n");
	if(rfork(RFPROC|RFFDG) == 0) exits("bye");
	w = wait(); print("%s\n", strchr(w->msg, ':')+2);
	i = 4; procfork(pr, &i, 0); rendezvous(&i, 0); print("%d\n", i); w = wait(); print("%s\n", strchr(w->msg, ':')+2);
	if((i = setjmp(j)) < 3) { print("jmp %d\n", i); longjmp(j, i+1); }
	if(setjmp(lab[nlab++]) == 0) longjmp(lab[0], 1);
	i = 5; By(+, 2); By(<<, 1); print("%d %d\n", nlab, i);
	print("%s", ctime(0));
	print("%d\n", (int)(time(0) > 1700000000));
	notify(h); alarm(10); if(sleep(1000) < 0) print("%r\n");
	alarm(10); sleep(1000); print("not here\n");
}

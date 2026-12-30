#include <u.h>
#include <libc.h>
#include <thread.h>
Channel *c, *d;
QLock q;
int sum;
void adder(void *v) {
	for(int i = 0; i < 100; i++){ qlock(&q); sum += recvul(c); qunlock(&q); }
	sendp(d, v);
}
void feeder(void*) { for(int i = 0; i < 400; i++) sendul(c, 1); sendp(d, nil); }
void runs(void *v) { procexecl(v, "/bin/echo", "echo", "from", "procexec", nil); }
void runslong(void *v) { procexecl(v, "/bin/sleep", "sleep", "60", nil); }
void bad(void *v) { procexecl(v, "/bin/nosuch", "nosuch", nil); print("%r\n"); }
void stuck(void*) { recvul(d); print("not killed\n"); }
void slow(void*) { char b[8]; int p[2]; pipe(p); print("%d", read(p[0], b, 8)); print(" %r\n"); sendp(d, nil); }
void threadmain(int, char**) {
	Channel *pc; Waitmsg *w; int i, id;
	c = chancreate(sizeof(ulong), 0); d = chancreate(sizeof(void*), 0); pc = chancreate(sizeof(ulong), 0);
	threadcreate(adder, nil, 8192); threadcreate(adder, nil, 8192); proccreate(adder, nil, 8192); proccreate(adder, nil, 8192);
	proccreate(feeder, nil, 8192);
	for(i = 0; i < 5; i++) recvp(d);
	print("sum %d\n", sum);
	id = proccreate(slow, nil, 8192); sleep(50); threadint(id); recvp(d);
	threadwaitchan();
	proccreate(runs, pc, 8192); id = recvul(pc); w = recvp(threadwaitchan()); print("%d '%s'\n", w->pid == id, w->msg);
	proccreate(bad, pc, 8192); id = recvul(pc); sleep(50); print("%d\n", id);
	// its pid comes when it starts, not when it ends
	proccreate(runslong, pc, 8192); id = recvul(pc); print("%d\n", postnote(PNPROC, id, "kill"));
	id = threadcreate(stuck, nil, 8192); yield(); threadkill(id); yield();
	threadexitsall("bye");
}

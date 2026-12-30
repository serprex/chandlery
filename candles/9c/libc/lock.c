// Locks are only held for a moment, so who can't have one tries again, & then sleeps in between
#include <u.h>
#include <libc.h>

long
ainc(long *p)
{
	return __builtin_atomic_add((_Atomic long*)p, 1) + 1;
}

long
adec(long *p)
{
	return __builtin_atomic_sub((_Atomic long*)p, 1) - 1;
}

int
_tas(int *p)
{
	return __builtin_atomic_swap((_Atomic int*)p, 1);
}

int
canlock(Lock *l)
{
	return _tas(&l->val) == 0;
}

void
lock(Lock *l)
{
	int i;

	for(i = 0; !canlock(l); i++)
		if(i >= 1000)
			sleep(1);
}

void
unlock(Lock *l)
{
	*(_Atomic int*)&l->val = 0;
}

// Those for vlong are in port/atomic64.c
long
agetl(Along *p)
{
	return *(_Atomic long*)&p->v;
}

void*
agetp(Aptr *p)
{
	return (void*)*(_Atomic long*)&p->v;
}

long
aswapl(Along *p, long v)
{
	return __builtin_atomic_swap((_Atomic long*)&p->v, v);
}

void*
aswapp(Aptr *p, void *v)
{
	return (void*)__builtin_atomic_swap((_Atomic long*)&p->v, (long)v);
}

long
aincl(Along *p, long d)
{
	return __builtin_atomic_add((_Atomic long*)&p->v, d) + d;
}

int
acasl(Along *p, long old, long new)
{
	return __builtin_atomic_cas((_Atomic long*)&p->v, &old, new);
}

int
acasp(Aptr *p, void *old, void *new)
{
	long o;

	o = (long)old;
	return __builtin_atomic_cas((_Atomic long*)&p->v, &o, (long)new);
}

// all of the above are in order already
void
coherence(void)
{
}

// Threads that take turns within a proc. Plan 9 has one process for them all, which changes stacks. wasm can't, so here each thread has a process
// of its own, & only the one whose turn it is runs. They share all but what rfork gives the one that calls it
#include <u.h>
#include <libc.h>
#include <thread.h>
#include "threadimpl.h"

_Thread_local Proc *_threadproc;

static void
gone(void)
{
	if(_threadexitsallstatus)
		_exits(_threadexitsallstatus);
}

// two that call it with the same tag wait for each other
static void
meet(void *tag)
{
	while(rendezvous(tag, 0) == (void*)~0)
		gone();
}

static void
unlinkproc(Proc *p)
{
	Proc **l;

	lock(&_threadpq.lock);
	for(l=&_threadpq.head; *l; l=&(*l)->next)
		if(*l == p){
			*l = p->next;
			if(*l == nil)
				_threadpq.tail = l;
			break;
		}
	unlock(&_threadpq.lock);
}

static void
unlinkthread(Proc *p, Thread *t)
{
	Thread **l;

	for(l=&p->threads.head; *l; l=&(*l)->nextt)
		if(*l == t){
			*l = t->nextt;
			if(*l == nil)
				p->threads.tail = l;
			p->nthreads--;
			break;
		}
}

// The next of p's that can run, once there is one. nil if p has none left
static Thread*
runthread(Proc *p)
{
	Thread *t;
	Tqueue *q;

	if(p->nthreads == 0)
		return nil;
	q = &p->ready;
	lock(&p->readylock);
	if(q->head == nil){
		q->asleep = 1;
		unlock(&p->readylock);
		meet(q);
		/* lock picked up from _threadready */
	}
	t = q->head;
	q->head = t->next;
	unlock(&p->readylock);
	t->state = Running;
	t->nextstate = Ready;
	p->thread = t;
	return t;
}

void
_threadready(Thread *t)
{
	Tqueue *q;

	assert(t->state == Ready);
	q = &t->proc->ready;
	lock(&t->proc->readylock);
	t->next = nil;
	if(q->head==nil)
		q->head = t;
	else
		*q->tail = t;
	q->tail = &t->next;
	if(q->asleep){
		q->asleep = 0;
		/* lock passes to runthread */
		meet(q);
	}else
		unlock(&t->proc->readylock);
}

// What the process of a thread that ended does. p's first one stays, as whoever started the program waits for it
static void
leave(Proc *p, int last)
{
	char s[ERRMAX];
	int first;

	first = p->first == getpid();
	if(last){
		unlinkproc(p);
		if(p->first != 0 && !first)
			meet(&p->first);
	}else if(first){
		meet(&p->first);
		last = 1;
	}
	if(!last)
		_exits(nil);
	if(p->first != 0 && !first)
		_exits(nil);	/* the first one frees p */
	utfecpy(s, s+sizeof s, p->exitstr);
	free(p);
	_exits(s);
}

void
_sched(void)
{
	Proc *p, *np;
	Thread *t, *n;

	p = _threadgetproc();
	t = p->thread;
	gone();
	lock(&p->lock);
	if(!t->moribund){
		if(p->needexec){
			t->ret = _schedexec(&p->exec);
			p->needexec = 0;
		}
		if((np = p->newproc) != nil){
			n = np->threads.head;
			if(n->moribund){
				unlinkproc(np);
				unlinkthread(np, n);
				free(n->cmdname);
				free(n);
				free(np);
				p->newproc = nil;
			}else if(_schedfork(np) != -1)
				p->newproc = nil;
		}
		t->state = t->nextstate;
		if(t->state == Ready)
			_threadready(t);
		unlock(&p->lock);
		n = runthread(p);
		if(n != t){
			meet(&n->turn);
			meet(&t->turn);
		}
		gone();
		if(!t->moribund)
			return;
		/* somebody killed it */
		lock(&p->lock);
	}
	t->state = Dead;
	unlinkthread(p, t);
	unlock(&p->lock);
	if(t->inrendez){
		_threadflagrendez(t);
		_threadbreakrendez();
	}
	free(t->cmdname);
	free(t);
	n = runthread(p);
	if(n != nil)
		meet(&n->turn);
	leave(p, n == nil);
}

// the process of a thread starts here
static void
start(void *v)
{
	Thread *t;

	t = v;
	_threadproc = t->proc;
	t->pid = getpid();
	if(t->proc->pid == -1){
		t->proc->pid = t->pid;
		runthread(t->proc);
	}else
		meet(&t->turn);
	gone();
	if(t->moribund)
		_sched();
	t->f(t->arg);
	threadexits(nil);
}

// one more in this proc
void
_threadstart(Thread *t)
{
	if(procfork(start, t, RFNOWAIT) < 0)
		sysfatal("can't start a thread: %r");
}

int
_schedfork(Proc *p)
{
	return procfork(start, p->threads.head, RFNOWAIT|p->rforkflag);
}

// the program's first proc
void
_schedinit(Proc *p)
{
	p->first = getpid();
	start(p->threads.head);
}

void
yield(void)
{
	_sched();
}

void
needstack(int)
{
}

// procfork(f, arg, flags) starts a process that runs f(arg) in this memory, on a stack of its own. It's what rfork(RFPROC|RFMEM) is for.
// The flags are rfork's, where RFPROC & RFMEM can be left out. When f returns the process ends
#include <u.h>
#include <libc.h>
#include "sys.h"

enum {
	Stack	= 256*1024,
};

// what each has: this, its thread-local data, & its stack
typedef struct Proc Proc;
struct Proc {
	Proc	*next;
	int	used;
	int	pid;
	void	(*f)(void*);
	void	*arg;
	Notes	notes;		// what the one that made it has
	char	msg[ERRMAX];	// what it says at its end
};

int	_threadnew(void*, void*, void*, void*, void*, int*, int);
extern char __tls_image[], __tls_filled[], __tls_size[], __tls_align[];	// their addresses are what they say, see link.wa

static Proc *procs;
static Lock procslock;
static _Thread_local Proc *self;

// Another can have the stack once used is 0, so what's said isn't there, & nothing is after that but the call
static void
ends(char *s)
{
	Proc *p;
	int n;

	p = self;
	if(p == nil)
		return;
	utfecpy(p->msg, p->msg+sizeof p->msg, s);
	n = strlen(p->msg);
	p->used = 0;
	sys_exits(p->msg, n);
}

static void
starts(void *v)
{
	self = v;
	_notes = self->notes;
	_notes.busy = 0;
	self->f(self->arg);
	_exits(nil);
}

int
procfork(void (*f)(void*), void *arg, int flags)
{
	Proc *p;
	char *tls, *low;
	ulong align, size;
	int pid;

	_onexits = ends;
	align = (ulong)__tls_align < 16? 16: (ulong)__tls_align;
	size = ((ulong)__tls_size + align-1) & ~(align-1);
	lock(&procslock);
	for(p = procs; p != nil && p->used; p = p->next)
		;
	if(p == nil){
		p = malloc(sizeof *p + align + size + Stack);
		if(p == nil){
			unlock(&procslock);
			return -1;
		}
		p->next = procs;
		procs = p;
	}
	p->used = 1;
	unlock(&procslock);
	p->f = f;
	p->arg = arg;
	p->notes = _notes;
	tls = (char*)(((ulong)(p+1) + align-1) & ~(align-1));
	memmove(tls, __tls_image, (ulong)__tls_filled);
	memset(tls + (ulong)__tls_filled, 0, (ulong)__tls_size - (ulong)__tls_filled);
	low = tls + size;
	if(_threadnew(starts, p, low + Stack, low, tls, &pid, flags|RFPROC)){
		p->used = 0;
		return -1;
	}
	p->pid = pid;
	return pid;
}

// The process pid has run another program since, so its stack here is free
void
_procgone(int pid)
{
	Proc *p;

	lock(&procslock);
	for(p = procs; p != nil; p = p->next)
		if(p->used && p->pid == pid)
			p->used = 0;
	unlock(&procslock);
}

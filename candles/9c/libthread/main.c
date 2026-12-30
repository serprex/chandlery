// Starts the first proc, & runs programs for procexec
#include <u.h>
#include <libc.h>
#include <thread.h>
#include "threadimpl.h"

extern void (*_sysfatal)(char*, va_list);
extern void (*__assert)(char*);

int	mainstacksize;

static int mainargc;

static void
mainlauncher(void *arg)
{
	threadmain(mainargc, arg);
	threadexits("threadmain");
}

void
main(int argc, char **argv)
{
	rfork(RFREND);
	_qlockinit(_threadrendezvous);
	_sysfatal = _threadsysfatal;
	__assert = _threadassert;
	notify(_threadnote);
	mainargc = argc;
	_schedinit(_newproc(mainlauncher, argv, 8*1024, "threadmain", 0, 0));
}

static void
efork(void *v)
{
	Execargs *e;
	char buf[ERRMAX];

	e = v;
	close(e->fd[0]);
	exec(e->prog, e->args);
	rerrstr(buf, sizeof buf);
	if(buf[0]=='\0')
		strcpy(buf, "exec failed");
	write(e->fd[1], buf, strlen(buf));
	_exits(buf);
}

int
_schedexec(Execargs *e)
{
	return procfork(efork, e, RFREND|RFNOTEG|RFFDG|(_threadwaitchan == nil? RFNOWAIT: 0));
}

void
_schedexecwait(void)
{
	int pid;
	Channel *c;
	Waitmsg *w;

	pid = _threadgetproc()->thread->ret;
	_procgone(pid);		/* exec worked, so it doesn't use our memory */
	rfork(RFCFDG);
	while((w = wait()) != nil && w->pid != pid)
		free(w);
	if(w != nil){
		if((c = _threadwaitchan) != nil)
			sendp(c, w);
		else
			free(w);
	}
	threadexits("procexec");
}

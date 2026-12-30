// The calls. A note is kept by the system till it's asked for, so what notify was given runs when a call ends. A loop that makes no calls sees it late
#include <u.h>
#include <libc.h>
#include "sys.h"

_Thread_local Notes _notes;
void (*_onexits)(char*);

// runs f for each note that waits
static void
take(void)
{
	char s[ERRMAX], e[ERRMAX];
	int r;

	while(_notes.f != nil && !_notes.busy){
		s[0] = 0;
		sys_sigtake(s, sizeof s);
		if(s[0] == 0)
			return;
		// f can make calls, & the call before this may have failed
		e[0] = 0;
		sys_errstr("", 0, e, sizeof e);
		_notes.busy = 1;
		r = setjmp(_notes.back);
		if(r == 0){
			_notes.f(nil, s);
			r = 1 + NDFLT;	// it has to call noted
		}
		_notes.busy = 0;
		if(r == 1 + NDFLT)
			_exits(s);
		sys_errstr(e, strlen(e), s, sizeof s);
	}
}

static int
done(int e)
{
	if(_notes.f != nil)
		take();
	return e? -1: 0;
}

int
notify(void (*f)(void*, char*))
{
	_notes.f = f;
	return done(sys_notify(f != nil));
}

int
noted(int v)
{
	if(_notes.busy)
		longjmp(_notes.back, 1 + v);
	return -1;
}

void
notejmp(void*, jmp_buf j, int r)
{
	_notes.busy = 0;
	longjmp(j, r);
}

int
errstr(char *s, uint n)
{
	char new[ERRMAX];

	utfecpy(new, new+sizeof new, s);
	return done(sys_errstr(new, strlen(new), s, n));
}

int
open(char *s, int mode)
{
	int fd;

	return done(sys_open(s, strlen(s), mode, &fd)) < 0? -1: fd;
}

int
create(char *s, int mode, ulong perm)
{
	int fd;

	return done(sys_create(s, strlen(s), mode, perm, &fd)) < 0? -1: fd;
}

int
close(int fd)
{
	return done(sys_close(fd));
}

long
pread(int fd, void *p, long n, vlong off)
{
	long r;

	return done(sys_pread(fd, p, n, off, &r)) < 0? -1: r;
}

long
pwrite(int fd, void *p, long n, vlong off)
{
	long r;

	return done(sys_pwrite(fd, p, n, off, &r)) < 0? -1: r;
}

vlong
seek(int fd, vlong off, int how)
{
	vlong r;

	return done(sys_seek(fd, off, how, &r)) < 0? -1: r;
}

int
dup(int fd, int to)
{
	int r;

	return done(sys_dup(fd, to, &r)) < 0? -1: r;
}

int
pipe(int *fd)
{
	return done(sys_pipe(fd));
}

int
fd2path(int fd, char *s, int n)
{
	return done(sys_fd2path(fd, s, n));
}

int
chdir(char *s)
{
	return done(sys_chdir(s, strlen(s)));
}

int
remove(char *s)
{
	return done(sys_remove(s, strlen(s)));
}

int
stat(char *s, uchar *p, int n)
{
	int r;

	return done(sys_stat(s, strlen(s), p, n, &r)) < 0? -1: r;
}

int
fstat(int fd, uchar *p, int n)
{
	int r;

	return done(sys_fstat(fd, p, n, &r)) < 0? -1: r;
}

int
wstat(char *s, uchar *p, int n)
{
	return done(sys_wstat(s, strlen(s), p, n)) < 0? -1: n;
}

int
fwstat(int fd, uchar *p, int n)
{
	return done(sys_fwstat(fd, p, n)) < 0? -1: n;
}

int
rfork(int flags)
{
	int pid;

	if(!(flags & RFPROC))
		return done(sys_rfork(flags));
	return done(sys_fork(&pid, flags)) < 0? -1: pid;
}

// gives the name & each arg, with a 0 after each
int
exec(char *s, char **argv)
{
	char *p, *q;
	int i, n;

	n = 0;
	for(i = 0; argv[i] != nil; i++)
		n += strlen(argv[i]) + 1;
	p = malloc(n + 1);
	if(p == nil)
		return -1;
	q = p;
	for(i = 0; argv[i] != nil; i++){
		strcpy(q, argv[i]);
		q += strlen(q) + 1;
	}
	n = sys_exec(s, strlen(s), p, n);
	free(p);
	return done(n);
}

void
_exits(char *s)
{
	if(s == nil)
		s = "";
	if(_onexits != nil)
		_onexits(s);
	sys_exits(s, strlen(s));
	__asm__(void, "unreachable");
}

int
await(char *s, int n)
{
	int r;

	return done(sys_await(s, n, &r)) < 0? -1: r;
}

int
sleep(long ms)
{
	return done(sys_sleep(ms));
}

long
alarm(ulong ms)
{
	long left;

	return done(sys_alarm(ms, &left)) < 0? -1: left;
}

void*
rendezvous(void *tag, void *v)
{
	void *r;

	return done(sys_rendezvous(tag, v, &r)) < 0? (void*)~0: r;
}

int
bind(char *new, char *old, int flags)
{
	return done(sys_bind(new, strlen(new), old, strlen(old), flags));
}

int
mount(int fd, int afd, char *old, int flags, char *spec)
{
	return done(sys_mount(fd, afd, old, strlen(old), flags, spec, strlen(spec)));
}

int
unmount(char *new, char *old)
{
	return done(sys_unmount(new, new == nil? 0: strlen(new), old, strlen(old)));
}

int
fauth(int fd, char *spec)
{
	int r;

	return done(sys_fauth(fd, spec, strlen(spec), &r)) < 0? -1: r;
}

vlong
nsec(void)
{
	vlong t;

	return sys_clock(0, 1, &t)? 0: t;
}

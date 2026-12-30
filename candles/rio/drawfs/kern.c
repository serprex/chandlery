/*
 * The rest of the kernel that the files from 9front call: errors, channels, & memory
 */
#include "u.h"
#include "../port/lib.h"
#include "../port/error.h"

_Thread_local Proc	*up;
char	*eve;
ulong	kerndate;
Mach	mach;

char Ebadarg[] = "bad arg in system call";
char Ebadctl[] = "bad process or channel control request";
char Ebadusefd[] = "inappropriate use of fd";
char Ecmdargs[] = "wrong #args in control message";
char Egreg[] = "jmk added reentrancy for threads";
char Einuse[] = "device or object already in use";
char Eisdir[] = "file is a directory";
char Enochild[] = "no living children";
char Enodev[] = "no free devices";
char Enomem[] = "kernel allocate failed";
char Enonexist[] = "file does not exist";
char Enotdir[] = "not a directory";
char Eperm[] = "permission denied";
char Eshort[] = "i/o count too small";
char Ewait[] = "has to wait";

_Noreturn void
nexterror(void)
{
	if(up->nerrlab == 0)
		panic("error outside of waserror: %s", up->errstr);
	longjmp(up->errlab[--up->nerrlab], 1);
}

_Noreturn void
error(char *s)
{
	if(s != Ewait && s != up->errbuf){
		utfecpy(up->errbuf, up->errbuf+ERRMAX, s);
		s = up->errbuf;
	}
	up->errstr = s;
	nexterror();
}

_Noreturn void
panic(char *f, ...)
{
	char s[ERRMAX];
	va_list a;

	va_start(a, f);
	vsnprint(s, sizeof s, f, a);
	va_end(a);
	sysfatal("panic: %s", s);
}

void
kstrcpy(char *s, char *t, int n)
{
	utfecpy(s, s+n, t);
}

/* p is up from now on */
void
enter(Proc *p)
{
	memset(p, 0, sizeof *p);
	p->user = eve;
	p->errstr = p->errbuf;
	up = p;
}

void*
smalloc(ulong n)
{
	void *p;

	p = mallocz(n, 1);
	if(p == nil)
		sysfatal("out of memory");
	return p;
}

Path*
newpath(char *s)
{
	Path *p;

	p = smalloc(sizeof *p + strlen(s) + 1);
	p->s = (char*)(p+1);
	strcpy(p->s, s);
	return p;
}

Chan*
newchan(void)
{
	Chan *c;

	c = smalloc(sizeof *c);
	incref(c);
	return c;
}

void
cclose(Chan *c)
{
	if(decref(c) != 0)
		return;
	if(!waserror()){
		devtab[c->type]->close(c);
		poperror();
	}
	free(c->path);
	free(c);
}

void
isdir(Chan *c)
{
	if(!(c->qid.type & QTDIR))
		error(Enotdir);
}

int
openmode(ulong m)
{
	m &= ~(OTRUNC|OCEXEC|ORCLOSE);
	if(m > OEXEC)
		error(Ebadarg);
	return m == OEXEC? OREAD: m;
}

int
readstr(ulong off, char *buf, ulong n, char *s)
{
	ulong size;

	size = strlen(s);
	if(off >= size)
		return 0;
	if(n > size - off)
		n = size - off;
	memmove(buf, s+off, n);
	return n;
}

/* no device has these */
Block*
allocb(int)
{
	error(Eperm);
}

void
freeb(Block*)
{
}

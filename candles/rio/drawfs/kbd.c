/*
 * /dev/kbd, as kbd(8) has it: messages that each end in a 0
 *	cR	R was typed
 *	kR..	a key went down, & these are all that are
 *	KR..	one went up, & these still are
 */
#include "u.h"
#include "../port/lib.h"
#include "../port/error.h"
#include <keyboard.h>

enum
{
	Ekey	= 1,		/* as in screen.c */
	Etext,

	Lctl	= 29,		/* Linux's numbers for some keys */
	Rctl	= 97,
};

/* What a key is with no shift, by Linux's number for it. What's typed with it comes as text, as only the host knows the keymap */
static Rune keys[128] = {
	0, Kesc, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', Kbs, '\t',
	'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n', Kctl, 'a', 's',
	'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`', Kshift, '\\', 'z', 'x', 'c', 'v',
	'b', 'n', 'm', ',', '.', '/', Kshift, '*', Kalt, ' ', Kcaps, KF|1, KF|2, KF|3, KF|4, KF|5,
	KF|6, KF|7, KF|8, KF|9, KF|10, Knum, Kscroll, '7', '8', '9', '-', '4', '5', '6', '+', '1',
	'2', '3', '0', '.', 0, 0, '\\', KF|11, KF|12, 0, 0, 0, 0, 0, 0, 0,
	'\n', Kctl, '/', Kprint, Kaltgr, 0, Khome, Kup, Kpgup, Kleft, Kright, Kend, Kdown, Kpgdown, Kins, Kdel,
	0, Kmute, Kvoldn, Kvolup, 0, '=', 0, Kbreak, 0, 0, 0, 0, 0, Kmod4, Kmod4, 0,
};

static uchar	down[nelem(keys)];
static char	queue[4096];		/* messages nobody has read */
static int	nqueue;
static Rendez	readr;
static Lock	kopen;

/* It isn't kept while nobody has the file open. If there's no room it's lost, but for "up", as a program would think the key's still down */
static void
put(char *s, int n)
{
	if(!kopen.val || nqueue + n > sizeof queue - (s[0] == 'K'? 0: 512) || nqueue + n > sizeof queue)
		return;
	memmove(queue+nqueue, s, n);
	nqueue += n;
	wakeup(&readr);
}

static void
putdown(int c)
{
	char s[1 + nelem(keys)*UTFmax + 1];
	int i, n;

	n = 1;
	s[0] = c;
	for(i = 0; i < nelem(keys); i++)
		if(down[i])
			n += runetochar(s+n, &keys[i]);
	s[n++] = 0;
	put(s, n);
}

static void
putchar(Rune r)
{
	char s[1 + UTFmax + 1];
	int n;

	s[0] = 'c';
	n = 1 + runetochar(s+1, &r);
	s[n++] = 0;
	put(s, n);
}

void
kbdevent(int *e)
{
	Rune r;

	if(e[0] == Etext){
		if(e[2] >= ' ' && e[2] != 0x7f)
			putchar(e[2]);
		return;
	}
	if(e[0] != Ekey || (uint)e[1] >= nelem(keys) || (r = keys[e[1]]) == 0)
		return;
	if(e[2] != 2){
		down[e[1]] = e[2];
		putdown(e[2]? 'k': 'K');
	}
	if(e[2] == 0)
		return;
	if((down[Lctl] || down[Rctl]) && r >= '@' && r < 0x7f)
		putchar(r & 0x1f);
	else if(r < ' ' || r == Kdel || (r >= KF && r != Kshift && r != Kctl && r != Kalt && r != Kaltgr && r != Kmod4 && r != Kcaps && r != Knum))
		putchar(r);
}

enum { Qdir, Qkbd };

static Dirtab kbdtab[] = {
	".",	{Qdir, 0, QTDIR},	0,	DMDIR|0555,
	"kbd",	{Qkbd},	0,	0444,
};

static Chan*
kbdattach(char *spec)
{
	return devattach('b', spec);
}

static Walkqid*
kbdwalk(Chan *c, Chan *nc, char **name, int nname)
{
	return devwalk(c, nc, name, nname, kbdtab, nelem(kbdtab), devgen);
}

static int
kbdstat(Chan *c, uchar *p, int n)
{
	return devstat(c, p, n, kbdtab, nelem(kbdtab), devgen);
}

static Chan*
kbdopen(Chan *c, int mode)
{
	if(c->qid.path == Qkbd){
		if(!canlock(&kopen))
			error(Einuse);
		nqueue = 0;
	}
	if(waserror()){
		if(c->qid.path == Qkbd)
			unlock(&kopen);
		nexterror();
	}
	c = devopen(c, mode, kbdtab, nelem(kbdtab), devgen);
	poperror();
	return c;
}

static void
kbdclose(Chan *c)
{
	if((c->flag & COPEN) && c->qid.path == Qkbd)
		unlock(&kopen);
}

static int
some(void*)
{
	return nqueue > 0;
}

/* as many whole messages as there's room for */
static long
kbdread(Chan *c, void *p, long n, vlong)
{
	int i, k;

	if(c->qid.type & QTDIR)
		return devdirread(c, p, n, kbdtab, nelem(kbdtab), devgen);
	sleep(&readr, some, nil);
	for(i = k = 0; i < nqueue && i < n; i++)
		if(queue[i] == 0)
			k = i+1;
	if(k == 0)
		error(Eshort);
	memmove(p, queue, k);
	nqueue -= k;
	memmove(queue, queue+k, nqueue);
	return k;
}

static long
kbdwrite(Chan*, void*, long, vlong)
{
	error(Eperm);
}

Dev kbddevtab = {
	'b',
	"kbd",

	devreset,
	devinit,
	devshutdown,
	kbdattach,
	kbdwalk,
	kbdstat,
	kbdopen,
	devcreate,
	kbdclose,
	kbdread,
	devbread,
	kbdwrite,
	devbwrite,
	devremove,
	devwstat,
};

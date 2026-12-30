/*
 * drawfs [-s 'W H'] [-m MTPT] [-S NAME]: Plan 9's screen as a file server
 *
 * It has the kernel's /dev/draw, /dev/winname, /dev/mouse, /dev/cursor, & /dev/kbd, & mounts them on /dev. The first ones are 9front's
 * devdraw.c & devmouse.c as they are. lib.h & kern.c have what those want of a kernel, & this turns 9P into calls of theirs
 */
#include "u.h"
#include "../port/lib.h"
#include "../port/error.h"
#define	Image	IMAGE
#include <draw.h>
#include <memdraw.h>
#include <cursor.h>
#include "screen.h"
/* it has some of the kernel's names for its own */
#define	Cmdbuf	Cmdbuf9
#define	Cmdtab	Cmdtab9
#define	parsecmd	parsecmd9
#define	lookupcmd	lookupcmd9
#define	readstr	readstr9
#include <9p.h>

Dev *devtab[] = {
	&drawdevtab,
	&mousedevtab,
	&kbddevtab,
	nil,
};

Conf conf = { 1 };

/* requests that wait, by aux. They're done again after a wakeup */
static Req	*waits;
static int	woke;

void
ksleep(Rendez*, int (*f)(void*), void *a)
{
	if(!f(a))
		error(Ewait);
}

void
wakeup(Rendez*)
{
	woke = 1;
}

/* its qids are the devices' own, with the device's place above */
static Qid
qidof(Chan *c)
{
	Qid q;

	q = c->qid;
	q.path |= (uvlong)(c->type+1) << 32;
	return q;
}

/* a dir's data is that of all devices' top dirs, one after another. A fid at the top has no Chan */
static long
topread(uchar *p, long n)
{
	Chan *c;
	long k, m;
	int i;

	m = 0;
	for(i = 0; devtab[i] != nil; i++){
		c = devtab[i]->attach("");
		while((k = devtab[i]->read(c, p+m, n-m, 0)) > 0)
			m += k;
		cclose(c);
	}
	return m;
}

/* does r, & answers it unless it has to wait. Gives 0 then */
static int
does(Req *r)
{
	Proc p, *was;
	Chan *c;
	Dir *d;
	uchar st[512];
	long n;

	was = up;
	enter(&p);
	c = r->fid->aux;
	if(waserror()){
		up = was;
		if(p.errstr == Ewait)
			return 0;
		respond(r, p.errstr);
		return 1;
	}
	switch(r->ifcall.type){
	case Topen:
		if(c != nil){
			c = devtab[c->type]->open(c, r->ifcall.mode);
			r->fid->aux = c;
			r->ofcall.qid = qidof(c);
			r->ofcall.iounit = 0;
		}
		break;
	case Tread:
		if(c == nil){
			if(r->ifcall.offset == 0)
				r->ofcall.count = topread((uchar*)r->ofcall.data, r->ifcall.count);
			else
				r->ofcall.count = 0;
			break;
		}
		if((c->qid.type & QTDIR) && r->ifcall.offset == 0)
			c->dri = 0;
		r->ofcall.count = devtab[c->type]->read(c, r->ofcall.data, r->ifcall.count, r->ifcall.offset);
		break;
	case Twrite:
		r->ofcall.count = devtab[c->type]->write(c, r->ifcall.data, r->ifcall.count, r->ifcall.offset);
		/* a program can move the mouse */
		arrowmoved();
		break;
	case Tstat:
		if(c == nil){
			r->d.name = estrdup9p("/");
			r->d.uid = estrdup9p(eve);
			r->d.gid = estrdup9p(eve);
			r->d.muid = estrdup9p(eve);
			r->d.qid = r->fid->qid;
			r->d.mode = DMDIR|0555;
			break;
		}
		n = devtab[c->type]->stat(c, st, sizeof st);
		d = smalloc(sizeof *d + n);
		convM2D(st, n, d, (char*)(d+1));
		r->d = *d;
		r->d.qid = qidof(c);
		r->d.name = estrdup9p(d->name);
		r->d.uid = estrdup9p(d->uid);
		r->d.gid = estrdup9p(d->gid);
		r->d.muid = estrdup9p(d->muid);
		free(d);
		break;
	}
	poperror();
	up = was;
	respond(r, nil);
	return 1;
}

/* goes on with those that waited for what just happened */
static void
again(void)
{
	Req **l, *r;

	while(woke){
		woke = 0;
		for(l = &waits; (r = *l) != nil; ){
			*l = r->aux;
			if(!does(r)){
				*l = r;
				l = (Req**)&r->aux;
			}
		}
	}
}

static void
fsreq(Req *r)
{
	Req **l;

	qlock(&big);
	if(!does(r)){
		/* the first to ask is the first to get it */
		for(l = &waits; *l != nil; l = (Req**)&(*l)->aux)
			;
		r->aux = nil;
		*l = r;
	}
	again();
	qunlock(&big);
}

static void
fsflush(Req *r)
{
	Req **l, *o;

	qlock(&big);
	for(l = &waits; (o = *l) != nil; l = (Req**)&o->aux)
		if(o == r->oldreq){
			*l = o->aux;
			respond(o, "interrupted");
			break;
		}
	qunlock(&big);
	respond(r, nil);
}

static void
fsattach(Req *r)
{
	r->fid->aux = nil;
	r->ofcall.qid = (Qid){0, 0, QTDIR};
	r->fid->qid = r->ofcall.qid;
	respond(r, nil);
}

static char*
fsclone(Fid *old, Fid *new)
{
	new->aux = old->aux;
	if(new->aux != nil)
		incref(new->aux);
	return nil;
}

/* name in dir c, or nil */
static Chan*
walk(Chan *c, char *name)
{
	Walkqid *q;
	Chan *nc;

	nc = nil;
	q = devtab[c->type]->walk(c, nil, &name, 1);
	if(q != nil){
		nc = q->clone;
		nc->type = c->type;
		free(q);
	}
	return nc;
}

static char*
fswalk1(Fid *f, char *name, Qid *q)
{
	static char err[ERRMAX];
	Proc p;
	Chan *c, *nc;
	int i;

	c = f->aux;
	if(c == nil && strcmp(name, "..") == 0){
		*q = f->qid;
		return nil;
	}
	qlock(&big);
	enter(&p);
	if(waserror()){
		up = nil;
		strcpy(err, p.errstr);
		qunlock(&big);
		return err;
	}
	nc = nil;
	if(c != nil){
		nc = walk(c, name);
		if(nc != nil && strcmp(name, "..") == 0 && nc->qid.path == 0){
			cclose(nc);
			cclose(c);
			f->aux = nil;
			*q = (Qid){0, 0, QTDIR};
			goto Done;
		}
	}else
		for(i = 0; nc == nil && devtab[i] != nil; i++){
			c = devtab[i]->attach("");
			nc = walk(c, name);
			cclose(c);
		}
	if(nc == nil)
		error(Enonexist);
	if(f->aux != nil)
		cclose(f->aux);
	f->aux = nc;
	*q = qidof(nc);
Done:
	poperror();
	up = nil;
	qunlock(&big);
	return nil;
}

static void
fsdestroyfid(Fid *f)
{
	Proc p, *was;

	if(f->aux == nil)
		return;
	/* respond, which does has called, can get here */
	was = up;
	if(was == nil)
		qlock(&big);
	enter(&p);
	cclose(f->aux);
	f->aux = nil;
	up = was;
	if(was == nil){
		again();
		qunlock(&big);
	}
}

/* the last to have it mounted is gone, so the console is back */
static void
fsend(Srv*)
{
	postnote(PNGROUP, getpid(), "kill");
	exits(nil);
}

static Srv fs = {
	.attach =	fsattach,
	.walk1 =	fswalk1,
	.clone =	fsclone,
	.open =		fsreq,
	.read =		fsreq,
	.write =	fsreq,
	.stat =		fsreq,
	.flush =	fsflush,
	.destroyfid =	fsdestroyfid,
	.end =		fsend,
	.msize =	32*1024,
};

static void
eventproc(void*)
{
	int e[4*64], i, n;

	while((n = read(screenfd, e, sizeof e)) > 0){
		qlock(&big);
		for(i = 0; i < n/4; i += 4)
			if(!screenevent(e+i))
				kbdevent(e+i);
		again();
		qunlock(&big);
	}
	sysfatal("can't read the screen: %r");
}

static void
start(Srv*)
{
	if(procfork(screenproc, nil, 0) < 0 || procfork(eventproc, nil, 0) < 0)
		sysfatal("procfork: %r");
}

static void
usage(void)
{
	fprint(2, "usage: drawfs [-s 'width height'] [-m mtpt] [-S srvname]\n");
	exits("usage");
}

void
main(int argc, char **argv)
{
	char *size, *mtpt, *name;
	Proc p;
	int i;

	size = nil;
	name = nil;
	mtpt = "/dev";
	ARGBEGIN{
	case 's':
		size = EARGF(usage());
		break;
	case 'm':
		mtpt = EARGF(usage());
		break;
	case 'S':
		name = EARGF(usage());
		break;
	case 'D':
		chatty9p++;
		break;
	default:
		usage();
	}ARGEND
	if(argc != 0)
		usage();

	eve = getuser();
	screeninit(size);
	qlock(&big);
	enter(&p);
	for(i = 0; devtab[i] != nil; i++){
		devtab[i]->reset();
		devtab[i]->init();
	}
	/* has devdraw.c take the screen */
	cclose(drawdevtab.attach(""));
	up = nil;
	qunlock(&big);

	fs.start = start;
	postmountsrv(&fs, name, mtpt, MBEFORE);
	exits(nil);
}

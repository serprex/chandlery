/*
 * The screen as devdraw.c wants it, & keys & the mouse, all by p9's #v. See layers/p9/screen.wa in waxos
 */
#include "u.h"
#include "../port/lib.h"
#include "../port/error.h"
#define	Image	IMAGE
#include <draw.h>
#include <memdraw.h>
#include <cursor.h>
#include "screen.h"

/* events, as in layers/os/layout.wa */
enum
{
	Ekey = 1,	/* code is Linux's number for it, & value 0 up, 1 down, or 2 repeated */
	Etext,
	Emove,
	Eturn,
	Ebutton,
	Ewheel,
	Edraw = 8,
};

typedef struct Iovec Iovec;
struct Iovec
{
	void	*p;
	int	n;
};
static _Import("plan9", "screen_put") int sys_put(int, Iovec*, int, int, int, int, int, int);

int	screenfd;
QLock	big;
Memimage	*gscreen;
static uchar	*shown;		/* the picture with the arrow on it, which is what's put */
static Rectangle	dirty;		/* what of it isn't put yet */
static Rendez	dirtyr;
static Rectangle	arrowr;	/* where the arrow was last time */
extern Cursor	cursor;

/* size is "W H", or nil for that of the window */
void
screeninit(char *size)
{
	char s[128], *f[8];
	int ctl, n, w, h;

	if((ctl = open("#v/ctl", ORDWR)) < 0)
		sysfatal("can't open #v/ctl: %r");
	if((n = read(ctl, s, sizeof s - 1)) <= 0)
		sysfatal("can't read #v/ctl: %r");
	s[n] = 0;
	if(size == nil && tokenize(s, f, nelem(f)) >= 4 && (w = atoi(f[2])) >= 640 && (h = atoi(f[3])) >= 480)
		size = smprint("%d %d", w, h);
	if(size != nil && fprint(ctl, "size %s", size) < 0)
		sysfatal("size %s: %r", size);
	if((screenfd = open("#v/screen", ORDWR)) < 0)
		sysfatal("can't open the screen: %r");
	/* we have an arrow of our own. Where there's no mouse it fails */
	fprint(ctl, "mouse 1");
	seek(ctl, 0, 0);
	if((n = read(ctl, s, sizeof s - 1)) <= 0)
		sysfatal("can't read #v/ctl: %r");
	close(ctl);
	s[n] = 0;
	tokenize(s, f, nelem(f));
	w = atoi(f[0]);
	h = atoi(f[1]);

	if(memimageinit() < 0)
		sysfatal("memimageinit: %r");
	gscreen = allocmemimage(Rect(0, 0, w, h), XBGR32);
	shown = malloc(w*h*4);
	if(gscreen == nil || shown == nil)
		sysfatal("out of memory");
	dirtyr.l = &big;
}

Memdata*
attachscreen(Rectangle *r, ulong *chan, int *d, int *width, int *softscreen)
{
	*r = gscreen->clipr;
	*chan = gscreen->chan;
	*d = gscreen->depth;
	*width = gscreen->width;
	*softscreen = 1;
	gscreen->data->ref++;
	return gscreen->data;
}

void
flushmemscreen(Rectangle r)
{
	if(!rectclip(&r, gscreen->r))
		return;
	if(Dx(dirty) <= 0)
		dirty = r;
	else
		combinerect(&dirty, r);
	rwakeup(&dirtyr);
}

/* where the arrow is now */
static Rectangle
arrowat(void)
{
	return rectaddpt(Rect(0, 0, 16, 16), addpt(mousexy(), cursor.offset));
}

void
arrowmoved(void)
{
	Rectangle r;

	r = arrowat();
	if(eqrect(r, arrowr))
		return;
	flushmemscreen(arrowr);
	flushmemscreen(r);
	arrowr = r;
}

void
setcursor(Cursor*)
{
	flushmemscreen(arrowr);
	arrowr = arrowat();
	flushmemscreen(arrowr);
}

static void
drawarrow(int stride)
{
	int x, y, bit;
	Rectangle r;
	uchar *p;

	r = arrowat();
	for(y = 0; y < 16; y++)
		for(x = 0; x < 16; x++){
			if(!ptinrect(Pt(r.min.x+x, r.min.y+y), gscreen->r))
				continue;
			p = shown + (r.min.y+y)*stride + (r.min.x+x)*4;
			bit = 0x80 >> (x&7);
			if(cursor.set[2*y + x/8] & bit)
				p[0] = p[1] = p[2] = 0;
			else if(cursor.clr[2*y + x/8] & bit)
				p[0] = p[1] = p[2] = 0xff;
		}
}

/* shows what changed. The next picture waits till the last one was shown, & what's drawn meanwhile adds up */
void
screenproc(void*)
{
	Rectangle r, a;
	Iovec v;
	int y, stride;

	stride = Dx(gscreen->r)*4;
	qlock(&big);
	for(;;){
		while(Dx(dirty) <= 0)
			rsleep(&dirtyr);
		r = dirty;
		dirty = Rect(0, 0, 0, 0);
		/* all of the arrow has to be new, as it's drawn whole */
		a = arrowat();
		if(rectclip(&a, gscreen->r) && rectXrect(a, r))
			combinerect(&r, a);
		for(y = r.min.y; y < r.max.y; y++)
			memmove(shown + y*stride + r.min.x*4, byteaddr(gscreen, Pt(r.min.x, y)), Dx(r)*4);
		drawarrow(stride);
		qunlock(&big);
		v.p = shown + r.min.y*stride + r.min.x*4;
		v.n = (Dy(r)-1)*stride + Dx(r)*4;
		if(sys_put(screenfd, &v, 1, r.min.x, r.min.y, Dx(r), Dy(r), stride) != 0)
			sysfatal("screen_put: %r");
		qlock(&big);
	}
}

int
screenevent(int *e)
{
	static int buttons, wheel, shift;
	int b;

	mach.ticks = nsec()/1000000;
	switch(e[0]){
	case Ekey:
		if(e[1] == 42 || e[1] == 54)
			shift = e[2] != 0;
		return 0;
	case Emove:
		absmousetrack(e[1], e[2], buttons, mach.ticks);
		break;
	case Ebutton:
		/* shift has the right one be the middle one, for those with two */
		b = e[1] == 0x110? 1: e[1] == 0x111? 4: e[1] == 0x112? 2: 0;
		if(b == 4 && (e[2]? shift: buttons & 2))
			b = 2;
		buttons = e[2]? buttons|b: buttons&~b;
		mousetrack(0, 0, buttons, mach.ticks);
		break;
	case Ewheel:
		for(wheel += e[2]; wheel >= 120 || wheel <= -120; wheel += wheel > 0? -120: 120){
			mousetrack(0, 0, buttons | (wheel > 0? 16: 8), mach.ticks);
			mousetrack(0, 0, buttons, mach.ticks);
		}
		break;
	case Edraw:
		flushmemscreen(gscreen->r);
		return 1;
	default:
		return 0;
	}
	arrowmoved();
	return 1;
}

void
getcolor(ulong i, ulong *r, ulong *g, ulong *b)
{
	ulong c;

	c = cmap2rgb(i & 255);
	*r = (c>>16 & 0xff)*0x01010101;
	*g = (c>>8 & 0xff)*0x01010101;
	*b = (c & 0xff)*0x01010101;
}

int
setcolor(ulong, ulong, ulong, ulong)
{
	return 0;
}

void
blankscreen(int)
{
}

void
mousectl(Cmdbuf *cb)
{
	cmderror(cb, Ebadctl);
}

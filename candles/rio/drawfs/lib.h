/*
 * What 9front's devdraw.c, devmouse.c, dev.c, & parse.c want of a kernel, in a program. candle.sh has it be what they include
 */
#include <libc.h>
#include <fcall.h>
#include <thread.h>

typedef struct Block	Block;
typedef struct Chan	Chan;
typedef struct Cmdbuf	Cmdbuf;
typedef struct Cmdtab	Cmdtab;
typedef struct Conf	Conf;
typedef struct Dev	Dev;
typedef struct DevConf	DevConf;
typedef struct Dirtab	Dirtab;
typedef struct Mach	Mach;
typedef struct Path	Path;
typedef struct Pgrp	Pgrp;
typedef struct Proc	Proc;
typedef struct Queue	Queue;
typedef struct Walkqid	Walkqid;
typedef int	Devgen(Chan*, char*, Dirtab*, int, int, Dir*);

enum
{
	KNAMELEN	= 28,
	NERR		= 16,
	READSTR		= 4000,
	DEVDOTDOT	= -1,
	COPEN		= 1,		/* in Chan.flag */
	CMSG		= 2,
};

struct Path
{
	char	*s;
};

struct Chan
{
	Ref;
	vlong	offset;
	int	type;			/* its place in devtab */
	ulong	dev;
	ushort	mode;
	ushort	flag;
	Qid	qid;
	int	dri;			/* the next entry of a dir that's read */
	ulong	iounit;
	void	*umh;
	Qid	mqid;
	void	*mcp;
	void	*aux;
	Path	*path;
};

struct Dirtab
{
	char	name[KNAMELEN];
	Qid	qid;
	vlong	length;
	long	perm;
};

struct Walkqid
{
	Chan	*clone;
	int	nqid;
	Qid	qid[1];
};

struct Dev
{
	int	dc;
	char*	name;

	void	(*reset)(void);
	void	(*init)(void);
	void	(*shutdown)(void);
	Chan*	(*attach)(char*);
	Walkqid*(*walk)(Chan*, Chan*, char**, int);
	int	(*stat)(Chan*, uchar*, int);
	Chan*	(*open)(Chan*, int);
	Chan*	(*create)(Chan*, char*, int, ulong);
	void	(*close)(Chan*);
	long	(*read)(Chan*, void*, long, vlong);
	Block*	(*bread)(Chan*, long, ulong);
	long	(*write)(Chan*, void*, long, vlong);
	long	(*bwrite)(Chan*, Block*, ulong);
	void	(*remove)(Chan*);
	int	(*wstat)(Chan*, uchar*, int);
	void	(*power)(int);
	int	(*config)(int, char*, DevConf*);
};

struct Cmdbuf
{
	char	*buf;
	char	**f;
	int	nf;
};

struct Cmdtab
{
	int	index;
	char	*cmd;
	int	narg;
};

/* dev.c looks at it, but nobody has one */
struct Pgrp
{
	RWLock	ns;
	u64int	notallowed[4];
};

struct Block
{
	uchar	*rp;
	uchar	*wp;
};
#define	BLEN(b)	((b)->wp - (b)->rp)

struct Conf
{
	int	monitor;
};

struct Mach
{
	ulong	ticks;			/* in ms */
};

struct Proc
{
	char	*user;
	char	*errstr;
	char	genbuf[ERRMAX];
	char	errbuf[ERRMAX];
	int	nerrlab;
	jmp_buf	errlab[NERR];
};

extern _Thread_local Proc	*up;
extern Dev	*devtab[];
extern char	*eve;
extern Mach	mach;
extern Conf	conf;

/* error goes back to the last waserror */
#define	waserror()	setjmp(up->errlab[up->nerrlab++])
#define	poperror()	(up->nerrlab--)
_Noreturn void	error(char*);
_Noreturn void	nexterror(void);
_Noreturn void	panic(char*, ...);

/*
 * Nothing waits in here: ksleep fails with Ewait if it would, & then the request is done again once there was a wakeup
 */
#define	sleep(r, f, a)	ksleep(r, f, a)
#define	tsleep(r, f, a, ms)	ksleep(r, f, a)
void	ksleep(Rendez*, int(*)(void*), void*);
void	wakeup(Rendez*);

#define	eqlock(q)	qlock(q)
#define	ilock(l)	lock(l)
#define	iunlock(l)	unlock(l)
#define	tas(p)		_tas(p)
#define	MACHP(n)	(&mach)
#define	TK2MS(t)	(t)
#define	seconds()	time(nil)
#define	iseve()		1
#define	kproc(name, f, arg)
#define	iprint(...)	fprint(2, __VA_ARGS__)

Block*	allocb(int);
void	cclose(Chan*);
_Noreturn void	cmderror(Cmdbuf*, char*);
Chan*	devattach(int, char*);
Block*	devbread(Chan*, long, ulong);
long	devbwrite(Chan*, Block*, ulong);
Chan*	devcreate(Chan*, char*, int, ulong);
void	devdir(Chan*, Qid, char*, vlong, char*, long, Dir*);
long	devdirread(Chan*, char*, long, Dirtab*, int, Devgen*);
Devgen	devgen;
int	devno(int, int);
void	devinit(void);
Chan*	devopen(Chan*, int, Dirtab*, int, Devgen*);
void	devpermcheck(char*, ulong, int);
void	devremove(Chan*);
void	devreset(void);
void	devshutdown(void);
int	devstat(Chan*, uchar*, int, Dirtab*, int, Devgen*);
Walkqid*	devwalk(Chan*, Chan*, char**, int, Dirtab*, int, Devgen*);
int	devwstat(Chan*, uchar*, int);
void	enter(Proc*);
void	freeb(Block*);
void	isdir(Chan*);
void	kstrcpy(char*, char*, int);
Cmdtab*	lookupcmd(Cmdbuf*, Cmdtab*, int);
void	mkqid(Qid*, vlong, ulong, int);
Chan*	newchan(void);
Path*	newpath(char*);
int	openmode(ulong);
Cmdbuf*	parsecmd(char*, int);
int	readstr(ulong, char*, ulong, char*);
void*	smalloc(ulong);

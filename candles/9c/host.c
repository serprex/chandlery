// Files as posix-c-dev's tools have them, in place of libc's sys.c. With this a tool runs while the layer is built, as yacc does. See ../layer.sh
#include <u.h>
#include <libc.h>

#define WASI(name) static _Import("wasi_snapshot_preview1", #name) int wasi_##name
typedef struct { void *p; ulong n; } Iovec;
WASI(fd_read)(int, Iovec*, int, long*);
WASI(fd_write)(int, Iovec*, int, long*);
WASI(fd_seek)(int, vlong, int, vlong*);
WASI(fd_close)(int);
WASI(path_unlink_file)(int, char*, int);
static _Import("wasi_snapshot_preview1", "proc_exit") void wasi_proc_exit(int);
static _Import("waxos", "open") int wax_open(int, char*, int, int, int, int, int, int*);

WASI(fd_prestat_get)(int, int*);

// the fd that paths start from: 3, unless whoever started this gave it one with that number
static int
cwd(void)
{
	static int fd;
	int st[2];

	if(fd == 0)
		for(fd = 3; fd < 1100 && (wasi_fd_prestat_get(fd, st) || (uchar)st[0] != 0); fd++)
			;
	return fd;
}

int
errstr(char *s, uint n)
{
	static char err[ERRMAX];
	char new[ERRMAX];

	utfecpy(new, new+sizeof new, s);
	utfecpy(s, s+n, err);
	strcpy(err, new);
	return 0;
}

static char opened[512];

static int
failed(int e)
{
	if(e == 0)
		return 0;
	werrstr("error %d", e);
	return -1;
}

int
open(char *s, int mode)
{
	int fd;

	utfecpy(opened, opened+sizeof opened, s);
	mode &= OTRUNC|3;
	if(failed(wax_open(cwd(), s, strlen(s), mode&OTRUNC? 8: 0, (mode&3) == OREAD? 2: (mode&3) == OWRITE? 64: 66, 0, 0, &fd)) < 0)
		return -1;
	return fd;
}

int
create(char *s, int mode, ulong perm)
{
	int fd;

	if(failed(wax_open(cwd(), s, strlen(s), 1|8, (mode&3) == OWRITE? 64: 66, 0, perm&0777, &fd)) < 0)
		return -1;
	return fd;
}

int
close(int fd)
{
	return failed(wasi_fd_close(fd));
}

// nothing here asks for a place in a file
long
pread(int fd, void *p, long n, vlong)
{
	Iovec v;
	long r;

	v.p = p;
	v.n = n;
	return failed(wasi_fd_read(fd, &v, 1, &r)) < 0? -1: r;
}

long
pwrite(int fd, void *p, long n, vlong)
{
	Iovec v;
	long r;

	v.p = p;
	v.n = n;
	return failed(wasi_fd_write(fd, &v, 1, &r)) < 0? -1: r;
}

vlong
seek(int fd, vlong off, int how)
{
	vlong r;

	return failed(wasi_fd_seek(fd, off, how, &r)) < 0? -1: r;
}

int
remove(char *s)
{
	return failed(wasi_path_unlink_file(cwd(), s, strlen(s)));
}

int
stat(char*, uchar*, int)
{
	werrstr("there's no stat here");
	return -1;
}

int
notify(void (*)(void*, char*))
{
	return 0;
}

int
noted(int)
{
	return -1;
}

// yacc asks for the path of what it just opened
int
fd2path(int, char *s, int n)
{
	utfecpy(s, s+n, opened);
	return 0;
}

void*
rendezvous(void*, void*)
{
	return (void*)~0;
}

int
sleep(long)
{
	return 0;
}

void
_exits(char *s)
{
	wasi_proc_exit(s != nil && s[0] != 0);
	__asm__(void, "unreachable");
}

// wasix FILE [arg ..]: runs a WASI or WASIX program, as Wasmer does. Its calls are done with what libc has.
// FILE is a wasm module, or a text that says what to run, as those that wasmer makes for each command of a package:
//   #!/lib/wasmer/bin/wasix
//   atom PATH       the module
//   arg0 NAME       what it's called
//   arg X           comes before its other args
//   cwd PATH        where it starts, if not where it's run
//   env NAME=VALUE  unless that's set. PATH is put before what's set
//   mount AT PATH   what it sees at AT is at PATH. If it changes something there it gets a copy, which is gone when it ends
//   volume AT PATH  as mount, but it can change those files. $WASIX_MOUNTS can have lines of both, for all that it starts
// With WASIX_TRACE=1 it says each call the program does, & the error of those that fail.
// It can reach all that who runs it can: nothing is kept from it.
// https://wasix.org/docs/api-reference has what the calls do, & wasix-libc's wasi/api_wasix.h has the types
#include "wasix.h"
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/uio.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

typedef long long ll;
extern char **environ;
// libc's own, see libc/wax.h. waxos's calls are WASI's where it has them, but for the numbers of files: __fd gives waxos's
int __fd(int fd);
extern int (*__came)(int e, int again);  // runs handlers of signals that came, once there are any
#define WASI(name) static _Import("wasi_snapshot_preview1", #name) int raw_##name
WASI(clock_time_get)(int, ll, ll *);
WASI(clock_res_get)(int, ll *);
WASI(fd_readdir)(int, void *, int, ll, int *);
WASI(fd_datasync)(int);
WASI(poll_oneoff)(const void *, void *, int, int *);
WASI(random_get)(void *, int);
static _Import("waxos", "thread_wait32") int raw_wait(int *, int, ll);

_Noreturn void die(const char *f, ...) {
	va_list ap;
	va_start(ap, f);
	died(f, ap);
	va_end(ap);
	va_start(ap, f);
	fputs("wasix: ", stderr);
	vfprintf(stderr, f, ap);
	fputc('\n', stderr);
	exit(126);
}
int missing(const char *name) {
	static const char *told[64];
	static int n;
	int i = 0;
	while (i < n && told[i] != name) i++;
	if (i == n && n < 64) {
		told[n++] = name;
		fprintf(stderr, "wasix: this has no %s yet\n", name);
	}
	return ENOSYS;
}
int no_engine(const char *name) {
	static int told;
	// edge stops at once without these two, even if it never runs any wasm
	if (!strcmp(name, "wasm_engine_new") || !strcmp(name, "wasm_store_new")) return (int)&told;
	if (!told && (!strcmp(name, "wasm_module_new") || !strcmp(name, "wasm_module_validate"))) {
		told = 1;
		fputs("wasix: this can't run wasm for a program yet, as WebAssembly in JS\n", stderr);
	}
	return 0;
}
int trace(const char *name) {
	dprintf(2, "%d %s\n", getpid(), name);
	return 0;
}
int traced(int e) {
	if (e) dprintf(2, "%d = %d %s\n", getpid(), e, strerror(e));
	return e;
}
static int err(int r) { return r < 0 ? errno : 0; }

// What it's started with
static int argc;
static char **argv;
static int list_sizes(char **v, int *n, int *size) {
	int i = 0, k = 0;
	for (; v[i]; i++) k += strlen(v[i]) + 1;
	*n = i;
	*size = k;
	return 0;
}
static int list_get(char **v, char **to, char *text) {
	for (int i = 0; v[i]; i++) {
		to[i] = text;
		text = stpcpy(text, v[i]) + 1;
	}
	return 0;
}
static int args_sizes_get(int *n, int *size) { return list_sizes(argv, n, size); }
static int args_get(char **to, char *text) { return list_get(argv, to, text); }
static int environ_sizes_get(int *n, int *size) { return list_sizes(environ, n, size); }
static int environ_get(char **to, char *text) { return list_get(environ, to, text); }

// Paths. fd 3 is /, & paths are from there. One that knows of no current dir also has that as 4, by the name .
enum { TOP = 3, HERE = 4 };
typedef struct { char *at, *path; int n, keep; } Mount; // keep: its files are a package's, so what's changed there goes to a copy
static Mount mounts[64];
static int nmounts;
// A copy lasts till the program ends
static char *copied[64];
static int ncopied, copier;
static int copy(const char *from, const char *to) {
	struct stat s;
	char b[PATH_MAX], b2[PATH_MAX];
	int e = 0;
	if (lstat(from, &s)) return errno;
	if (S_ISLNK(s.st_mode)) {
		int n = readlink(from, b, sizeof b - 1);
		if (n < 0) return errno;
		b[n] = 0;
		return symlink(b, to) ? errno : 0;
	}
	if (S_ISDIR(s.st_mode)) {
		DIR *d = opendir(from);
		if (!d) return errno;
		if (mkdir(to, 0700) && errno != EEXIST) e = errno;
		for (struct dirent *f; !e && (f = readdir(d));) {
			if (!strcmp(f->d_name, ".") || !strcmp(f->d_name, "..")) continue;
			if (snprintf(b, sizeof b, "%s/%s", from, f->d_name) >= sizeof b || snprintf(b2, sizeof b2, "%s/%s", to, f->d_name) >= sizeof b2) e = ENAMETOOLONG;
			else e = copy(b, b2);
		}
		closedir(d);
		return e;
	}
	int in = open(from, O_RDONLY | O_CLOEXEC), out = in < 0 ? -1 : open(to, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, s.st_mode & 0777), n = 0;
	char *p = out < 0 ? NULL : malloc(65536);
	if (!p) e = errno;
	while (!e && (n = read(in, p, 65536)) > 0) if (write(out, p, n) != n) e = errno ? errno : ENOSPC;
	if (n < 0) e = errno;
	free(p);
	if (in >= 0) close(in);
	if (out >= 0 && close(out) && !e) e = errno;
	return e;
}
static void drop(const char *at) {
	struct stat s;
	char b[PATH_MAX];
	if (lstat(at, &s)) return;
	DIR *d = S_ISDIR(s.st_mode) ? opendir(at) : NULL;
	if (!d) { unlink(at); return; }
	for (struct dirent *f; (f = readdir(d));)
		if (strcmp(f->d_name, ".") && strcmp(f->d_name, "..") && snprintf(b, sizeof b, "%s/%s", at, f->d_name) < sizeof b) drop(b);
	closedir(d);
	rmdir(at);
}
static void drop_copies(void) {
	if (getpid() == copier) while (ncopied) drop(copied[--ncopied]);
}
static int own_copy(Mount *m) {
	static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
	int e = 0;
	pthread_mutex_lock(&lock);
	if (m->keep) {
		char *tmp = getenv("TMPDIR"), *to = malloc(PATH_MAX);
		if (!to) e = ENOMEM;
		else {
			snprintf(to, PATH_MAX, "%s/wasix.XXXXXX", tmp && *tmp == '/' ? tmp : "/tmp");
			if (!mkdtemp(to)) e = errno;
			else {
				if (copier != getpid()) {
					if (!copier) atexit(drop_copies);
					copier = getpid();
					ncopied = 0;
				}
				copied[ncopied++] = to;
				if (!(e = copy(m->path, to))) m->path = to, m->keep = 0;
			}
		}
	}
	pthread_mutex_unlock(&lock);
	return e;
}
// The path of n bytes at p, from dir *fd, in b. Where a package has files of its own it's changed to those
static char *place(int *fd, const char *p, int n, char *b, int change) {
	char t[PATH_MAX];
	if (n < 0 || n >= PATH_MAX - 1) { errno = ENAMETOOLONG; return NULL; }
	if (memchr(p, 0, n)) { errno = EINVAL; return NULL; }
	int here = *fd == HERE && !has_getcwd;
	if ((*fd == TOP || here) && *p != '/') *t = '/', memcpy(t + 1, p, n), t[n + 1] = 0;
	else memcpy(t, p, n), t[n] = 0;
	if (*fd == TOP || here) *fd = AT_FDCWD;
	if (*p == '/') here = 0; // some give whole paths from there too
	if (*t != '/') return strcpy(b, t);
	// In Wasmer it starts in /, so a package can have files there that it finds from the current dir. What's really here comes first
	struct stat s;
	if (here && (!nmounts || !lstat(t[1] ? t + 1 : ".", &s))) return strcpy(b, t[1] ? t + 1 : ".");
	// without // & /./
	char *to = b;
	for (char *s = t; *s;) {
		if (*s == '/' && s[1] == '/') s++;
		else if (*s == '/' && s[1] == '.' && (s[2] == '/' || !s[2])) s += 2;
		else *to++ = *s++;
	}
	if (to == b) *to++ = '/';
	*to = 0;
	int best = -1;
	for (int i = 0; i < nmounts; i++)
		if (!strncmp(b, mounts[i].at, mounts[i].n) && (b[mounts[i].n] == '/' || !b[mounts[i].n]) && (best < 0 || mounts[i].n > mounts[best].n)) best = i;
	if (best < 0 && here) return strcpy(b, t[1] ? t + 1 : ".");
	// one at / has only some of what's there
	if (best >= 0 && !mounts[best].n) {
		if (snprintf(t, sizeof t, "%s%s", mounts[best].path, b) >= sizeof t || !b[1] || lstat(t, &s)) best = -1;
	}
	if (best >= 0) {
		int e = change && mounts[best].keep ? own_copy(&mounts[best]) : 0;
		if (e) { errno = e; return NULL; }
		strcpy(t, b + mounts[best].n);
		if (snprintf(b, PATH_MAX, "%s%s", mounts[best].path, t) >= PATH_MAX) { errno = ENAMETOOLONG; return NULL; }
	}
	return b;
}
static char *where(int *fd, const char *p, int n, char *b, int change) {
	char *r = place(fd, p, n, b, change);
	if (getenv("WASIX_TRACE")) dprintf(2, "%d   %.*s is %s\n", getpid(), n, p, r ? r : strerror(errno));
	return r;
}
#define PATH(b, fd, p, n) char b[PATH_MAX]; if (!where(&fd, p, n, b, 0)) return errno
#define CHANGE(b, fd, p, n) char b[PATH_MAX]; if (!where(&fd, p, n, b, 1)) return errno

static int fd_prestat_get(int fd, int *r) {
	if (fd != TOP && (fd != HERE || has_getcwd)) return EBADF;
	r[0] = 0;
	r[1] = 1;
	return 0;
}
static int fd_prestat_dir_name(int fd, char *p, int n) {
	int r[2];
	if (fd_prestat_get(fd, r)) return EBADF;
	if (n) *p = fd == TOP ? '/' : '.';
	return 0;
}

static void forget(int fd), used(int fd, int how); // for epoll
enum { E_IN = 1, E_OUT = 2, E_ERR = 16, E_HUP = 32, E_ET = 64, E_ONCE = 128 };
static int fd_read(int fd, const struct iovec *v, int n, int *res) {
	int r = readv(fd, v, n), e = err(r);
	used(fd, E_IN);
	*res = r < 0 ? 0 : r;
	return e;
}
static int fd_write(int fd, const struct iovec *v, int n, int *res) {
	int r = writev(fd, v, n), e = err(r);
	used(fd, E_OUT);
	*res = r < 0 ? 0 : r;
	return e;
}
static int at_each(int fd, const struct iovec *v, int n, ll at, int *res, int out) {
	int all = 0;
	for (; n > 0; n--, v++) {
		int r = out ? pwrite(fd, v->iov_base, v->iov_len, at + all) : pread(fd, v->iov_base, v->iov_len, at + all);
		if (r < 0 && !all) return errno;
		if (r > 0) all += r;
		if (r != v->iov_len) break;
	}
	*res = all;
	return 0;
}
static int fd_pread(int fd, const struct iovec *v, int n, ll at, int *res) { return at_each(fd, v, n, at, res, 0); }
static int fd_pwrite(int fd, const struct iovec *v, int n, ll at, int *res) { return at_each(fd, v, n, at, res, 1); }
static int fd_seek(int fd, ll by, int from, ll *res) {
	ll r = lseek(fd, by, from == 0 ? SEEK_SET : from == 1 ? SEEK_CUR : from == 2 ? SEEK_END : -1);
	if (r < 0) return errno;
	*res = r;
	return 0;
}
static int old_seek(int fd, ll by, int from, ll *res) { return fd_seek(fd, by, from == 2 ? 0 : from + 1, res); }
static int fd_tell(int fd, ll *res) { return fd_seek(fd, 0, 1, res); }
static int fd_sync(int fd) { return err(fsync(fd)); }
static int fd_datasync(int fd) { return err(fsync(fd)); }
static int fd_close(int fd) {
	forget(fd);
	return err(close(fd));
}
// here the old one stays, as with dup2
static int fd_renumber(int from, int to) {
	if (from != to) forget(to);
	return err(dup2(from, to));
}
static int fd_dup(int fd, int *res) { return err(*res = fcntl(fd, F_DUPFD, 0)); }
static int fd_dup2(int fd, int least, int cloexec, int *res) { return err(*res = fcntl(fd, cloexec ? F_DUPFD_CLOEXEC : F_DUPFD, least)); }
static int fd_pipe(int *a, int *b) {
	int p[2];
	if (pipe(p)) return errno;
	*a = p[0];
	*b = p[1];
	return 0;
}
static int fd_fdflags_get(int fd, short *res) {
	int r = fcntl(fd, F_GETFD);
	*res = r > 0 && r & FD_CLOEXEC;
	return err(r);
}
static int fd_fdflags_set(int fd, int v) { return err(fcntl(fd, F_SETFD, v & 1 ? FD_CLOEXEC : 0)); }
static int fd_advise(int fd, ll at, ll n, int how) { return err(fcntl(fd, F_GETFD)); }
static int fd_allocate(int fd, ll at, ll n) {
	struct stat s;
	if (fstat(fd, &s)) return errno;
	return at + n > s.st_size ? err(ftruncate(fd, at + n)) : 0;
}

enum { SEEK = 1 << 2, TELL = 1 << 5 }; // rights
typedef struct { char type; short flags; ll may, inherit; } Fdstat;
static int type_of(int m, int fd) {
	if (S_ISBLK(m)) return 1;
	if (S_ISCHR(m)) return 2;
	if (S_ISDIR(m)) return 3;
	if (S_ISREG(m)) return 4;
	if (S_ISLNK(m)) return 7;
	if (S_ISSOCK(m)) {
		int t = SOCK_STREAM;
		socklen_t n = sizeof t;
		if (fd >= 0) getsockopt(fd, SOL_SOCKET, SO_TYPE, &t, &n);
		return t == SOCK_DGRAM ? 5 : 6;
	}
	return 0;
}
static int fd_fdstat_get(int fd, Fdstat *r) {
	struct stat s;
	int fl = fcntl(fd, F_GETFL);
	if (fl < 0 || fstat(fd, &s)) return errno;
	*r = (Fdstat){ type_of(s.st_mode, fd), (fl & O_APPEND ? 1 : 0) | (fl & O_NONBLOCK ? 4 : 0), 0x3fffffff, 0x3fffffff };
	// that it can't seek is how it knows a terminal
	if (r->type == 2 && isatty(fd)) r->may &= ~(ll)(SEEK | TELL);
	return 0;
}
static int fd_fdstat_set_flags(int fd, int v) { return err(fcntl(fd, F_SETFL, (v & 1 ? O_APPEND : 0) | (v & 4 ? O_NONBLOCK : 0))); }
static int fd_fdstat_set_rights(int fd, ll may, ll inherit) { return 0; }

typedef struct { ll dev, ino; char type; ll nlink, size, atim, mtim, ctim; } Filestat;
typedef struct { ll dev, ino; char type; int nlink; ll size, atim, mtim, ctim; } Oldstat;
static ll ns(struct timespec t) { return t.tv_sec * 1000000000LL + t.tv_nsec; }
static void give_stat(const struct stat *s, int fd, void *to, int old) {
	Filestat f = { s->st_dev, s->st_ino, type_of(s->st_mode, fd), s->st_nlink, s->st_size, ns(s->st_atim), ns(s->st_mtim), ns(s->st_ctim) };
	if (old) *(Oldstat *)to = (Oldstat){ f.dev, f.ino, f.type, f.nlink, f.size, f.atim, f.mtim, f.ctim };
	else *(Filestat *)to = f;
}
static int stat_fd(int fd, void *to, int old) {
	struct stat s;
	if (fstat(fd, &s)) return errno;
	give_stat(&s, fd, to, old);
	return 0;
}
static int stat_path(int fd, int follow, const char *p, int n, void *to, int old) {
	struct stat s;
	PATH(b, fd, p, n);
	if (fstatat(fd, b, &s, follow & 1 ? 0 : AT_SYMLINK_NOFOLLOW)) return errno;
	give_stat(&s, -1, to, old);
	return 0;
}
static int fd_filestat_get(int fd, void *to) { return stat_fd(fd, to, 0); }
static int old_fdstat(int fd, void *to) { return stat_fd(fd, to, 1); }
static int path_filestat_get(int fd, int follow, const char *p, int n, void *to) { return stat_path(fd, follow, p, n, to, 0); }
static int old_pathstat(int fd, int follow, const char *p, int n, void *to) { return stat_path(fd, follow, p, n, to, 1); }
static int fd_filestat_set_size(int fd, ll n) { return err(ftruncate(fd, n)); }
// how: 1 sets the time it was read, 2 to now, 4 & 8 the same for when it was written
static void two_times(struct timespec *t, ll a, ll m, int how) {
	t[0] = (struct timespec){ a / 1000000000, how & 2 ? UTIME_NOW : how & 1 ? a % 1000000000 : UTIME_OMIT };
	t[1] = (struct timespec){ m / 1000000000, how & 8 ? UTIME_NOW : how & 4 ? m % 1000000000 : UTIME_OMIT };
}
static int fd_filestat_set_times(int fd, ll a, ll m, int how) {
	struct timespec t[2];
	two_times(t, a, m, how);
	return err(futimens(fd, t));
}
static int path_filestat_set_times(int fd, int follow, const char *p, int n, ll a, ll m, int how) {
	struct timespec t[2];
	two_times(t, a, m, how);
	CHANGE(b, fd, p, n);
	return err(utimensat(fd, b, t, follow & 1 ? 0 : AT_SYMLINK_NOFOLLOW));
}

static int path_open2(int fd, int follow, const char *p, int n, int how, ll may, ll inherit, int flags, int more, int *res) {
	char b[PATH_MAX];
	if (!where(&fd, p, n, b, !(how & 2) && (may >> 6 & 1 || how & 13))) return errno;
	int reads = may >> 1 & 1, writes = may >> 6 & 1;
	int fl = (writes ? reads ? O_RDWR : O_WRONLY : O_RDONLY) | (how & 1 ? O_CREAT : 0) | (how & 4 ? O_EXCL : 0) | (how & 8 ? O_TRUNC : 0) |
		(follow & 1 ? 0 : O_NOFOLLOW) | (flags & 1 ? O_APPEND : 0) | (flags & 4 ? O_NONBLOCK : 0) | (flags & 18 ? O_SYNC : 0) | (more & 1 ? O_CLOEXEC : 0);
	// a dir is opened with all it could have
	if (how & 2) fl = O_RDONLY | O_DIRECTORY | (fl & (O_NOFOLLOW | O_CLOEXEC));
	int r = openat(fd, b, fl, 0666);
	if (r < 0 && errno == EISDIR && !(how & 9)) r = openat(fd, b, O_RDONLY | (fl & (O_NOFOLLOW | O_CLOEXEC)));
	*res = r;
	return err(r);
}
static int path_open(int fd, int follow, const char *p, int n, int how, ll may, ll inherit, int flags, int *res) {
	return path_open2(fd, follow, p, n, how, may, inherit, flags, 0, res);
}
static int fd_readdir(int fd, void *b, int n, ll from, int *res) {
	int h = __fd(fd);
	return h < 0 ? EBADF : raw_fd_readdir(h, b, n, from, res);
}
static int path_create_directory(int fd, const char *p, int n) {
	CHANGE(b, fd, p, n);
	return err(mkdirat(fd, b, 0777));
}
static int path_unlink_file(int fd, const char *p, int n) {
	CHANGE(b, fd, p, n);
	return err(unlinkat(fd, b, 0));
}
static int path_remove_directory(int fd, const char *p, int n) {
	CHANGE(b, fd, p, n);
	return err(unlinkat(fd, b, AT_REMOVEDIR));
}
static int path_rename(int fd, const char *p, int n, int fd2, const char *p2, int n2) {
	CHANGE(b, fd, p, n);
	CHANGE(b2, fd2, p2, n2);
	return err(renameat(fd, b, fd2, b2));
}
static int path_link(int fd, int follow, const char *p, int n, int fd2, const char *p2, int n2) {
	CHANGE(b, fd, p, n);
	CHANGE(b2, fd2, p2, n2);
	return err(linkat(fd, b, fd2, b2, follow & 1 ? AT_SYMLINK_FOLLOW : 0));
}
static int path_symlink(const char *to, int tn, int fd, const char *p, int n) {
	char t[PATH_MAX];
	if (tn < 0 || tn >= PATH_MAX) return ENAMETOOLONG;
	memcpy(t, to, tn);
	t[tn] = 0;
	CHANGE(b, fd, p, n);
	return err(symlinkat(t, fd, b));
}
static int path_readlink(int fd, const char *p, int n, char *to, int size, int *res) {
	PATH(b, fd, p, n);
	int r = readlinkat(fd, b, to, size);
	*res = r < 0 ? 0 : r;
	return err(r);
}
static int getcwd_(char *to, int *n) {
	char b[PATH_MAX];
	if (!getcwd(b, sizeof b)) return errno;
	for (int i = 0; i < nmounts; i++) {
		// what it knows that by
		int n = strlen(mounts[i].path);
		if (!mounts[i].n || strncmp(b, mounts[i].path, n) || (b[n] && b[n] != '/')) continue;
		char t[PATH_MAX];
		strcpy(t, b + n);
		snprintf(b, sizeof b, "%s%s", mounts[i].at, t);
		break;
	}
	int k = strlen(b), room = *n;
	*n = k;
	if (k > room) return ERANGE;
	memcpy(to, b, k);
	if (k < room) to[k] = 0;
	return 0;
}
static int chdir_(const char *p, int n) {
	int fd = AT_FDCWD;
	// paths from there on are the system's
	CHANGE(b, fd, p, n);
	return err(chdir(b));
}

static int clock_time_get(int id, ll prec, ll *res) { return raw_clock_time_get(id, prec, res); }
static int clock_res_get(int id, ll *res) { return raw_clock_res_get(id, res); }
static int random_get(void *p, int n) { return raw_random_get(p, n); }
static int sched_yield_(void) { sched_yield(); return 0; }

// What it waits for. type: 0 a clock, 1 to read, 2 to write
typedef struct { ll data; char type; int pad, id; ll time, prec; short abs; } Sub;
typedef struct { ll data; char type; ll name; int id; ll time, prec; short abs; } Oldsub;
typedef struct { ll data; short err; char type; ll n; short gone; } Event;
static int poll_oneoff(const Sub *in, Event *out, int n, int *res) {
	if (n <= 0 || n > 65536) return EINVAL;
	Sub few[8], *s = n > 8 ? malloc(n * sizeof *s) : few;
	if (!s) return ENOMEM;
	int bad = 0, e;
	for (int i = 0; i < n; i++) {
		s[i] = in[i];
		if (!s[i].type) continue;
		s[i].id = __fd(in[i].id);
		if (s[i].id < 0) out[bad++] = (Event){ in[i].data, EBADF, in[i].type };
	}
	if (bad) *res = bad, e = 0;
	else e = raw_poll_oneoff(s, out, n, res);
	if (n > 8) free(s);
	if (e == EINTR && __came) __came(e, 0);
	return e;
}
static int old_poll(const Oldsub *in, Event *out, int n, int *res) {
	if (n <= 0 || n > 65536) return EINVAL;
	Sub *s = malloc(n * sizeof *s);
	if (!s) return ENOMEM;
	for (int i = 0; i < n; i++) {
		s[i] = (Sub){ in[i].data, in[i].type, 0, in[i].id, in[i].time, in[i].prec, in[i].abs };
		if (in[i].type) s[i].id = (int)in[i].name;
	}
	int e = poll_oneoff(s, out, n, res);
	free(s);
	return e;
}

typedef struct { int cols, rows, width, height; char in, out, errs, echo, lines, feeds; } Tty;
static int tty_get(Tty *t) {
	struct termios a;
	struct winsize w;
	int fd = 0;
	while (fd < 3 && !isatty(fd)) fd++;
	*t = (Tty){ 80, 25, 800, 600, isatty(0), isatty(1), isatty(2), 1, 1, 1 };
	if (fd == 3) return 0;
	if (!tcgetwinsize(fd, &w)) t->cols = w.ws_col, t->rows = w.ws_row;
	if (!tcgetattr(fd, &a)) t->echo = !!(a.c_lflag & ECHO), t->lines = !!(a.c_lflag & ICANON), t->feeds = !!(a.c_oflag & OPOST);
	return 0;
}
static int tty_set(const Tty *t) {
	struct termios a;
	int fd = 0;
	while (fd < 3 && !isatty(fd)) fd++;
	if (fd == 3) return 0;
	if (tcgetattr(fd, &a)) return errno;
	a.c_lflag = (a.c_lflag & ~(ECHO | ICANON)) | (t->echo ? ECHO : 0) | (t->lines ? ICANON : 0);
	if (!t->lines) a.c_cc[VMIN] = 1, a.c_cc[VTIME] = 0;
	return err(tcsetattr(fd, TCSADRAIN, &a));
}

// Going back to where it was, for setjmp & longjmp. The guest was made with Binaryen's asyncify, so it can leave all its functions
// & come back in: what they had is written to a buffer, & read again as they're called. Each thread has its own
typedef struct { char *at, *end; } Stack;
typedef struct Snap { struct Snap *next; const void *of; ll *res; int sp, n; char data[]; } Snap;
enum { STACK = 1 << 20 };
enum { ON, SAVES, LEAVES, RETURNS }; // SAVES & LEAVES are on the way out, RETURNS on the way in
static struct { void (*out)(Stack *), (*out_done)(void), (*in)(Stack *), (*in_done)(void); } async;
static _Thread_local struct { int state; Stack *b; Snap *snaps, *to; const void *of; ll *res, val; } me;
static void find_async(void) {
	async.out = (void (*)(Stack *))guest("asyncify_start_unwind");
	async.out_done = (void (*)(void))guest("asyncify_stop_unwind");
	async.in = (void (*)(Stack *))guest("asyncify_start_rewind");
	async.in_done = (void (*)(void))guest("asyncify_stop_rewind");
	if (!async.out_done || !async.in || !async.in_done || !get_sp || !set_sp) async.out = NULL;
}
static void leave(int why) {
	if (!me.b && !(me.b = malloc(sizeof(Stack) + STACK))) die("out of memory");
	me.b->at = (char *)(me.b + 1);
	me.b->end = me.b->at + STACK;
	me.state = why;
	async.out(me.b);
}
static int stack_checkpoint(ll *snap, ll *res) {
	if (me.state == RETURNS) {
		async.in_done();
		me.state = ON;
		*me.to->res = me.val;
		return 0;
	}
	if (!async.out) { *res = 0; return 0; }
	me.of = snap;
	me.res = res;
	leave(SAVES);
	return 0;
}
static void stack_restore(const ll *snap, ll val) {
	if (!async.out) die("it wants to go back to an earlier place, as longjmp does, but wasn't made for that");
	Snap *s = me.snaps;
	while (s && (int)s != (int)*snap) s = s->next;
	if (!s) die("it went back to a place that's gone");
	me.to = s;
	me.val = val;
	leave(LEAVES);
}
// Once the guest has left: 1 when it's to be called again
static int again(void) {
	if (me.state == ON) return 0;
	async.out_done();
	if (me.state == SAVES) {
		int sp = get_sp(), n = me.b->at - (char *)me.b;
		// those of functions that have returned since are gone, & so is the last one from this place
		for (Snap **p = &me.snaps; *p;) {
			Snap *s = *p;
			if (s->sp < sp || (s->sp == sp && s->of == me.of)) *p = s->next, free(s);
			else p = &s->next;
		}
		Snap *s = malloc(sizeof *s + n);
		if (!s) die("out of memory");
		*s = (Snap){ me.snaps, me.of, me.res, sp, n };
		memcpy(s->data, me.b, n);
		*(ll *)me.of = (int)s;
		me.snaps = me.to = s;
		me.val = 0;
	} else {
		memcpy(me.b, me.to->data, me.to->n);
		set_sp(me.to->sp);
	}
	me.state = RETURNS;
	async.in(me.b);
	return 1;
}

// Processes
static _Noreturn void proc_exit(int n) { exit(n); }
static int proc_id(int *res) { *res = getpid(); return 0; }
static int proc_parent(int pid, int *res) { *res = getppid(); return 0; }
static timer_t timer;
static int has_timer;
static int proc_fork(int copy, int *res) {
	int r = fork();
	if (r < 0) return errno;
	if (!r) has_timer = 0; // a child has none
	*res = r;
	return 0;
}
typedef struct { char is; int pid; } Pid;
typedef struct { char type; short a; char b; } Status;
static int proc_join(Pid *p, int how, Status *res) {
	int s, r = waitpid(p->is ? p->pid : -1, &s, (how & 1 ? WNOHANG : 0) | (how & 2 ? WUNTRACED : 0));
	if (r < 0) { *res = (Status){ 0 }; return errno; }
	*p = (Pid){ 1, r };
	*res = !r ? (Status){ 0 } : WIFEXITED(s) ? (Status){ 1, WEXITSTATUS(s) } : WIFSIGNALED(s) ? (Status){ 2, 0, WTERMSIG(s) } : (Status){ 3, WSTOPSIG(s) };
	return 0;
}
static int proc_signal(int pid, int sig) { return err(kill(pid, sig)); }
static int proc_raise(int sig) { return err(raise(sig)); }
static int proc_raise_interval(int sig, ll t, int repeat) {
	if (sig != SIGALRM) return ENOTSUP;
	if (!has_timer && timer_create(CLOCK_REALTIME, NULL, &timer)) return errno;
	has_timer = 1;
	struct itimerspec v = { { 0 }, { t / 1000000000, t % 1000000000 } };
	if (repeat) v.it_interval = v.it_value;
	return err(timer_settime(timer, 0, &v, NULL));
}
// Those that were ignored when it started, & one that wasn't. Its libc has no default for any till it's told of one
typedef struct { char sig, how; } Disp;
static int ignored(int sig) {
	struct sigaction s;
	return !sigaction(sig, NULL, &s) && s.sa_handler == SIG_IGN;
}
static int proc_signals_sizes_get(int *n) {
	*n = 1;
	for (int i = 1; i < 32; i++) *n += ignored(i);
	return 0;
}
static int proc_signals_get(Disp *p) {
	*p++ = (Disp){ SIGWINCH, 0 };
	for (int i = 1; i < 32; i++) if (ignored(i)) *p++ = (Disp){ i, 1 };
	return 0;
}

static const char self[] = "/lib/wasmer/bin/wasix";
// A list of strings, a line each in the n bytes at p, or for NULL none
static char **lines(const char *p, int n, char **t) {
	char *s = *t = malloc(n + 1);
	int k = 1;
	if (!s) return NULL;
	memcpy(s, p, n);
	s[n] = 0;
	for (int i = 0; i < n; i++) k += s[i] == '\n';
	char **v = malloc((k + 4) * sizeof *v);
	if (!v) return NULL;
	// two are left for ours
	int to = 2;
	while (*s) {
		char *e = s + strcspn(s, "\n");
		v[to++] = s;
		if (!*e) break;
		*e = 0;
		s = e + 1;
	}
	v[to] = NULL;
	return v;
}
static char **copies(char *const *p, int n) {
	char **v = malloc((n + 4) * sizeof *v);
	if (!v) return NULL;
	if (n) memcpy(v + 2, p, n * sizeof *v);
	v[n + 2] = NULL;
	return v;
}
// Finds the program for name, looking in the dirs of path when it has no /. Puts where it is in b
static int look_for(const char *name, int n, int search, const char *path, int pn, char *b) {
	int fd = AT_FDCWD, e = ENOENT;
	if (!search || memchr(name, '/', n)) return where(&fd, name, n, b, 0) ? err(access(b, X_OK)) : errno;
	if (!path) path = getenv("PATH"), pn = path ? strlen(path) : 0;
	char t[PATH_MAX];
	for (int i = 0; i <= pn;) {
		int k = 0;
		while (i + k < pn && path[i + k] != ':') k++;
		if (k + n + 2 < PATH_MAX) {
			int len = snprintf(t, sizeof t, "%.*s%s%.*s", k, path + i, k ? "/" : "", n, name);
			struct stat s;
			fd = AT_FDCWD;
			if (where(&fd, t, len, b, 0) && !stat(b, &s) && S_ISREG(s.st_mode)) {
				if (!access(b, X_OK)) return 0;
				e = EACCES;
			}
		}
		i += k + 1;
	}
	return e;
}
// v has room for two before it, & its first is the name. A module that waxos can't run by itself is run by us
static char **by_us(char *b, char **v) {
	unsigned char h[8192];
	int fd = open(b, O_RDONLY | O_CLOEXEC), n = fd < 0 ? 0 : read(fd, h, sizeof h);
	if (fd >= 0) close(fd);
	if (!v[2]) v[2] = b, v[3] = NULL;
	if (n <= 0 || !scan(h, n)) return v + 2;
	v[2] = strdup(b);
	v[1] = (char *)self;
	strcpy(b, self);
	return v + 1;
}
static int run(char **args, char **envs, const char *name, int nn, int search, const char *path, int pn, posix_spawn_file_actions_t *a, posix_spawnattr_t *at, int *pid) {
	char b[PATH_MAX];
	if (!args) return ENOMEM;
	int e = look_for(name, nn, search, path, pn, b);
	if (e) return e;
	args = by_us(b, args);
	char **env = envs ? envs + 2 : environ;
	fflush(NULL);
	if (pid) return posix_spawn(pid, b, a, at, args, env);
	execve(b, args, env);
	return errno;
}
static int proc_exec3(const char *name, int nn, const char *args, int an, const char *envs, int en, int search, const char *path, int pn) {
	char *t, *t2;
	return run(lines(args, an, &t), envs ? lines(envs, en, &t2) : NULL, name, nn, search, path, pn, NULL, NULL, NULL);
}
static void proc_exec2(const char *name, int nn, const char *args, int an, const char *envs, int en) {
	int e = proc_exec3(name, nn, args, an, envs, en, 0, NULL, 0);
	die("can't run %.*s: %s", nn, name, strerror(e));
}
static void proc_exec(const char *name, int nn, const char *args, int an) { proc_exec2(name, nn, args, an, NULL, 0); }
static int proc_exec4(const char *name, int nn, char *const *args, int an, char *const *envs, int en, int search, const char *path, int pn) {
	return run(copies(args, an), envs ? copies(envs, en) : NULL, name, nn, search, path, pn, NULL, NULL, NULL);
}
typedef struct { char what; int fd, from; const char *path; int n, follow; short how; ll may, inherit; short flags, more; } Op;
static int spawns(char **args, char **envs, const char *name, int nn, const Op *op, int nop, const Disp *d, int nd, int search, const char *path, int pn, int *res) {
	posix_spawn_file_actions_t a;
	posix_spawnattr_t at;
	sigset_t dfl;
	int e = 0;
	posix_spawn_file_actions_init(&a);
	posix_spawnattr_init(&at);
	sigemptyset(&dfl);
	for (; nd > 0; nd--, d++) if (!d->how) sigaddset(&dfl, d->sig);
	posix_spawnattr_setsigdefault(&at, &dfl);
	posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGDEF);
	for (; nop > 0 && !e; nop--, op++) {
		char b[PATH_MAX];
		int fd = TOP;
		if ((op->what == 2 || op->what == 3) && !where(op->path && *op->path != '/' ? (fd = AT_FDCWD, &fd) : &fd, op->path, op->n, b, 1)) e = errno;
		else switch (op->what) {
		case 0: e = posix_spawn_file_actions_addclose(&a, op->fd); break;
		case 1: e = posix_spawn_file_actions_adddup2(&a, op->from, op->fd); break;
		case 2:
			e = posix_spawn_file_actions_addopen(&a, op->fd, b, (op->may >> 6 & 1 ? op->may >> 1 & 1 ? O_RDWR : O_WRONLY : O_RDONLY) |
				(op->how & 1 ? O_CREAT : 0) | (op->how & 4 ? O_EXCL : 0) | (op->how & 8 ? O_TRUNC : 0) | (op->flags & 1 ? O_APPEND : 0), 0666);
			break;
		case 3: e = posix_spawn_file_actions_addchdir(&a, b); break;
		case 4: e = posix_spawn_file_actions_addfchdir(&a, op->fd); break;
		default: e = EINVAL;
		}
	}
	if (!e) e = run(args, envs, name, nn, search, path, pn, &a, &at, res);
	posix_spawn_file_actions_destroy(&a);
	posix_spawnattr_destroy(&at);
	free(args);
	free(envs);
	return e;
}
static int proc_spawn2(const char *name, int nn, const char *args, int an, const char *envs, int en, const Op *op, int nop, const Disp *d, int nd,
	int search, const char *path, int pn, int *res) {
	char *t = NULL, *t2 = NULL;
	int e = spawns(lines(args, an, &t), envs ? lines(envs, en, &t2) : NULL, name, nn, op, nop, d, nd, search, path, pn, res);
	free(t);
	free(t2);
	return e;
}
static int proc_spawn3(const char *name, int nn, char *const *args, int an, char *const *envs, int en, const Op *op, int nop, const Disp *d, int nd,
	int search, const char *path, int pn, int *res) {
	return spawns(copies(args, an), envs ? copies(envs, en) : NULL, name, nn, op, nop, d, nd, search, path, pn, res);
}

// Signals. The guest has one function for all of them, & knows itself which it does something with
static void (*on_signal)(int);
static void signalled(int sig) {
	int e = errno;
	if (me.state == ON) on_signal(sig);
	errno = e;
}
static void callback_signal(const char *name, int n) {
	char b[100];
	if (n < 0 || n >= sizeof b) return;
	memcpy(b, name, n);
	b[n] = 0;
	if (on_signal || !(on_signal = (void (*)(int))guest(b))) return;
	// The rest do what they do for any program: its libc would only end it with a message for them
	static const char all[] = { SIGHUP, SIGINT, SIGQUIT, SIGUSR1, SIGUSR2, SIGALRM, SIGTERM, SIGCHLD, SIGURG, SIGWINCH };
	struct sigaction old, s = { 0 };
	s.sa_handler = signalled;
	for (int i = 0; i < sizeof all; i++)
		if (!sigaction(all[i], NULL, &old) && old.sa_handler != SIG_IGN) sigaction(all[i], &s, NULL);
}

// Threads
typedef struct { int id; void *x; } Start;
static _Atomic int last_id = 1;
static _Thread_local int id = 1;
static void (*start_thread)(int, void *);
static void *thread(void *p) {
	Start s = *(Start *)p;
	free(p);
	id = s.id;
	dl_thread(s.x);
	do start_thread(s.id, s.x); while (again());
	return NULL;
}
static int thread_spawn(void *x) {
	if (!start_thread && !(start_thread = (void (*)(int, void *))guest("wasi_thread_start"))) return -ENOTSUP;
	pthread_t t;
	pthread_attr_t a;
	Start *s = malloc(sizeof *s);
	if (!s) return -ENOMEM;
	*s = (Start){ ++last_id, x };
	int n = s->id;
	pthread_attr_init(&a);
	pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
	int e = pthread_create(&t, &a, thread, s);
	pthread_attr_destroy(&a);
	if (!e) return n;
	free(s);
	return -e;
}
static int thread_spawn_v2(void *x, int *res) {
	int r = thread_spawn(x);
	if (r < 0) return -r;
	*res = r;
	return 0;
}
static void thread_exit(int n) { pthread_exit(NULL); }
static int thread_id(int *res) { *res = id; return 0; }
static int thread_parallelism(int *res) { *res = sysconf(_SC_NPROCESSORS_ONLN); return 0; }
static int thread_sleep(ll t) {
	struct timespec s = { t / 1000000000, t % 1000000000 };
	return err(nanosleep(&s, NULL));
}
// with one thread it's that, as not all ask what number that has
static int thread_signal(int to, int sig) { return to == id || last_id == 1 ? err(raise(sig)) : ENOTSUP; }
typedef struct { char is; ll t; } Time;
static int futex_wait(int *p, int old, const Time *t, char *res) {
	ll until = 0;
	if (t && t->is) {
		raw_clock_time_get(CLOCK_MONOTONIC, 1, &until);
		until += t->t > 0 ? t->t : 1;
	}
	int e = raw_wait(p, old, until);
	*res = e != ETIMEDOUT;
	if (e == EINTR && __came) __came(e, 0);
	return e == EINTR ? e : 0;
}
static int wake(int *p, int n, char *res) {
	*res = __asm__(int, "memory.atomic.notify", p, n) > 0;
	return 0;
}
static int futex_wake(int *p, char *res) { return wake(p, 1, res); }
static int futex_wake_all(int *p, char *res) { return wake(p, -1, res); }

// Modules it loads. A name with no / is looked for where Wasmer does
static const char *lib_path;
static int lib_len;
static char *slurped(int fd, struct stat *s, size_t *n);
char *library(const char *name, size_t *n, struct stat *st) {
	char f[PATH_MAX], b[PATH_MAX];
	static const char dirs[] = "/lib:/usr/lib:/usr/local/lib";
	const char *list[] = { lib_path, dirs };
	int len[] = { lib_len, sizeof dirs - 1 }, slash = !!strchr(name, '/');
	for (int k = slash; k < 2; k++)
		for (const char *p = list[k], *e = p + len[k]; p && p < e;) {
			int l = 0, fd = has_getcwd && *name != '/' && slash ? AT_FDCWD : TOP;
			while (p + l < e && p[l] != ':') l++;
			if (slash) l = snprintf(f, sizeof f, "%s", name), p = e;
			else {
				const char *at = p;
				p += l + 1;
				l = snprintf(f, sizeof f, "%.*s/%s", l, at, name);
			}
			if (l >= sizeof f || !place(&fd, f, l, b, 0)) continue;
			fd = openat(fd, b, O_RDONLY | O_CLOEXEC);
			if (fd >= 0) return slurped(fd, st, n);
		}
	errno = ENOENT;
	return NULL;
}
static int dlopen_(const char *p, int n, int how, char *e, int size, const char *dirs, int ndirs, int *res) {
	char b[PATH_MAX];
	if (size) *e = 0;
	if (n < 0 || n >= sizeof b) return ENAMETOOLONG;
	memcpy(b, p, n);
	b[n] = 0;
	lib_path = dirs;
	lib_len = ndirs;
	*res = p && n ? dl_open(b, e, size) : dl_first();
	return *res ? 0 : EINVAL;
}
static int dlsym_(int h, const char *p, int n, char *e, int size, int *res) {
	*res = !h || dl_known(h) ? dl_sym(h, p, n) : 0;
	if (*res) return 0;
	snprintf(e, size, "%.*s isn't in it", n, p);
	return EINVAL;
}
static int dl_invalid_handle(int h) { return dl_known(h) ? 0 : EINVAL; }

// Funcs whose types are found or made at run time
static const char kinds[] = "ilfdv";
static int reflect_signature(int f, char *from, int nfrom, char *to, int nto, unsigned short *res) {
	const char *t = func_type(f), *mid = t ? strchr(t, '>') : NULL;
	*(char *)res = t && !closure_at(f); // whether that stays so
	res[1] = t ? mid - t : 0;
	res[2] = t ? strlen(mid + 1) : 0;
	if (!t) return EINVAL;
	if (res[1] > (nfrom & 65535) || res[2] > (nto & 65535)) return EOVERFLOW;
	for (; t < mid; t++) *from++ = strchr(kinds, *t) - kinds;
	while (*++t) *to++ = strchr(kinds, *t) - kinds;
	return 0;
}
// When there are fewer bytes than it takes the rest is 0, & results that don't fit are lost
static int call_short(Caller c, int f, const void *v, int n, int size, void *res, int nres, int rsize) {
	char *b = calloc(size + rsize + 1, 1);
	if (!b) return ENOMEM;
	memcpy(b, v, n < size ? n : size);
	c(b, b + size, f);
	memcpy(res, b + size, nres < rsize ? nres : rsize);
	free(b);
	return 0;
}
// It can be left by a longjmp, so this has nothing on our stack
static int call_dynamic(int f, const void *v, int n, void *res, int nres, int strict) {
	const char *t = func_type(f);
	if (!t) return EINVAL;
	int size = values_size(t), rsize = values_size(strchr(t, '>') + 1);
	if (strict & 255 && (n != size || nres != rsize)) return EINVAL;
	Caller c = caller(t);
	if (!c) return ENOTSUP;
	if (n < size || nres < rsize) return call_short(c, f, v, n, size, res, nres, rsize);
	c(v, res, f);
	return 0;
}
static int closure_allocate(int *res) { return (*res = closure_new()) ? 0 : ENOTSUP; }
static int closure_free(int at) { return closure_drop(at) ? 0 : EINVAL; }
static int closure_prepare(int f, int at, const unsigned char *from, int nfrom, const unsigned char *to, int nto, void *data) {
	char t[2100], *s = t;
	if (nfrom < 0 || nto < 0 || nfrom > 1000 || nto > 1000) return EINVAL;
	for (int i = 0; i < nfrom; i++) if (from[i] < 5) *s++ = kinds[from[i]]; else return EINVAL;
	*s++ = '>';
	for (int i = 0; i < nto; i++) if (to[i] < 5) *s++ = kinds[to[i]]; else return EINVAL;
	*s = 0;
	return closure_set(at, f, t, data) ? 0 : EINVAL;
}

// epoll. The file it has a number for is /dev/null, so it can be closed & such like others. epoll_wait is a poll
typedef struct { int ptr, fd, data1, pad; ll data2; } Edata;
typedef struct { int events, pad; Edata data; } Eevent;
typedef struct Want { struct Want *next; int ep, fd, told; Eevent e; } Want; // told: which it has given of those that are only given when they change
static Want *wants;
static struct Ep { struct Ep *next; int fd; } *eps;
static pthread_mutex_t elock = PTHREAD_MUTEX_INITIALIZER;
static int is_epoll(int fd) {
	struct Ep *p = eps;
	while (p && p->fd != fd) p = p->next;
	return p != NULL;
}
// fd is closed
static void forget(int fd) {
	if (!eps) return;
	pthread_mutex_lock(&elock);
	for (Want **p = &wants; *p;) {
		Want *w = *p;
		if (w->fd == fd || w->ep == fd) *p = w->next, free(w);
		else p = &w->next;
	}
	for (struct Ep **p = &eps; *p;) {
		struct Ep *w = *p;
		if (w->fd == fd) *p = w->next, free(w);
		else p = &w->next;
	}
	pthread_mutex_unlock(&elock);
}
// fd was read or written, so whether it's ready is news again
static void used(int fd, int how) {
	if (!wants) return;
	pthread_mutex_lock(&elock);
	for (Want *w = wants; w; w = w->next) if (w->fd == fd) w->told &= ~how;
	pthread_mutex_unlock(&elock);
}
static int epoll_create_(int *res) {
	struct Ep *p = malloc(sizeof *p);
	int fd = p ? open("/dev/null", O_RDWR | O_CLOEXEC) : -1;
	if (fd < 0) { free(p); return errno; }
	pthread_mutex_lock(&elock);
	*p = (struct Ep){ eps, fd };
	eps = p;
	pthread_mutex_unlock(&elock);
	*res = fd;
	return 0;
}
// op is as in Linux, though the header has others: 1 adds, 2 removes, 3 changes. An old libc has 0 to add
static int epoll_ctl_(int ep, int op, int fd, const Eevent *e) {
	struct stat s;
	if (fstat(fd, &s)) return errno;
	if (op != 2 && (S_ISREG(s.st_mode) || S_ISDIR(s.st_mode))) return EPERM;
	pthread_mutex_lock(&elock);
	int r = is_epoll(ep) && ep != fd ? 0 : EINVAL;
	Want **p = &wants, *w;
	while (*p && !((*p)->ep == ep && (*p)->fd == fd)) p = &(*p)->next;
	w = *p;
	if (r);
	else if (op < 2 && w) r = EEXIST;
	else if (op == 0 || op == 1) {
		if (!(w = malloc(sizeof *w))) r = ENOMEM;
		else *w = (Want){ NULL, ep, fd, 0, *e }, *p = w;
	} else if (!w) r = ENOENT;
	else if (op == 3) w->e = *e, w->told = 0;
	else if (op == 2) *p = w->next, free(w);
	else r = EINVAL;
	pthread_mutex_unlock(&elock);
	return r;
}
static int epoll_wait_(int ep, Eevent *out, int most, ll t, int *res) {
	ll now, until = 0;
	*res = 0;
	if (most <= 0) return EINVAL;
	raw_clock_time_get(CLOCK_MONOTONIC, 1, &now);
	if (t >= 0 && (until = now + t) < now) t = -1;
	for (;;) {
		struct pollfd *f = NULL;
		int n = 0, r;
		pthread_mutex_lock(&elock);
		if (!is_epoll(ep)) { pthread_mutex_unlock(&elock); return EINVAL; }
		for (Want *w = wants; w; w = w->next) n += w->ep == ep;
		if (n && !(f = malloc(n * sizeof *f))) { pthread_mutex_unlock(&elock); return ENOMEM; }
		n = 0;
		for (Want *w = wants; w; w = w->next) {
			int on = w->e.events & ~w->told & (E_IN | E_OUT);
			if (w->ep == ep && !(w->told & E_HUP)) f[n++] = (struct pollfd){ w->fd, (on & E_IN ? POLLIN : 0) | (on & E_OUT ? POLLOUT : 0) };
		}
		pthread_mutex_unlock(&elock);
		// another thread may change what's waited for, so then it looks again now & then
		ll left = t < 0 ? -1 : until > now ? (until - now + 999999) / 1000000 : 0;
		if (last_id > 1 && (left < 0 || left > 20)) left = 20;
		r = poll(f, n, left > INT_MAX ? INT_MAX : (int)left);
		if (r < 0) { r = errno; free(f); return r; }
		pthread_mutex_lock(&elock);
		for (int i = 0; i < n && r && *res < most; i++) {
			if (!f[i].revents) continue;
			Want *w = wants;
			while (w && !(w->ep == ep && w->fd == f[i].fd)) w = w->next;
			if (!w) continue;
			int is = (f[i].revents & POLLIN ? E_IN : 0) | (f[i].revents & POLLOUT ? E_OUT : 0) | (f[i].revents & (POLLERR | POLLNVAL) ? E_ERR : 0) |
				(f[i].revents & POLLHUP ? E_HUP : 0);
			is &= w->e.events | E_ERR | E_HUP;
			if (!is) continue;
			out[*res].events = is;
			out[(*res)++].data = w->e.data;
			if (w->e.events & E_ET) w->told |= is & E_ERR ? is | E_HUP : is;
			if (w->e.events & E_ONCE) w->told = E_IN | E_OUT | E_HUP;
		}
		pthread_mutex_unlock(&elock);
		free(f);
		if (*res || !t) return 0;
		raw_clock_time_get(CLOCK_MONOTONIC, 1, &now);
		if (t > 0 && now >= until) return 0;
	}
}

// Sockets. An address has its family, 1 for IPv4, 2 for IPv6 & 3 for a path, & 2 bytes on its port & the rest
typedef union { struct sockaddr a; struct sockaddr_in in; struct sockaddr_in6 in6; struct sockaddr_un un; struct sockaddr_storage all; } Addr;
static int to_addr(const unsigned char *p, Addr *a) {
	short port;
	memcpy(&port, p + 2, 2);
	memset(a, 0, sizeof *a);
	switch (*p) {
	case 1:
		a->in.sin_family = AF_INET;
		a->in.sin_port = htons(port);
		memcpy(&a->in.sin_addr, p + 4, 4);
		return sizeof a->in;
	case 2:
		a->in6.sin6_family = AF_INET6;
		a->in6.sin6_port = htons(port);
		memcpy(&a->in6.sin6_addr, p + 4, 16);
		return sizeof a->in6;
	case 3:
		a->un.sun_family = AF_UNIX;
		memcpy(a->un.sun_path, p + 2, sizeof a->un.sun_path < 108 ? sizeof a->un.sun_path : 108);
		return sizeof a->un;
	}
	errno = EAFNOSUPPORT;
	return -1;
}
static void from_addr(const Addr *a, unsigned char *p) {
	short port;
	memset(p, 0, 110);
	switch (a->a.sa_family) {
	case AF_INET:
		*p = 1;
		port = ntohs(a->in.sin_port);
		memcpy(p + 2, &port, 2);
		memcpy(p + 4, &a->in.sin_addr, 4);
		break;
	case AF_INET6:
		*p = 2;
		port = ntohs(a->in6.sin6_port);
		memcpy(p + 2, &port, 2);
		memcpy(p + 4, &a->in6.sin6_addr, 16);
		break;
	case AF_UNIX:
		*p = 3;
		memcpy(p + 2, a->un.sun_path, sizeof a->un.sun_path < 108 ? sizeof a->un.sun_path : 108);
	}
}
static int family(int f) { return f == 1 ? AF_INET : f == 2 ? AF_INET6 : f == 3 ? AF_UNIX : -1; }
static int kind(int t) { return t == 1 ? SOCK_STREAM : t == 2 ? SOCK_DGRAM : t == 3 ? SOCK_RAW : t == 4 ? SOCK_SEQPACKET : -1; }
static int sock_open(int f, int t, int proto, int *res) { return err(*res = socket(family(f), kind(t), family(f) == AF_UNIX ? 0 : proto)); } // its libc says TCP for a path too
static int sock_pair(int f, int t, int proto, int *a, int *b) {
	int p[2];
	if (socketpair(AF_UNIX, kind(t), 0, p)) return errno;
	*a = p[0];
	*b = p[1];
	return 0;
}
static int sock_bind(int fd, const void *p) {
	Addr a;
	int n = to_addr(p, &a);
	return n < 0 ? errno : err(bind(fd, &a.a, n));
}
static int sock_connect(int fd, const void *p) {
	Addr a;
	int n = to_addr(p, &a);
	return n < 0 ? errno : err(connect(fd, &a.a, n));
}
static int sock_listen(int fd, int n) { return err(listen(fd, n)); }
static int sock_accept_v2(int fd, int flags, int *res, void *p) {
	Addr a = { 0 };
	socklen_t n = sizeof a;
	int r = accept(fd, &a.a, &n), e = err(r);
	used(fd, E_IN);
	*res = r;
	if (e) return e;
	if (flags & 4) fcntl(r, F_SETFL, O_NONBLOCK);
	if (p) from_addr(&a, p);
	return 0;
}
static int sock_accept(int fd, int flags, int *res) { return sock_accept_v2(fd, flags, res, NULL); }
static int sock_addr_local(int fd, void *p) {
	Addr a = { 0 };
	socklen_t n = sizeof a;
	if (getsockname(fd, &a.a, &n)) return errno;
	from_addr(&a, p);
	return 0;
}
static int sock_addr_peer(int fd, void *p) {
	Addr a = { 0 };
	socklen_t n = sizeof a;
	if (getpeername(fd, &a.a, &n)) return errno;
	from_addr(&a, p);
	return 0;
}
static int sock_recv_from(int fd, struct iovec *v, int n, int flags, int *res, short *out, void *p) {
	Addr a = { 0 };
	struct msghdr m = { 0 };
	m.msg_iov = v;
	m.msg_iovlen = n;
	if (p) m.msg_name = &a, m.msg_namelen = sizeof a;
	int r = recvmsg(fd, &m, (flags & 1 ? MSG_PEEK : 0) | (flags & 2 ? MSG_WAITALL : 0) | (flags & 8 ? MSG_DONTWAIT : 0)), e = err(r);
	used(fd, E_IN);
	*res = r < 0 ? 0 : r;
	*out = r >= 0 && m.msg_flags & MSG_TRUNC ? 1 : 0;
	if (r >= 0 && p) from_addr(&a, p);
	return e;
}
static int sock_recv(int fd, struct iovec *v, int n, int flags, int *res, short *out) { return sock_recv_from(fd, v, n, flags, res, out, NULL); }
static int sock_send_to(int fd, struct iovec *v, int n, int flags, const void *p, int *res) {
	Addr a;
	struct msghdr m = { 0 };
	m.msg_iov = v;
	m.msg_iovlen = n;
	if (p) {
		int k = to_addr(p, &a);
		if (k < 0) return errno;
		m.msg_name = &a;
		m.msg_namelen = k;
	}
	int r = sendmsg(fd, &m, MSG_NOSIGNAL | (flags & 1 ? MSG_DONTWAIT : 0)), e = err(r);
	used(fd, E_OUT);
	*res = r < 0 ? 0 : r;
	return e;
}
static int sock_send(int fd, struct iovec *v, int n, int flags, int *res) { return sock_send_to(fd, v, n, flags, NULL, res); }
static int sock_shutdown(int fd, int how) { return err(shutdown(fd, how == 1 ? SHUT_RD : how == 2 ? SHUT_WR : how == 3 ? SHUT_RDWR : -1)); }
static int option(int o, int *level) {
	*level = SOL_SOCKET;
	switch (o) {
	case 2: return SO_REUSEADDR;
	case 3: *level = IPPROTO_TCP; return TCP_NODELAY;
	case 4: return SO_DONTROUTE;
	case 5: *level = IPPROTO_IPV6; return IPV6_V6ONLY;
	case 6: return SO_BROADCAST;
	case 10: return SO_ACCEPTCONN;
	case 11: return SO_ERROR;
	case 12: return SO_KEEPALIVE;
	case 14: return SO_OOBINLINE;
	case 15: return SO_RCVBUF;
	case 16: return SO_SNDBUF;
	case 17: return SO_RCVLOWAT;
	case 18: return SO_SNDLOWAT;
	case 19: return SO_RCVTIMEO;
	case 20: return SO_SNDTIMEO;
	case 25: return SO_TYPE;
	}
	return -1;
}
static int get_opt(int fd, int o, int *v) {
	int level, k = option(o, &level);
	socklen_t n = sizeof *v;
	*v = 0;
	if (k < 0) return ENOPROTOOPT;
	if (getsockopt(fd, level, k, v, &n)) return errno;
	if (o == 25) *v = *v == SOCK_STREAM ? 1 : *v == SOCK_DGRAM ? 2 : *v == SOCK_RAW ? 3 : 4;
	return 0;
}
static int set_opt(int fd, int o, int v) {
	int level, k = option(o, &level);
	return k < 0 ? ENOPROTOOPT : err(setsockopt(fd, level, k, &v, sizeof v));
}
static int sock_set_opt_flag(int fd, int o, int v) { return set_opt(fd, o, v); }
static int sock_get_opt_flag(int fd, int o, char *res) {
	int v, e = get_opt(fd, o, &v);
	*res = !!v;
	return e;
}
static int sock_set_opt_size(int fd, int o, ll v) { return set_opt(fd, o, v); }
static int sock_get_opt_size(int fd, int o, ll *res) {
	int v, e = get_opt(fd, o, &v);
	*res = v;
	return e;
}
static int sock_set_opt_time(int fd, int o, const Time *t) {
	int level, k = option(o, &level);
	ll n = t && t->is ? t->t : 0;
	struct timeval v = { n / 1000000000, n % 1000000000 / 1000 };
	return k < 0 ? ENOPROTOOPT : err(setsockopt(fd, level, k, &v, sizeof v));
}
static int sock_get_opt_time(int fd, int o, Time *t) {
	int level, k = option(o, &level);
	struct timeval v = { 0 };
	socklen_t n = sizeof v;
	if (k < 0) return ENOPROTOOPT;
	if (getsockopt(fd, level, k, &v, &n)) return errno;
	*t = (Time){ v.tv_sec || v.tv_usec, v.tv_sec * 1000000000LL + v.tv_usec * 1000 };
	return 0;
}
static int sock_status(int fd, char *res) {
	int v, e = get_opt(fd, 11, &v);
	*res = v ? 3 : 1;
	return e;
}
static int resolve(const char *host, int n, int port, unsigned char *to, int most, int *res) {
	char b[256];
	struct addrinfo *all, hint = { 0 };
	if (n < 0 || n >= sizeof b) return ENAMETOOLONG;
	memcpy(b, host, n);
	b[n] = 0;
	hint.ai_socktype = SOCK_STREAM;
	int e = getaddrinfo(b, NULL, &hint, &all), k = 0;
	*res = 0;
	if (e) return e == EAI_AGAIN ? EAGAIN : ENOENT;
	for (struct addrinfo *a = all; a && k < most; a = a->ai_next, k++, to += 18) {
		*to = a->ai_family == AF_INET ? 1 : 2;
		if (*to == 1) memcpy(to + 2, &((struct sockaddr_in *)a->ai_addr)->sin_addr, 4);
		else memcpy(to + 2, &((struct sockaddr_in6 *)a->ai_addr)->sin6_addr, 16);
	}
	freeaddrinfo(all);
	*res = k;
	return 0;
}

#define C(name, types) { #name, types, (void *)name }
const Call calls[] = {
	C(args_sizes_get, "ii>i"), C(args_get, "ii>i"), C(environ_sizes_get, "ii>i"), C(environ_get, "ii>i"),
	C(clock_time_get, "ili>i"), C(clock_res_get, "ii>i"), C(random_get, "ii>i"), { "sched_yield", ">i", (void *)sched_yield_ },
	C(fd_prestat_get, "ii>i"), C(fd_prestat_dir_name, "iii>i"), C(fd_read, "iiii>i"), C(fd_write, "iiii>i"),
	C(fd_pread, "iiili>i"), C(fd_pwrite, "iiili>i"), C(fd_seek, "ilii>i"), C(fd_tell, "ii>i"), C(fd_sync, "i>i"), C(fd_datasync, "i>i"),
	C(fd_close, "i>i"), C(fd_renumber, "ii>i"), C(fd_dup, "ii>i"), C(fd_dup2, "iiii>i"), C(fd_pipe, "ii>i"),
	C(fd_fdflags_get, "ii>i"), C(fd_fdflags_set, "ii>i"), C(fd_advise, "illi>i"), C(fd_allocate, "ill>i"),
	C(fd_fdstat_get, "ii>i"), C(fd_fdstat_set_flags, "ii>i"), C(fd_fdstat_set_rights, "ill>i"),
	C(fd_filestat_get, "ii>i"), C(path_filestat_get, "iiiii>i"), C(fd_filestat_set_size, "il>i"),
	C(fd_filestat_set_times, "illi>i"), C(path_filestat_set_times, "iiiilli>i"),
	C(path_open, "iiiiillii>i"), C(path_open2, "iiiiilliii>i"), C(fd_readdir, "iiili>i"),
	C(path_create_directory, "iii>i"), C(path_unlink_file, "iii>i"), C(path_remove_directory, "iii>i"), C(path_rename, "iiiiii>i"),
	C(path_link, "iiiiiii>i"), C(path_symlink, "iiiii>i"), C(path_readlink, "iiiiii>i"),
	{ "getcwd", "ii>i", (void *)getcwd_ }, { "chdir", "ii>i", (void *)chdir_ },
	C(poll_oneoff, "iiii>i"), C(tty_get, "i>i"), C(tty_set, "i>i"), C(stack_checkpoint, "ii>i"), C(stack_restore, "il>"),
	C(proc_exit, "i>"), { "proc_exit2", "i>", (void *)proc_exit }, C(proc_id, "i>i"), C(proc_parent, "ii>i"), C(proc_fork, "ii>i"),
	C(proc_join, "iii>i"), C(proc_signal, "ii>i"), C(proc_raise, "i>i"), C(proc_raise_interval, "ili>i"),
	C(proc_signals_sizes_get, "i>i"), C(proc_signals_get, "i>i"), C(callback_signal, "ii>"),
	C(proc_exec, "iiii>"), C(proc_exec2, "iiiiii>"), C(proc_exec3, "iiiiiiiii>i"), C(proc_exec4, "iiiiiiiii>i"),
	C(proc_spawn2, "iiiiiiiiiiiiii>i"), C(proc_spawn3, "iiiiiiiiiiiiii>i"),
	{ "thread-spawn", "i>i", (void *)thread_spawn }, C(thread_spawn_v2, "ii>i"), C(thread_exit, "i>"), C(thread_id, "i>i"),
	C(thread_parallelism, "i>i"), C(thread_sleep, "l>i"), C(thread_signal, "ii>i"),
	C(futex_wait, "iiii>i"), C(futex_wake, "ii>i"), C(futex_wake_all, "ii>i"),
	C(sock_open, "iiii>i"), C(sock_pair, "iiiii>i"), C(sock_bind, "ii>i"), C(sock_connect, "ii>i"), C(sock_listen, "ii>i"),
	C(sock_accept, "iii>i"), C(sock_accept_v2, "iiii>i"), C(sock_addr_local, "ii>i"), C(sock_addr_peer, "ii>i"),
	C(sock_recv, "iiiiii>i"), C(sock_recv_from, "iiiiiii>i"), C(sock_send, "iiiii>i"), C(sock_send_to, "iiiiii>i"), C(sock_shutdown, "ii>i"),
	C(sock_set_opt_flag, "iii>i"), C(sock_get_opt_flag, "iii>i"), C(sock_set_opt_size, "iil>i"), C(sock_get_opt_size, "iii>i"),
	C(sock_set_opt_time, "iii>i"), C(sock_get_opt_time, "iii>i"), C(sock_status, "ii>i"), C(resolve, "iiiiii>i"),
	{ "dlopen", "iiiiiiii>i", (void *)dlopen_ }, { "dlsym", "iiiiii>i", (void *)dlsym_ }, C(dl_invalid_handle, "i>i"),
	C(reflect_signature, "iiiiii>i"), C(call_dynamic, "iiiiii>i"), C(closure_allocate, "i>i"), C(closure_prepare, "iiiiiii>i"), C(closure_free, "i>i"),
	{ "epoll_create", "i>i", (void *)epoll_create_ }, { "epoll_ctl", "iiii>i", (void *)epoll_ctl_ }, { "epoll_wait", "iiili>i", (void *)epoll_wait_ },
	// those of the first WASI that differ, see find in load.c
	{ "-fd_seek", "ilii>i", (void *)old_seek }, { "-fd_filestat_get", "ii>i", (void *)old_fdstat },
	{ "-path_filestat_get", "iiiii>i", (void *)old_pathstat }, { "-poll_oneoff", "iiii>i", (void *)old_poll },
	{ NULL }
};

static char *slurped(int fd, struct stat *st, size_t *n) {
	struct stat s;
	if (fstat(fd, &s)) return NULL;
	if (st) *st = s;
	char *p = malloc(s.st_size + 1);
	if (!p) die("out of memory");
	size_t k = 0;
	int r;
	while (k < s.st_size && (r = read(fd, p + k, s.st_size - k)) > 0) k += r;
	close(fd);
	p[k] = 0;
	*n = k;
	return p;
}
static char *slurp(const char *f, size_t *n) {
	int fd = open(f, O_RDONLY | O_CLOEXEC);
	char *p = fd < 0 ? NULL : slurped(fd, NULL, n);
	if (!p) die("%s: %s", f, strerror(errno));
	return p;
}
static void mount(char *x, int keep) {
	char *p = strchr(x, ' ');
	if (!p) return;
	if (nmounts == sizeof mounts / sizeof *mounts) die("it has too many mounts");
	*p++ = 0;
	mounts[nmounts].at = x;
	mounts[nmounts].n = strlen(x);
	mounts[nmounts].keep = keep;
	mounts[nmounts++].path = p;
}
static void more_mounts(void) {
	char *s = getenv("WASIX_MOUNTS");
	if (!s || !(s = strdup(s))) return;
	for (char *e; *s; s = e) {
		e = s + strcspn(s, "\n");
		if (*e) *e++ = 0;
		if (!strncmp(s, "mount ", 6)) mount(s + 6, 1);
		else if (!strncmp(s, "volume ", 7)) mount(s + 7, 0);
	}
}
static char *start_in;
// Reads the text of a command. Gives the module's path
static char *command(char *s, char *name, char **rest) {
	char *atom = NULL, **v = NULL;
	int n = 1, extra = 0;
	while (rest[extra]) extra++;
	argv = v = malloc((extra + 2) * sizeof *v);
	if (!v) die("out of memory");
	v[0] = strrchr(name, '/') ? strrchr(name, '/') + 1 : name;
	for (char *e; *s; s = e) {
		e = s + strcspn(s, "\n");
		if (*e) *e++ = 0;
		char *x = strchr(s, ' ');
		if (*s == '#' || !x) continue;
		*x++ = 0;
		if (!strcmp(s, "atom")) atom = x;
		else if (!strcmp(s, "arg0")) v[0] = x;
		else if (!strcmp(s, "arg")) {
			if (!(argv = v = realloc(v, (++n + extra + 1) * sizeof *v))) die("out of memory");
			v[n - 1] = x;
		} else if (!strcmp(s, "env")) {
			char *q = strchr(x, '=');
			if (!q) continue;
			*q++ = 0;
			char *old = getenv(x), *all;
			// its own dirs come first
			if (!strcmp(x, "PATH") && old && (all = malloc(strlen(q) + strlen(old) + 2))) {
				stpcpy(stpcpy(stpcpy(all, q), ":"), old);
				setenv(x, all, 1);
				free(all);
			} else setenv(x, q, 0);
		} else if (!strcmp(s, "mount")) mount(x, 1);
		else if (!strcmp(s, "cwd")) start_in = x;
	}
	for (int i = 0; i < extra; i++) v[n + i] = rest[i];
	v[n + extra] = NULL;
	if (!atom) die("%s says no module", name);
	// Wasmer has it there
	if (*v[0] == '/' || !strchr(v[0], '/')) {
		char *s = malloc(strlen(v[0]) + strlen(name) + 7);
		if (!s) die("out of memory");
		sprintf(s, "%s%s %s", *v[0] == '/' ? "" : "/bin/", v[0], name);
		mount(s, 0);
	}
	return atom;
}

static void put(int fd, const void *p, size_t n) {
	int r;
	for (const char *s = p; n; s += r, n -= r) if ((r = write(fd, s, n)) <= 0) die("can't write a larger wasix: %s", strerror(errno));
}
// If the guest starts with more memory than there is below BASE, this makes a wasix with a higher one, & runs that. any.c says what's in
// the file for it. env is what we got, as that one reads the command again
static void larger(unsigned pages, char **v, char **env) {
	enum { ROOM = 8 << 4, MOST = 1 << 14 }; // in pages. ROOM is what the guest can grow by before that has to come from malloc
	if (pages < BASE >> 16 || pages > MOST) return;
	size_t n;
	char *f = slurp("/lib/wasmer/bin/wasix.any", &n), name[] = "/tmp/wasix.XXXXXX";
	int *at = (int *)f, k = *at++;
	unsigned char *p = (unsigned char *)(at + k);
	// it's at 1 GiB
	int by = (pages + ROOM << 16) - (1 << 30);
	for (int i = 0; i < k; i++) {
		unsigned char *q = p + (at[i] & 0x3fffffff);
		int kind = (unsigned)at[i] >> 30, x = 0, size = kind == 2 ? 3 : 5;
		if (kind == 1) {
			memcpy(&x, q, 4);
			x += by;
			memcpy(q, &x, 4);
			continue;
		}
		for (int j = 0; j < size; j++) x |= (q[j] & 127) << j * 7;
		x += kind == 2 ? by >> 16 : by;
		for (int j = 0; j < size; j++) q[j] = x >> j * 7 & 127 | (j < size - 1) << 7;
	}
	int fd = mkstemp(name);
	if (fd < 0) die("%s: %s", name, strerror(errno));
	unlink(name);
	fchmod(fd, 0700);
	put(fd, p, n - ((char *)p - f));
	fcntl(fd, F_SETFD, FD_CLOEXEC);
	fexecve(fd, v, env);
	die("can't run a larger wasix: %s", strerror(errno));
}

int main(int c, char **v) {
	size_t n;
	if (c < 2) {
		fputs("usage: wasix file [arg ..]\n", stderr);
		return 2;
	}
	// sh gives those it execs one without =
	char **to = environ;
	for (char **e = environ; *e; e++) if (strchr(*e, '=')) *to++ = *e;
	*to = NULL;
	char **was = malloc((to - environ + 1) * sizeof *was);
	if (!was) die("out of memory");
	memcpy(was, environ, (to - environ + 1) * sizeof *was);
	char *p = slurp(v[1], &n);
	if (n >= 2 && !memcmp(p, "#!", 2)) p = slurp(command(p, v[1], v + 2), &n);
	else argv = v + 1;
	larger(starts_with((unsigned char *)p, n), v, was);
	free(was);
	more_mounts();
	load((unsigned char *)p, n);
	free(p);
	int fd = open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	if (fd != TOP && fd >= 0) dup2(fd, TOP), close(fd);
	fcntl(TOP, F_SETFD, FD_CLOEXEC);
	if (!has_getcwd) {
		fd = open(".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
		if (fd != HERE && fd >= 0) dup2(fd, HERE), close(fd);
		fcntl(HERE, F_SETFD, FD_CLOEXEC);
	}
	if (start_in && (fd = chdir_(start_in, strlen(start_in)))) die("%s: %s", start_in, strerror(fd));
	find_async();
	void (*start)(void) = (void (*)(void))guest("_start");
	if (!start) die("it has no _start, so it isn't a program");
	do start(); while (again());
	return 0;
}

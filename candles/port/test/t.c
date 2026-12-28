#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <memory.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <utime.h>
#define OK(x) ((x) ? (void)0 : (printf("t.c:%d: %s\n", __LINE__, #x), bad = 1))
static int bad;
static volatile sig_atomic_t rang;
static void ring(int s) { rang++; }
static void die(const char *, ...) __attribute__((noreturn, format(printf, 1, 2)));
static void die(const char *f, ...) { exit(9); }
static __inline__ __attribute__((__always_inline__)) int twice(int x __attribute__((unused))) { return 2 * x; }
static __thread int mine = 4;

int main(int argc, char **argv) {
	struct winsize w;
	if (argc > 1) {
		if (ioctl(0, TIOCGWINSZ, &w)) die("no size");
		printf("%d %d\n", w.ws_row, w.ws_col);
		return 0;
	}
	OK(twice(mine) == 8 && __builtin_expect(3, 1) == 3);
	OK(__builtin_clz(1) == 31 && __builtin_clzll(1) == 63 && __builtin_ctz(8) == 3 && __builtin_ctzll(1ULL << 40) == 40);
	OK(__builtin_popcount(7) == 3 && __builtin_popcountll(~0ULL) == 64);

	int f = open("f", O_RDWR | O_CREAT, 0600), g = open("f", O_RDWR);
	OK(ioctl(f, TIOCGWINSZ, &w) == -1 && errno == ENOTTY);
	OK(ioctl(f, 1, 0) == -1 && errno == ENOSYS);
	OK(!flock(f, LOCK_EX));
	OK(flock(g, LOCK_EX | LOCK_NB) == -1 && errno == EWOULDBLOCK);
	OK(!flock(f, LOCK_UN) && !flock(f, LOCK_SH) && !flock(g, LOCK_SH | LOCK_NB));
	OK(flock(f, 3) == -1 && errno == EINVAL);

	struct stat st;
	OK(!utime("f", &(struct utimbuf){ 1000, 2000 }) && !stat("f", &st) && st.st_atime == 1000 && st.st_mtime == 2000);
	OK(!utime("f", NULL) && !stat("f", &st) && st.st_mtime > 2000);

	const char *s = "a Range: b";
	OK(strcasestr(s, "rANGE") == s + 2 && !strcasestr(s, "ranges") && strcasestr(s, "") == s);
	OK(chroot("/") == -1 && errno == ENOSYS && setgroups(0, NULL) == -1 && errno == ENOSYS);
	char *a = alloca(MAXPATHLEN);
	memset(a, 1, MAXPATHLEN);
	OK(a[MAXPATHLEN - 1] == 1);

	struct timeval now;
	time_t from = time(NULL);
	OK(!gettimeofday(&now, NULL) && now.tv_sec >= from && now.tv_sec <= time(NULL) && now.tv_usec >= 0 && now.tv_usec < 1000000);

	struct itimerval t = { { 0 }, { 0, 20000 } }, left;
	signal(SIGALRM, ring);
	OK(!setitimer(ITIMER_REAL, &t, NULL));
	for (int i = 0; i < 100 && !rang; i++) usleep(10000);
	OK(rang == 1);
	OK(!getitimer(ITIMER_REAL, &left) && !left.it_value.tv_sec && !left.it_value.tv_usec);
	OK(!setitimer(ITIMER_REAL, &(struct itimerval){ { 0 }, { 100 } }, NULL) && !setitimer(ITIMER_REAL, &(struct itimerval){ 0 }, &left));
	OK(left.it_value.tv_sec == 99 || left.it_value.tv_sec == 100);
	OK(setitimer(1, &t, NULL) == -1 && errno == EINVAL);
	// fork's child gets one of its own
	int how;
	pid_t p = fork();
	if (!p) {
		rang = 0;
		if (setitimer(ITIMER_REAL, &t, NULL)) _exit(2);
		for (int i = 0; i < 100 && !rang; i++) usleep(10000);
		_exit(!rang);
	}
	OK(waitpid(p, &how, 0) == p && !how);

	struct hostent *h = gethostbyname("127.0.0.1");
	OK(h && h->h_addrtype == PF_INET && ((struct in_addr *)h->h_addr)->s_addr == htonl(0x7f000001));
	return bad;
}

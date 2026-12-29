
// For waxos, at the end of config.h
#include <port/bsd.h>
#define caddr_t char *
#define isascii(c) ((unsigned)(c) < 128)
#define timerclear(t) ((t)->tv_sec = (t)->tv_usec = 0)
#define timerisset(t) ((t)->tv_sec || (t)->tv_usec)
#define timercmp(a, b, is) ((a)->tv_sec == (b)->tv_sec ? (a)->tv_usec is (b)->tv_usec : (a)->tv_sec is (b)->tv_sec)
#define NSIG 32
#define SIGSYS (-1)
#define IN_LOOPBACKNET 127
#define EPFNOSUPPORT EAFNOSUPPORT
int initgroups(const char *, gid_t);
#define DISABLE_FD_PASSING 1
// Only sshd wants these, so nothing here has them. test/sshd.c does
#define HAVE_OPENPTY 1
struct termios;
struct winsize;
int openpty(int *, int *, char *, const struct termios *, const struct winsize *);
char *crypt(const char *, const char *);

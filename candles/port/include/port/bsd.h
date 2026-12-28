// What BSD has in headers that POSIX has too, but without these. For cc -include port/bsd.h
#ifndef PORT_BSD_H
#define PORT_BSD_H
#include <alloca.h>
#include <netdb.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
typedef unsigned char u_char;
typedef unsigned short u_short;
typedef unsigned u_int;
typedef unsigned long u_long;

// <string.h>
char *strcasestr(const char *, const char *);

// <unistd.h>. These two give ENOSYS
int chroot(const char *), setgroups(size_t, const gid_t *);
int usleep(unsigned);

// <sys/time.h>. Issue 8 took these out. The time zone is left as it is, & ITIMER_REAL is the only timer
int gettimeofday(struct timeval *restrict, void *restrict);
#define ITIMER_REAL 0
struct itimerval { struct timeval it_interval, it_value; };
int setitimer(int, const struct itimerval *restrict, struct itimerval *restrict), getitimer(int, struct itimerval *);

// <sys/socket.h> & <netinet/in.h>
#define AF_LOCAL AF_UNIX
#define PF_UNSPEC AF_UNSPEC
#define PF_UNIX AF_UNIX
#define PF_LOCAL AF_UNIX
#define PF_INET AF_INET
#define PF_INET6 AF_INET6
#ifndef INADDR_NONE
#define INADDR_NONE 0xffffffff
#endif

// <netdb.h>. They only know IPv4, & what they give is good till the next call
struct hostent *gethostbyname(const char *), *gethostbyaddr(const void *, socklen_t, int);
#define h_addr h_addr_list[0]
#endif

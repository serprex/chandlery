// What's in here takes the place of openbsd-compat/getrrsetbyname.c
#include "includes.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>
#include "getrrsetbyname.h"

// Host keys from DNS, which only ssh looks for
int getrrsetbyname(const char *name, unsigned class, unsigned type, unsigned flags, struct rrsetinfo **set) { return ERRSET_FAIL; }
void freerrset(struct rrsetinfo *set) {}

// All programs are in group root, & no other
int setgroups(size_t n, const gid_t *list) {
	for (size_t i = 0; i < n; i++) if (list[i]) return errno = EPERM, -1;
	return 0;
}
int initgroups(const char *name, gid_t group) { return setgroups(1, &group); }
// no password is right
char *crypt(const char *password, const char *salt) { return "*"; }
int openpty(int *master, int *slave, char *name, const struct termios *t, const struct winsize *w) {
	int fd = posix_openpt(O_RDWR | O_NOCTTY);
	if (fd == -1) return -1;
	if (grantpt(fd) || unlockpt(fd) || (*slave = open(ptsname(fd), O_RDWR | O_NOCTTY)) == -1) return close(fd), -1;
	*master = fd;
	return 0;
}

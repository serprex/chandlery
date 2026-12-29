// What sshd wants & waxos has no such thing of, only so there's one to test ssh with. It runs as root, & keeps nothing apart
#include "includes.h"
#include <fcntl.h>
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>

int chroot(const char *dir) { return 0; }
int setgroups(size_t n, const gid_t *list) { return 0; }
// no password is right
char *crypt(const char *password, const char *salt) { return "*"; }
int openpty(int *master, int *slave, char *name, const struct termios *t, const struct winsize *w) {
	int fd = posix_openpt(O_RDWR | O_NOCTTY);
	if (fd == -1) return -1;
	if (grantpt(fd) || unlockpt(fd) || (*slave = open(ptsname(fd), O_RDWR | O_NOCTTY)) == -1) return close(fd), -1;
	*master = fd;
	return 0;
}

#include <errno.h>
#include <port/bsd.h>
int chroot(const char *path) { return errno = ENOSYS, -1; }
int setgroups(size_t n, const gid_t *list) { return errno = ENOSYS, -1; }

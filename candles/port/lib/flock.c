#include <errno.h>
#include <sys/file.h>
#include <unistd.h>
int flock(int fd, int how) {
	struct flock l = { .l_whence = SEEK_SET };
	switch (how & ~LOCK_NB) {
	case LOCK_SH: l.l_type = F_RDLCK; break;
	case LOCK_EX: l.l_type = F_WRLCK; break;
	case LOCK_UN: l.l_type = F_UNLCK; break;
	default: return errno = EINVAL, -1;
	}
	int e = fcntl(fd, how & LOCK_NB ? F_OFD_SETLK : F_OFD_SETLKW, &l);
	if (e == -1 && errno == EACCES) errno = EWOULDBLOCK;
	return e == -1 ? -1 : 0;
}

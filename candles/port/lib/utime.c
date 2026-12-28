#include <fcntl.h>
#include <sys/stat.h>
#include <utime.h>
int utime(const char *path, const struct utimbuf *t) {
	return utimensat(AT_FDCWD, path, t ? (struct timespec[]){ { t->actime }, { t->modtime } } : NULL, 0);
}

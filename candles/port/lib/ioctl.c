#include <errno.h>
#include <stdarg.h>
#include <sys/ioctl.h>
int ioctl(int fd, unsigned long what, ...) {
	va_list ap;
	va_start(ap, what);
	struct winsize *w = va_arg(ap, struct winsize *);
	va_end(ap);
	switch (what) {
	case TIOCGWINSZ: return tcgetwinsize(fd, w);
	case TIOCSWINSZ: return tcsetwinsize(fd, w);
	}
	return errno = ENOSYS, -1;
}

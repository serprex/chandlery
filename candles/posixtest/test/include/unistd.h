// Some tests wait with usleep, which POSIX no longer has. Others don't include these two, though they use them
#include "/usr/include/unistd.h"
#include <signal.h>
#include <sys/mman.h>
#include <time.h>
static inline int usleep(unsigned n) { return nanosleep(&(struct timespec){ n / 1000000, n % 1000000 * 1000 }, NULL); }

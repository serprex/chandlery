#include <time.h>
#include <port/bsd.h>
int usleep(unsigned us) { return nanosleep(&(struct timespec){ us / 1000000, us % 1000000 * 1000 }, NULL); }

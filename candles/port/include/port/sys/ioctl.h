// Only for the terminal's size. Any other request gives ENOSYS
#ifndef _SYS_IOCTL_H
#define _SYS_IOCTL_H
#include <termios.h>
#define TIOCGWINSZ 0x5413
#define TIOCSWINSZ 0x5414
int ioctl(int, unsigned long, ...);
#endif

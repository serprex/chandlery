// flock is made of fcntl's locks of an open file. So LOCK_EX wants it open for writing, & LOCK_SH for reading
#ifndef _SYS_FILE_H
#define _SYS_FILE_H
#include <fcntl.h>
#define LOCK_SH 1
#define LOCK_EX 2
#define LOCK_NB 4
#define LOCK_UN 8
int flock(int, int);
#endif

// What Python wants that waxos doesn't have. Every C file has this first
#include "port/gnu.h"
#include "port/bsd.h"
// signals have no stack of their own
#define SA_ONSTACK 0
// for Modules/_hacl
#define __USE_SYSTEM_ENDIAN_H__
#define KRML_NOINLINE
#define KRML_MUSTINLINE inline
// Issue 8 took this out
#define isascii(c) ((unsigned)(c) < 128)
// port's gethostbyname doesn't say why it failed
#define h_errno 1
// how many RLIMIT_ there are
#define RLIM_NLIMITS 7
#define DEEPER ((void)alloca(512))
// for threads, unless the program asks for another size. See main.c
#define THREAD_STACK_SIZE (4 << 20)

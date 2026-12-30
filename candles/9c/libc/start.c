// Where a program starts & ends, & its memory
#include <u.h>
#include <libc.h>
#include "sys.h"

extern char __heap_base[];	// from the linker: where the data ends
int	__main(int, char**);

void
_start(void)
{
	int n, size;
	char **argv, *s;

	sys_args_sizes(&n, &size);
	argv = sbrk((n+1)*sizeof *argv);
	s = sbrk(size+1);
	sys_args(argv, s);
	argv[n] = nil;
	__main(n, argv);
	exits("main");
}

void
abort(void)
{
	__asm__(void, "unreachable");
}

static char *top = __heap_base;

int
brk(void *p)
{
	ulong have;

	have = __asm__(ulong, "memory.size") << 16;
	if((ulong)p > have && __asm__(int, "memory.grow", ((ulong)p - have + 0xffff) >> 16) < 0){
		werrstr("out of memory");
		return -1;
	}
	top = p;
	return 0;
}

void*
sbrk(ulong n)
{
	char *p;

	p = (char*)(((ulong)top + 7) & ~7);
	if(p + n < p || brk(p + n) < 0)
		return (void*)-1;
	return p;
}

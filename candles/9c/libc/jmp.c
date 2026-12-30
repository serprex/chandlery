// setjmp is in the compiler: see gen.c in 9c
#include <u.h>
#include <libc.h>

_Thread_local int __sjid;

void
longjmp(jmp_buf j, int v)
{
	j[2] = v? v: 1;
	__asm__(void, "throw 0", j);
}

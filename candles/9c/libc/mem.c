// What wasm has instructions for
#include <u.h>
#include <libc.h>

void*
memmove(void *a, void *b, ulong n)
{
	__asm__(void, "memory.copy", a, b, n);
	return a;
}

void*
memcpy(void *a, void *b, ulong n)
{
	__asm__(void, "memory.copy", a, b, n);
	return a;
}

void*
memset(void *a, int c, ulong n)
{
	__asm__(void, "memory.fill", a, c, n);
	return a;
}

double
fabs(double x)
{
	return __asm__(double, "f64.abs", x);
}

double
floor(double x)
{
	return __asm__(double, "f64.floor", x);
}

double
ceil(double x)
{
	return __asm__(double, "f64.ceil", x);
}

double
sqrt(double x)
{
	return __asm__(double, "f64.sqrt", x);
}

// wasm can't trap or round floats in another way
ulong
getfcr(void)
{
	return 0;
}

void
setfcr(ulong)
{
}

ulong
getfsr(void)
{
	return 0;
}

void
setfsr(ulong)
{
}

void
cycles(uvlong *p)
{
	*p = 0;
}

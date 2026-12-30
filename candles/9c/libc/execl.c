#include <u.h>
#include <libc.h>

int
execl(char *f, ...)
{
	va_list a;
	char **v;
	int n;

	va_start(a, f);
	for(n = 1; va_arg(a, char*) != nil; n++)
		;
	va_end(a);
	v = malloc(n*sizeof *v);
	if(v == nil)
		return -1;
	va_start(a, f);
	for(n = 0; (v[n] = va_arg(a, char*)) != nil; n++)
		;
	va_end(a);
	n = exec(f, v);
	free(v);
	return n;
}

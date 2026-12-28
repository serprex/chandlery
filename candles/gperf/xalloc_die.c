// in place of gnulib's, which wants glibc's error.h
#include <config.h>
#include <stdio.h>
#include <stdlib.h>
#include "xalloc.h"
void xalloc_die(void) {
	fputs("gperf: memory exhausted\n", stderr);
	exit(1);
}

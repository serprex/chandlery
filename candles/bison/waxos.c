// What gnulib asks of a FILE's insides, or of the system, that it has no answer to for waxos
#include <config.h>
#include <stdio.h>
#include <stddef.h>

// is there output that wasn't written yet? It asks when fclose failed, to tell if that matters. It always does
size_t __fpending(FILE *f) { (void)f; return 1; }
// how much was read ahead. fclose & exit put stdin back to where the program is by themselves
size_t freadahead(FILE *f) { (void)f; return 0; }
// it's called after a printf that failed, & all who call that look at what it gave
void fseterr(FILE *f) { (void)f; }
const char *getprogname(void) { return "bison"; }

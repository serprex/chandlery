// Goes in each program sabi makes. wasi-libc has all start in /, as WASI has no current dir. waxos knows which it is
#include <limits.h>
#include <unistd.h>

__attribute__((import_module("waxos"), import_name("getcwd"))) int waxos_getcwd(char *, size_t, size_t *);

__attribute__((constructor(101))) static void cwd(void) {
	char dir[PATH_MAX];
	size_t n;
	if (waxos_getcwd(dir, sizeof dir - 1, &n)) return;
	dir[n] = 0;
	(void)!chdir(dir);
}

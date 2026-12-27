// The end of wasi-libc's getcwd.c. That has a program start in /, & once it's linked, paths that don't start with / are from there. This has it be the dir waxos started the program in
__attribute__((import_module("waxos"), import_name("getcwd"))) int waxos_getcwd(char *, size_t, size_t *);
__attribute__((constructor(50))) static void start_cwd(void) {
	static char dir[4096];
	size_t n;
	if (waxos_getcwd(dir, sizeof dir - 1, &n)) return;
	dir[n] = 0;
	__wasilibc_cwd = dir;
}

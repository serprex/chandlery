// cat with -v, -e & -t, which POSIX doesn't have, & upstream's tests want
#include <stdio.h>
#include <string.h>
#include <unistd.h>
static int v, e, t;
static void show(int fd) {
	char b[4096];
	ssize_t n;
	while ((n = read(fd, b, sizeof b)) > 0) {
		for (ssize_t i = 0; i < n; i++) {
			int c = (unsigned char)b[i];
			if (c == '\n' && e) printf("$\n");
			else if (c == '\n' || (c == '\t' && !t) || !v) putchar(c);
			else {
				if (c > 127) { printf("M-"); c -= 128; }
				if (c == 127 || c < 32) printf("^%c", c ^ 64);
				else putchar(c);
			}
		}
		// what's piped shows at once
		fflush(stdout);
	}
}
int main(int argc, char **argv) {
	int i = 1, bad = 0;
	if (argc > 1 && argv[1][0] == '-' && argv[1][1]) {
		v = 1;
		e = !!strchr(argv[1], 'e');
		t = !!strchr(argv[1], 't');
		i++;
	}
	if (i == argc) show(0);
	for (; i < argc; i++) {
		FILE *f = strcmp(argv[i], "-") ? fopen(argv[i], "r") : stdin;
		if (!f) { fprintf(stderr, "cat: %s: ", argv[i]); perror(NULL); bad = 1; continue; }
		show(fileno(f));
		if (f != stdin) fclose(f);
	}
	return bad;
}

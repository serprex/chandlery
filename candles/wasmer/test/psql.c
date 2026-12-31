// psql PORT: sends each line of its input to a Postgres server on 127.0.0.1 as a query, & prints what that gives. Values have | between them
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

static FILE *in, *out;
static unsigned word(const char *p) {
	unsigned v;
	memcpy(&v, p, 4);
	return ntohl(v);
}
static void put(unsigned v) {
	v = htonl(v);
	fwrite(&v, 4, 1, out);
}
// what the server says, till it's ready for a query
static int answers(void) {
	static char *b;
	for (int c; (c = getc(in)) != EOF;) {
		char n[4];
		if (fread(n, 4, 1, in) != 1) break;
		unsigned k = word(n) - 4;
		b = realloc(b, k + 1);
		if (k && fread(b, k, 1, in) != 1) break;
		b[k] = 0;
		if (c == 'R' && word(b)) printf("it wants a password\n");
		if (c == 'D') {
			char *p = b + 2;
			for (int i = 0, m = (unsigned char)b[0] << 8 | (unsigned char)b[1]; i < m; i++) {
				int l = (int)word(p);
				p += 4;
				printf("%s%.*s", i ? "|" : "", l < 0 ? 4 : l, l < 0 ? "NULL" : p);
				if (l > 0) p += l;
			}
			putchar('\n');
		}
		if (c == 'E' || c == 'N')
			for (char *p = b; *p; p += strlen(p) + 1) if (*p == 'M') printf("%s: %s\n", c == 'E' ? "error" : "notice", p + 1);
		if (c == 'Z') return 1;
	}
	return 0;
}
int main(int c, char **v) {
	struct sockaddr_in a = { 0 };
	char line[10000];
	int fd = -1;
	a.sin_family = AF_INET;
	a.sin_port = htons(atoi(v[1]));
	a.sin_addr.s_addr = inet_addr("127.0.0.1");
	for (int i = 0; i < 100; i++) {
		fd = socket(AF_INET, SOCK_STREAM, 0);
		if (!connect(fd, (struct sockaddr *)&a, sizeof a)) break;
		close(fd);
		fd = -1;
		nanosleep(&(struct timespec){ 0, 100000000 }, NULL);
	}
	if (fd < 0) { puts("nothing answers"); return 1; }
	in = fdopen(fd, "r");
	out = fdopen(dup(fd), "w");
	static const char who[] = "user\0postgres\0database\0postgres\0";
	put(sizeof who + 8);
	put(3 << 16);
	fwrite(who, sizeof who, 1, out);
	fflush(out);
	if (!answers()) { puts("it hung up"); return 1; }
	while (fgets(line, sizeof line, stdin)) {
		line[strcspn(line, "\n")] = 0;
		putc('Q', out);
		put(strlen(line) + 5);
		fwrite(line, strlen(line) + 1, 1, out);
		fflush(out);
		if (!answers()) { puts("it hung up"); return 1; }
	}
	putc('X', out);
	put(4);
	fflush(out);
	return 0;
}

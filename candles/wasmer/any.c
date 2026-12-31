// any A B >C: A & B are the same program, linked for data that starts DELTA higher in B. C is A, after a list of where its addresses are, so
// that wasix can move it to anywhere, see larger in wasix.c. A starts at 1 GiB, where all addresses in code have 5 bytes, as they can up to 2 GiB.
// C has how many there are, where each is, then A. Those are ints, & a place has what's there in its top 2 bits: 0 an address in code,
// 1 one in data, & 2 how many pages of memory it starts with, in 3 bytes
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char *slurp(const char *f, int *n) {
	FILE *i = fopen(f, "r");
	unsigned char *p = malloc(1 << 24);
	if (!i || !p) { perror(f); exit(1); }
	*n = fread(p, 1, (1 << 24) - 8, i);
	memset(p + *n, 0, 8);
	fclose(i);
	return p;
}
// the number of n bytes at p, or -1 if it has another size
static int leb(const unsigned char *p, int n) {
	int v = 0;
	for (int i = 0; i < n; i++) {
		if (p[i] >> 7 != (i < n - 1)) return -1;
		v |= (p[i] & 127) << i * 7;
	}
	return v;
}
int main(int c, char **v) {
	int n, m, k = 0, pages = 0;
	if (c != 3) return 2;
	unsigned char *a = slurp(v[1], &n), *b = slurp(v[2], &m);
	int *at = malloc((n + 1) * sizeof *at);
	if (n != m || !at) { fputs("any: they differ in size\n", stderr); return 1; }
	for (int i = 0; i < n;) {
		int x, y;
		if (a[i] == b[i]) { i++; continue; }
		memcpy(&x, a + i, 4);
		memcpy(&y, b + i, 4);
		if (y - x == DELTA) at[++k] = i | 1 << 30, i += 4;
		else if ((x = leb(a + i, 5)) > 0 && leb(b + i, 5) - x == DELTA) at[++k] = i, i += 5;
		else if (!pages++ && (x = leb(a + i, 3)) >= 16384 && (y = leb(b + i, 3) - x) > 0 && y <= DELTA / 65536 + 1) at[++k] = i | 2 << 30, i += 3;
		else { fprintf(stderr, "any: they differ at %d, in what isn't an address\n", i); return 1; }
	}
	if (pages != 1) { fputs("any: no memory\n", stderr); return 1; }
	at[0] = k;
	fwrite(at, sizeof *at, k + 1, stdout);
	fwrite(a, 1, n, stdout);
	return fflush(stdout) ? 1 : 0;
}

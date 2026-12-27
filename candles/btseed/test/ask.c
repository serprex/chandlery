// ask PORT INFOHASH ROOT    asks a peer what those with only a magnet do. The info dict goes to ./meta, & the hashes of the first 2 pieces to ./hashes.
// It then asks for hashes & a block that aren't there. Status 3 if it doesn't know the torrent
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int s;
static unsigned char m[32768];
static unsigned n;
static void die(const char *why) {
	puts(why);
	exit(1);
}
static int all(void *p, size_t len) {
	for (size_t k = 0; k < len;) {
		ssize_t r = read(s, (char *)p + k, len - k);
		if (r <= 0) return 0;
		k += r;
	}
	return 1;
}
static void hex(unsigned char *out, const char *in) {
	for (int i = 0; i < 32; i++) {
		unsigned x;
		if (sscanf(in + 2 * i, "%2x", &x) != 1) die("bad hex");
		out[i] = x;
	}
}
// the next message with this id
static int next(int id) {
	do {
		if (!all(m, 4)) return 0;
		n = m[2] << 8 | m[3];
		if (m[0] || m[1] || n > sizeof m || !all(m, n)) die("a message that's wrong");
	} while (!n || m[0] != id);
	return 1;
}
static void put(const char *name, const void *p, size_t len) {
	FILE *f = fopen(name, "w");
	if (!f || fwrite(p, 1, len, f) != len || fclose(f)) die("can't write");
}
int main(int argc, char **argv) {
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(atoi(argv[1])), .sin_addr.s_addr = htonl(0x7f000001) };
	unsigned char hi[68] = "\23BitTorrent protocol", hash[32], q[53] = { 0, 0, 0, 49, 21 };
	hex(hash, argv[2]);
	hex(q + 5, argv[3]);
	hi[25] = 0x10;
	memcpy(hi + 28, hash, 20);
	s = socket(AF_INET, SOCK_STREAM, 0);
	if (s < 0 || connect(s, (struct sockaddr *)&a, sizeof a)) die("can't connect");
	write(s, hi, 68);
	if (!all(m, 68)) return 3;
	if (memcmp(m, hi, 20) || memcmp(m + 28, hash, 20) || !(m[25] & 0x10)) die("a hello that's wrong");
	// our id for ut_metadata is 7
	write(s, "\0\0\0\34\24\0d1:md11:ut_metadatai7eee", 32);
	if (!next(20) || m[1] || !strstr((char *)m + 2, "11:ut_metadatai1e")) die("no ut_metadata");
	write(s, "\0\0\0\33\24\1d8:msg_typei0e5:piecei0ee", 31);
	if (!next(20) || m[1] != 7) die("no info dict");
	unsigned char *p = m + 2;
	while (p < m + n - 4 && memcmp(p, "eed9:", 5)) p++;
	put("meta", p + 2, m + n - p - 2);
	// 64 blocks are a piece, so pieces are 6 up
	q[40] = 6;
	q[48] = 2;
	write(s, q, 53);
	if (!next(22) || n != 49 + 64) die("no hashes");
	put("hashes", m + 49, 64);
	// one block with all that lead to the root: 7, less none as 2 blocks aren't more than it gives by itself
	q[40] = 0;
	q[48] = 2;
	q[52] = 7;
	write(s, q, 53);
	if (!next(22) || n != 49 + 32 * (2 + 6)) die("not the hashes that lead to the root");
	q[40] = 9;
	write(s, q, 53);
	if (!next(23)) die("hashes that can't be weren't refused");
	write(s, "\0\0\0\1\2\0\0\0\15\6\0\0\0\11\0\0\0\0\0\0\100\0", 22);
	if (next(7)) die("it gave a block that isn't there");
	return 0;
}

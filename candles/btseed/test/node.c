// node PORT    a DHT node for candle.sh. It gives a token, & as peers those that told it they have the torrent, once they give that token back
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>

static struct { char hash[20]; int port; } told[16];
static int ntold;

static char *find(char *q, size_t n, const char *s) {
	for (size_t i = 0; i + strlen(s) <= n; i++) if (!memcmp(q + i, s, strlen(s))) return q + i + strlen(s);
	return NULL;
}
int main(int argc, char **argv) {
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(atoi(argv[1])), .sin_addr.s_addr = htonl(0x7f000001) };
	int s = socket(AF_INET, SOCK_DGRAM, 0);
	if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof a)) return perror("bind"), 1;
	puts("ready");
	fflush(stdout);
	for (;;) {
		char q[2048], r[512];
		socklen_t len = sizeof a;
		ssize_t n = recvfrom(s, q, sizeof q - 1, 0, (struct sockaddr *)&a, &len);
		if (n < 0) return perror("recvfrom"), 1;
		q[n] = 0;
		char *tag = find(q, n, "1:t4:"), *hash = find(q, n, "9:info_hash20:"), *port = find(q, n, "4:porti");
		if (!tag || !hash || memcmp(q + n - 7, "1:y1:qe", 7)) return puts("a query that's wrong"), 1;
		int k = sprintf(r, "d1:rd2:id20:aaaaaaaaaaaaaaaaaaaa");
		if (find(q, n, "13:announce_peer")) {
			if (!port || !find(q, n, "5:token5:to:en")) return puts("told without the token"), 1;
			if (ntold < 16) memcpy(told[ntold].hash, hash, 20), told[ntold++].port = atoi(port);
			puts("told");
			fflush(stdout);
		} else {
			k += sprintf(r + k, "5:token5:to:en6:valuesl");
			for (int i = 0; i < ntold; i++) if (!memcmp(told[i].hash, hash, 20)) {
				k += sprintf(r + k, "6:");
				memcpy(r + k, "\177\0\0\1", 4);
				r[k + 4] = told[i].port >> 8;
				r[k + 5] = told[i].port;
				k += 6;
			}
			r[k++] = 'e';
		}
		k += sprintf(r + k, "e1:t4:");
		memcpy(r + k, tag, 4);
		k += 4;
		k += sprintf(r + k, "1:y1:re");
		sendto(s, r, k, 0, (struct sockaddr *)&a, len);
	}
}

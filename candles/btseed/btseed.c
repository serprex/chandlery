// btseed [-d HOST:PORT] [-p PORT] [DIR]    gives the files in DIR to BitTorrent peers, for each DIR/torrents/*.torrent. DIR is /var/wick if not given.
// Each is a BitTorrent v2 torrent with one file, as index.sh makes. It looks in DIR each minute, so torrents can come & go while it runs.
// A file is only given if it has the Merkle root its torrent says.
// Peers connect to PORT, 6881 if not given, which has to be reachable from outside. It tells the DHT it's there every 15 minutes.
// -d has it ask that DHT node first, & not the usual ones.
// It only uploads, never connects to a peer, & doesn't answer DHT queries. IPv4 only.
// Status: 1 when it can't start, 2 when used wrong. Else it runs until it's killed
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

typedef unsigned char byte;
enum {
	BLOCK = 16384, MOST = 1 << 30, TORRENT = 1 << 22, INFO = BLOCK, // most bytes of a file, a .torrent & its info dict
	CONNS = 64, HASHES = 512, // peers at once, & hashes a peer can ask for at once
	ROOM = 18000, // more than the longest answer
	NODES = 256, NEAR = 32, KEEP = 64, TELL = 8, // DHT nodes known, those worth asking, kept for the next torrent, & told we're here
	STEP = 250, SETTLE = 2000, LOOKUP = 15000, SCAN = 60000, SOON = 60000, AGAIN = 900000, IDLE = 180000, // in ms
	METADATA = 1, // the id we give ut_metadata
};
static void die(const char *s) {
	fprintf(stderr, "btseed: %s\n", s);
	exit(1);
}
static long long now(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}
static void put32(byte *p, uint32_t x) { for (int i = 0; i < 4; i++) p[i] = x >> (24 - 8 * i); }
static uint32_t get32(const byte *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

void sha256(byte *out, const byte *p, size_t n); // in sha256.wa

// ---- bencode: d KEY VALUE .. e, l VALUE .. e, i NUMBER e, or LENGTH:BYTES

// the string at p, whose length goes in n, or NULL
static const byte *string(const byte *p, const byte *end, size_t *n) {
	const byte *s = p;
	if (!p) return NULL;
	for (*n = 0; p < end && *p >= '0' && *p <= '9' && *n < TORRENT; p++) *n = *n * 10 + *p - '0';
	return p > s && p < end && *p == ':' && (size_t)(end - p - 1) >= *n ? p + 1 : NULL;
}
// what's after the value at p, or NULL
static const byte *after(const byte *p, const byte *end, int deep) {
	size_t n;
	if (p == end || deep > 8) return NULL;
	if (*p == 'd' || *p == 'l') {
		for (p++; p < end && *p != 'e';) if (!(p = after(p, end, deep + 1))) return NULL;
		return p < end ? p + 1 : NULL;
	}
	if (*p == 'i') return (p = memchr(p, 'e', end - p)) ? p + 1 : NULL;
	return (p = string(p, end, &n)) ? p + n : NULL;
}
// the value key has in the dict at p, or NULL
static const byte *value(const byte *p, const byte *end, const char *key) {
	size_t n;
	if (!p || p == end || *p != 'd') return NULL;
	for (p++; p < end && *p != 'e';) {
		const byte *k = string(p, end, &n);
		if (!k) return NULL;
		if (n == strlen(key) && !memcmp(k, key, n)) return k + n < end ? k + n : NULL;
		if (!(p = after(k + n, end, 0))) return NULL;
	}
	return NULL;
}
// the number at p, or -1 if it's none, or over MOST
static long number(const byte *p, const byte *end) {
	long x = 0;
	if (!p || p == end || *p++ != 'i' || p == end || *p == 'e') return -1;
	for (; p < end && *p >= '0' && *p <= '9'; p++) if ((x = x * 10 + *p - '0') > MOST) return -1;
	return p < end && *p == 'e' ? x : -1;
}

// ---- torrents

struct mark { long long size, sec, nsec, inode; }; // tells if a file changed
struct torrent {
	struct torrent *rest;
	char *name; // of its .torrent
	char file[256];
	struct mark was, file_was;
	int fd, seen; // fd is -1 if it can't be given, which is only said once
	byte hash[32], root[32], *info, *tree; // tree has 2 << height hashes: the root is 1, & those below K are 2K & 2K+1
	size_t ninfo, size, piece;
	int height;
	long long tell_at; // when the DHT has to hear of it
};
static struct torrent *torrents;
static const char *dir = "/var/wick";

static struct mark mark_of(const char *path) {
	struct stat s;
	struct mark m = { -1, 0, 0, 0 };
	if (!stat(path, &s) && S_ISREG(s.st_mode)) m = (struct mark){ s.st_size, s.st_mtim.tv_sec, s.st_mtim.tv_nsec, s.st_ino };
	return m;
}
static int same(struct mark a, struct mark b) { return a.size == b.size && a.sec == b.sec && a.nsec == b.nsec && a.inode == b.inode; }
static void path_of(char *out, size_t n, const char *in, const char *name) { snprintf(out, n, "%s/%s%s", dir, in, name); }

static size_t pieces(const struct torrent *t) { return (t->size + t->piece - 1) / t->piece; }

// hashes the file. Those of blocks that are missing at the end are 0. Gives 0 if it isn't what the torrent says
static int plant(struct torrent *t) {
	static byte block[BLOCK];
	size_t blocks = (t->size + BLOCK - 1) / BLOCK, width = 1;
	for (t->height = 0; width < blocks; width *= 2) t->height++;
	if (!(t->tree = calloc(2 * width, 32))) die("no memory");
	for (size_t i = 0; i < blocks; i++) {
		size_t n = i < blocks - 1 ? BLOCK : t->size - i * BLOCK;
		if (pread(t->fd, block, n, i * BLOCK) != (ssize_t)n) return 0;
		sha256(t->tree + 32 * (width + i), block, n);
	}
	for (size_t i = width - 1; i; i--) sha256(t->tree + 32 * i, t->tree + 64 * i, 64);
	return !memcmp(t->tree + 32, t->root, 32);
}
// reads the .torrent at path. Gives what's wrong with it, or NULL
static const char *parse(struct torrent *t, const char *path) {
	static byte text[TORRENT];
	const byte *end, *info, *p, *root;
	size_t n;
	long size, piece;
	int fd = open(path, O_RDONLY);
	if (fd < 0) return "can't be read";
	size_t len = 0;
	for (ssize_t r; len < sizeof text && (r = read(fd, text + len, sizeof text - len)) > 0;) len += r;
	close(fd);
	end = text + len;
	if (len == sizeof text || !(info = value(text, end, "info")) || !(end = after(info, end, 0))) return "isn't a torrent";
	if (number(value(info, end, "meta version"), end) != 2) return "isn't of BitTorrent v2";
	t->ninfo = end - info;
	if (t->ninfo > INFO) return "says too much";
	piece = number(value(info, end, "piece length"), end);
	p = value(info, end, "file tree");
	if (piece < BLOCK || piece & (piece - 1) || !p || *p != 'd' || !(p = string(p + 1, end, &n))) return "is wrong";
	if (!n || n >= sizeof t->file || memchr(p, '/', n) || memchr(p, 0, n) || *p == '.') return "has a file with a bad name";
	memcpy(t->file, p, n);
	p += n;
	const byte *next = after(p, end, 0);
	if (!next || next == end || *next != 'e' || !(p = value(p, end, ""))) return "has more than one file";
	size = number(value(p, end, "length"), end);
	root = string(value(p, end, "pieces root"), end, &n);
	if (size < 1 || !root || n != 32) return "is wrong, or its file is too large";
	t->size = size;
	t->piece = piece;
	memcpy(t->root, root, 32);
	if (!(t->info = malloc(t->ninfo))) die("no memory");
	memcpy(t->info, info, t->ninfo);
	sha256(t->hash, info, t->ninfo);
	return NULL;
}
static const char *load(struct torrent *t, const char *path) {
	char file[4096];
	const char *wrong = parse(t, path);
	if (wrong) return wrong;
	path_of(file, sizeof file, "", t->file);
	t->file_was = mark_of(file);
	if (t->file_was.size < 0) return "has no file here";
	if (t->file_was.size != (long long)t->size) return "has a file of another size";
	if ((t->fd = open(file, O_RDONLY | O_CLOEXEC)) < 0) return "has a file that can't be read";
	if (plant(t)) return NULL;
	close(t->fd);
	t->fd = -1;
	return "has a file with another Merkle root";
}

// ---- peers

struct conn {
	int fd; // -1 when it's not in use
	struct torrent *t; // NULL until it said which it wants
	int open, metadata; // whether it may ask, & the id it gave ut_metadata, or 0
	long long last; // when it last asked, or took some of what it asked for
	size_t nin, nout; // of bytes in in & out
	byte in[8192], out[4 * ROOM];
};
static struct conn conns[CONNS];

static void hang_up(struct conn *c) {
	close(c->fd);
	c->fd = -1;
}
static void say(struct conn *c, const void *p, size_t n) {
	memcpy(c->out + c->nout, p, n);
	c->nout += n;
}
// a message: its length, id & n bytes, which the caller fills in at what this gives
static byte *message(struct conn *c, int id, size_t n) {
	byte *p = c->out + c->nout;
	put32(p, n + 1);
	p[4] = id;
	c->nout += 5 + n;
	return p + 5;
}
// extended with ut_metadata, by which those with only a magnet get the info dict
static void say_hello(struct conn *c, int extended) {
	byte hi[68] = "\23BitTorrent protocol";
	size_t n = (pieces(c->t) + 7) / 8;
	hi[25] = 0x10; // ut_metadata & the like
	hi[27] = 0x10; // v2
	memcpy(hi + 28, c->t->hash, 20);
	memcpy(hi + 48, "-WX0001-", 8);
	getentropy(hi + 56, 12);
	say(c, hi, 68);
	byte *p = message(c, 5, n);
	memset(p, 255, n);
	if (pieces(c->t) % 8) p[n - 1] = 255 << (8 - pieces(c->t) % 8);
	if (!extended) return;
	char s[128];
	n = sprintf(s, "d1:md11:ut_metadatai%dee13:metadata_sizei%zue4:reqqi250ee", METADATA, c->t->ninfo);
	p = message(c, 20, n + 1);
	*p = 0;
	memcpy(p + 1, s, n);
}
static int give_block(struct conn *c, const byte *q) {
	size_t piece = get32(q), at = get32(q + 4), n = get32(q + 8);
	const struct torrent *t = c->t;
	if (!c->open || piece >= pieces(t) || !n || n > BLOCK || at >= t->piece || n > t->piece - at) return 0;
	at += piece * t->piece;
	if (at >= t->size || n > t->size - at) return 0;
	byte *p = message(c, 7, 8 + n);
	memcpy(p, q, 8);
	return pread(t->fd, p + 8, n, at) == (ssize_t)n;
}
// hashes of the tree, which those with only a magnet need too. q has the root, then 4 numbers: how far above the blocks, the first one, how many,
// & how far up from there to go with the hashes that lead to the root. Those that follow from the ones it gets are left out
static void give_hashes(struct conn *c, const byte *q) {
	const struct torrent *t = c->t;
	uint32_t up = get32(q + 32), first = get32(q + 36), n = get32(q + 40), proof = get32(q + 44);
	size_t width = up <= (uint32_t)t->height ? (size_t)1 << (t->height - up) : 0, k = width + first, more = 0;
	if (memcmp(q, t->root, 32) || !n || n > HASHES || n & (n - 1) || n > width || first >= width || first % n || proof > t->height - up) {
		memcpy(message(c, 23, 48), q, 48);
		return;
	}
	byte *start = c->out + c->nout, *p = message(c, 22, 48 + 32 * n);
	memcpy(p, q, 48);
	memcpy(p + 48, t->tree + 32 * k, 32 * n);
	p += 48 + 32 * n;
	for (uint32_t i = 0, covers = 2; i < proof; i++, covers *= 2) {
		k /= 2;
		if (covers < n || k < 2) continue;
		memcpy(p + 32 * more++, t->tree + 32 * (k ^ 1), 32);
	}
	c->nout += 32 * more;
	put32(start, 49 + 32 * (n + more));
}
static int extended(struct conn *c, const byte *p, const byte *end) {
	if (p == end) return 0;
	int id = *p++;
	if (!id) {
		long m = number(value(value(p, end, "m"), end, "ut_metadata"), end);
		c->metadata = m > 0 && m < 256 ? m : 0;
		return 1;
	}
	if (id != METADATA || !c->metadata || number(value(p, end, "msg_type"), end) != 0) return 1;
	long piece = number(value(p, end, "piece"), end);
	char s[96];
	// it's all in the first piece, as INFO is no more than one has
	int n = piece ? sprintf(s, "d8:msg_typei2e5:piecei%ldee", piece) : sprintf(s, "d8:msg_typei1e5:piecei0e10:total_sizei%zuee", c->t->ninfo);
	if (piece < 0) return 0;
	byte *out = message(c, 20, 1 + n + (piece ? 0 : c->t->ninfo));
	*out = c->metadata;
	memcpy(out + 1, s, n);
	if (!piece) memcpy(out + 1 + n, c->t->info, c->t->ninfo);
	return 1;
}
// one message, without its length. Gives 0 if it's no good
static int hear(struct conn *c, const byte *p, size_t n) {
	if (!n) return 1;
	switch (*p) {
	case 2:
		if (!c->open) message(c, 1, 0);
		c->open = 1;
		return 1;
	case 6:
		c->last = now();
		return n == 13 && give_block(c, p + 1);
	case 20:
		return extended(c, p + 1, p + n);
	case 21:
		if (n != 49) return 0;
		c->last = now();
		give_hashes(c, p + 1);
		return 1;
	}
	return 1;
}
// answers what's in c->in, as long as there's room. Gives 0 if we're done with it
static int answer(struct conn *c) {
	size_t at = 0;
	if (!c->t) {
		if (c->nin < 68) return 1;
		// one that tries it encrypted first ends here. It then connects again without
		if (memcmp(c->in, "\23BitTorrent protocol", 20)) return 0;
		for (struct torrent *t = torrents; t && !c->t; t = t->rest) if (t->fd >= 0 && !memcmp(c->in + 28, t->hash, 20)) c->t = t;
		if (!c->t) return 0;
		say_hello(c, c->in[25] & 0x10);
		at = 68;
	}
	while (c->nin - at >= 4 && sizeof c->out - c->nout >= ROOM) {
		size_t n = get32(c->in + at);
		if (n > sizeof c->in - 4) return 0;
		if (c->nin - at - 4 < n) break;
		if (!hear(c, c->in + at + 4, n)) return 0;
		at += 4 + n;
	}
	memmove(c->in, c->in + at, c->nin -= at);
	return 1;
}
// Gives 0 if we're done with it
static int serve(struct conn *c, int events) {
	if (events & (POLLIN | POLLHUP | POLLERR) && c->nin < sizeof c->in) {
		ssize_t r = read(c->fd, c->in + c->nin, sizeof c->in - c->nin);
		if (!r || (r < 0 && errno != EAGAIN && errno != EINTR)) return 0;
		if (r > 0) c->nin += r;
	}
	// again after each write, as poll says nothing of what's still in c->in
	for (;;) {
		if (!answer(c)) return 0;
		if (!c->nout) return 1;
		ssize_t r = write(c->fd, c->out, c->nout);
		if (r <= 0) return r < 0 && (errno == EAGAIN || errno == EINTR);
		memmove(c->out, c->out + r, c->nout -= r);
		c->last = now();
	}
}
static struct conn *room(void) {
	for (struct conn *c = conns; c < conns + CONNS; c++) if (c->fd < 0) return c;
	return NULL;
}
static void let_in(int door) {
	struct conn *c = room();
	int fd = c ? accept(door, NULL, NULL) : -1;
	if (fd < 0) return;
	if (fcntl(fd, F_SETFL, O_NONBLOCK)) {
		close(fd);
		return;
	}
	c->fd = fd;
	c->t = NULL;
	c->open = c->metadata = c->nin = c->nout = 0;
	c->last = now();
}

// ---- DHT

// those nearest to the infohash of seeking, nearest first. far is their id xor that. One that answered has a token, which it wants back when it's told
static struct node { byte far[20], token[64]; size_t ntoken; struct addr { byte ip[4], port[2]; } at; int asked; } nodes[NODES];
static struct torrent *seeking;
static int nnodes, udp, port = 6881;
static byte me[20], tag[4];

static void add_node(const byte *id, const byte *at) {
	byte far[20];
	int k = nnodes;
	if (!at[4] && !at[5]) return;
	for (int i = 0; i < 20; i++) far[i] = id[i] ^ seeking->hash[i];
	for (int i = 0; i < nnodes; i++) if (!memcmp(&nodes[i].at, at, 6)) return;
	while (k && memcmp(far, nodes[k - 1].far, 20) < 0) k--;
	if (k == NODES) return;
	if (nnodes < NODES) nnodes++;
	memmove(nodes + k + 1, nodes + k, (nnodes - 1 - k) * sizeof *nodes);
	memset(nodes + k, 0, sizeof *nodes);
	memcpy(nodes[k].far, far, 20);
	memcpy(&nodes[k].at, at, 6);
}
static void send_to(const struct addr *at, const void *p, size_t n) {
	struct sockaddr_in a = { .sin_family = AF_INET };
	memcpy(&a.sin_addr, at->ip, 4);
	memcpy(&a.sin_port, at->port, 2);
	sendto(udp, p, n, 0, (struct sockaddr *)&a, sizeof a);
}
static void ask_node(const struct addr *at) {
	// ro says we don't answer
	byte q[] = "d1:ad2:id20:....................9:info_hash20:....................e1:q9:get_peers2:roi1e1:t4:....1:y1:qe";
	memcpy(q + 12, me, 20);
	memcpy(q + 46, seeking->hash, 20);
	memcpy(q + 93, tag, 4);
	send_to(at, q, sizeof q - 1);
}
static void tell_node(const struct node *d) {
	byte q[256] = "d1:ad2:id20:....................9:info_hash20:....................";
	memcpy(q + 12, me, 20);
	memcpy(q + 46, seeking->hash, 20);
	int n = 66 + sprintf((char *)q + 66, "4:porti%de5:token%zu:", port, d->ntoken);
	memcpy(q + n, d->token, d->ntoken);
	n += d->ntoken;
	n += sprintf((char *)q + n, "e1:q13:announce_peer2:roi1e1:t4:....1:y1:qe");
	memcpy(q + n - 11, tag, 4);
	send_to(&d->at, q, n);
}
static void hear_nodes(void) {
	static byte m[2048];
	struct sockaddr_in a;
	socklen_t len = sizeof a;
	ssize_t got;
	size_t n;
	for (; (got = recvfrom(udp, m, sizeof m, 0, (struct sockaddr *)&a, &len)) > 0; len = sizeof a) {
		const byte *end = m + got, *p = string(value(m, end, "t"), end, &n), *r = value(m, end, "r");
		if (!seeking || !p || n != 4 || memcmp(p, tag, 4)) continue;
		byte at[6];
		memcpy(at, &a.sin_addr, 4);
		memcpy(at + 4, &a.sin_port, 2);
		// the first one asked isn't in nodes yet
		if ((p = string(value(r, end, "id"), end, &n)) && n == 20) add_node(p, at);
		if ((p = string(value(r, end, "token"), end, &n)) && n && n <= sizeof nodes->token)
			for (int i = 0; i < nnodes; i++) if (!memcmp(&nodes[i].at, at, 6)) {
				memcpy(nodes[i].token, p, n);
				nodes[i].ntoken = n;
				nodes[i].asked = 1;
			}
		if ((p = string(value(r, end, "nodes"), end, &n))) for (; n >= 26; n -= 26, p += 26) add_node(p, p + 20);
	}
}
// asks each address of HOST:PORT
static int ask_first(const char *s) {
	char host[256], *colon;
	struct addrinfo hints = { .ai_family = AF_INET, .ai_socktype = SOCK_DGRAM }, *all;
	if (strlen(s) >= sizeof host || !(colon = strrchr(strcpy(host, s), ':'))) return 0;
	*colon++ = 0;
	if (getaddrinfo(host, colon, &hints, &all)) return 0;
	for (struct addrinfo *a = all; a; a = a->ai_next) {
		struct sockaddr_in *in = (struct sockaddr_in *)a->ai_addr;
		struct addr at;
		memcpy(at.ip, &in->sin_addr, 4);
		memcpy(at.port, &in->sin_port, 2);
		ask_node(&at);
	}
	freeaddrinfo(all);
	return 1;
}
// starts with the nodes that answered for the last torrent, so the usual ones are rarely needed
static void seek(struct torrent *t, const byte *last, const char **first) {
	static struct node old[KEEP];
	int n = 0;
	for (int i = 0; i < nnodes && n < KEEP; i++) if (nodes[i].ntoken) old[n++] = nodes[i];
	nnodes = 0;
	seeking = t;
	getentropy(tag, sizeof tag);
	for (int i = 0; i < n; i++) {
		byte id[20];
		for (int k = 0; k < 20; k++) id[k] = old[i].far[k] ^ last[k];
		add_node(id, (byte *)&old[i].at);
	}
	if (!nnodes) for (; *first; first++) ask_first(*first);
}
// finds the nodes nearest to one torrent at a time, & tells them we have it
static void tell_dht(long long t, const char **first) {
	static long long until, asked;
	static byte last[20];
	static int silent;
	if (!seeking) {
		struct torrent *next = NULL;
		for (struct torrent *x = torrents; x; x = x->rest) if (x->fd >= 0 && x->tell_at <= t && (!next || x->tell_at < next->tell_at)) next = x;
		if (!next) return;
		seek(next, last, first);
		memcpy(last, next->hash, 20);
		// looking up the usual ones can take a while
		until = now() + LOOKUP;
		asked = 0;
	}
	if (t < asked + STEP) return;
	int k = 0;
	for (int i = 0; i < nnodes && i < NEAR && k < 8; i++) {
		if (nodes[i].asked) continue;
		nodes[i].asked = 1;
		ask_node(&nodes[i].at);
		k++;
	}
	if (k) asked = t;
	if (t < until && (k || !nnodes || t < asked + SETTLE)) return;
	int told = 0;
	for (int i = 0; i < nnodes && told < TELL; i++) if (nodes[i].ntoken) tell_node(&nodes[i]), told++;
	if (!told && !silent) fputs("btseed: no DHT node answers, so peers can't find this. It'll keep trying\n", stderr);
	if (told && silent) fputs("btseed: DHT nodes answer again\n", stderr);
	silent = !told;
	seeking->tell_at = t + (told ? AGAIN : SOON);
	seeking = NULL;
}

// ---- the rest

static void forget(struct torrent **at) {
	struct torrent *t = *at;
	*at = t->rest;
	for (struct conn *c = conns; c < conns + CONNS; c++) if (c->fd >= 0 && c->t == t) hang_up(c);
	if (seeking == t) seeking = NULL;
	if (t->fd >= 0) {
		printf("- %s\n", t->file);
		close(t->fd);
	}
	free(t->name);
	free(t->info);
	free(t->tree);
	free(t);
}
// looks at what's in DIR. Gives 1 if there may be more, as it only loads one torrent, so that peers needn't wait for all
static int scan(void) {
	char path[4096];
	path_of(path, sizeof path, "torrents", "");
	DIR *d = opendir(path);
	int loaded = 0;
	// it could be there again later, but then all start anew
	for (struct torrent *t = torrents; t; t = t->rest) t->seen = 0;
	for (struct dirent *e; d && !loaded && (e = readdir(d));) {
		size_t n = strlen(e->d_name);
		if (n < 9 || strcmp(e->d_name + n - 8, ".torrent")) continue;
		struct torrent **at = &torrents, *t;
		while (*at && strcmp((*at)->name, e->d_name)) at = &(*at)->rest;
		path_of(path, sizeof path, "torrents/", e->d_name);
		struct mark is = mark_of(path);
		if (is.size < 0) continue;
		if ((t = *at)) {
			char file[4096];
			path_of(file, sizeof file, "", t->file);
			if (same(t->was, is) && (!*t->file || same(t->file_was, mark_of(file)))) {
				t->seen = 1;
				continue;
			}
			forget(at);
		}
		if (!(t = calloc(1, sizeof *t)) || !(t->name = strdup(e->d_name))) die("no memory");
		t->fd = -1;
		t->was = is;
		t->rest = torrents;
		torrents = t;
		const char *wrong = load(t, path);
		if (wrong) fprintf(stderr, "btseed: %s %s\n", t->name, wrong);
		else printf("+ %s\n", t->file);
		loaded = 1;
	}
	if (d) closedir(d);
	for (struct torrent **at = &torrents; !loaded && *at;) {
		if ((*at)->seen) at = &(*at)->rest;
		else forget(at);
	}
	fflush(stdout);
	return loaded;
}
static void usage(void) {
	fputs("usage: btseed [-d HOST:PORT] [-p PORT] [DIR]\n", stderr);
	exit(2);
}

int main(int argc, char **argv) {
	static const char *usual[] = { "dht.libtorrent.org:25401", "router.bittorrent.com:6881", "dht.transmissionbt.com:6881", NULL }, *given[2];
	const char **first = usual;
	int o, door, on = 1;
	while ((o = getopt(argc, argv, "d:p:")) != -1) {
		if (o == 'd') *given = optarg, first = given;
		else if (o == 'p') {
			char *end;
			port = strtol(optarg, &end, 10);
			if (!*optarg || *end || port < 1 || port > 65535) usage();
		} else usage();
	}
	if (argc - optind > 1) usage();
	if (optind < argc) dir = argv[optind];
	signal(SIGPIPE, SIG_IGN);
	getentropy(me, sizeof me);
	for (struct conn *c = conns; c < conns + CONNS; c++) c->fd = -1;

	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(port) };
	door = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
	udp = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0);
	if (door < 0 || udp < 0) die(strerror(errno));
	setsockopt(door, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
	if (bind(door, (struct sockaddr *)&a, sizeof a) || listen(door, 16)) {
		fprintf(stderr, "btseed: port %d: %s\n", port, strerror(errno));
		return 1;
	}

	for (long long scan_at = 0;;) {
		long long t = now();
		if (t >= scan_at && !scan()) scan_at = t + SCAN;
		t = now();
		tell_dht(t, first);
		struct pollfd fds[CONNS + 2] = { { .fd = udp, .events = POLLIN }, { .fd = room() ? door : -1, .events = POLLIN } };
		for (int i = 0; i < CONNS; i++) {
			struct conn *c = &conns[i];
			if (c->fd >= 0 && t - c->last > IDLE) hang_up(c);
			fds[i + 2].fd = c->fd;
			// one that doesn't take its answers isn't listened to
			fds[i + 2].events = (sizeof c->out - c->nout >= ROOM ? POLLIN : 0) | (c->nout ? POLLOUT : 0);
		}
		if (poll(fds, CONNS + 2, t >= scan_at ? 0 : seeking ? STEP : 1000) < 0 && errno != EINTR) die(strerror(errno));
		if (fds[0].revents) hear_nodes();
		for (int i = 0; i < CONNS; i++) if (conns[i].fd >= 0 && fds[i + 2].revents && !serve(&conns[i], fds[i + 2].revents)) hang_up(&conns[i]);
		// after the others, as what poll said is about those that were there then
		if (fds[1].revents) let_in(door);
	}
}

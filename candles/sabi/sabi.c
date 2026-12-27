// sabi [-e edition] [-C option] .. [-o file] main.rs [file ..]    compiles a Rust program. candle.sh has more.
//   -C is rustc's, as -C opt-level=3
//   other files are those main.rs uses, as modules & what it has in include_str!
// Status: 0, 1 when it doesn't compile, 2 when used wrong
//
// It has three programs do the work: sabi-analyse makes units of IR from the source, sabi-emit an object of each, & sabi-link a program of those.
// Each reads /in/input, & what that refers to in /store, where a file is named by its BLAKE3, in a dir named by the first 2 digits. It writes /out/result, & what that refers to in
// /out/staged. All these are structs of sabi's: 8 bytes for its kind, then its fields. A number has 4 bytes, low first, a text or list starts with
// how many it has, & a ref is a kind & a digest. crates/sabi-contracts/shapes.txt in sabi's repo has them all
#include <errno.h>
#include <ftw.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

enum { DIGEST = 32, REF = 8 + DIGEST, UNITS = 4 };
extern char **environ;
static char tmp[] = "/tmp/sabi.XXXXXX";
static int made;	// tmp is there

static void die(const char *fmt, ...) {
	va_list a;
	fputs("sabi: ", stderr);
	va_start(a, fmt);
	vfprintf(stderr, fmt, a);
	va_end(a);
	fputc('\n', stderr);
	exit(1);
}
static void usage(void) {
	fputs("usage: sabi [-e edition] [-C option] .. [-o file] main.rs [file ..]\n", stderr);
	exit(2);
}
static int gone(const char *p, const struct stat *s, int type, struct FTW *w) {
	(void)s, (void)type, (void)w;
	remove(p);
	return 0;
}
static void clean(void) {
	if (made) nftw(tmp, gone, 8, FTW_DEPTH | FTW_PHYS);
}

// ---- bytes

typedef struct { unsigned char *p; size_t n, cap; } Buf;
static void put(Buf *b, const void *p, size_t n) {
	if (b->cap - b->n < n) {
		b->cap = (b->n + n) * 2;
		if (!(b->p = realloc(b->p, b->cap))) die("no memory");
	}
	if (n) memcpy(b->p + b->n, p, n);
	b->n += n;
}
static void put_num(Buf *b, uint32_t v) { put(b, (unsigned char[]){ v, v >> 8, v >> 16, v >> 24 }, 4); }
static void put_text(Buf *b, const char *s) {
	put_num(b, strlen(s));
	put(b, s, strlen(s));
}
// a kind is FNV-1a of its name
static void put_kind(Buf *b, const char *name) {
	uint64_t h = 0xcbf29ce484222325;
	for (; *name; name++) h = (h ^ (unsigned char)*name) * 0x100000001b3;
	put_num(b, h);
	put_num(b, h >> 32);
}
static char *join(const char *fmt, ...) {
	va_list a;
	va_start(a, fmt);
	int n = vsnprintf(NULL, 0, fmt, a);
	va_end(a);
	char *s = malloc(n + 1);
	if (!s) die("no memory");
	va_start(a, fmt);
	vsnprintf(s, n + 1, fmt, a);
	va_end(a);
	return s;
}
static Buf load(const char *path) {
	Buf b = { 0 };
	char part[65536];
	FILE *f = fopen(path, "r");
	if (!f) die("%s: %s", path, strerror(errno));
	for (size_t n; (n = fread(part, 1, sizeof part, f));) put(&b, part, n);
	if (ferror(f)) die("%s: %s", path, strerror(errno));
	fclose(f);
	return b;
}
static void save(const char *path, const void *p, size_t n) {
	FILE *f = fopen(path, "w");
	if (!f) die("%s: %s", path, strerror(errno));
	if (fwrite(p, 1, n, f) != n || fclose(f)) die("%s: %s", path, strerror(errno));
}

// what's being read, & where in it
typedef struct { Buf b; size_t at; } In;
static const unsigned char *take(In *in, size_t n) {
	if (in->b.n - in->at < n) die("a result ends too soon");
	in->at += n;
	return in->b.p + in->at - n;
}
static uint32_t num(In *in) {
	const unsigned char *p = take(in, 4);
	return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}
static int flag(In *in) { return *take(in, 1); }
static void skip_texts(In *in) {
	for (uint32_t n = num(in); n; n--) take(in, num(in));
}

// ---- BLAKE3

static const uint32_t IV[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
enum { START = 1, END = 2, PARENT = 4, ROOT = 8 };
static uint32_t ror(uint32_t x, int n) { return x >> n | x << (32 - n); }
static void mix(uint32_t *s, int a, int b, int c, int d, uint32_t x, uint32_t y) {
	s[a] += s[b] + x; s[d] = ror(s[d] ^ s[a], 16);
	s[c] += s[d]; s[b] = ror(s[b] ^ s[c], 12);
	s[a] += s[b] + y; s[d] = ror(s[d] ^ s[a], 8);
	s[c] += s[d]; s[b] = ror(s[b] ^ s[c], 7);
}
// changes cv by a block of len bytes
static void squeeze(uint32_t *cv, const unsigned char *p, size_t len, uint32_t count, int flags) {
	static const unsigned char order[16] = { 2, 6, 3, 10, 7, 0, 4, 13, 1, 11, 12, 5, 9, 14, 15, 8 };
	unsigned char block[64] = { 0 };
	uint32_t m[16], next[16], s[16];
	if (len) memcpy(block, p, len);
	for (int i = 0; i < 16; i++) m[i] = block[4 * i] | block[4 * i + 1] << 8 | block[4 * i + 2] << 16 | (uint32_t)block[4 * i + 3] << 24;
	memcpy(s, cv, 32);
	memcpy(s + 8, IV, 16);
	s[12] = count, s[13] = 0, s[14] = len, s[15] = flags;
	for (int round = 0; round < 7; round++) {
		mix(s, 0, 4, 8, 12, m[0], m[1]); mix(s, 1, 5, 9, 13, m[2], m[3]);
		mix(s, 2, 6, 10, 14, m[4], m[5]); mix(s, 3, 7, 11, 15, m[6], m[7]);
		mix(s, 0, 5, 10, 15, m[8], m[9]); mix(s, 1, 6, 11, 12, m[10], m[11]);
		mix(s, 2, 7, 8, 13, m[12], m[13]); mix(s, 3, 4, 9, 14, m[14], m[15]);
		for (int i = 0; i < 16; i++) next[i] = m[order[i]];
		memcpy(m, next, sizeof m);
	}
	for (int i = 0; i < 8; i++) cv[i] = s[i] ^ s[i + 8];
}
static void le(unsigned char *to, const uint32_t *w) {
	for (int i = 0; i < DIGEST; i++) to[i] = w[i / 4] >> i % 4 * 8;
}
// the digest of n bytes, the first of which are in chunk number count. root is ROOT for all there is
static void blake3(unsigned char *to, const unsigned char *p, size_t n, uint32_t count, int root) {
	uint32_t cv[8];
	memcpy(cv, IV, sizeof cv);
	if (n > 1024) {
		unsigned char two[64];
		size_t left = 1024;
		while (left * 2 < n) left *= 2;
		blake3(two, p, left, count, 0);
		blake3(two + 32, p + left, n - left, count + left / 1024, 0);
		squeeze(cv, two, 64, 0, PARENT | root);
	} else {
		int start = START;
		for (; n > 64; p += 64, n -= 64, start = 0) squeeze(cv, p, 64, count, start);
		squeeze(cv, p, n, count, start | END | root);
	}
	le(to, cv);
}

// ---- running the programs

typedef struct { char *v[4096]; int n; } List;
static void more(List *l, char *s) {
	if (l->n == sizeof l->v / sizeof *l->v - 1) die("too many files");
	l->v[l->n++] = s;
	l->v[l->n] = NULL;
}
static List store;	// box's flags for the files we made that belong in /store
static char *hex(const unsigned char *d) {
	char *s = malloc(2 * DIGEST + 1);
	if (!s) die("no memory");
	for (int i = 0; i < DIGEST; i++) sprintf(s + 2 * i, "%02x", d[i]);
	return s;
}
// where the file with that digest is
static char *stored(const char *digest) { return join("/store/%.2s/%s", digest, digest); }
// has the programs see path as the one in /store with digest d
static void in_store(const char *path, const unsigned char *d) {
	char *flag = join("%s:%s:ro", path, stored(hex(d)));
	// two units can make the same object
	for (int i = 1; i < store.n; i += 2)
		if (!strcmp(strchr(store.v[i], ':'), strchr(flag, ':'))) return;
	more(&store, "-v");
	more(&store, flag);
}
// puts b in /store, if it isn't yet, & a ref to it in to. Both start with its kind
static void ref(Buf *to, Buf *b) {
	unsigned char d[DIGEST];
	blake3(d, b->p, b->n, 0, ROOT);
	char *path = join("%s/%s", tmp, hex(d));
	if (access(path, F_OK)) {
		save(path, b->p, b->n);
		in_store(path, d);
	}
	put(to, b->p, 8);
	put(to, d, DIGEST);
	free(b->p);
}
// starts a program in a box where path is its input. n is for the name of the dir it writes to. wait_for gives its result
typedef struct { const char *program; char *out; pid_t pid; } Run;
static Run start(const char *program, const char *input, int n) {
	Run r = { program, join("%s/%s%d", tmp, program, n), 0 };
	List *l = calloc(1, sizeof *l);
	if (!l) die("no memory");
	if (mkdir(r.out, 0777) || mkdir(join("%s/staged", r.out), 0777)) die("%s: %s", r.out, strerror(errno));
	more(l, "box");
	more(l, "-r");
	more(l, "-v");
	more(l, join("%s:/in/input:ro", input));
	more(l, "-v");
	more(l, join("%s:/out", r.out));
	for (int i = 0; i < store.n; i++) more(l, store.v[i]);
	more(l, "/");
	more(l, (char *)program);
	int e = posix_spawnp(&r.pid, "box", NULL, NULL, l->v, environ);
	if (e) die("box: %s", strerror(e));
	free(l);
	return r;
}
static In wait_for(Run r) {
	int st;
	if (waitpid(r.pid, &st, 0) < 0) die("%s: %s", r.program, strerror(errno));
	if (WIFSIGNALED(st)) die("%s was ended by signal %d", r.program, WTERMSIG(st));
	if (WEXITSTATUS(st)) die("%s ended with %d", r.program, WEXITSTATUS(st));
	In in = { load(join("%s/result", r.out)), 0 };
	take(&in, 8);
	return in;
}
// the file a run made that a ref, which is next in in, is to. d gets its digest
static char *staged(Run r, In *in, unsigned char *d) {
	const unsigned char *p = take(in, REF);
	if (d) memcpy(d, p + 8, DIGEST);
	return join("%s/staged/%s", r.out, hex(p + 8));
}

// ---- messages

static int hex4(const char *s) {
	char d[5] = { 0 };
	memcpy(d, s, 4);
	return strtol(d, NULL, 16);
}
// prints a JSON string, from after its first quote
static void unquote(const char *s) {
	for (; *s && *s != '"'; s++) {
		if (*s != '\\') { fputc(*s, stderr); continue; }
		switch (*++s) {
		case 'n': fputc('\n', stderr); break;
		case 't': fputc('\t', stderr); break;
		case 'r': fputc('\r', stderr); break;
		case 'b': fputc('\b', stderr); break;
		case 'f': fputc('\f', stderr); break;
		// only control characters are written so, & what isn't one is as it is
		case 'u':
			if (strlen(s) < 5) return;
			fputc(hex4(s + 1), stderr);
			s += 4;
			break;
		case 0: return;
		default: fputc(*s, stderr);
		}
	}
}
// prints the messages in a file. Each is JSON, where rendered has it as rustc shows it. Those without one aren't for people
static void show(const char *path) {
	In in = { load(path), 0 };
	take(&in, 8);
	for (uint32_t n = num(&in); n; n--) {
		static const char key[] = "\"rendered\":\"";
		uint32_t len = num(&in);
		char *s = join("%.*s", (int)len, (const char *)take(&in, len));
		char *p = strstr(s, key);
		if (p) unquote(p + sizeof key - 1);
		else if (*s != '{') fprintf(stderr, "%s\n", s);
		free(s);
	}
	free(in.b.p);
}

// ---- the source

// one file of the crate, & the path it has there
typedef struct { char *path; Buf b; } File;
static int by_path(const void *a, const void *b) { return strcmp(((const File *)a)->path, ((const File *)b)->path); }
static void put_blob(Buf *to, const void *p, size_t n) {
	Buf b = { 0 };
	put_kind(&b, "sabi.blob.v1");
	put(&b, p, n);
	ref(to, &b);
}
static char *plain(char *path) {
	while (!strncmp(path, "./", 2)) path += 2 + strspn(path + 2, "/");
	char *all = join("/%s/", path);
	if (strstr(all, "//") || strstr(all, "/./") || strstr(all, "/../") || strchr(path, '\\'))
		die("%s: it has to be a path in the current dir, without . or ..", path);
	free(all);
	return path;
}

// the source tree of the files given
static void put_source(Buf *to, char **path, int n) {
	File *f = calloc(n, sizeof *f);
	if (!f) die("no memory");
	for (int i = 0; i < n; i++) {
		f[i].path = plain(path[i]);
		f[i].b = load(path[i]);
	}
	qsort(f, n, sizeof *f, by_path);
	for (int i = 1; i < n; i++)
		if (!strcmp(f[i - 1].path, f[i].path)) die("%s is there twice", f[i].path);
	Buf tree = { 0 };
	put_kind(&tree, "sabi.source_tree.v1");
	put_num(&tree, n);
	for (int i = 0; i < n; i++) {
		put_text(&tree, f[i].path);
		put_blob(&tree, f[i].b.p, f[i].b.n);
	}
	ref(to, &tree);
}
static void put_options(Buf *to, const char *name, const char *edition, const List *codegen) {
	Buf b = { 0 };
	put_kind(&b, "sabi.options.v1");
	put_text(&b, name);
	put_num(&b, 1);
	put_text(&b, "bin");
	put_text(&b, edition);
	put_text(&b, "wasm32-wasip1");
	put_num(&b, 0);	// cfgs
	put_num(&b, 0);	// check_cfgs
	put_num(&b, 0);	// lints
	put(&b, "", 1);	// cap_lints
	put_num(&b, codegen->n);
	for (int i = 0; i < codegen->n; i++) put_text(&b, codegen->v[i]);
	put_num(&b, 0);	// unstable
	put_num(&b, 0);	// unstable_features: only stable ones
	put_num(&b, 0);	// environment
	put_num(&b, 0);	// native_libraries
	put_num(&b, 0);	// prints
	put(&b, "", 1);	// explain
	put(&b, "\0\0\0", 4);	// version, verbose, help, test
	put(&b, "", 1);	// diagnostic_width
	put_num(&b, 0);	// json
	put_text(&b, isatty(2) ? "always" : "never");
	put_text(&b, "human");
	put_num(&b, 0);	// emit
	put_num(&b, 0);	// remap_path_prefix
	put_num(&b, 0);	// remap_path_scope
	ref(to, &b);
}

// ---- what's linked

// a list of the objects of the crates whose numbers in are next, from the list of all crates in set
static void put_libraries(Buf *to, In *in, In set) {
	Buf b = { 0 };
	take(&set, 8);
	uint32_t all = num(&set);
	struct { const unsigned char *name, *objects; uint32_t name_len, count; } *crate = calloc(all + 1, sizeof *crate);
	if (!crate) die("no memory");
	for (uint32_t i = 0; i < all; i++) {
		crate[i].name_len = num(&set);
		crate[i].name = take(&set, crate[i].name_len);
		if (flag(&set)) take(&set, num(&set));	// extern_name
		take(&set, REF);	// metadata
		if (num(&set)) die("std has a crate that isn't objects");
		crate[i].count = num(&set);
		crate[i].objects = take(&set, (size_t)crate[i].count * REF);
		if (flag(&set)) take(&set, REF);	// source
	}
	put_kind(&b, "sabi.link.libraries.v1");
	uint32_t n = num(in);
	put_num(&b, n);
	for (; n; n--) {
		uint32_t i = num(in);
		if (i >= all) die("it uses a crate that isn't there");
		put_num(&b, crate[i].name_len);
		put(&b, crate[i].name, crate[i].name_len);
		put_num(&b, crate[i].count);
		put(&b, crate[i].objects, (size_t)crate[i].count * REF);
	}
	free(crate);
	ref(to, &b);
}
// goes past a LinkDirectives. missing gets the names of the C libraries it wants that we have none of
static void skip_directives(In *in, List *missing) {
	skip_texts(in);	// exported_symbols
	skip_texts(in);	// link_args
	for (uint32_t n = num(in); n; n--) {	// native_libraries
		uint32_t len = num(in);
		char *name = join("%.*s", (int)len, (const char *)take(in, len));
		if (strcmp(name, "c")) more(missing, name);
		if (flag(in)) take(in, num(in));
		skip_texts(in);
	}
	for (uint32_t n = num(in); n; n--) {	// linker_lints
		take(in, num(in));
		take(in, 4);
		skip_texts(in);
	}
}

int main(int argc, char **argv) {
	const char *edition = "2024", *to = NULL;
	static List codegen;
	more(&codegen, "opt-level=2");
	more(&codegen, "strip=debuginfo");
	more(&codegen, join("codegen-units=%d", UNITS));
	for (int o; (o = getopt(argc, argv, "C:e:o:")) != -1;) switch (o) {
	case 'C': more(&codegen, optarg); break;
	case 'e': edition = optarg; break;
	case 'o': to = optarg; break;
	default: usage();
	}
	if (optind == argc) usage();
	char *main_rs = argv[optind], *name = strrchr(main_rs, '/');
	name = join("%s", name ? name + 1 : main_rs);
	size_t len = strlen(name);
	if (len < 4 || strcmp(name + len - 3, ".rs")) die("%s isn't a .rs file", main_rs);
	name[len - 3] = 0;
	if (!to) to = join("%s", name);
	for (char *p = name; *p; p++) if (*p == '-') *p = '_';

	atexit(clean);
	if (!mkdtemp(tmp)) die("%s: %s", tmp, strerror(errno));
	made = 1;
	Buf input = { 0 }, options = { 0 };
	char *path = join("%s/input", tmp);
	put_kind(&input, "sabi.analyse.input.v2");
	put_source(&input, argv + optind, argc - optind);
	put_text(&input, plain(main_rs));
	put_options(&options, name, edition, &codegen);
	put(&input, options.p, options.n);
	// std's list of crates is in /store already
	Buf std = load("/lib/sabi/std");
	if (std.n < 2 * DIGEST) die("/lib/sabi/std is broken");
	Buf set = load(stored(join("%.*s", 2 * DIGEST, (char *)std.p)));
	put(&input, set.p, 8);
	for (int i = 0; i < DIGEST; i++) {
		char d[3] = { std.p[2 * i], std.p[2 * i + 1], 0 };
		put(&input, &(unsigned char){ strtol(d, NULL, 16) }, 1);
	}
	save(path, input.p, input.n);

	Run r = start("sabi-analyse", path, 0);
	In in = wait_for(r);
	show(staged(r, &in, NULL));
	if (num(&in) != 1) return 1;
	take(&in, REF);	// metadata
	uint32_t units = num(&in);
	Run *run = calloc(units + 1, sizeof *run);
	if (!run) die("no memory");
	for (uint32_t i = 0; i < units; i++) run[i] = start("sabi-emit", staged(r, &in, NULL), i);

	Buf link = { 0 };
	put_kind(&link, "sabi.link.input.v1");
	put_num(&link, 1);	// output: a program
	put_num(&link, units);
	for (uint32_t i = 0; i < units; i++) {
		unsigned char d[DIGEST];
		In e = wait_for(run[i]);
		if (num(&e) != 1) {
			for (uint32_t n = num(&e); n; n--) {
				if (flag(&e)) take(&e, 4);	// symbol
				if (flag(&e)) take(&e, 4);	// location
				uint32_t len = num(&e);
				fprintf(stderr, "sabi: can't compile: %.*s\n", (int)len, (const char *)take(&e, len));
			}
			return 1;
		}
		put(&link, e.b.p + e.at, REF);
		in_store(staged(run[i], &e, d), d);
	}
	size_t at = in.at;
	static List missing;
	skip_directives(&in, &missing);
	size_t end = in.at;
	skip_texts(&in);	// crate_types
	put_libraries(&link, &in, (In){ set, 0 });
	put(&link, in.b.p + at, end - at);
	put(&link, options.p, options.n);
	// native: what starts a program, & libc
	Buf native = load("/lib/sabi/native");
	put(&link, native.p, native.n);
	put_num(&link, 0);	// named_native
	put_num(&link, missing.n);	// missing_native
	for (int i = 0; i < missing.n; i++) put_text(&link, missing.v[i]);
	save(path, link.p, link.n);

	r = start("sabi-link", path, 0);
	in = wait_for(r);
	show(staged(r, &in, NULL));
	if (num(&in) != 1) return 1;
	Buf wasm = load(staged(r, &in, NULL));
	if (wasm.n < 8) die("sabi-link made nothing");
	save(to, wasm.p + 8, wasm.n - 8);
	if (chmod(to, 0755)) die("%s: %s", to, strerror(errno));
	return 0;
}

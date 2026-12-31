// webc FILE DIR AT: unpacks a package of Wasmer's, version 2 or 3 of webc, in the new dir DIR, which will be at AT:
//   atoms/NAME    its modules
//   fs/N          its volumes, dirs of files, by number
//   bin/NAME      its commands, for wasix to run
//   mounts        "AT PATH" for each volume it wants to see
//   uses          the packages it needs, one a line
//   entry         the command that's run when none is named
// A webc is 0, "webc003", 2, how long the index is, that, the manifest, the atoms, & volumes. The index & manifest are CBOR.
// Each part has a number for its kind, a hash, & how long the rest is. Version 2 has no hashes there or in dirs, & no times. Numbers elsewhere are 8 bytes, the low one first. It isn't trusted: names with / or that are .. are refused, & nothing is written elsewhere.
// Its checksum isn't looked at, as wasmer has checked that of the whole file
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static _Noreturn void die(const char *f, ...) {
	va_list ap;
	va_start(ap, f);
	fputs("webc: ", stderr);
	vfprintf(stderr, f, ap);
	fputc('\n', stderr);
	exit(1);
}
typedef unsigned char Byte;
typedef struct { const Byte *p, *end; } Part;
static _Noreturn void broken(void) { die("the package is broken"); }
static const Byte *take(Part *a, unsigned long long n) {
	if (n > a->end - a->p) broken();
	a->p += n;
	return a->p - n;
}
static unsigned long long num(Part *a) {
	const Byte *p = take(a, 8);
	unsigned long long v = 0;
	for (int i = 8; i--;) v = v << 8 | p[i];
	return v;
}
static Part part(Part *a, unsigned long long n) {
	const Byte *p = take(a, n);
	return (Part){ p, p + n };
}

// CBOR: one item is at p
static unsigned long long head(Part *a, int *type) {
	int c = *take(a, 1), n = c & 31;
	*type = c >> 5;
	if (n < 24) return n;
	if (n > 27) broken();
	unsigned long long v = 0;
	for (n = 1 << (n - 24); n; n--) v = v << 8 | *take(a, 1);
	return v;
}
static void skip(Part *a, int deep) {
	int t;
	if (deep > 50) broken();
	unsigned long long n = head(a, &t);
	if (t == 2 || t == 3) take(a, n);
	if (t == 6) skip(a, deep + 1);
	if (t == 5) n *= 2;
	if (t == 4 || t == 5) for (; n; n--) skip(a, deep + 1);
}
// how many a list has, or 0 when it isn't one. a goes on to the first
static unsigned long long items(Part *a, int type) {
	int t;
	if (a->p == a->end) return 0;
	unsigned long long n = head(a, &t);
	return t == type ? n : 0;
}
static Part text(Part *a) {
	int t;
	if (a->p == a->end) return *a;
	unsigned long long n = head(a, &t);
	return t == 3 ? part(a, n) : (Part){ 0 };
}
static int is(Part a, const char *s) { return a.end - a.p == strlen(s) && !memcmp(a.p, s, strlen(s)); }
// what map a has by that name, or an empty part
static Part get(Part a, const char *name) {
	for (unsigned long long n = items(&a, 5); n; n--) {
		Part k = text(&a), v = a;
		skip(&a, 0);
		if (is(k, name)) return (Part){ v.p, a.p };
	}
	return (Part){ 0 };
}
static unsigned long long number(Part a) {
	int t;
	unsigned long long n = head(&a, &t);
	if (t) broken();
	return n;
}
// t as a string that can go in a line, & with name in a dir. NULL when there's none
static char *string(Part t, int name) {
	int n = t.end - t.p;
	if (!t.p) return NULL;
	char *s = malloc(n + 1);
	if (!s) die("out of memory");
	memcpy(s, t.p, n);
	s[n] = 0;
	if (memchr(s, 0, n) || memchr(s, '\n', n)) die("a name in the package has a 0 or a newline");
	if (name && (!n || strchr(s, '/') || !strcmp(s, ".") || !strcmp(s, ".."))) die("%s: the package can't have a file by that name", s);
	return s;
}
static char *string_of(Part map, const char *key, int name) {
	Part a = get(map, key);
	return a.p ? string(text(&a), name) : NULL;
}

static const char *top, *at;
static int old; // it's version 2
static char *path(const char *f, ...) {
	char *p = malloc(PATH_MAX);
	va_list ap;
	va_start(ap, f);
	if (!p) die("out of memory");
	int n = snprintf(p, PATH_MAX, "%s/", top);
	if (n >= PATH_MAX || vsnprintf(p + n, PATH_MAX - n, f, ap) >= PATH_MAX - n) die("a path in the package is too long");
	return p;
}
static void dir(const char *p) { if (mkdir(p, 0777)) die("%s: %s", p, strerror(errno)); }
static FILE *create(const char *p, int mode) {
	int fd = open(p, O_WRONLY | O_CREAT | O_EXCL, mode);
	FILE *f = fd < 0 ? NULL : fdopen(fd, "w");
	if (!f) die("%s: %s", p, strerror(errno));
	return f;
}
static void done(FILE *f, const char *p) { if (ferror(f) | fclose(f)) die("%s: can't write it", p); }

// Unpacks the dir or file at place where of the list, as to. A dir is 30, how long the rest is, 3 times, a hash, & for each in it its place,
// hash & name. A file is 31, where it is in data & its end, a hash, & 3 times
static void unpack(Part list, unsigned long long where, Part data, const char *to, int mode) {
	Part a = list;
	take(&a, where);
	int t = *take(&a, 1);
	if (t == 31) {
		unsigned long long from = num(&a), end = num(&a);
		if (end < from) broken();
		take(&data, from);
		Part b = part(&data, end - from);
		FILE *f = create(to, mode);
		fwrite(b.p, 1, b.end - b.p, f);
		done(f, to);
		return;
	}
	if (t != 30) broken();
	Part all = part(&a, num(&a));
	if (!old) take(&all, 56);
	dir(to);
	while (all.p < all.end) {
		unsigned long long next = num(&all);
		if (!old) take(&all, 32);
		char *name = string(part(&all, num(&all)), 1), *p = path("%s/%s", to + strlen(top) + 1, name);
		// what a dir has comes after it, so none can be in itself
		if (next <= where) broken();
		unpack(list, next, data, p, mode);
		free(p);
		free(name);
	}
}
// The atoms or a volume, which has its name first
static void section(Part all, Part span, int tag, const char *to) {
	take(&all, number(get(span, "start")));
	all = part(&all, number(get(span, "len")));
	if (*take(&all, 1) != tag) broken();
	if (!old) take(&all, 32);
	all = part(&all, num(&all));
	if (tag == 4) take(&all, num(&all));
	Part list = part(&all, num(&all));
	unpack(list, 0, part(&all, num(&all)), to, tag == 3 ? 0755 : 0666);
}

static Part volumes;
// writes the lines of what's to be seen elsewhere
static void mounts(Part fs, FILE *f) {
	for (unsigned long long n = items(&fs, 4); n; n--) {
		Part a = fs, v = volumes;
		skip(&fs, 0);
		char *name = string_of(a, "volume_name", 0), *to = string_of(a, "mount_path", 0), *sub = string_of(a, "host_path", 0), *from = string_of(a, "from", 0);
		// a package's own only
		if (!name || !to || from) continue;
		if (*to != '/' || strchr(to, ' ')) die("%s: files can't be put there", to);
		if (sub && (strstr(sub, "/../") || !strncmp(sub, "../", 3) || !strcmp(sub, "..") || (strlen(sub) > 2 && !strcmp(sub + strlen(sub) - 3, "/..")))) die("%s: a volume's path can't have ..", sub);
		int i = 0;
		for (unsigned long long k = items(&v, 5); k; k--, i++) {
			if (is(text(&v), name)) {
				while (*to && to[strlen(to) - 1] == '/') to[strlen(to) - 1] = 0;
				if (sub) while (*sub == '/') sub++;
				fprintf(f, "mount %s %s/fs/%d%s%s\n", to, at, i, sub && *sub ? "/" : "", sub ? sub : "");
				break;
			}
			skip(&v, 0);
		}
	}
}

int main(int c, char **v) {
	struct stat s;
	if (c != 4) {
		fputs("usage: webc file dir at\n", stderr);
		return 2;
	}
	top = v[2];
	at = v[3];
	int fd = open(v[1], O_RDONLY);
	if (fd < 0 || fstat(fd, &s)) die("%s: %s", v[1], strerror(errno));
	Byte *b = malloc(s.st_size + 1);
	size_t n = 0;
	int r;
	if (!b) die("out of memory");
	while (n < s.st_size && (r = read(fd, b + n, s.st_size - n)) > 0) n += r;
	Part all = { b, b + n };
	if (n < 18 || memcmp(b, "\0webc", 5)) die("%s isn't a package", v[1]);
	old = !memcmp(b + 5, "002", 3);
	if (!old && memcmp(b + 5, "003", 3)) die("%s has version %.3s of webc, & this only knows 2 & 3", v[1], b + 5);
	Part a = all;
	take(&a, 9);
	Part index = part(&a, num(&a)), man = all;
	Part span = get(get(index, "manifest"), "span");
	take(&man, number(get(span, "start")));
	man = part(&man, number(get(span, "len")));
	take(&man, old ? 1 : 33);
	man = part(&man, num(&man));

	dir(top);
	section(all, get(get(index, "atoms"), "span"), 3, path("atoms"));
	dir(path("fs"));
	volumes = get(index, "volumes");
	Part x = volumes;
	unsigned long long k = items(&x, 5);
	for (int i = 0; i < k; i++) {
		text(&x);
		Part one = x;
		skip(&x, 0);
		section(all, get(one, "span"), 4, path("fs/%d", i));
	}
	Part package = get(man, "package"), fs = get(package, "fs");
	FILE *f = create(path("mounts"), 0666);
	mounts(fs, f);
	done(f, "mounts");

	f = create(path("uses"), 0666);
	x = get(man, "use");
	for (k = items(&x, 5); k; k--) {
		skip(&x, 0);
		char *u = string(text(&x), 0);
		if (u) fprintf(f, "%s\n", u);
	}
	done(f, "uses");
	f = create(path("entry"), 0666);
	char *entry = string_of(man, "entrypoint", 1);
	if (entry) fprintf(f, "%s\n", entry);
	done(f, "entry");

	dir(path("bin"));
	x = get(man, "commands");
	for (k = items(&x, 5); k; k--) {
		char *name = string(text(&x), 1), *p = path("bin/%s", name);
		Part how = get(x, "annotations");
		skip(&x, 0);
		Part wasi = get(how, "wasi"), atom = get(how, "atom");
		char *is = string_of(atom, "name", 1), *of = string_of(atom, "dependency", 0), *as = string_of(wasi, "exec-name", 0), *cwd = string_of(wasi, "cwd", 0);
		if (!as) as = string_of(wasi, "exec_name", 0);
		if (!is) is = string_of(wasi, "atom", 1);
		if (!is) continue;
		f = create(p, 0777);
		fprintf(f, "#!/lib/wasmer/bin/wasix\n");
		// wasmer puts that package's place there
		if (of) fprintf(f, "of %s\natom %s\n", of, is);
		else fprintf(f, "atom %s/atoms/%s\n", at, is);
		fprintf(f, "arg0 %s\n", as ? as : name);
		for (int j = 0; j < 2; j++) {
			Part l = get(wasi, j ? "env" : "main-args");
			if (!j && !l.p) l = get(wasi, "main_args");
			for (unsigned long long i = items(&l, 4); i; i--) {
				char *t = string(text(&l), 0);
				if (t) fprintf(f, "%s %s\n", j ? "env" : "arg", t);
			}
		}
		// / is where all start in Wasmer. Here that's where they're run
		if (cwd && strcmp(cwd, "/")) fprintf(f, "cwd %s\n", cwd);
		mounts(fs, f);
		done(f, p);
	}
	return 0;
}

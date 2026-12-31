// Makes a program out of a WASI or WASIX module, the guest. Its imports become ours: a small module, the shim, has a func for each,
// which calls the C function through the table. In the guest's own code only memory.size & memory.grow change, as it can't know
// that there's more in its memory.
// One made to load others is like that too, see https://github.com/WebAssembly/tool-conventions/blob/main/DynamicLinking.md: it can be at
// any place in memory, & takes its table, stack pointer, & the addresses of names from outside. It & what it loads, all Mods here, have
// our own table, which waxos copies to new threads. The shim then has globals for the addresses, & a func for each it calls in another Mod.
// That calls what its Cell has, which is found at the first call
#include "wasix.h"
#include <errno.h>
#include <pthread.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wasm.h>

// libc's own, see libc/mod.h
int __table_export(int h, const char *name, int n), __table_more(int n), __table_share(int from);
void __wasm_section(wasm_buf *o, int id, wasm_buf *b);
void __wasm_name(wasm_buf *b, const char *s, int n);
int __wasm_new(const wasm_buf *m, int rt, int base, int tbase, char *e);

typedef const unsigned char *Bytes;
static Bytes end; // of what's read
static _Noreturn void broken(void) { die("this isn't a whole module, or it has wasm that's newer than this knows"); }
static unsigned num(Bytes *p) {
	unsigned v = 0, c;
	int k = 0;
	do {
		if (*p >= end || k > 63) broken();
		c = *(*p)++;
		if (k < 32) v |= (c & 127) << k;
		k += 7;
	} while (c > 127);
	return v;
}
static void skip(Bytes *p, unsigned n) {
	if (n > (unsigned)(end - *p)) broken();
	*p += n;
}
static int byte(Bytes *p) { skip(p, 1); return (*p)[-1]; }
static int whole(Bytes *p) { // a number with a sign
	Bytes at = *p;
	unsigned v = num(p);
	int k = (*p - at) * 7;
	return k < 32 && (*p)[-1] & 64 ? v | -1u << k : v;
}
static void value(Bytes *p) { // skips a type
	int c = byte(p);
	if (c == 0x63 || c == 0x64) num(p);
}
static void limits(Bytes *p, int *flags, unsigned *min) {
	*flags = byte(p);
	*min = num(p);
	if (*flags & 1) num(p);
}
static void op(wasm_buf *b, int c, long long v) { wasm_op(b, c); wasm_int(b, v); }
static void opu(wasm_buf *b, int c, unsigned v) { wasm_op(b, c); wasm_uint(b, v); }

int has_getcwd, ours;
static struct { Bytes at; unsigned n; } sec[14]; // 0 is dylink.0, which only a Mod has
static struct { Bytes p, end; } *types;
static unsigned ntypes, nfuncs, ntables, nimports, min;

// The names a Mod gives. at is an address, for FUNC its place in the table or 0 till that's asked for, & for TLS a place in what each thread has
enum { FUNC, DATA, TLS };
typedef struct { const char *name; int n, kind, at; const char *type; } Sym;
typedef struct Mod {
	struct Mod *next;
	struct stat st;       // of its file
	int inst, base, tbase, nsyms, ngot;
	Sym *syms;
	int (*tls)(void);     // where this thread's data is
	void *(*new_tls)(void); // makes that for a thread, but not for the first Mod, whose libc does it
	void (*set)(int *);   // sets its globals for addresses
	int *got;             // to these
	struct { struct Mod *of; int at; } *tlsgot; // or for those with an of, this in that one's data for the thread
	int has_tls;
} Mod;
static Mod *mods, *now; // now is the one that's being made
static pthread_mutex_t lock;
typedef struct { _Atomic int at; const char *name; } Cell;
static int stack_low, stack_high;
static void (*move)(int to, int from); // copies in the table
static int first_shim;  // has the stack pointer & tags that all share
typedef struct { const char *name; int n, func; } Got;
static Got *gots;       // the addresses that now wants
static const char **ftypes; // of each func in what's read, as Call has them
static int reloc_func;  // which func now fills in the pointers in its data with, or -1
static Bytes relocs, relocs_end; // that func's code, if we do that ourselves
static int *globals;    // what the globals it imports are: BASE_, TBASE_, OTHER, or which of gots
enum { BASE_ = -1, TBASE_ = -2, OTHER = -3 };
static int nglobals;
static int own;         // where in the table its own funcs are, that it wants to know the place of

// finds the sections
static int sections(Bytes p, size_t n) {
	if (n < 8 || memcmp(p, "\0asm\1\0\0\0", 8)) return 0;
	end = p + n;
	memset(sec, 0, sizeof sec);
	for (p += 8; p < end;) {
		int id = byte(&p);
		unsigned k = num(&p);
		if (id > 13) broken();
		if (id) {
			sec[id].at = p;
			sec[id].n = k;
		} else if (k > 9 && !memcmp(p, "\10dylink.0", 9)) {
			sec[0].at = p + 9;
			sec[0].n = k - 9;
		}
		skip(&p, k);
	}
	return 1;
}

static void read_types(void) {
	Bytes p = sec[1].at;
	ntypes = p ? num(&p) : 0;
	if (ntypes > sec[1].n || !(types = malloc((ntypes + 1) * sizeof *types))) broken();
	for (unsigned i = 0; i < ntypes; i++) {
		types[i].p = p;
		if (byte(&p) != 0x60) die("it has types that this doesn't know");
		for (int k = 0; k < 2; k++) for (unsigned n = num(&p); n; n--) value(&p);
		types[i].end = p;
	}
}
static void rest(Bytes *p, int c);
// type t as Call has it
static void words(unsigned t, char *s, int size) {
	if (t >= ntypes) broken();
	Bytes p = types[t].p + 1;
	for (int k = 0; k < 2; k++) {
		for (unsigned n = num(&p); n; n--) {
			int c = byte(&p);
			if (size-- > 3) *s++ = c == 0x7f ? 'i' : c == 0x7e ? 'l' : c == 0x7d ? 'f' : c == 0x7c ? 'd' : c == 0x7b ? 'v' : '?';
			if (c == 0x63 || c == 0x64) num(&p);
		}
		if (!k) *s++ = '>';
	}
	*s = 0;
}

static void *room(size_t n) {
	void *p = calloc(n + 1, 1);
	if (!p) die("out of memory");
	return p;
}
// The types of funcs in the table, for reflect_signature. NULL for those that aren't the guest's
static const char **known;
static int nknown;
static void know(int at, const char *type) {
	if (at < 0) return;
	if (at >= nknown) {
		int n = at + at / 2 + 64;
		if (!(known = realloc(known, n * sizeof *known))) die("out of memory");
		memset(known + nknown, 0, (n - nknown) * sizeof *known);
		nknown = n;
	}
	known[at] = type;
}
// Fills in ftypes
static void read_funcs(void) {
	Bytes p = sec[2].at, q = sec[3].at;
	unsigned n = p ? num(&p) : 0, own = q ? num(&q) : 0, k = 0;
	if (n > sec[2].n || own > sec[3].n) broken();
	const char **t = room(ntypes * sizeof *t);
	ftypes = room((n + own) * sizeof *ftypes);
	for (unsigned i = 0; i < ntypes; i++) {
		int size = types[i].end - types[i].p + 4;
		char *s = room(size);
		words(i, s, size);
		t[i] = s;
	}
	for (; n; n--) {
		skip(&p, num(&p));
		skip(&p, num(&p));
		int kind = byte(&p), flags;
		unsigned x;
		if (kind == 1) skip(&p, 1);
		if (kind == 1 || kind == 2) limits(&p, &flags, &x);
		else if (kind) skip(&p, 1), num(&p);
		else if ((x = num(&p)) < ntypes) ftypes[k++] = t[x];
		else broken();
	}
	for (nfuncs = k + own; k < nfuncs;) {
		unsigned x = num(&q);
		if (x >= ntypes) broken();
		ftypes[k++] = t[x];
	}
	free(t);
}
// Notes what the module puts in the table. Of a Mod it's all from tbase on
static void read_elems(int tbase) {
	Bytes p = sec[9].at;
	for (unsigned n = p ? num(&p) : 0; n; n--) {
		unsigned flags = num(&p), at = 0;
		int here = !(flags & 1);
		if (flags > 7) broken();
		if (here) {
			if (flags & 2 && num(&p)) here = 0;
			for (int c;;) {
				Bytes q = p;
				if ((c = byte(&p)) == 0x0b) break;
				rest(&p, c);
				q++;
				if (c == 0x41) at += whole(&q);
				else if (c == 0x23) at += tbase;
			}
		}
		if (flags & 3) value(&p); // what it's of, one byte when that's 0 for funcs
		for (unsigned k = num(&p); k; k--, at++) {
			unsigned f = -1;
			if (flags & 4) for (int c; (c = byte(&p)) != 0x0b;) {
				Bytes q = p;
				rest(&p, c);
				if (c == 0xd2) f = num(&q);
			}
			else f = num(&p);
			if (here && f < nfuncs && at < 1 << 24) know(at, ftypes[f]);
		}
	}
}

static const Call *find(const char *mod, int m, const char *name, int n) {
	// the first WASI had some calls that differ. Those are in calls with a - before them
	int old = m == 13 && !memcmp(mod, "wasi_unstable", 13);
	for (; old >= 0; old--)
		for (const Call *c = calls; c->name; c++)
			if (old == (*c->name == '-') && strlen(c->name + old) == n && !memcmp(c->name + old, name, n)) return c;
	return NULL;
}

static int same(const char *s, int n, const char *is) { return n == strlen(is) && !memcmp(s, is, n); }
static Sym *within(Mod *m, const char *name, int n) {
	for (int i = 0; i < m->nsyms; i++) {
		Sym *s = &m->syms[i];
		if (s->n != n || memcmp(s->name, name, n)) continue;
		if (s->kind == FUNC && !s->at) {
			if ((s->at = __table_export(m->inst, name, n)) < 0) die("no room for %.*s", n, name);
			know(s->at, s->type);
		}
		return s;
	}
	return NULL;
}
static Sym *lookup(const char *name, int n, Mod **of) {
	Sym *s = NULL;
	for (Mod *m = mods; m && !s; m = m->next) s = within(*of = m, name, n);
	return s;
}
// Finds what's called for the first time
static int lost(Cell *c) {
	Mod *m;
	pthread_mutex_lock(&lock);
	Sym *s = lookup(c->name, strlen(c->name), &m);
	if (!s || s->kind != FUNC) pthread_mutex_unlock(&lock), die("it calls %s, which nothing it has loaded has", c->name);
	c->at = s->at;
	if (getenv("WASIX_TRACE")) trace(c->name);
	pthread_mutex_unlock(&lock);
	return s->at;
}
// the part of dylink.0 with that id, or NULL
static Bytes part(int id) {
	Bytes p = sec[0].at;
	while (p < sec[0].at + sec[0].n) {
		int is = byte(&p);
		unsigned n = num(&p);
		if (is == id) return p;
		skip(&p, n);
	}
	return NULL;
}
static int flagged(int id, const char *name, int n, int flag) {
	Bytes p = part(id);
	for (unsigned k = p ? num(&p) : 0; k; k--) {
		if (id == 4) skip(&p, num(&p));
		unsigned l = num(&p);
		Bytes s = p;
		skip(&p, l);
		if (num(&p) & flag && l == n && !memcmp(s, name, n)) return 1;
	}
	return 0;
}

// Fills in now's got. When it's all there, last is set, & then a name that nothing has is wrong
static void addresses(int last) {
	int at = own;
	for (int g = 0; g < now->ngot; g++) {
		Got *q = &gots[g];
		Mod *of = NULL;
		Sym *s = NULL;
		int mine = q->func ? at++ : 0;
		if (!q->func && (same(q->name, q->n, "__stack_high") || same(q->name, q->n, "__heap_base"))) now->got[g] = stack_high;
		else if (!q->func && same(q->name, q->n, "__stack_low")) now->got[g] = stack_low;
		else if (q->func && now->inst == 0) {
			// its own aren't there yet, so they get a place that's filled in later
			for (Mod *m = mods; m && m != now && !s; m = m->next) s = within(m, q->name, q->n);
			now->got[g] = s ? s->at : mine;
		} else if (!(s = lookup(q->name, q->n, &of))) {
			if (last && !flagged(4, q->name, q->n, 1)) die("it wants %.*s, which nothing it has loaded has", q->n, q->name);
			now->got[g] = 0;
		} else if ((s->kind == FUNC) != q->func) die("%.*s is both a function & data", q->n, q->name);
		else if (s->kind == TLS) {
			now->has_tls = 1;
			now->tlsgot[g].of = of;
			now->tlsgot[g].at = s->at;
			now->got[g] = of->tls ? of->tls() + s->at : 0;
		} else if (of != now || !q->func) now->got[g] = s->at;
		else move(mine, s->at), know(mine, s->type), now->got[g] = mine;
	}
}

// f(x)
static void call1(wasm_buf *b, int x, int (*f)(const char *)) {
	op(b, 0x41, x);
	op(b, 0x41, (int)f);
	opu(b, 0x11, ntypes);
	wasm_uint(b, 0);
}
// Writes the guest's imports to out, & the funcs for them to shim. Each has its number as its name there
static void imports(wasm_buf *out, wasm_buf *shim) {
	wasm_buf list = {0}, funcs = {0}, names = {0}, code = {0}, one = {0}, b = {0}, globs = {0}, sets = {0};
	Bytes p = sec[2].at;
	unsigned n = p ? num(&p) : 0, i = 0, mem = 0, all = n, nglobs = 1;
	if (now) gots = room(n * sizeof *gots), globals = room(n * sizeof *globals), nglobals = 0;
	char is[1100], num_[12];
	int tracing = !!getenv("WASIX_TRACE");
	for (; n; n--) {
		unsigned ml = num(&p);
		const char *mod = (char *)p;
		skip(&p, ml);
		unsigned nl = num(&p);
		const char *name = (char *)p;
		skip(&p, nl);
		int kind = byte(&p), flags;
		if (kind == 2) {
			if (mem++) die("it has more than one memory");
			limits(&p, &flags, &min);
			if (flags & 4) die("its memory has 64-bit addresses");
			continue;
		}
		if (now && kind == 1) {
			byte(&p);
			limits(&p, &flags, &ntables);
			ntables = 1;
			wasm_put(&list, "\3env\x19__indirect_function_table\1\x70\0\0", 34);
			continue;
		}
		if (now && (kind == 3 || kind == 4)) {
			Bytes type = p;
			skip(&p, 1);
			num(&p);
			int *g = &globals[nglobals];
			nglobals += kind == 3;
			if (kind == 3) *g = OTHER;
			int is_got = same(mod, ml, "GOT.func") || same(mod, ml, "GOT.mem");
			if (ml == 3 && kind == 3 && (same(name, nl, "__memory_base") || same(name, nl, "__table_base"))) {
				*g = same(name, nl, "__memory_base") ? BASE_ : TBASE_;
				__wasm_name(&list, "env", 3);
				__wasm_name(&list, name, nl);
			} else {
				__wasm_name(&list, "rt", 2);
				if (is_got) {
					sprintf(num_, "g%u", now->ngot);
					__wasm_name(&list, num_, strlen(num_));
					__wasm_name(&names, num_, strlen(num_));
					opu(&names, 3, nglobs++);
					*g = now->ngot;
					gots[now->ngot++] = (Got){ name, nl, ml == 8 };
				} else {
					static const char *known[] = { "__stack_pointer", "__c_longjmp", "__cpp_exception" };
					int j = 0;
					while (j < 3 && !same(name, nl, known[j])) j++;
					if (j == 3) die("it imports %.*s.%.*s, which this doesn't know", ml, mod, nl, name);
					__wasm_name(&list, name, nl);
				}
			}
			wasm_op(&list, kind);
			wasm_put(&list, type, p - type);
			continue;
		}
		if (kind) die("it imports %.*s.%.*s, which isn't a function", ml, mod, nl, name);
		unsigned t = num(&p);
		words(t, is, sizeof is);
		int env = now && same(mod, ml, "env");
		const Call *c = env ? NULL : find(mod, ml, name, nl);
		if (c && strcmp(c->types, is)) {
			fprintf(stderr, "wasix: %s should be %s, & is %s here\n", c->name, c->types, is);
			c = NULL;
		}
		if (nl == 6 && !memcmp(name, "getcwd", 6)) has_getcwd = 1;
		sprintf(num_, "%u", i);
		__wasm_name(&list, "rt", 2);
		__wasm_name(&list, num_, strlen(num_));
		opu(&list, 0, t);
		wasm_uint(&funcs, t);
		__wasm_name(&names, num_, strlen(num_));
		opu(&names, 0, i);
		wasm_uint(&one, 0);
		if (c) {
			if (tracing) call1(&one, (int)c->name, trace), wasm_op(&one, 0x1a);
			for (int k = 0; is[k] != '>'; k++) opu(&one, 0x20, k);
			op(&one, 0x41, (int)c->f);
			opu(&one, 0x11, t), wasm_uint(&one, 0);
			if (tracing && strstr(is, ">i")) {
				op(&one, 0x41, (int)traced);
				opu(&one, 0x11, ntypes), wasm_uint(&one, 0);
			}
		} else if (env) {
			Cell *x = room(sizeof *x);
			char *s = room(nl);
			x->name = memcpy(s, name, nl);
			int args = strchr(is, '>') - is;
			one.n = 0;
			wasm_put(&one, "\1\1\x7f", 3); // an int
			for (int k = 0; k < args; k++) opu(&one, 0x20, k);
			op(&one, 0x41, (int)&x->at);
			wasm_put(&one, "\x28\2\0", 3);
			opu(&one, 0x22, args);
			wasm_put(&one, "\4\x7f", 2);
			opu(&one, 0x20, args);
			wasm_op(&one, 5);
			op(&one, 0x41, (int)x);
			op(&one, 0x41, (int)lost);
			opu(&one, 0x11, ntypes);
			wasm_put(&one, "\0\x0b", 2);
			opu(&one, 0x11, t), wasm_uint(&one, 0);
		} else {
			char *s = room(nl);
			memcpy(s, name, nl);
			// it gives an errno, or NULL
			call1(&one, (int)s, same(mod, ml, "wasm_c_api_v0") ? no_engine : missing);
			char *to = strchr(is, '>') + 1;
			if (!*to) wasm_op(&one, 0x1a);
			else if (*to != 'i') wasm_op(&one, 0);
		}
		wasm_op(&one, 0x0b);
		wasm_uint(&code, one.n);
		wasm_put(&code, one.p, one.n);
		one.n = 0;
		i++;
	}
	nimports = i;
	// the memory is ours, whether it had one or imported it
	wasm_uint(&b, all + !mem);
	wasm_put(&b, list.p, list.n);
	wasm_put(&b, "\3env\6memory\2\3", 13);
	wasm_uint(&b, min);
	wasm_uint(&b, 65536);
	__wasm_section(out, 2, &b);

	// what addresses it has now, for threads that run already. Others are set later
	if (now) {
		int ownfuncs = 0;
		now->got = room(now->ngot * sizeof *now->got);
		now->tlsgot = room(now->ngot * sizeof *now->tlsgot);
		for (int g = 0; g < now->ngot; g++) ownfuncs += gots[g].func;
		if ((own = __table_more(ownfuncs)) < 0) die("no room in its table");
		addresses(0);
		for (int g = 0; g < now->ngot; g++) {
			wasm_put(&globs, "\x7f\1", 2);
			op(&globs, 0x41, now->got[g]);
			wasm_op(&globs, 0x0b);
			wasm_put(&sets, "\x20\0\x28\2", 4);
			wasm_uint(&sets, g * 4);
			opu(&sets, 0x24, g + 1);
		}
	}
	wasm_put(shim, "\0asm\1\0\0\0", 8);
	wasm_uint(&b, ntypes + 2);
	if (ntypes) wasm_put(&b, types[0].p, types[ntypes - 1].end - types[0].p);
	wasm_put(&b, "\x60\1\x7f\1\x7f\x60\1\x7f\0", 9);
	__wasm_section(shim, 1, &b);
	int made = now && !first_shim;
	wasm_uint(&b, !now ? 1 : made ? 2 : 5);
	wasm_put(&b, "\3env\x19__indirect_function_table\1\x70\0\0", 34);
	if (now) {
		wasm_put(&b, "\3env\6memory\2\3\1\x80\x80\4", 17);
		if (!made) {
			wasm_put(&b, "\2rt\x0f__stack_pointer\3\x7f\1", 22);
			wasm_put(&b, "\2rt\x0b__c_longjmp\4\0", 17);
			wasm_uint(&b, ntypes + 1);
			wasm_put(&b, "\2rt\x0f__cpp_exception\4\0", 21);
			wasm_uint(&b, ntypes + 1);
		}
	}
	__wasm_section(shim, 2, &b);
	wasm_uint(&b, i + !!now);
	wasm_put(&b, funcs.p, funcs.n);
	if (now) wasm_uint(&b, ntypes + 1);
	__wasm_section(shim, 3, &b);
	if (made) {
		wasm_put(&b, "\2\0", 2);
		wasm_uint(&b, ntypes + 1);
		wasm_op(&b, 0);
		wasm_uint(&b, ntypes + 1);
		__wasm_section(shim, 13, &b);
	}
	if (now) {
		wasm_uint(&b, now->ngot + made);
		if (made) {
			wasm_put(&b, "\x7f\1", 2);
			op(&b, 0x41, stack_high);
			wasm_op(&b, 0x0b);
		}
		wasm_put(&b, globs.p, globs.n);
		__wasm_section(shim, 6, &b);
	}
	wasm_uint(&b, i + (now ? now->ngot + 4 : 0));
	wasm_put(&b, names.p, names.n);
	if (now) {
		wasm_put(&b, "\x0f__stack_pointer\3\0\x0b__c_longjmp\4\0\x0f__cpp_exception\4\1\3set\0", 55);
		wasm_uint(&b, i);
	}
	__wasm_section(shim, 7, &b);
	wasm_uint(&b, i + !!now);
	wasm_put(&b, code.p, code.n);
	if (now) {
		wasm_uint(&b, sets.n + 2);
		wasm_op(&b, 0);
		wasm_put(&b, sets.p, sets.n);
		wasm_op(&b, 0x0b);
	}
	__wasm_section(shim, 10, &b);
	wasm_buf *done[] = { &list, &funcs, &names, &code, &one, &b, &globs, &sets };
	for (int k = 0; k < 8; k++) shim->__full |= done[k]->__full, wasm_free(done[k]);
}

static void address(Bytes *p) {
	if (num(p) & 64) num(p);
	num(p);
}
// Skips the type of a block, which can also be the number of a func type
static void block(Bytes *p) {
	if (*p < end && **p & 128) num(p);
	else value(p);
}
// Skips what comes after instruction c
static void rest(Bytes *p, int c) {
	unsigned n;
	switch (c) {
	case 0x02: case 0x03: case 0x04: case 0x06: block(p); return;
	case 0x07: case 0x08: case 0x09: case 0x0c: case 0x0d: case 0x10: case 0x12: case 0x14: case 0x15: case 0x18:
	case 0x20: case 0x21: case 0x22: case 0x23: case 0x24: case 0x25: case 0x26: case 0x3f: case 0x40: case 0x41: case 0x42:
	case 0xd0: case 0xd2: case 0xd5: case 0xd6: num(p); return;
	case 0x11: case 0x13: num(p); num(p); return;
	case 0x0e: for (n = num(p) + 1; n; n--) num(p); return;
	case 0x1c: for (n = num(p); n; n--) value(p); return;
	case 0x1f:
		block(p);
		for (n = num(p); n; n--) {
			if (byte(p) < 2) num(p);
			num(p);
		}
		return;
	case 0x43: skip(p, 4); return;
	case 0x44: skip(p, 8); return;
	case 0xfc:
		c = num(p);
		if (c > 17) broken();
		for (n = "\0\0\0\0\0\0\0\0\2\1\2\1\2\1\2\1\1\1"[c]; n; n--) num(p);
		return;
	case 0xfd:
		c = num(p);
		if (c < 12 || (c >= 84 && c <= 93)) address(p);
		if (c == 12 || c == 13) skip(p, 16);
		if ((c >= 21 && c <= 34) || (c >= 84 && c <= 91)) skip(p, 1);
		return;
	case 0xfe:
		c = num(p);
		if (c == 3) skip(p, 1);
		else address(p);
		return;
	}
	if (c >= 0x28 && c <= 0x3e) address(p);
	else if (!(c <= 0x01 || c == 0x05 || c == 0x0a || c == 0x0b || c == 0x0f || c == 0x19 || c == 0x1a || c == 0x1b || (c >= 0x45 && c <= 0xc4) ||
		c == 0xd1 || c == 0xd3 || c == 0xd4)) broken();
}
// memory.grow for the guest. First it gets what's left below BASE, then it's from malloc, as that takes it that only it makes memory grow.
// So what it gets isn't always next to what it had. dlmalloc can ask twice for one block, & take it that those are next to each other.
// The second is never more than what it had in one piece before, so that much is kept free after a new place
int bottom = START;
static int piece, until; // where what it has in one piece starts, & how far that can grow, in pages
static int grow(int n) {
	static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
	int at = -1;
	pthread_mutex_lock(&lock);
	if (!until) until = (BASE >> 16) - 1;
	int size = *GUEST_END;
	if (n >= 0 && n <= until - size) at = size;
	else if (n > 0 && n <= 0x7000) {
		int all = n + size - piece + 1;
		char *p = all > 0x7000 ? NULL : aligned_alloc(65536, all << 16);
		if (!p) p = aligned_alloc(65536, (all = n) << 16);
		if (p) piece = at = (unsigned)p >> 16, until = at + all;
	}
	if (at >= 0) {
		if (at >= BASE >> 16) memset((void *)(at << 16), 0, n << 16);
		*GUEST_END = at + n;
	}
	pthread_mutex_unlock(&lock);
	return at;
}
// Goes through a func that only puts sums of consts & globals in memory, & does that if m isn't NULL. Gives 0 if there's more to it.
// These can be so large that V8 won't have them
static int fill_in(Bytes p, Bytes stop, Mod *m) {
	unsigned st[8], n = 0, x;
	if (num(&p)) return 0; // locals
	while (p < stop) {
		int c = byte(&p);
		if (c == 0x0b) return p == stop && !n;
		if (n == 8 && (c == 0x41 || c == 0x23)) return 0;
		if (c == 0x41) st[n++] = whole(&p);
		else if (c == 0x23) {
			if ((x = num(&p)) >= nglobals || globals[x] == OTHER) return 0;
			int g = globals[x];
			st[n++] = !m ? 0 : g == BASE_ ? m->base : g == TBASE_ ? m->tbase : m->got[g];
		} else if (c == 0x6a && n > 1) n--, st[n - 1] += st[n];
		else if (c == 0x36 && n > 1) {
			if (num(&p) > 2) return 0;
			x = num(&p);
			n -= 2;
			if (m) memcpy((void *)(st[n] + x), &st[n + 1], 4);
		} else return 0;
	}
	return 0;
}
// Has the guest call funcs of its own in place of memory.size & memory.grow, which are after all others
static void code(wasm_buf *out) {
	wasm_buf b = {0}, one = {0};
	Bytes p = sec[10].at;
	unsigned n = p ? num(&p) : 0;
	wasm_uint(&b, n + 2);
	Bytes from = p; // what's not copied yet
	relocs = NULL;
	for (int i = nimports; n; n--, i++) {
		Bytes start = p;
		unsigned size = num(&p);
		Bytes body = p, stop = p + size, kept = p;
		if (size > (unsigned)(end - p)) broken();
		if (now && i == reloc_func && fill_in(p, stop, NULL)) {
			relocs = p;
			relocs_end = p = stop;
			wasm_put(&b, from, start - from);
			wasm_put(&b, "\2\0\x0b", 3);
			from = stop;
			continue;
		}
		for (unsigned k = num(&p); k; k--) { num(&p); value(&p); }
		while (p < stop) {
			Bytes at = p;
			int c = byte(&p);
			rest(&p, c);
			if (c != 0x3f && c != 0x40) continue;
			wasm_put(&one, kept, at - kept);
			opu(&one, 0x10, nimports + nfuncs + (c == 0x40));
			kept = p;
		}
		if (p != stop) broken();
		if (kept == body) continue;
		wasm_put(&one, kept, stop - kept);
		wasm_put(&b, from, start - from);
		wasm_uint(&b, one.n);
		wasm_put(&b, one.p, one.n);
		one.n = 0;
		from = stop;
	}
	wasm_put(&b, from, p - from);
	// size
	wasm_uint(&one, 0);
	op(&one, 0x41, (int)GUEST_END);
	wasm_put(&one, "\x28\2\0\x0b", 4);
	wasm_uint(&b, one.n);
	wasm_put(&b, one.p, one.n);
	one.n = 0;
	// grow n calls what's in the table we add
	wasm_put(&one, "\0\x20\0", 3);
	op(&one, 0x41, now ? (int)grow : 0);
	opu(&one, 0x11, ntypes + 1);
	wasm_uint(&one, now ? 0 : ntables);
	wasm_op(&one, 0x0b);
	wasm_uint(&b, one.n);
	wasm_put(&b, one.p, one.n);
	out->__full |= b.__full | one.__full;
	__wasm_section(out, 10, &b);
	wasm_free(&one);
	wasm_free(&b);
}

static char why[200];
static int inst;
static int make_at(wasm_buf *m, int rt, int base, int tbase) {
	int i = __wasm_new(m, rt, base, tbase, why);
	if (i < 0) die("waxos can't run it: %s", why);
	wasm_free(m);
	return i;
}
static int make(wasm_buf *m, int rt) { return make_at(m, rt, 0, 0); }
void *guest(const char *name) {
	int i = __table_export(inst, name, strlen(name));
	return i < 0 ? NULL : (void *)i;
}

int (*get_sp)(void);
void (*set_sp)(int);
static int exports_sp(void) {
	Bytes p = sec[7].at;
	for (unsigned n = p ? num(&p) : 0; n; n--) {
		unsigned k = num(&p);
		int is = k == 15 && end - p > 15 && !memcmp(p, "__stack_pointer", 15);
		skip(&p, k);
		is &= byte(&p) == 3;
		num(&p);
		if (is) return 1;
	}
	return 0;
}
// Funcs that give & set a global of instance h
static void reach(int h, const char *name, int (**get)(void), void (**set)(int)) {
	wasm_buf m = {0}, b = {0};
	wasm_put(&m, "\0asm\1\0\0\0" "\1\x09\2\x60\0\1\x7f\x60\1\x7f\0", 19);
	wasm_put(&b, "\1\2rt", 4);
	__wasm_name(&b, name, strlen(name));
	wasm_put(&b, "\3\x7f\1", 3);
	__wasm_section(&m, 2, &b);
	static const char rest[] = "\3\3\2\0\1" "\7\x09\2\1g\0\0\1s\0\1" "\x0a\x0d\2\4\0\x23\0\x0b\6\0\x20\0\x24\0\x0b";
	wasm_put(&m, rest, sizeof rest - 1);
	h = make(&m, h);
	*get = (int (*)(void))__table_export(h, "g", 1);
	if (set) *set = (void (*)(int))__table_export(h, "s", 1);
}

int scan(Bytes p, size_t n) {
	if (n < 8 || memcmp(p, "\0asm\1\0\0\0", 8)) return 0;
	Bytes stop = p + n;
	for (p += 8; p < stop;) {
		// num needs an end
		end = stop;
		int id = *p++;
		if (stop - p < 5) return 0;
		unsigned k = num(&p);
		if (id != 2) {
			if (k >= stop - p) return 0;
			p += k;
			continue;
		}
		static const char *has[] = { "wasi_snapshot_preview1", "waxos", "math", "plan9", NULL };
		for (unsigned i = num(&p); i && stop - p > 200; i--) {
			unsigned l = num(&p);
			int j = 0;
			while (has[j] && !(strlen(has[j]) == l && !memcmp(has[j], p, l))) j++;
			if (!has[j]) return 1;
			skip(&p, l);
			skip(&p, num(&p));
			if (*p++) return 1;
			num(&p);
		}
		return 0;
	}
	return 0;
}

// puts that in the guest's table
static void give_grow(void) {
	static const char m[] = "\0asm\1\0\0\0" "\1\5\1\x60\1\x7f\0" "\2\x2f\2\2rt\4grow\1\x70\0\1\3env\x19__indirect_function_table\1\x70\0\0" "\3\2\1\0" "\7\5\1\1f\0\0"
		"\x0a\x0c\1\x0a\0\x41\0\x20\0\x25\1\x26\0\x0b";
	wasm_buf b = {0};
	wasm_put(&b, m, sizeof m - 1);
	((void (*)(void *))__table_export(make(&b, inst), "f", 1))((void *)grow);
}

// The names it gives. In a Mod a global is a const: the address from where its data starts
static void read_names(Mod *m) {
	Bytes g = sec[6].at, p = sec[7].at, imp = sec[2].at;
	int from = 0, n = g ? num(&g) : 0;
	for (unsigned k = imp ? num(&imp) : 0; k; k--) {
		skip(&imp, num(&imp));
		skip(&imp, num(&imp));
		int kind = byte(&imp), flags;
		unsigned x;
		from += kind == 3;
		if (kind == 1) skip(&imp, 1);
		if (kind == 1 || kind == 2) limits(&imp, &flags, &x);
		else if (kind) skip(&imp, 1), num(&imp);
		else num(&imp);
	}
	int *at = room(n * sizeof *at);
	for (int i = 0; i < n; i++) {
		value(&g);
		skip(&g, 1);
		Bytes q = g;
		if (byte(&q) == 0x41) at[i] = whole(&q);
		for (int c; (c = byte(&g)) != 0x0b;) rest(&g, c);
	}
	n = p ? num(&p) : 0;
	reloc_func = -1;
	m->syms = room(n * sizeof *m->syms);
	char *text = room(sec[7].n);
	for (; n; n--) {
		unsigned k = num(&p);
		Sym *s = &m->syms[m->nsyms];
		s->name = memcpy(text, p, k);
		s->n = k;
		text += k;
		skip(&p, k);
		int kind = byte(&p), i = num(&p);
		if (kind != 0 && kind != 3) continue;
		m->nsyms++;
		if (!kind) {
			if (i < 0 || i >= nfuncs) broken();
			s->type = ftypes[i];
			if (same(s->name, s->n, "__wasm_apply_data_relocs")) reloc_func = i;
			continue;
		}
		if ((i -= from) < 0) continue;
		s->kind = DATA;
		s->at = m->base + at[i];
	}
	free(at);
	Bytes tls = part(3);
	for (unsigned k = tls ? num(&tls) : 0; k; k--) {
		unsigned l = num(&tls);
		const char *name = (char *)tls;
		skip(&tls, l);
		Sym *s;
		if (num(&tls) & 0x100 && (s = within(m, name, l)) && s->kind == DATA) s->kind = TLS, s->at -= m->base;
	}
}

// Puts together the guest or a Mod, now, in m, & its shim in shim
static void rewrite(wasm_buf *m, wasm_buf *shim) {
	wasm_buf b = {0};
	Bytes p = sec[3].at;
	nfuncs = p ? num(&p) : 0;
	ntables = min = 0;
	if ((p = sec[5].at) && num(&p)) {
		int flags;
		limits(&p, &flags, &min);
		if (flags & 4) die("its memory has 64-bit addresses");
	}
	wasm_put(m, "\0asm\1\0\0\0", 8);
	wasm_uint(&b, ntypes + 2);
	if (ntypes) wasm_put(&b, types[0].p, types[ntypes - 1].end - types[0].p);
	wasm_put(&b, "\x60\0\1\x7f\x60\1\x7f\1\x7f", 9);
	__wasm_section(m, 1, &b);
	imports(m, shim);
	// memory is dropped, & what else there is stays
	static const char order[] = { 3, 4, 13, 6, 7, 8, 9, 12, 10, 11 };
	for (int i = 0; i < sizeof order; i++) {
		int id = order[i];
		if (id == 3) {
			p = sec[3].at;
			if (p) num(&p);
			wasm_uint(&b, nfuncs + 2);
			if (p) wasm_put(&b, p, sec[3].at + sec[3].n - p);
			wasm_uint(&b, ntypes);
			wasm_uint(&b, ntypes + 1);
			__wasm_section(m, 3, &b);
		} else if (id == 4 && !now) {
			// & one for grow
			p = sec[4].at;
			ntables = p ? num(&p) : 0;
			wasm_uint(&b, ntables + 1);
			if (p) wasm_put(&b, p, sec[4].at + sec[4].n - p);
			wasm_put(&b, "\x70\0\1", 3);
			__wasm_section(m, 4, &b);
		} else if (id == 7 && !now) {
			p = sec[7].at;
			wasm_uint(&b, (p ? num(&p) : 0) + 1);
			if (p) wasm_put(&b, p, sec[7].at + sec[7].n - p);
			__wasm_name(&b, "grow", 4);
			opu(&b, 1, ntables);
			__wasm_section(m, 7, &b);
		} else if (id == 10) code(m);
		else if (sec[id].at) {
			opu(m, id, sec[id].n);
			wasm_put(m, sec[id].at, sec[id].n);
		}
	}
	wasm_free(&b);
	free(types);
}

// This thread's globals for addresses that are in threads' own data
static void set_got(Mod *m) {
	int *v = m->got;
	if (m->has_tls) {
		v = room(m->ngot * sizeof *v);
		memcpy(v, m->got, m->ngot * sizeof *v);
		for (int i = 0; i < m->ngot; i++)
			if (m->tlsgot[i].of) v[i] = m->tlsgot[i].of->tls() + m->tlsgot[i].at;
	}
	m->set(v);
	if (v != m->got) free(v);
}
static void run(Mod *m, const char *name) {
	Sym *s = within(m, name, strlen(name));
	if (s) ((void (*)(void))s->at)();
}
static void needs(void);
// Makes a Mod of the module that's been read, after those it needs. The first is the guest
static Mod *mod(const struct stat *st) {
	int first = !mods, mark = __table_more(0);
	Bytes p = part(1);
	unsigned size = p ? num(&p) : 0, align = p ? num(&p) : 0, tsize = p ? num(&p) : 0;
	if (align > 16 || size > 1u << 30 || tsize > 1 << 20) broken();
	Mod *m = room(sizeof *m);
	if (st) m->st = *st;
	align = 1 << align;
	if (align < 16) align = 16;
	if (first) {
		// it's from align on, & then come its stack & what it grows by. If it's too large for that it can be anywhere
		enum { STACK = 8 << 20 };
		unsigned low = (align + size + 65535) & -65536, all = low + STACK;
		m->base = align;
		if (all > BASE - 65536) m->base = (int)aligned_alloc(65536, all - align), all = 0;
		stack_low = m->base - align + low;
		stack_high = stack_low + STACK;
		*GUEST_END = (all ? all : BASE - 65536) >> 16;
	} else m->base = (int)aligned_alloc(align, (size + align) & -align);
	if (!m->base) die("out of memory");
	if (m->base >= BASE) memset((void *)m->base, 0, first ? stack_high - m->base : size);
	if ((m->tbase = __table_more(tsize)) < 0) die("no room in its table");
	read_types();
	read_funcs();
	read_names(m);
	read_elems(m->tbase);
	free(ftypes);
	now = m;
	// the last is looked in last
	Mod **to = &mods;
	while (*to) to = &(*to)->next;
	*to = m;
	wasm_buf out = {0}, shim = {0};
	rewrite(&out, &shim);
	int s = make(&shim, first_shim);
	if (first) {
		first_shim = s;
		reach(s, "__stack_pointer", &get_sp, &set_sp);
	}
	m->set = (void (*)(int *))__table_export(s, "set", 3);
	m->inst = make_at(&out, s, m->base, m->tbase);
	Sym *own_tls = within(m, "__tls_size", 10);
	if (own_tls && own_tls->at != m->base) {
		reach(m->inst, "__tls_base", &m->tls, NULL);
		if (!first && (own_tls = within(m, "__wasix_init_tls", 16))) m->new_tls = (void *(*)(void))own_tls->at;
	}
	if (first) {
		inst = m->inst;
		needs();
		now = m;
	}
	addresses(1);
	set_got(m);
	free(gots);
	if (relocs) fill_in(relocs, relocs_end, m);
	free(globals);
	__table_share(mark);
	run(m, "__wasm_apply_data_relocs");
	run(m, "__wasm_apply_tls_relocs");
	return m;
}

static jmp_buf *back;  // where die goes while something is loaded for dlopen
static char *why_not;
static int why_size;
void died(const char *f, va_list ap) {
	if (!back) return;
	vsnprintf(why_not, why_size, f, ap);
	longjmp(*back, 1);
}
static Mod *load_mod(const char *name);
// The modules that the one that's been read says it needs. This one's place in the lists of what's read is kept
static void needs(void) {
	Bytes p = part(2), was = end;
	char keep[sizeof sec];
	unsigned n = p ? num(&p) : 0;
	if (!n) return;
	Got *g = gots;
	int o = own, *gl = globals, ngl = nglobals;
	Bytes r = relocs, rend = relocs_end;
	memcpy(keep, sec, sizeof sec);
	for (; n; n--) {
		unsigned l = num(&p);
		char *s = room(l);
		memcpy(s, p, l);
		skip(&p, l);
		load_mod(s);
		free(s);
		end = was;
	}
	memcpy(sec, keep, sizeof sec);
	gots = g;
	own = o;
	globals = gl;
	nglobals = ngl;
	relocs = r;
	relocs_end = rend;
}
static Mod *load_mod(const char *name) {
	size_t n;
	struct stat st;
	char *p = library(name, &n, &st);
	if (!p) die("%s: %s", name, strerror(errno));
	for (Mod *m = mods; m; m = m->next)
		if (m->st.st_ino == st.st_ino && m->st.st_dev == st.st_dev) { free(p); return m; }
	if (!sections((Bytes)p, n) || !sec[0].at) die("%s: it isn't a module that can be loaded", name);
	needs();
	Mod *m = mod(&st);
	free(p);
	run(m, "__wasm_call_ctors");
	return m;
}
int dl_open(const char *name, char *e, int size) {
	jmp_buf here, *was;
	pthread_mutex_lock(&lock);
	if (!mods) snprintf(e, size, "this program can't load others"), pthread_mutex_unlock(&lock);
	if (!mods) return 0;
	was = back;
	Mod *m = NULL;
	Mod *last = mods;
	while (last->next) last = last->next;
	if (setjmp(here)) {
		// what's in the table stays
		last->next = NULL;
		m = NULL;
	} else {
		back = &here;
		why_not = e;
		why_size = size;
		m = load_mod(name);
	}
	back = was;
	pthread_mutex_unlock(&lock);
	return (int)m;
}
int dl_known(int h) {
	Mod *m = mods;
	pthread_mutex_lock(&lock);
	while (m && (int)m != h) m = m->next;
	pthread_mutex_unlock(&lock);
	return m != NULL;
}
int dl_first(void) { return (int)mods; }
int dl_sym(int h, const char *name, int n) {
	Mod *m;
	pthread_mutex_lock(&lock);
	Sym *s = h ? within((Mod *)h, name, n) : lookup(name, n, &m);
	if (h) m = (Mod *)h;
	pthread_mutex_unlock(&lock);
	return !s ? 0 : s->kind == TLS ? m->tls() + s->at : s->at;
}
// For a new thread, whose globals are copies of another's. x is what wasi_thread_start gets, which has its stack & data
void dl_thread(const int *x) {
	if (!mods) return;
	pthread_mutex_lock(&lock);
	int any = 0;
	for (Mod *m = mods; m; m = m->next) any |= m->new_tls || m->has_tls;
	if (any) {
		Sym *s = within(mods, "__wasm_init_tls", 15);
		set_sp(x[0]);
		if (s) ((void (*)(int))s->at)(x[1]);
		for (Mod *m = mods; m; m = m->next) if (m->new_tls) m->new_tls();
		for (Mod *m = mods; m; m = m->next) if (m->has_tls) set_got(m);
	}
	pthread_mutex_unlock(&lock);
}

// Calls of funcs whose types are only known when they're made. Values are in memory one after another, with no space between
static const char kinds[] = "ilfdv";
static const char sizes[] = { 4, 8, 4, 8, 16 }, codes[] = { 0x7f, 0x7e, 0x7d, 0x7c, 0x7b };
const char *func_type(int at) {
	pthread_mutex_lock(&lock);
	const char *t = at > 0 && at < nknown ? known[at] : NULL;
	pthread_mutex_unlock(&lock);
	return t && !strchr(t, '?') ? t : NULL;
}
int values_size(const char *t) { // up to the >, or the end
	int n = 0;
	for (; *t && *t != '>'; t++) n += sizes[strchr(kinds, *t) - kinds];
	return n;
}
// Loads or stores the value of kind k that's at from local l
static void access(wasm_buf *b, int store, int k, int at) {
	if (k == 4) wasm_op(b, 0xfd), wasm_uint(b, store ? 11 : 0);
	else wasm_op(b, (store ? 0x36 : 0x28) + k);
	wasm_uint(b, 0);
	wasm_uint(b, at);
}
static void put_type(wasm_buf *b, const char *t) {
	const char *mid = strchr(t, '>');
	wasm_op(b, 0x60);
	wasm_uint(b, mid - t);
	for (; t < mid; t++) wasm_op(b, codes[strchr(kinds, *t) - kinds]);
	wasm_uint(b, strlen(++t));
	for (; *t; t++) wasm_op(b, codes[strchr(kinds, *t) - kinds]);
}
// A module with one func, f, of type 0, whose code after its locals is in code. It can call type 1
static int one_func(const char *type0, const char *type1, wasm_buf *code) {
	wasm_buf m = {0}, b = {0};
	wasm_put(&m, "\0asm\1\0\0\0", 8);
	wasm_uint(&b, 2);
	put_type(&b, type0);
	put_type(&b, type1);
	__wasm_section(&m, 1, &b);
	wasm_put(&b, "\3\3env\x19__indirect_function_table\1\x70\0\0\3env\6memory\2\3\1\x80\x80\4\2rt\x0f__stack_pointer\3\x7f\1", 74);
	__wasm_section(&m, 2, &b);
	wasm_put(&m, "\3\2\1\0\7\5\1\1f\0\0", 11);
	wasm_op(code, 0x0b);
	wasm_uint(&b, 1);
	wasm_uint(&b, code->n);
	wasm_put(&b, code->p, code->n);
	b.__full |= code->__full;
	wasm_free(code);
	__wasm_section(&m, 10, &b);
	int f = __table_export(make(&m, first_shim), "f", 1);
	if (f < 0) die("no room in its table");
	return f;
}
// A func that calls one of type t: with where its values are, where to put results, & the func. NULL if it can't be made
Caller caller(const char *t) {
	static struct Made { struct Made *next; const char *type; Caller f; } *all;
	if (!mods) return NULL;
	pthread_mutex_lock(&lock);
	struct Made *m = all;
	while (m && strcmp(m->type, t)) m = m->next;
	if (!m) {
		wasm_buf b = {0};
		const char *to = strchr(t, '>') + 1;
		int n = strlen(to), at = 0;
		// results are kept in locals first, as the last comes off first
		wasm_uint(&b, n);
		for (int i = 0; i < n; i++) wasm_uint(&b, 1), wasm_op(&b, codes[strchr(kinds, to[i]) - kinds]);
		for (const char *s = t; *s != '>'; s++) {
			int k = strchr(kinds, *s) - kinds;
			opu(&b, 0x20, 0);
			access(&b, 0, k, at);
			at += sizes[k];
		}
		opu(&b, 0x20, 2);
		opu(&b, 0x11, 1), wasm_uint(&b, 0);
		for (int i = n; i--;) opu(&b, 0x21, 3 + i);
		at = 0;
		for (int i = 0; i < n; i++) {
			int k = strchr(kinds, to[i]) - kinds;
			opu(&b, 0x20, 1);
			opu(&b, 0x20, 3 + i);
			access(&b, 1, k, at);
			at += sizes[k];
		}
		m = room(sizeof *m);
		m->f = (Caller)one_func("iii>", t, &b);
		m->type = t;
		m->next = all;
		all = m;
	}
	pthread_mutex_unlock(&lock);
	return m->f;
}

// Closures: funcs made from another & a pointer that it gets. One that's freed is used again
typedef struct Closure { struct Closure *next; int at, used, func; void *data; char *type; } Closure;
static Closure *closures;
int closure_new(void) {
	if (!mods) return 0;
	pthread_mutex_lock(&lock);
	Closure *c = closures;
	while (c && c->used) c = c->next;
	if (!c) {
		c = room(sizeof *c);
		if ((c->at = __table_more(1)) < 0) die("no room in its table");
		c->next = closures;
		closures = c;
	}
	c->used = 1;
	pthread_mutex_unlock(&lock);
	return c->at;
}
static Closure *closure(int at) {
	Closure *c = closures;
	while (c && c->at != at) c = c->next;
	return c && c->used ? c : NULL;
}
int closure_at(int at) {
	pthread_mutex_lock(&lock);
	Closure *c = closure(at);
	pthread_mutex_unlock(&lock);
	return c != NULL;
}
int closure_drop(int at) {
	pthread_mutex_lock(&lock);
	Closure *c = closure(at);
	if (c) c->used = 0;
	pthread_mutex_unlock(&lock);
	return c != NULL;
}
// func gets where the values are, where to put results, & data
int closure_set(int at, int func, const char *t, void *data) {
	pthread_mutex_lock(&lock);
	Closure *c = closure(at);
	if (c) c->func = func, c->data = data;
	if (c && (!c->type || strcmp(c->type, t))) {
		wasm_buf b = {0};
		const char *to = strchr(t, '>') + 1;
		int n = to - 1 - t, v = 0, all = (values_size(t) + 15) & -16, k;
		int size = all + ((values_size(to) + 15) & -16);
		wasm_put(&b, "\1\1\x7f\x23\0", 5); // sp
		op(&b, 0x41, size);
		wasm_op(&b, 0x6b);
		opu(&b, 0x22, n);
		opu(&b, 0x24, 0);
		for (int i = 0; i < n; i++, v += sizes[k]) {
			k = strchr(kinds, t[i]) - kinds;
			opu(&b, 0x20, n);
			opu(&b, 0x20, i);
			access(&b, 1, k, v);
		}
		opu(&b, 0x20, n);
		opu(&b, 0x20, n);
		op(&b, 0x41, all);
		wasm_op(&b, 0x6a);
		op(&b, 0x41, (int)&c->data);
		access(&b, 0, 0, 0);
		op(&b, 0x41, (int)&c->func);
		access(&b, 0, 0, 0);
		opu(&b, 0x11, 1), wasm_uint(&b, 0);
		for (v = all; *to; to++, v += sizes[k]) {
			k = strchr(kinds, *to) - kinds;
			opu(&b, 0x20, n);
			access(&b, 0, k, v);
		}
		opu(&b, 0x20, n);
		op(&b, 0x41, size);
		wasm_put(&b, "\x6a\x24\0", 3);
		c->type = strcpy(room(strlen(t)), t);
		move(at, one_func(t, "iii>", &b));
		know(at, c->type);
		__table_share(at);
	}
	pthread_mutex_unlock(&lock);
	return c != NULL;
}

unsigned starts_with(Bytes p, size_t n) {
	unsigned pages = 0, x;
	int flags;
	if (!sections(p, n)) return 0;
	if ((p = sec[5].at) && num(&p)) limits(&p, &flags, &pages);
	p = sec[2].at;
	for (unsigned k = p ? num(&p) : 0; k; k--) {
		skip(&p, num(&p));
		skip(&p, num(&p));
		int kind = byte(&p);
		if (kind == 1) value(&p);
		if (kind == 1 || kind == 2) limits(&p, &flags, kind == 2 ? &pages : &x);
		else if (kind == 3) value(&p), skip(&p, 1);
		else if (kind) skip(&p, 1), num(&p);
		else num(&p);
	}
	return pages;
}
void load(Bytes p, size_t n) {
	if (!sections(p, n)) die("it isn't a wasm module. A component isn't either");
	if (sec[0].at) {
		static const char m[] = "\0asm\1\0\0\0" "\1\6\1\x60\2\x7f\x7f\0" "\2\x23\1\3env\x19__indirect_function_table\1\x70\0\0" "\3\2\1\0" "\7\5\1\1m\0\0"
			"\x0a\x0c\1\x0a\0\x20\0\x20\1\x25\0\x26\0\x0b";
		wasm_buf b = {0};
		pthread_mutexattr_t a;
		pthread_mutexattr_init(&a);
		pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
		pthread_mutex_init(&lock, &a);
		wasm_put(&b, m, sizeof m - 1);
		move = (void (*)(int, int))__table_export(make(&b, 0), "m", 1);
		mod(NULL);
		return;
	}
	wasm_buf m = {0}, shim = {0};
	read_types();
	read_funcs();
	read_elems(0);
	free(ftypes);
	rewrite(&m, &shim);
	if (min >= BASE >> 16) die("it starts with %u MiB of memory. 1024 is the most this can give it", min / 16);
	*GUEST_END = min;
	int s = make(&shim, 0);
	inst = make(&m, s);
	if (exports_sp()) reach(inst, "__stack_pointer", &get_sp, &set_sp);
	give_grow();
}

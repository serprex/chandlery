// libffi for what c17 makes. A wasm call has its types in the code, so there's a function for each list of types, made by wasm_func.
// c17 has a struct or _Complex with no more than two numbers or pointers in all, its leaves, as each of those, also as result.
// A union has those of its largest member, the first if there are more, unless that has gaps other members may use.
// Other structs & unions are an address, of a copy when it's a param. The place for one as result is the first param.
// What's in ... is the last param: the address of 8 bytes for each, or NULL
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wasm.h>
#include <ffi.h>
#include <ffi_common.h>

// What libc's dlopen has, see libc/table.wa & wax.h of posix-c-dev. Each thread has a table of its own, so all who add to them take this lock,
// till the others have what's new. It can be taken again by who has it, as wasm_func does
typedef struct Lock Lock;
extern Lock __table_lock;
extern int (*__take)(Lock *, int wait);
extern void (*__give)(Lock *);
int __table_more(int n), __table_share(int from);
static void lock(void) { if (__take) __take(&__table_lock, 1); }
static void unlock(void) { if (__take) __give(&__table_lock); }

// what's in a param or result. The first of a list is the result, the rest params, & after them there's one more for a second result
typedef union { int i; long long l; float f; double d; void *p; } Val;

static int isagg(const ffi_type *t) { return t->type == FFI_TYPE_STRUCT || t->type == FFI_TYPE_COMPLEX; }
// as wasm_func has types, or 0
static int kind(const ffi_type *t) {
	switch (t->type) {
	case FFI_TYPE_FLOAT: return 'f';
	case FFI_TYPE_DOUBLE: return 'd';
	case FFI_TYPE_UINT64: case FFI_TYPE_SINT64: return 'l';
	case FFI_TYPE_INT: case FFI_TYPE_POINTER: case FFI_TYPE_STRUCT: case FFI_TYPE_COMPLEX:
	case FFI_TYPE_UINT8: case FFI_TYPE_SINT8: case FFI_TYPE_UINT16: case FFI_TYPE_SINT16: case FFI_TYPE_UINT32: case FFI_TYPE_SINT32: return 'i';
	}
	return 0;
}
typedef struct { const ffi_type *t[2]; size_t at[2]; } Leaves;
static size_t rounded(size_t n, size_t to) { return (n + to - 1) / to * to; }
// adds the leaves of t, which is at at, to the n there are. Gives how many there are then, or -1 when that's too many
static int add(Leaves *l, int n, const ffi_type *t, size_t at) {
	if (!isagg(t)) {
		if (n == 2 || !kind(t)) return -1;
		l->t[n] = t;
		l->at[n] = at;
		return n + 1;
	}
	if (t->type == FFI_TYPE_COMPLEX) {
		const ffi_type *p = t->elements[0];
		n = add(l, n, p, at);
		return n < 0 ? n : add(l, n, p, at + p->size);
	}
	size_t off = 0;
	const ffi_type *most = t->elements[0];
	if (!most) return -1;
	for (ffi_type **e = t->elements; *e; e++) {
		off = rounded(off, (*e)->alignment) + (*e)->size;
		if ((*e)->size > most->size) most = *e;
	}
	if (rounded(off, t->alignment) == t->size) {
		off = 0;
		for (ffi_type **e = t->elements; *e && n >= 0; e++) {
			off = rounded(off, (*e)->alignment);
			n = add(l, n, *e, at + off);
			off += (*e)->size;
		}
		return n;
	}
	// A union has one element, its largest member, as libffi's docs have it. But ctypes gives all members, with the size of a union.
	// It also has a pointer for a long array, but says how large the struct is
	if (rounded(most->size, t->alignment) != t->size) return -1;
	int was = n;
	size_t bytes = 0;
	n = add(l, n, most, at);
	for (int i = was; i < n; i++) bytes += l->t[i]->size;
	return bytes == most->size ? n : -1;
}
// How many leaves t is passed as, or 0 when it's one value: a number, or the address of a struct
static int leaves(const ffi_type *t, Leaves *l) {
	int n = isagg(t) ? add(l, 0, t, 0) : 0;
	return n < 0 ? 0 : n;
}
static int isbig(const ffi_type *t) { Leaves l; return isagg(t) && !leaves(t, &l); }
static int fixed(const ffi_cif *c) { return c->nfixed < 0 ? (int)c->nargs : c->nfixed; }
// all params, with those for the result & ...
static int params(const ffi_cif *c) {
	Leaves l;
	int n = isbig(c->rtype) + (c->nfixed >= 0);
	for (int i = 0; i < fixed(c); i++) {
		int k = leaves(c->arg_types[i], &l);
		n += k ? k : 1;
	}
	return n;
}
static char *kinds(const ffi_type *t, char *s) {
	Leaves l;
	int n = leaves(t, &l);
	if (!n) *s++ = kind(t);
	for (int i = 0; i < n; i++) *s++ = kind(l.t[i]);
	return s;
}
// writes the types as wasm_func has them
static void typed(const ffi_cif *c, char *s) {
	int big = isbig(c->rtype);
	if (big) *s++ = 'i';
	for (int i = 0; i < fixed(c); i++) s = kinds(c->arg_types[i], s);
	if (c->nfixed >= 0) *s++ = 'i';
	*s++ = '>';
	if (!big && c->rtype->type != FFI_TYPE_VOID) s = kinds(c->rtype, s);
	*s = 0;
}

static ffi_status prep(ffi_cif *c, int nfixed) {
	c->nfixed = nfixed;
	c->call = NULL;
	if (c->rtype->type != FFI_TYPE_VOID && !kind(c->rtype)) return FFI_BAD_TYPEDEF;
	for (unsigned i = 0; i < c->nargs; i++)
		if (!kind(c->arg_types[i])) return FFI_BAD_TYPEDEF;
	// wasm has no more
	return params(c) > 1000 ? FFI_BAD_TYPEDEF : FFI_OK;
}
ffi_status ffi_prep_cif_machdep(ffi_cif *c) { return prep(c, -1); }
ffi_status ffi_prep_cif_machdep_var(ffi_cif *c, unsigned nfixed, unsigned n) { (void)n; return prep(c, nfixed); }

static void get(wasm_buf *b, int i) { wasm_op(b, 0x20); wasm_uint(b, i); }
static void num(wasm_buf *b, int n) { wasm_op(b, 0x41); wasm_int(b, n); }
// a load or store of number i of a list
static void mem(wasm_buf *b, int store, int k, int i) {
	int t = k == 'i' ? 0 : k == 'l' ? 1 : k == 'f' ? 2 : 3;
	wasm_op(b, (store ? 0x36 : 0x28) + t);
	wasm_uint(b, t & 1 ? 3 : 2);
	wasm_uint(b, i * sizeof(Val));
}
// calls type 1 through the table
static void indirect(wasm_buf *b) { wasm_op(b, 0x11); wasm_uint(b, 1); wasm_uint(b, 0); }

// a function that calls another with params from a list, & gives 1, or 0 if that has other types. wasm would end the program
static void *caller(const ffi_cif *c) {
	int n = params(c);
	char types[n + 9];
	wasm_buf b = {0};
	strcpy(types, "ii>i ");
	typed(c, types + 5);
	int k = types[5 + n + 1], k2 = k ? types[5 + n + 2] : 0;
	// a local for the second result
	wasm_uint(&b, k2 != 0);
	if (k2) { wasm_uint(&b, 1); wasm_op(&b, k2 == 'i' ? 0x7f : k2 == 'l' ? 0x7e : k2 == 'f' ? 0x7d : 0x7c); }
	wasm_op(&b, 0x02); wasm_op(&b, 0x40);         // block
	get(&b, 0);
	wasm_op(&b, 0xfc10); wasm_uint(&b, 0);        // table.size
	wasm_op(&b, 0x4f);                            // i32.ge_u
	wasm_op(&b, 0x0d); wasm_uint(&b, 0);          // br_if
	get(&b, 0);
	wasm_op(&b, 0x25); wasm_uint(&b, 0);          // table.get
	wasm_op(&b, 0xfb14); wasm_int(&b, 1);         // ref.test
	wasm_op(&b, 0x45);                            // i32.eqz
	wasm_op(&b, 0x0d); wasm_uint(&b, 0);
	if (k2) get(&b, 1);
	if (k) get(&b, 1);
	for (int i = 0; i < n; i++) { get(&b, 1); mem(&b, 0, types[5 + i], i + 1); }
	get(&b, 0);
	indirect(&b);
	if (k2) { wasm_op(&b, 0x21); wasm_uint(&b, 2); }
	if (k) mem(&b, 1, k, 0);
	if (k2) { get(&b, 2); mem(&b, 1, k2, n + 1); }
	num(&b, 1);
	wasm_op(&b, 0x0f);                            // return
	wasm_op(&b, 0x0b);
	num(&b, 0);
	wasm_op(&b, 0x0b);
	void *f = wasm_func(types, &b);
	wasm_free(&b);
	return f;
}

static void load(Val *v, const ffi_type *t, const void *p) {
	switch (t->type) {
	case FFI_TYPE_UINT8: v->i = *(unsigned char *)p; break;
	case FFI_TYPE_SINT8: v->i = *(signed char *)p; break;
	case FFI_TYPE_UINT16: v->i = *(unsigned short *)p; break;
	case FFI_TYPE_SINT16: v->i = *(short *)p; break;
	default: memcpy(v, p, t->size);
	}
}

ffi_status ffi_try_call(ffi_cif *c, void (*f)(void), void *result, void **args) {
	int n = 1, nfixed = fixed(c), nva = c->nargs - nfixed, last = params(c) + 1;
	int big = isbig(c->rtype);
	Val v[last + 1], va[nva + 1];
	Leaves l;
	if (!c->call && !(c->call = caller(c))) return FFI_BAD_TYPEDEF;
	if (big) v[n++].p = result ? result : alloca(c->rtype->size);
	for (unsigned i = 0; i < c->nargs; i++) {
		const ffi_type *t = c->arg_types[i];
		int k = (int)i < nfixed ? leaves(t, &l) : 0;
		for (int j = 0; j < k; j++) load(&v[n++], l.t[j], (char *)args[i] + l.at[j]);
		if (k) continue;
		Val *to = (int)i < nfixed ? &v[n++] : &va[i - nfixed];
		if (isagg(t)) {
			char *p = alloca(t->size + t->alignment);
			p += -(size_t)p & (t->alignment - 1);
			to->p = memcpy(p, args[i], t->size);
		} else load(to, t, args[i]);
	}
	if (c->nfixed >= 0) v[n].p = nva ? va : NULL;
	if (!c->call(f, v)) return FFI_BAD_ARGTYPE;
	if (!result || big || c->rtype->type == FFI_TYPE_VOID) return FFI_OK;
	int k = leaves(c->rtype, &l);
	for (int j = 0; j < k; j++) memcpy((char *)result + l.at[j], &v[j ? last : 0], l.t[j]->size);
	if (k) return FFI_OK;
	// ints are given as a whole ffi_arg
	if (kind(c->rtype) == 'i') {
		load(v, c->rtype, &(int){ v->i });
		*(ffi_arg *)result = v->i;
	} else memcpy(result, v, c->rtype->size);
	return FFI_OK;
}
void ffi_call(ffi_cif *c, void (*f)(void), void *result, void **args) {
	ffi_status e = ffi_try_call(c, f, result, args);
	if (e == FFI_OK) return;
	fprintf(stderr, "ffi_call: %s\n", e == FFI_BAD_ARGTYPE ? "the function has other types" : wasm_error());
	abort();
}

// Closures. The address of one is known before its types are, so it's a place in the table that's empty at first.
// What goes there is a function that knows its Thunk. waxos can't take those back, so they're used again for the same types.
// It stays there when its closure is freed, as with threads each change of the table costs time, & memory till the program ends.
typedef struct Slot { struct Slot *next; int at; struct Thunk *t; } Slot;
typedef struct Thunk { struct Thunk *next; ffi_closure *of; Slot *in; void *f; char types[]; } Thunk;
static Thunk *thunks;
static Slot *spare;

// what each of them calls, with its params in a list
static void run(Thunk *t, Val *v) {
	ffi_closure *o = t->of;
	ffi_cif *c = o->cif;
	int n = 1, nfixed = fixed(c), last = params(c) + 1;
	void *args[c->nargs + 1];
	Leaves l, lr;
	int big = isbig(c->rtype), kr = leaves(c->rtype, &lr);
	Val r[2] = {0};
	void *result = big ? v[n++].p : kr ? r : v;
	Val *va = c->nfixed >= 0 ? v[last - 1].p : NULL;
	for (int i = 0; i < (int)c->nargs; i++) {
		const ffi_type *t = c->arg_types[i];
		int k = i < nfixed ? leaves(t, &l) : 0;
		if (k) {
			char *p = args[i] = alloca(t->size);
			for (int j = 0; j < k; j++) memcpy(p + l.at[j], &v[n++], l.t[j]->size);
			continue;
		}
		Val *a = i < nfixed ? &v[n++] : &va[i - nfixed];
		args[i] = isagg(t) ? a->p : a;
	}
	o->fun(c, result, args, o->user_data);
	for (int j = 0; j < kr; j++) load(&v[j ? last : 0], lr.t[j], (char *)result + lr.at[j]);
	if (!isagg(c->rtype) && kind(c->rtype) == 'i') load(v, c->rtype, &(int){ v->i });
}
// one for closure o, whose place is s
static Thunk *thunk(const ffi_cif *c, ffi_closure *o, Slot *s) {
	int n = params(c), size = (n + 3) / 2 * 16;
	char types[n + 8];
	typed(c, types);
	Thunk *was = s->t;
	if (was && was->in == s && (!was->of || was->of == o) && !strcmp(was->types, types)) return was;
	if (was && was->of == o) was->of = NULL;
	for (Thunk *t = thunks; t; t = t->next)
		if (!t->of && !strcmp(t->types, types)) return t;
	Thunk *t = malloc(sizeof *t + n + 8);
	if (!t) return NULL;
	strcpy(t->types, types);
	int k = types[n + 1], k2 = k ? types[n + 2] : 0;
	strcat(types, " ii>");
	wasm_buf b = {0};
	// a local, for the list on the stack
	wasm_uint(&b, 1); wasm_uint(&b, 1); wasm_op(&b, 0x7f);
	wasm_op(&b, 0x23); wasm_uint(&b, 0);
	num(&b, size);
	wasm_op(&b, 0x6b);
	wasm_op(&b, 0x22); wasm_uint(&b, n);
	wasm_op(&b, 0x24); wasm_uint(&b, 0);
	for (int i = 0; i < n; i++) { get(&b, n); get(&b, i); mem(&b, 1, types[i], i + 1); }
	num(&b, (int)t);
	get(&b, n);
	num(&b, (int)run);
	indirect(&b);
	if (k) { get(&b, n); mem(&b, 0, k, 0); }
	if (k2) { get(&b, n); mem(&b, 0, k2, n + 1); }
	get(&b, n);
	num(&b, size);
	wasm_op(&b, 0x6a);
	wasm_op(&b, 0x24); wasm_uint(&b, 0);
	wasm_op(&b, 0x0b);
	t->f = wasm_func(types, &b);
	wasm_free(&b);
	if (!t->f) { free(t); return NULL; }
	t->of = NULL;
	t->in = NULL;
	t->next = thunks;
	return thunks = t;
}

// a new place in the table, or -1
static int grow(void) {
	int at = __table_more(1);
	return at < 0 || __table_share(at) ? -1 : at;
}
// has place `at` be the function f, for all threads
static int put(int at, void *f) {
	wasm_buf b = {0};
	wasm_uint(&b, 0);
	get(&b, 0);
	get(&b, 1);
	wasm_op(&b, 0x25); wasm_uint(&b, 0);          // table.get
	wasm_op(&b, 0x26); wasm_uint(&b, 0);          // table.set
	wasm_op(&b, 0x0b);
	void (*set)(int, void *) = (void (*)(int, void *))wasm_func("ii>", &b);
	wasm_free(&b);
	if (!set) return -1;
	set(at, f);
	return __table_share(at) ? -1 : 0;
}

void *ffi_closure_alloc(size_t size, void **code) {
	void *o = calloc(1, size < sizeof(ffi_closure) ? sizeof(ffi_closure) : size);
	if (!o) return NULL;
	lock();
	Slot *s = spare;
	if (s) spare = s->next;
	else if ((s = calloc(1, sizeof *s)) && (s->at = grow()) < 0) { free(s); s = NULL; }
	unlock();
	if (!s) { free(o); return NULL; }
	*(Slot **)o = s;
	*code = (void *)s->at;
	return o;
}
void ffi_closure_free(void *o) {
	if (!o) return;
	Slot *s = *(Slot **)o;
	lock();
	if (s->t && s->t->of == o) s->t->of = NULL;
	s->next = spare;
	spare = s;
	unlock();
	free(o);
}
// Only with one from ffi_closure_alloc, & the address that gave
ffi_status ffi_prep_closure_loc(ffi_closure *o, ffi_cif *c, void (*f)(ffi_cif *, void *, void **, void *), void *data, void *code) {
	if (c->abi != FFI_C17 || code == o) return FFI_BAD_ABI;
	Slot *s = *(Slot **)o;
	if (!s || (void *)s->at != code) return FFI_BAD_ABI;
	o->cif = c;
	o->fun = f;
	o->user_data = data;
	lock();
	Thunk *t = thunk(c, o, s);
	int bad = !t;
	if (t) {
		t->of = o;
		if (t->in != s || s->t != t) bad = put(s->at, t->f);
		t->in = bad ? NULL : s;
		if (bad) t->of = NULL;
	}
	s->t = bad ? NULL : t;
	unlock();
	return bad ? FFI_BAD_ABI : FFI_OK;
}

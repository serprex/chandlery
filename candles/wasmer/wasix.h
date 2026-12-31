// What load.c & wasix.c share
#include <stddef.h>
#include <stdarg.h>
#include <sys/stat.h>
// A guest has the memory below BASE, & what it grows by. All of ours is above that, see ld.wa. candle.sh says what START is.
// It's a variable as larger in wasix.c moves the program, & changes this like any address
extern int bottom;
#define BASE bottom
// The page below BASE is ours too. Here is where the guest thinks memory ends, in pages
#define GUEST_END ((int *)(BASE - 8))

// a call it can import. types is as in wasm.h: i for int & pointers, l for long long, > & the result
typedef struct { const char *name, *types; void *f; } Call;
extern const Call calls[];
int missing(const char *name); // what's called for one that isn't in there
int no_engine(const char *name); // the same for the C API of wasm. Most of that gives pointers, so this gives NULL for all but its engine & store

int trace(const char *name), traced(int e); // called before & after each when $WASIX_TRACE is set. traced gives e

// Makes an instance of the n bytes of wasm at p. Ends the program if it can't
void load(const unsigned char *p, size_t n);
unsigned starts_with(const unsigned char *p, size_t n); // how many pages of memory it wants at the start
extern int has_getcwd;         // whether the guest imports that, so it knows of a current dir
extern int ours;               // the imports are more than waxos has
int scan(const unsigned char *p, size_t n); // whether only we can run it. It needn't be whole
void *guest(const char *name); // a function the guest exports, or NULL
extern int (*get_sp)(void);    // the guest's stack pointer, NULL when it has none we can reach
extern void (*set_sp)(int);
_Noreturn void die(const char *f, ...);
void died(const char *f, va_list ap); // called by die. While something is loaded for dl_open it doesn't return

// Modules that the guest loads
char *library(const char *name, size_t *n, struct stat *st); // the file, which is looked for if the name has no /. NULL with errno
int dl_open(const char *name, char *e, int size); // a handle, or 0 with why in the size bytes at e
int dl_known(int h), dl_first(void);              // first is that of the guest, or 0 when it can't load any
int dl_sym(int h, const char *name, int n);       // an address or 0. h can be 0 for all
void dl_thread(const int *x);                     // call this first in a new thread

// Funcs of types that are only known when they're called. A type is as in Call
typedef void (*Caller)(const void *values, void *results, int func);
const char *func_type(int at);     // of what's in the table there, NULL if there's none of the guest's
int values_size(const char *type); // how many bytes there are up to the >, or the end
Caller caller(const char *type);   // NULL if the guest can't load others, which goes for these too
int closure_new(void);             // where in the table it is, or 0
int closure_set(int at, int func, const char *type, void *data), closure_drop(int at), closure_at(int at); // 0 if there's none there

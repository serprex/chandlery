// What cutils.h has from pthreads. There's one thread
// Linux & BSD have it. dlsym finds nothing with any handle
#define RTLD_DEFAULT ((void *)0)
typedef void (*sighandler_t)(int);
typedef int js_once_t;
#define JS_ONCE_INIT 0
#define js_once(once, f) (*(once) ? (void)0 : (*(once) = 1, f()))

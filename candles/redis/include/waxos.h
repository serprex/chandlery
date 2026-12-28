// What Redis has from headers that include others, or from Linux
#ifndef WAXOS_H
#define WAXOS_H
#include <errno.h>
#include <time.h>
#define ESOCKTNOSUPPORT EPROTONOSUPPORT
#define EPFNOSUPPORT EAFNOSUPPORT
// POSIX has it with a _t
#define Dl_info Dl_info_t
#define CROARING_IS_BIG_ENDIAN 0
#define CROARING_ATOMIC_IMPL CROARING_ATOMIC_IMPL_C
#endif

// What ffi.h has of waxos: how c17 calls functions
#ifndef LIBFFI_TARGET_H
#define LIBFFI_TARGET_H
#ifndef LIBFFI_H
#error "include ffi.h instead"
#endif
typedef unsigned long ffi_arg;
typedef signed long ffi_sarg;
typedef enum ffi_abi { FFI_FIRST_ABI, FFI_C17, FFI_LAST_ABI, FFI_DEFAULT_ABI = FFI_C17 } ffi_abi;
#define FFI_CLOSURES 1
#define FFI_NATIVE_RAW_API 0
#define FFI_TRAMPOLINE_SIZE 4
#define FFI_TARGET_HAS_COMPLEX_TYPE 1
#define FFI_TARGET_SPECIFIC_VARIADIC 1
// params before the ..., or -1 with no ..., & what ffi_call made for these types
#define FFI_EXTRA_CIF_FIELDS int nfixed; int (*call)(void (*)(void), void *)
#endif

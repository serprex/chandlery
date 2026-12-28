// What programs have from GNU C, for cc -include port/gnu.h
#ifndef PORT_GNU_H
#define PORT_GNU_H
#define __inline inline
#define __inline__ inline
#define __restrict restrict
#define __restrict__ restrict
#define __volatile__ volatile
#define __const__ const
#define __extension__
#define __thread _Thread_local

// Attributes that change nothing are left out. One that isn't here, as packed or constructor, is an error, since without it the program would be wrong
#define __attribute__(list) __port_list list
#define __attribute __attribute__
#define __port_list(...) __port_each(__VA_ARGS__, , , , )
#define __port_each(a, b, c, d, ...) __port_##a __port_##b __port_##c __port_##d
#define __port_
// after a struct's } an unknown word would only be a variable's name, so these are errors wherever they are
#define __port_packed !packed
#define __port___packed__ !__packed__
#define __port_aligned !aligned
#define __port___aligned__ !__aligned__
#define __port_transparent_union !transparent_union
#define __port___transparent_union__ !__transparent_union__
#define __port_ms_struct !ms_struct
#define __port_gcc_struct !gcc_struct
#define __port_alloc_size(...)
#define __port_always_inline
#define __port___always_inline__
#define __port_cold
#define __port___cold__
#define __port_const
#define __port___const__
#define __port_deprecated
#define __port___deprecated__
#define __port_fallthrough
#define __port___fallthrough__
#define __port_format(...)
#define __port___format__(...)
#define __port_format_arg(n)
#define __port___format_arg__(n)
#define __port_hot
#define __port___hot__
#define __port_malloc
#define __port___malloc__
#define __port_noinline
#define __port___noinline__
#define __port_nonnull
#define __port_noreturn
#define __port___noreturn__
#define __port__Noreturn
#define __port_nothrow
#define __port___nothrow__
#define __port_pure
#define __port___pure__
#define __port_unused
#define __port___unused__
#define __port_used
#define __port___used__
#define __port_warn_unused_result
#define __port___warn_unused_result__

#define __builtin_expect(x, want) (x)
#define __builtin_unreachable() __asm__(void, "unreachable")
#define __builtin_popcount(x) __asm__(int, "i32.popcnt", (int)(x))
#define __builtin_popcountl(x) __builtin_popcount(x)
#define __builtin_popcountll(x) ((int)__asm__(long long, "i64.popcnt", (long long)(x)))
#define __builtin_clz(x) __asm__(int, "i32.clz", (int)(x))
#define __builtin_clzl(x) __builtin_clz(x)
#define __builtin_clzll(x) ((int)__asm__(long long, "i64.clz", (long long)(x)))
#define __builtin_ctz(x) __asm__(int, "i32.ctz", (int)(x))
#define __builtin_ctzl(x) __builtin_ctz(x)
#define __builtin_ctzll(x) ((int)__asm__(long long, "i64.ctz", (long long)(x)))
#endif

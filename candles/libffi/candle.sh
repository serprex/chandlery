# libffi, which calls functions whose types are only known while a program runs, & makes functions of such types. It has no programs:
# name it in tools, & build with c17 -l ffi
# It's for functions made by c17, as clang has another way to pass structs & varargs. A function with ... needs ffi_prep_cif_var.
# Each list of types takes one of the about 4000 functions all programs together can make with wasm.h, & so does each closure there is at once.
# A function called with other types than its own ends the program. ffi_try_call is ffi_call, but gives FFI_BAD_ARGTYPE then, & FFI_BAD_TYPEDEF when
# there's no room for these types.
# ffi_type has no unions. Give one the size & alignment it has, & as its only element its largest member, the first if there are more. The size is what
# tells a union from a struct when all members are given, as ctypes does. A small struct with bit-fields looks like one of those, so it can't be passed
version=3.8.3
source='https://github.com/libffi/libffi/releases/download/v3.8.3/libffi-3.8.3.tar.gz ec4eced49619165c5a18a66b00a0a501250e74eb1b0e7b6547c8beabf95a98e2'
tools='posix-xsi posix-c-dev'
build() {
	mkdir -p "$root/usr/include" "$root/usr/lib"
	cd libffi-$version
	# c17 has no __attribute__
	sed 's/ __attribute__((deprecated));/;/; s/@VERSION@/3.8.3/; s/@FFI_VERSION_STRING@/3.8.3/; s/@FFI_VERSION_NUMBER@/30803/; s/@TARGET@/WASM32/; s/@HAVE_LONG_DOUBLE@/0/; s/@FFI_EXEC_TRAMPOLINE_TABLE@/0/
		/^void ffi_call(/i\
ffi_status ffi_try_call(ffi_cif *cif, void (*fn)(void), void *rvalue, void **avalue);
	' include/ffi.h.in >../include/ffi.h
	c17 -c -I ../include -I include ../ffi.c src/prep_cif.c src/types.c src/raw_api.c src/java_raw_api.c
	ar -rc "$root/usr/lib/libffi.a" *.o
	cp ../include/ffi.h ../include/ffitarget.h "$root/usr/include/"
}

# QuickJS, a JavaScript engine, as kept up by quickjs-ng. There are no threads, so no Worker & no Atomics, & no modules in C
#   qjs              a prompt, where .help has help
#   qjs FILE.js      runs a script in the current dir. --std has std & os there as globals
#   qjs -e 'print(1)'
# sh & what posix has are for std.popen & os.exec
version=0.19.0
source='https://github.com/quickjs-ng/quickjs/archive/refs/tags/v0.19.0.tar.gz 99e20b45dc75293abad3a795957de1a5302e16bdbc707c93550aaf20c9891baf'
needs='base wash posix'
tools='posix-xsi port'
run=qjs
build() {
	. /usr/lib/port.sh
	cd quickjs-$version
	# cutils.h then has no threads, & asks getentropy for random numbers
	{ printf '#include "bits.h"\n#define EMSCRIPTEN\n'; cat cutils.h; echo '#undef EMSCRIPTEN'; } >c.h
	mv c.h cutils.h
	# C has no goto to an address
	edit quickjs.c 's/^#define DIRECT_DISPATCH  1/#define DIRECT_DISPATCH 0/'
	# there is 1 MB of stack, & it has to notice before that is full
	cc -include port/gnu.h -include port/bsd.h -I ../include -I . -D __STDC_NO_ATOMICS__=1 -D "JS_DEFAULT_STACK_SIZE=(768 * 1024)" \
		-o "$root/bin/qjs" qjs.c quickjs-libc.c quickjs.c libregexp.c libunicode.c dtoa.c gen/repl.c gen/standalone.c -l m
}

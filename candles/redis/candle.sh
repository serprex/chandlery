# Redis, a server that keeps data in memory, & redis-cli to talk to it. Its run is the server, at port 6379. More flags can follow
#   ./run.sh -l redis -- sh -c 'redis-server --save "" >log & sleep 1; redis-cli set a 1; redis-cli get a'
version=8.12.2
source='https://download.redis.io/releases/redis-8.12.2.tar.gz 4e8d8d5d9922eff2357a1c091bf1dc88438c3cded5dd1a826b38d0a8dd667c00'
tools='posix-xsi port'
run=redis-server
cc='-I include -include port/gnu.h -include port/bsd.h -include waxos.h'
# lib NAME FLAGS.. -- FILES..   makes a library of one in deps/
lib() {
	name=$1
	shift
	objects "o/$name" $cc "$@"
	ar -rc "o/lib$name.a" "o/$name"/*.o
}
fix() {
	# c17 can't pack structs. Redis needs strings at odd addresses, so their headers end where the text starts
	for f in src/sds.[ch] src/mstr.[ch] src/debug.c src/object.c deps/hiredis/sds.[ch]; do
		edit $f 's/sizeof(struct \([a-z]*hdr[0-9#T]*\) *)/offsetof(struct \1, buf)/g'
	done
	edit src/object.h 's/^    unsigned \([a-z_]* : [0-9];\)/    unsigned char \1/'
	# with those, & as wasm can read numbers at any address, what's packed only takes more room without it
	for f in src/sds.h src/mstr.h src/object.h src/server.h deps/hiredis/sds.h; do edit $f 's/__attribute__ *((__packed__)) //'; done
	# aligned is only for speed
	for f in src/zmalloc.c src/server.h; do edit $f 's/__attribute__((aligned(CACHE_LINE_SIZE))) //'; done
	# only x86 uses its vectors
	edit src/crccombine.h '/^typedef .*v2uq/d'
	# how often a program had to wait isn't counted, & POSIX doesn't have it
	edit src/slowlog.c 's/ru\.ru_ni*vcsw/0/'
	for f in src/fmacros.h deps/hiredis/fmacros.h; do edit $f '/define _XOPEN_SOURCE/d'; done
	edit src/util.c 's/^#if defined(__linux__) || defined(__sun)$/#if 1/'
	edit deps/croaring/include/roaring/portability.h '/^#warning/d'
	edit deps/hdr_histogram/hdr_histogram.c 's/^#error "Unable to determine atomic.*/#include "hdr_atomic.h"/'
	cat >src/release.h <<-'END'
		#include "version.h"
		#define REDIS_GIT_SHA1 "00000000"
		#define REDIS_GIT_DIRTY "0"
		#define REDIS_BUILD_ID_RAW REDIS_VERSION
	END
}
# the files its Makefile has for a program, without .o
files() { sed -n "s/^REDIS_$1_OBJ=//p" src/Makefile | tr ' ' '\n' | sed -n 's/\.o$//p'; }
build() {
	. /usr/lib/port.sh
	cp -R include redis-$version/
	cd redis-$version
	fix
	lib hiredis -- $(ls deps/hiredis/*.c | grep -Ev '/(dict|ssl|test)\.c$')
	lib linenoise -- deps/linenoise/linenoise.c
	lib hdr_histogram -D 'HDR_MALLOC_INCLUDE="hdr_redis_malloc.h"' -- deps/hdr_histogram/hdr_histogram.c
	lib fpconv -- deps/fpconv/fpconv_dtoa.c
	lib xxhash -- deps/xxhash/xxhash.c
	lib tre -D TRE_REGEX_T_FIELD=value -I deps/tre/local_includes -I deps/tre/lib -- deps/tre/lib/*.c
	lib croaring -D ROARING_DISABLE_X64=1 -D DISABLENEON=1 -I deps/croaring/include -I deps/croaring/src -- $(find deps/croaring/src -name '*.c')
	lib lua -D LUA_ANSI -D ENABLE_CJSON_GLOBAL -D REDIS_STATIC= -D LUA_USE_MKSTEMP -- $(ls deps/lua/src/*.c | grep -Ev '/(lua|luac|print)\.c$')
	flags=
	for d in hiredis linenoise lua/src hdr_histogram fpconv xxhash croaring/include; do flags="$flags -I deps/$d"; done
	objects o/src $cc -D REDIS_STATIC= $flags -- $(for p in SERVER CLI BENCHMARK; do files $p; done | sort -u | sed 's,.*,src/&.c,')
	for p in server cli benchmark; do
		cc -o "$root/bin/redis-$p" $(files $(echo $p | tr a-z A-Z) | sed 's,.*,o/src/src-&.o,') -L o \
			-l hiredis -l linenoise -l hdr_histogram -l fpconv -l xxhash -l tre -l croaring -l lua
	done
}

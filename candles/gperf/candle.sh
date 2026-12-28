# gperf, which writes a C or C++ function that looks words up in a fixed set, with a hash that no two of them share
#   gperf words.gperf >words.c
# It's in C++, which c17 can't compile, so clang from molds/llvm builds it
version=3.3
source='https://ftp.gnu.org/gnu/gperf/gperf-3.3.tar.gz fd87e0aba7e43ae054837afd6cd4db03a3f2693deb3619085e6ed9d8d9604ad8
https://github.com/serprex/chandlery/releases/download/llvm-23.1.6/llvm-23.1.6-waxos.tar.gz 8e70cf08fdb1c880fb7b27e6f472a3c089592a6606459ed6dabb1c638732689b'
tools=posix
build() {
	PATH=$PWD/llvm/bin:$PATH
	cd gperf-$version
	# with no undef, what's set by -D stays
	for d in lib src; do sed '/^ *# *undef /d' $d/config.h.in >$d/config.h; done
	flags='-O2 -D GNULIB_XALLOC_DIE -I lib'
	# what it reads is never secret, so nothing has to be wiped
	clang $flags -std=gnu23 -D memset_explicit=memset -c lib/gl_map.c lib/gl_xmap.c lib/gl_hash_map.c lib/read-file.c ../xalloc_die.c
	clang++ $flags -w -fwasm-exceptions -I src -Wl,--strip-all -o "$root/bin/gperf" src/*.cc lib/hash.cc *.o -l unwind
}

# LLVM's C & C++ compiler & linker, clang, clang++ & wasm-ld, with llvm-ar, llvm-nm, llvm-objdump & more of its tools
#   clang -O2 -o hello hello.c && ./hello
#   clang++ -fno-exceptions -o hello hello.cc         or with exceptions: -fwasm-exceptions -l unwind
# It comes built, by molds/llvm/build.sh in chandlery. Its libc is wasi-libc, so programs have files, args & env, but not fork, signals or terminals. c17's
# has those, & is what most C is built with. The first compile takes some seconds, as the kernel has to compile the compiler
version=23.1.6
source="https://github.com/serprex/chandlery/releases/download/llvm-$version/llvm-$version-waxos.tar.gz 8e70cf08fdb1c880fb7b27e6f472a3c089592a6606459ed6dabb1c638732689b"
needs=wash
tools=posix
build() {
	to=/usr/lib/llvm
	mkdir -p "$root/usr/lib"
	# a script for each tool there. The binary itself finds its headers & libc by where it is
	for f in llvm/bin/*; do
		n=${f##*/}
		case $n in llvm | *.cfg) continue ;; esac
		printf '#!/bin/sh\nexec %s/bin/%s "$@"\n' $to $n >"$root/bin/$n"
	done
	# moved, as waxos has little room for another copy
	mv llvm "$root$to"
}

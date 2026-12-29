# rustc, the Rust compiler, with std for wasm32-wasip1 & wasm32-wasip1-threads. There's no cargo
#   rustc --edition 2024 -O hello.rs && ./hello.wasm
#   rustc --edition 2024 --target wasm32-wasip1-threads a.rs && wasi-threads a.wasm a && chmod +x a && ./a     for a program with threads
# It comes built, by molds/rust/build.sh in chandlery. Its std is patched to have processes, pipes & the current dir. sabi is a smaller Rust compiler.
# The first compile takes some seconds, as the kernel has to compile the compiler
version=1.101.0
source="https://github.com/serprex/chandlery/releases/download/rust-$version/rust-$version-waxos.tar.gz 046b0ccb051349954e7a2068ef0c5726e4048cfee9999215db46e028574476e9"
# llvm has wasm-ld, which rustc links with
needs='wash llvm'
tools=posix
build() {
	to=/usr/lib/rust
	mkdir -p "$root/usr/lib"
	# rustc finds std by where it is
	for n in rustc wasi-threads; do printf '#!/bin/sh\nexec %s/bin/%s "$@"\n' $to $n >"$root/bin/$n"; done
	# moved, as waxos has little room for another copy
	mv rust "$root$to"
}

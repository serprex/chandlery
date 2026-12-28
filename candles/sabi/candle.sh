# sabi, a Rust compiler that is wasm itself: rustc's frontend, Cranelift & the Wild linker
#   sabi hello.rs && ./hello
#   sabi -o tool src/main.rs src/args.rs     a crate of more than one file has them all given
# It comes built, by molds/sabi/build.sh in chandlery, with Rust's std for wasm32-wasip1. So files, args, env & the like work, but not std::process::Command,
# threads & sockets, which WASI has none of. The first compile takes some seconds, as the kernel has to compile the compiler. With CPU=wasm it needs a
# dir from waxos's seed.sh: where files are in memory, as on the page, there isn't enough left for it
version=0.1.0-rc1
source="https://github.com/serprex/chandlery/releases/download/sabi-$version/sabi-$version-waxos.tar.gz 11df27b8e0bedbd317ed569015ed21f3c0956626025992a02b29cd2291877f57"
# sabi starts each of the three in a box
needs=waxwing
tools=waxwing
build() {
	# moved, as waxos has no room for another copy while the candle is packed
	rmdir "$root/bin"
	mv sabi/* "$root/"
	c17 -D _XOPEN_SOURCE=800 -o "$root/bin/sabi" sabi.c
}

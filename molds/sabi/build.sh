#!/bin/sh
# sabi, a Rust compiler that is wasm, for waxos: its programs from its own release, & Rust's std for wasm32-wasip1. Everyone who runs this gets the same bytes
#   molds/sabi/build.sh        needs cargo, any that's new enough for sabi, for a program that packs std
# sabi/ in the archive has
#   bin/sabi-analyse, sabi-emit & sabi-link     the compiler
#   store/XX/DIGEST      std & wasi-libc, in the form sabi reads
#   lib/sabi/std         the digest of the list of std's crates
#   lib/sabi/native      wasi-libc & what starts a program, cwd.c too, as the field native of a LinkInput has them
. "$(dirname "$0")/../lib.sh"
. "$molds/sdk"
. "$here/version"
name=sabi-$version-waxos
fresh "$work/$name"
cd "$work"
getsdk
cd "$work/$name"
unpack "$(fetch "https://github.com/iamacoffeepot/sabi/archive/refs/tags/v$version.tar.gz" $sum)" src
unpack "$(fetch "https://static.rust-lang.org/dist/rust-std-$rust-wasm32-wasip1.tar.xz" $stdsum)" std
mkdir -p sabi/bin sabi/store sabi/lib/sabi
for x in analyse emit link; do
	eval "s=\$$x"
	gunzip -c "$(fetch "https://github.com/iamacoffeepot/sabi/releases/download/v$version/$x.wasm.gz" "$s")" >sabi/bin/sabi-$x
	chmod +x sabi/bin/sabi-$x
done
# it uses sabi's own code. sabi asks for the Rust it's made with, but what this writes doesn't depend on that
mkdir -p src/crates/sabi-sysroot/src/bin
cp "$here/std.rs" src/crates/sabi-sysroot/src/bin/waxos-std.rs
(cd src && RUSTUP_TOOLCHAIN=${RUSTUP_TOOLCHAIN:-stable} cargo build --locked --profile fast -p sabi-sysroot --bin waxos-std --target-dir ../target)
../sdk/bin/clang --target=wasm32-wasip1 -Os -c -o cwd.o "$here/cwd.c"
target/fast/waxos-std std/rust-std-wasm32-wasip1/lib/rustlib/wasm32-wasip1/lib cwd.o sabi
cp src/LICENSE-APACHE src/LICENSE-MIT sabi/lib/sabi/
pack $name sabi

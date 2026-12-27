#!/bin/sh
# rustc for waxos, & std for programs built with it. It needs wasm-ld from llvm-*-waxos.tar.gz to link
#   molds/rust/build.sh        it goes on from where it was if work/rust is there. JOBS says how many run at once
# rustc has threads, so it's built for wasi-threads, & molds/threads/ has it use waxos' in place of those
# waxos.patch gives std processes, pipes & the current dir, & lets rustc be built for WASI, where it can't load libraries
. "$(dirname "$0")/../lib.sh"
. "$molds/sdk"
. "$here/version"
name=rust-$version-waxos$release
jobs=${JOBS:-$(nproc)}
host=$(rustc -vV | sed -n 's/^host: //p')
wasm=wasm32-wasip1-threads
cd "$work"
getsdk
cwdlibc
if [ ! -f patched ]; then
	[ -d src ] || unpack "$(fetch "https://static.rust-lang.org/dist/rustc-$version-src.tar.xz" $sum)" src
	(cd src && patch -p1 --no-backup-if-mismatch <"$here/waxos.patch")
	(cd src/src/llvm-project && patch -p1 --no-backup-if-mismatch <"$molds/llvm/waxos.patch")
	touch patched
fi

# LLVM as libraries, with threads. rustc's own copy, as that has a few changes
common='-G Ninja -DCMAKE_BUILD_TYPE=Release -DLLVM_TARGETS_TO_BUILD=WebAssembly -DLLVM_ENABLE_ASSERTIONS=OFF -DLLVM_ENABLE_PIC=OFF
	-DLLVM_INCLUDE_TESTS=OFF -DLLVM_INCLUDE_BENCHMARKS=OFF -DLLVM_INCLUDE_EXAMPLES=OFF -DLLVM_INCLUDE_DOCS=OFF -DLLVM_INCLUDE_RUNTIMES=OFF
	-DLLVM_ENABLE_ZLIB=OFF -DLLVM_ENABLE_ZSTD=OFF -DLLVM_ENABLE_LIBXML2=OFF -DLLVM_ENABLE_LIBEDIT=OFF -DLLVM_ENABLE_LIBPFM=OFF'
if [ ! -f llvm/bin/llvm-config ]; then
	cmake -S src/src/llvm-project/llvm -B host $common -DCMAKE_C_COMPILER="${CC:-cc}" -DCMAKE_CXX_COMPILER="${CXX:-c++}"
	ninja -C host -j "$jobs" llvm-tblgen llvm-config
	toolchain $wasm
	flags="-pthread -mcpu=lime1 -matomics -D_WASI_EMULATED_MMAN -ffile-prefix-map=$work/src=/rust -ffile-prefix-map=$work/libs=/build"
	cmake -S src/src/llvm-project/llvm -B libs $common -DCMAKE_TOOLCHAIN_FILE="$work/$wasm.cmake" -DLLVM_NATIVE_TOOL_DIR="$work/host/bin" \
		-DCMAKE_C_FLAGS="$flags" -DCMAKE_CXX_FLAGS="$flags" -DCMAKE_INSTALL_PREFIX="$work/llvm" \
		-DLLVM_DEFAULT_TARGET_TRIPLE=wasm32-wasip1 -DLLVM_ENABLE_THREADS=ON -DLLVM_BUILD_STATIC=ON -DLLVM_ENABLE_PLUGINS=OFF \
		-DLLVM_BUILD_TOOLS=OFF -DLLVM_APPEND_VC_REV=OFF
	ninja -C libs ${KEEP:+-k 0} -j "$jobs" install-llvm-headers install-llvm-libraries
	# one for this computer, which tells of the LLVM it's next to
	mkdir -p llvm/bin
	cp host/bin/llvm-config llvm/bin/llvm-config
fi

sys=$work/sdk/share/wasi-sysroot
cat >bootstrap.toml <<END
change-id = "ignore"
build.build = "$host"
build.host = ["$wasm"]
build.target = ["wasm32-wasip1", "$wasm"]
build.build-dir = "$work/build"
build.docs = false
build.extended = false
build.jobs = $jobs
llvm.download-ci-llvm = true
rust.channel = "stable"
rust.lld = false
rust.llvm-tools = false
rust.debug = false
rust.debuginfo-level = 0
rust.compress-debuginfo = "off"
rust.codegen-units = 16
rust.remap-debuginfo = true
rust.omit-git-hash = true
# a fatal error in rustc is a panic, & waxos can unwind
rust.wasm-panic-unwind-default = true
rust.deny-warnings = false
target.wasm32-wasip1.linker = "$work/sdk/bin/wasm-ld"
target.wasm32-wasip1.wasi-root = "$sys"
target.$wasm.linker = "$work/sdk/bin/wasm-ld"
target.$wasm.wasi-root = "$sys"
target.$wasm.llvm-config = "$work/llvm/bin/llvm-config"
target.$wasm.llvm-has-rust-patches = true
END
export WASI_SDK_PATH="$work/sdk"
# the C++ in rustc is built as LLVM was
export "CXXFLAGS_$(echo $wasm | tr - _)=-pthread -mcpu=lime1 -matomics -D_WASI_EMULATED_MMAN"
python3 src/x.py build --config bootstrap.toml --stage 2 compiler/rustc library

# wasi-threads is for this computer first, & then one of its own for waxos
export CARGO_TARGET_DIR="$work/threads"
cargo build --release --locked --manifest-path "$molds/threads/Cargo.toml"
adapt=$work/threads/release/wasi-threads
one=build/$host/stage2
# cargo doesn't see that std is another one
rm -rf "$work/threads/wasm32-wasip1"
RUSTC="$work/build/$host/stage1/bin/rustc" CARGO_TARGET_WASM32_WASIP1_LINKER="$work/sdk/bin/wasm-ld" \
	cargo build --release --locked --manifest-path "$molds/threads/Cargo.toml" --target wasm32-wasip1

rm -rf "$work/rust"
mkdir -p rust/bin rust/lib/rustlib/$wasm/bin
$adapt build/$wasm/stage2/bin/rustc.wasm rust/bin/rustc
cp threads/wasm32-wasip1/release/wasi-threads.wasm rust/bin/wasi-threads
for t in wasm32-wasip1 $wasm; do
	mkdir -p rust/lib/rustlib/$t
	cp -RL $one/lib/rustlib/$t/lib rust/lib/rustlib/$t/
done
# where rustc looks for its linker first. The rest is found in PATH
printf '#!/bin/sh\n# rustc says -flavor wasm first\nshift 2\nexec wasm-ld "$@"\n' >rust/lib/rustlib/$wasm/bin/rust-lld
chmod +x rust/bin/* rust/lib/rustlib/$wasm/bin/rust-lld
cp src/COPYRIGHT src/LICENSE-APACHE src/LICENSE-MIT rust/
pack $name rust

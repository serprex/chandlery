#!/bin/sh
# clang, clang++, wasm-ld & LLVM's other tools for waxos, & all they need to build programs in C & C++
#   molds/llvm/build.sh        it goes on from where it was if work/llvm is there. JOBS says how many run at once
# waxos.patch lets LLVM be built for WASI, which is from https://github.com/YoWASP/llvm-project, & has it start programs, lock files & set modes as waxos does
. "$(dirname "$0")/../lib.sh"
. "$molds/sdk"
. "$here/version"
name=llvm-$version-waxos$release
jobs=${JOBS:-$(nproc)}
cd "$work"
getsdk
cwdlibc
if [ ! -f src/patched ]; then
	[ -d src ] || unpack "$(fetch "https://github.com/llvm/llvm-project/releases/download/llvmorg-$version/llvm-project-$version.src.tar.xz" $sum)" src
	echo "$sdkpatches" | while read -r url s; do
		p=$(fetch "$url" "$s")
		patch -d src -p1 --no-backup-if-mismatch <"$p"
	done
	patch -d src -p1 --no-backup-if-mismatch <"$here/waxos.patch"
	touch src/patched
fi

# what of LLVM both builds have
common='-G Ninja -DLLVM_ENABLE_PROJECTS=clang;lld -DLLVM_TARGETS_TO_BUILD=WebAssembly -DLLVM_ENABLE_ASSERTIONS=OFF
	-DLLVM_INCLUDE_TESTS=OFF -DLLVM_INCLUDE_BENCHMARKS=OFF -DLLVM_INCLUDE_EXAMPLES=OFF -DLLVM_INCLUDE_DOCS=OFF -DLLVM_INCLUDE_RUNTIMES=OFF
	-DLLVM_ENABLE_ZLIB=OFF -DLLVM_ENABLE_ZSTD=OFF -DLLVM_ENABLE_LIBXML2=OFF -DLLVM_ENABLE_LIBEDIT=OFF -DLLVM_ENABLE_LIBPFM=OFF
	-DCLANG_ENABLE_STATIC_ANALYZER=OFF -DCLANG_INCLUDE_TESTS=OFF -DCLANG_INCLUDE_DOCS=OFF'
# 2 programs that write some of the source, for Linux
cmake -S src/llvm -B host $common -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER="${CC:-cc}" -DCMAKE_CXX_COMPILER="${CXX:-c++}"
ninja -C host -j "$jobs" llvm-tblgen clang-tblgen

toolchain wasm32-wasip1
# the paths of this computer aren't to be in it. It's made small, as the kernel compiles all of it when it starts. C++ needs a deep stack, & with it first, going too deep traps
flags="-mcpu=lime1 -D_WASI_EMULATED_MMAN -ffile-prefix-map=$work/src=/llvm -ffile-prefix-map=$work/build=/build"
cmake -S src/llvm -B build $common -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_TOOLCHAIN_FILE="$work/wasm32-wasip1.cmake" -DLLVM_NATIVE_TOOL_DIR="$work/host/bin" \
	-DCMAKE_C_FLAGS="$flags" -DCMAKE_CXX_FLAGS="$flags" \
	-DCMAKE_EXE_LINKER_FLAGS='-lwasi-emulated-mman -Wl,--max-memory=4294967296 -Wl,-z,stack-size=8388608 -Wl,--stack-first -Wl,--strip-all' \
	-DLLVM_DEFAULT_TARGET_TRIPLE=wasm32-wasip1 -DLLVM_ENABLE_THREADS=OFF -DLLVM_ENABLE_PIC=OFF -DLLVM_BUILD_STATIC=ON -DLLVM_ENABLE_PLUGINS=OFF \
	-DLLVM_TOOL_LLVM_DRIVER_BUILD=ON -DLLVM_APPEND_VC_REV=OFF -DCLANG_VENDOR=waxos
ninja -C build ${KEEP:+-k 0} -j "$jobs" llvm-driver clang-resource-headers

# Each tool is in one binary, so each name is a script that has it be that one
rm -rf "$work/llvm"
mkdir -p llvm/bin llvm/share/wasi-sysroot/lib
cp build/bin/llvm llvm/bin/llvm
tool() {
	printf '#!/bin/sh\nexec "${0%%/*}/llvm" %s "$@"\n' "$2" >"llvm/bin/$1"
	chmod +x "llvm/bin/$1"
}
for x in clang clang++ wasm-ld; do tool $x $x; done
tool clang-cpp 'clang --driver-mode=cpp'
for x in ar cxxfilt dwarfdump nm objcopy objdump ranlib readelf readobj size strings strip symbolizer; do
	tool llvm-$x $x
done
major=${version%%.*}
mkdir -p llvm/lib/clang
cp -R build/lib/clang/$major llvm/lib/clang/
# libc, libc++ & what clang calls for things wasm can't do. wasi-sdk has them built
sys=sdk/share/wasi-sysroot
for t in wasm32-wasip1 wasm32-wasip1-threads; do
	cp -R $sys/lib/$t llvm/share/wasi-sysroot/lib/
	mkdir -p llvm/lib/clang/$major/lib/wasm32-unknown-${t#wasm32-}
	cp sdk/lib/clang/$major/lib/wasm32-unknown-${t#wasm32-}/* llvm/lib/clang/$major/lib/wasm32-unknown-${t#wasm32-}/
done
cp -R $sys/include llvm/share/wasi-sysroot/
for x in clang clang++; do echo '--sysroot=<CFGDIR>/../share/wasi-sysroot' >llvm/bin/$x.cfg; done
cp src/llvm/LICENSE.TXT llvm/LICENSE.TXT
pack $name llvm

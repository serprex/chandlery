#!/bin/sh
# Tests the adapter: random modules have to be valid once it's done with them, & programs built by wasi-sdk have to run in waxos. Needs wasm-tools
#   molds/threads/test/test.sh WAXOS     WAXOS is a clone of github.com/serprex/waxos. SDK is a wasi-sdk, one of those the other molds got if it's not set
set -eu
here=$(cd "$(dirname "$0")" && pwd)
top=$(cd "$here/../../.." && pwd)
waxos=$(cd "$1" && pwd)
for d in "$top"/work/*/sdk; do SDK=${SDK:-$d}; done
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
export t SDK here waxos
cargo build --release --locked --manifest-path "$here/../Cargo.toml" --target-dir "${CARGO_TARGET_DIR:-$top/work/threads}"
export adapt="${CARGO_TARGET_DIR:-$top/work/threads}/release/wasi-threads"

# each imports thread-spawn & has a wasi_thread_start, which is what makes it one for the adapter
echo '(module (import "wasi" "thread-spawn" (func (param i32) (result i32))) (import "env" "f" (func (param i64))) (import "env" "g" (global i32)))' >"$t/imports.wat"
echo '(module (func (export "wasi_thread_start") (param i32 i32)) (memory (export "memory") 1 9 shared))' >"$t/exports.wat"
seq "${SEEDS:-200}" | xargs -P "$(nproc)" -I @ sh -c '
	awk -v seed=@ "BEGIN { srand(seed); for (i = 0; i < 4000; i++) printf \"%c\", 1 + int(rand() * 127) }" >"$t/@.seed"
	wasm-tools smith --available-imports "$t/imports.wat" --exports "$t/exports.wat" --max-memories 1 --min-funcs 3 --memory64-enabled false --threads-enabled true "$t/@.seed" -o "$t/@.wasm" &&
	"$adapt" "$t/@.wasm" "$t/@.out" && wasm-tools validate --features all "$t/@.out" || echo "seed @"' >"$t/bad" 2>&1
[ ! -s "$t/bad" ] || { head -20 "$t/bad"; exit 1; }
echo "random modules: $(cat "$t"/*.out | wc -c) bytes, all valid. $(for f in "$t"/*.out; do wasm-tools print "$f"; done | grep -c '"thread_new"') have threads"

mkdir "$t/bin"
for f in t.c w.c e.c p.cc; do
	case $f in *.cc) cc="clang++ -fno-exceptions" ;; *) cc=clang ;; esac
	"$SDK"/bin/$cc --target=wasm32-wasip1-threads -pthread -O2 -Wno-everything -Wl,--max-memory=67108864 "$here/$f" -o "$t/${f%.*}.wasm"
	"$adapt" "$t/${f%.*}.wasm" "$t/bin/${f%.*}"
done
chmod +x "$t"/bin/*
(cd "$waxos" && CPU=linux ./run.sh -n -l posix)
n=0
while read -r args; do
	n=$((n + 1))
	{
		s=0
		CPU=linux timeout 100 "$waxos/run.sh" -q -l posix -r "$t/bin:/t" -- /t/$args </dev/null >"$t/said.$n" 2>&1 || s=$?
		echo "$args gave $s" >>"$t/said.$n"
	} &
done <<'END'
t
w
p
e
e x
e x y
END
wait
# how many a race loses isn't the same each time
cat "$t"/said.* | grep -v '^bare ' | diff "$here/expect" - && echo "programs: ok"

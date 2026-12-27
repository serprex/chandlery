#!/bin/sh
# Writes waxos.patch: what differs between ORIG, as rustc's source was unpacked, & CHANGED. LLVM's is in molds/llvm/waxos.patch
#   molds/rust/diff.sh ORIG CHANGED
set -eu
to=$(cd "$(dirname "$0")" && pwd)/waxos.patch
export LC_ALL=C
orig=$(cd "$1" && pwd) changed=$(cd "$2" && pwd) tmp=$(mktemp -d)
trap 'rm -f "$tmp/a" "$tmp/b"; rmdir "$tmp"' EXIT
ln -s "$orig" "$tmp/a"
ln -s "$changed" "$tmp/b"
cd "$tmp"
for d in Cargo.toml Cargo.lock compiler library/std library/Cargo.lock src/bootstrap; do
	diff -ruN -x '*.orig' -x '*.rej' -x __pycache__ "a/$d" "b/$d" || [ $? = 1 ]
done | sed -E '/^diff -ruN/d; s/^(---|\+\+\+) ([^\t]*)\t.*/\1 \2/' >"$to"

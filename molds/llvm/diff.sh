#!/bin/sh
# Writes waxos.patch: what differs between ORIG, as it was unpacked, & CHANGED, in what we build of LLVM
#   molds/llvm/diff.sh ORIG CHANGED
set -eu
to=$(cd "$(dirname "$0")" && pwd)/waxos.patch
export LC_ALL=C
orig=$(cd "$1" && pwd) changed=$(cd "$2" && pwd) tmp=$(mktemp -d)
trap 'rm -f "$tmp/a" "$tmp/b"; rmdir "$tmp"' EXIT
ln -s "$orig" "$tmp/a"
ln -s "$changed" "$tmp/b"
cd "$tmp"
for d in cmake llvm clang lld; do diff -ruN -x test -x unittests -x docs -x '*.orig' -x '*.rej' "a/$d" "b/$d" || [ $? = 1 ]; done |
	sed -E '/^diff -ruN/d; s/^(---|\+\+\+) ([^\t]*)\t.*/\1 \2/' >"$to"

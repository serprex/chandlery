#!/bin/sh
# Writes waxos.patch anew: molds/go/diff.sh ORIG CHANGED, two dirs that go.dev's archive was unpacked in
set -eu
here=$(cd "$(dirname "$0")" && pwd)
t=$(mktemp -d)
trap 'rm "$t/a" "$t/b" "$t/patch"; rmdir "$t"' EXIT
ln -s "$(cd "$1" && pwd)" "$t/a"
ln -s "$(cd "$2" && pwd)" "$t/b"
cd "$t"
# without times, so it only changes when Go does
diff -urN a/src b/src | sed -E '/^(---|\+\+\+) /s/\t.*//; /^diff /d' >patch || true
[ -s patch ]
cat patch >"$here/waxos.patch"

#!/bin/sh
# Runs molds/TOOL/test/test.sh in waxos, with what molds/TOOL/build.sh made at /TOOL & the tests at /test. Fails unless it says what's in molds/TOOL/test/expect
#   molds/test.sh TOOL WAXOS [OTHER ..]     WAXOS is a clone of github.com/serprex/waxos. OTHER are tools it needs in there, as llvm for rust
set -eu
molds=$(cd "$(dirname "$0")" && pwd)
top=$(cd "$molds/.." && pwd)
tool=$1 waxos=$2
shift 2
new=$(mktemp -d)
trap 'rm -rf "$new"' EXIT
dirs=
for x in "$tool" "$@"; do
	(. "$molds/$x/version"; tar -C "$new" -xzf "$top/out/$x-$version-waxos${release:-}.tar.gz")
	dirs="$dirs -r $new/$x:/$x"
done
# the tests write next to what they're made of
cp -R "$molds/$tool/test" "$new/test"
[ -e "$waxos/out/waxos/posix/tape-linux" ] || (cd "$waxos" && CPU=linux ./run.sh -n -l posix)
s=0
CPU=linux timeout "${LIMIT:-600}" "$waxos/run.sh" -q -l posix $dirs -r "$new/test:/test" -- sh /test/test.sh >"$new/got" 2>&1 || s=$?
diff "$molds/$tool/test/expect" "$new/got" && [ $s = 0 ] || { echo "$tool: failed, status $s" >&2; exit 1; }
echo "$tool: ok"

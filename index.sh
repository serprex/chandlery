#!/bin/sh
# Keeps the index, which wick gets candles by. .github/workflows/candles.yml runs this, & puts the index on GitHub Pages. It has a line for each candle:
#   NAME VERSION KEY SIZE ROOT MAGNET
# ROOT is the Merkle root BitTorrent v2 has for the file. BUILT is the index with a hash of the recipe before each line, which tells what changed since.
#   ./index.sh changed BUILT        prints the names of candles that aren't in it as they are now, or are built with one that changed
#   ./index.sh add BUILT [FILE ..]  puts candles in it, in place of those with the same names, & leaves out those with no recipe here
set -eu
export LC_ALL=C
usage() { sed -n '/^#   \.\/index/s/^# *//p' "$0" >&2; exit 2; }
[ $# -gt 1 ] || usage
do=$1
case $do in changed | add) ;; *) usage ;; esac
# whole paths, as the rest is run from the top dir
whole() { case $1 in /*) echo "$1" ;; *) echo "$PWD/$1" ;; esac; }
built=$(whole "$2")
shift 2
for f; do
	shift
	set -- "$@" "$(whole "$f")"
done
cd "$(dirname "$0")"
# all torrents have this, so the info dict can be made from the index alone
piece=1048576
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT

# bytes HEX: writes them
bytes() { printf "$(printf '\\%03o' $(echo "$1" | sed 's/../0x& /g'))"; }
sum() { sha256sum | cut -d ' ' -f 1; }
# root FILE: hashes of blocks of 16 KiB, then of each 2 of those, until there's one. What's missing at the end is hashes of 0
root() {
	split -b 16384 --filter='sha256sum' "$1" | cut -d ' ' -f 1 >"$t/level"
	pad=0000000000000000000000000000000000000000000000000000000000000000
	while [ "$(wc -l <"$t/level")" -gt 1 ]; do
		while read -r a; do
			read -r b || b=$pad
			bytes "$a$b" | sum
		done <"$t/level" >"$t/next"
		mv "$t/next" "$t/level"
		pad=$(bytes "$pad$pad" | sum)
	done
	cat "$t/level"
}

# setting NAME WHAT: one setting of a recipe
setting() { (tools= needs=; . "./candles/$1/candle.sh"; eval "echo \$$2"); }
# with NAME: sets all to it & the candles it's built with, & what those need
with() {
	case " $all " in *" $1 "*) return ;; esac
	[ -f "candles/$1/candle.sh" ] || return 0
	all="$all $1"
	for x in $(setting "$1" tools) $(setting "$1" needs); do with "$x"; done
}
# recipe NAME: a hash of what git has of those, but for tests
recipe() {
	all=
	with "$1"
	for x in $all; do git ls-files -s -- "candles/$x" ":!candles/$x/test"; done | sort | sum
}

if [ $do = changed ]; then
	for d in candles/*/; do
		n=${d#candles/}
		n=${n%/}
		grep -q "^$(recipe "$n") $n " "$built" || echo "$n"
	done
	exit
fi
# those whose recipe is gone go too
while read -r hash name rest; do
	[ ! -f "candles/$name/candle.sh" ] || echo "$hash $name $rest"
done <"$built" >"$t/index"
for f; do
	file=${f##*/}
	tar -xzOf "$f" .info >"$t/info"
	name=$(sed -n 's/^name //p' "$t/info")
	version=$(sed -n 's/^version //p' "$t/info")
	key=$(sed -n 's/^key //p' "$t/info")
	case $file in "$name-$version-$(echo "$key" | cut -c 1-16).tar.gz") ;; *) echo "index.sh: $f isn't named as wick names it" >&2; exit 1 ;; esac
	size=$(($(wc -c <"$f")))
	root=$(root "$f")
	hash=$({
		printf 'd9:file treed%s:%sd0:d6:lengthi%se11:pieces root32:' ${#file} "$file" $size
		bytes "$root"
		printf 'eee12:meta versioni2e4:name%s:%s12:piece lengthi%see' ${#file} "$file" $piece
	} | sum)
	awk -v n="$name" '$2 != n' "$t/index" >"$t/new"
	echo "$(recipe "$name") $name $version $key $size $root magnet:?xt=urn:btmh:1220$hash&dn=$file" >>"$t/new"
	mv "$t/new" "$t/index"
done
sort -k 2 "$t/index" >"$t/new"
cat "$t/new" >"$built"

#!/bin/sh
# Keeps the index, which wick gets candles by. .github/workflows/candles.yml runs this, & puts the index on GitHub Pages. It has:
#   SLH-DSA-SHA2-128s HEX    a signature of all after this line
#   NUMBER    the time it was signed, so wick can refuse an older one
#   NAME VERSION KEY SIZE ROOT MAGNET    a line for each candle
# ROOT is the Merkle root BitTorrent v2 has for the file. BUILT is those lines with a hash of the recipe before each, which tells what changed since.
#   ./index.sh changed BUILT        prints the names of candles that aren't in it as they are now, or are built with one that changed
#   ./index.sh add BUILT [FILE ..]  puts candles in it, in place of those with the same names, & leaves out those with no recipe here
#   ./index.sh sign BUILT KEYFILE   prints the index of it, signed with the private key in KEYFILE, which openssl genpkey -algorithm SLH-DSA-SHA2-128s made
#   ./index.sh version NAME         prints the version of that candle
#   ./index.sh seed DIR             gets the files of the index on GitHub Pages that DIR lacks, from the release named candles, & makes DIR/torrents, with a .torrent for each
#   ./index.sh seed --mirror DIR    also removes files & torrents that are no longer in the index. Files without a .torrent are kept
set -eu
export LC_ALL=C
usage() { sed -n '/^#   \.\/index/s/^# *//p' "$0" >&2; exit 2; }
[ $# -gt 1 ] || usage
do=$1
case $do in changed | add | sign | version | seed) ;; *) usage ;; esac
mirror=
if [ "$do $2" = "seed --mirror" ]; then
	mirror=1
	shift
	[ $# -gt 1 ] || usage
fi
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
# After 6 rounds they are of pieces, which $t/pieces keeps for its .torrent
	split -b 16384 --filter='sha256sum' "$1" | cut -d ' ' -f 1 >"$t/level"
	pad=0000000000000000000000000000000000000000000000000000000000000000
	rounds=0
	while [ "$(wc -l <"$t/level")" -gt 1 ]; do
		while read -r a; do
			read -r b || b=$pad
			bytes "$a$b" | sum
		done <"$t/level" >"$t/next"
		mv "$t/next" "$t/level"
		rounds=$((rounds + 1))
		[ $rounds != 6 ] || cp "$t/level" "$t/pieces"
		pad=$(bytes "$pad$pad" | sum)
	done
	cat "$t/level"
}

# info NAME SIZE ROOT: the info dict of the torrent that has this file
info() {
	printf 'd9:file treed%s:%sd0:d6:lengthi%se11:pieces root32:' ${#1} "$1" "$2"
	bytes "$3"
	printf 'eee12:meta versioni2e4:name%s:%s12:piece lengthi%see' ${#1} "$1" $piece
}

# setting NAME WHAT: one setting of a recipe
setting() { (version= source= tools= needs= from=; . "./candles/$1/candle.sh"; eval "echo \$$2"); }
# with NAME: sets all to it, the candles it's built with, what those need, & the one it has its version & source from
with() {
	case " $all " in *" $1 "*) return ;; esac
	[ -f "candles/$1/candle.sh" ] || return 0
	all="$all $1"
	for x in $(setting "$1" tools) $(setting "$1" needs) $(setting "$1" from); do with "$x"; done
}
# recipe NAME: a hash of what git has of those, but for tests
recipe() {
	all=
	with "$1"
	for x in $all; do git ls-files -s -- "candles/$x" ":!candles/$x/test"; done | sort | sum
}

if [ $do = version ]; then
	[ $# = 0 ] || usage
	name=${built##*/}
	version=$(setting "$name" version)
	[ "$version" ] || version=$(setting "$(setting "$name" from)" version)
	echo "$version"
	exit
fi
if [ $do = seed ]; then
	[ $# = 0 ] || usage
	mkdir -p "$built/torrents"
	curl -fsS -o "$t/all" https://serprex.github.io/chandlery/index
	awk 'NF == 6' "$t/all" >"$t/index"
	# else --mirror would remove all
	[ -s "$t/index" ] || { echo "index.sh: the index has no candles" >&2; exit 1; }
	while read -r name version key size root magnet; do
		file=${magnet##*&dn=}
		echo "$file" >>"$t/files"
		torrent=$built/torrents/$file.torrent
		[ ! -f "$built/$file" ] || [ ! -f "$torrent" ] || continue
		if [ ! -f "$built/$file" ]; then
			echo "getting $file"
			mkdir -p "$t/new"
			curl -fsSL --retry 3 -o "$t/new/$file" "https://github.com/serprex/chandlery/releases/download/candles/$file"
		else mkdir -p "$t/new"; cp "$built/$file" "$t/new/"; fi
		[ "$(root "$t/new/$file")" = "$root" ] || { echo "index.sh: $file isn't what the index has" >&2; exit 1; }
		info "$file" "$size" "$root" >"$t/info"
		case $magnet in *":1220$(sum <"$t/info")&"*) ;; *) echo "index.sh: the magnet of $file is of another torrent" >&2; exit 1 ;; esac
		{
			printf 'd4:info'
			cat "$t/info"
			printf '12:piece layersd'
			# only a file of more than one piece has them
			if [ "$size" -gt $piece ]; then
				printf '32:'
				bytes "$root"
				printf '%s:' $(($(wc -l <"$t/pieces") * 32))
				while read -r h; do bytes "$h"; done <"$t/pieces"
			fi
			printf 'ee'
		} >"$t/torrent"
		[ -f "$built/$file" ] || mv "$t/new/$file" "$built/"
		mv "$t/torrent" "$torrent"
	done <"$t/index"
	if [ "$mirror" ]; then
		for torrent in "$built"/torrents/*.torrent; do
			file=${torrent##*/}
			file=${file%.torrent}
			! grep -qxF -e "$file" "$t/files" || continue
			echo "removing $file"
			# .torrent goes last, so if this is stopped between them the next run still finds it
			rm -f "$built/$file"
			rm -f "$torrent"
		done
	fi
	echo "$(($(ls "$built/torrents" | wc -l))) torrents are in $built/torrents"
	exit
fi
if [ $do = sign ]; then
	[ $# = 1 ] || usage
	{ date +%s; cut -d ' ' -f 2- "$built"; } >"$t/index"
	openssl pkeyutl -sign -inkey "$1" -rawin -in "$t/index" -out "$t/sig"
	echo "SLH-DSA-SHA2-128s $(od -An -v -tx1 "$t/sig" | tr -d ' \n')"
	cat "$t/index"
	exit
fi
if [ $do = changed ]; then
	for d in candles/*/candle.sh; do
		n=${d#candles/}
		n=${n%/candle.sh}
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
	hash=$(info "$file" $size "$root" | sum)
	awk -v n="$name" '$2 != n' "$t/index" >"$t/new"
	echo "$(recipe "$name") $name $version $key $size $root magnet:?xt=urn:btmh:1220$hash&dn=$file" >>"$t/new"
	mv "$t/new" "$t/index"
done
sort -k 2 "$t/index" >"$t/new"
cat "$t/new" >"$built"

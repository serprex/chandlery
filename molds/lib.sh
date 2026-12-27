# What the build scripts share. They're run as molds/TOOL/build.sh, on x86-64 Linux, & put what goes in the release in out/
set -eu
molds=$(cd "$(dirname "$0")/.." && pwd)
top=$(cd "$molds/.." && pwd)
here=$(cd "$(dirname "$0")" && pwd)
dl=${DL:-$top/dl}		# what was downloaded
work=${WORK:-$top/work}/${here##*/}
out=$top/out
mkdir -p "$dl" "$work" "$out"
export LC_ALL=C TZ=UTC

# fetch URL SHA256   gives where it is, once it's sure it's the right one
fetch() {
	f=$dl/$2-${1##*/}
	if [ ! -f "$f" ]; then
		curl -fsSL --retry 3 -o "$f.part" "$1"
		mv "$f.part" "$f"
	fi
	echo "$2  $f" | sha256sum -c - >&2 || { echo "$1 isn't what it was" >&2; return 1; }
	echo "$f"
}

# unpack FILE DIR   into DIR, which mustn't be there yet, without the dir all is in
unpack() {
	mkdir "$2"
	tar -xf "$1" -C "$2" --strip-components=1
}

# pack NAME DIR   makes out/NAME.tar.gz of DIR, the same bytes each time. ustar is what wick reads
pack() {
	tar -C "$(dirname "$2")" --format=ustar --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner --mode=u=rwX,go=rX -cf - "${2##*/}" | gzip -9n >"$out/$1.tar.gz"
	(cd "$out" && sha256sum "$1.tar.gz" | tee "$1.tar.gz.sha256")
}

# fresh DIR   the dir for this build, which mustn't have one of before in it
fresh() {
	[ ! -e "$1" ] || { echo "$1 is there from before. Remove it first" >&2; return 1; }
	mkdir -p "$1"
}

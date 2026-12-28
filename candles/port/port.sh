# Functions for recipes. In build(), after . /usr/lib/port.sh

# edit FILE SED: changes FILE with sed. It fails if that changes nothing, as when a new version no longer has the line
edit() {
	sed "$2" "$1" >"${TMPDIR:-/tmp}/edited" || return 1
	if cmp -s "$1" "${TMPDIR:-/tmp}/edited"; then echo "edit: nothing to change in $1" >&2; return 1; fi
	cat "${TMPDIR:-/tmp}/edited" >"$1"
}

# objects DIR FLAGS.. -- FILES..   compiles .c files to DIR with cc. a/b.c is a-b.o there, so files with the same name can go in one library.
# Paths in FLAGS are from the current dir
objects() (
	dir=$1 t=${TMPDIR:-/tmp}/objects.$$ n=0
	shift
	rm -rf "$t"
	mkdir -p "$dir" "$t" || exit 1
	while [ "$1" != -- ]; do
		[ $# -gt $n ] || { echo "objects: no -- before the files" >&2; exit 2; }
		set -- "$@" "$1"
		shift
		n=$((n + 1))
	done
	shift
	n=$(($# - n))
	[ $n -gt 0 ] || { echo "objects: no files for $dir" >&2; exit 2; }
	while [ $n -gt 0 ]; do
		f=${1#./}
		shift
		n=$((n - 1))
		case $f in /*) p=$f f=${f#/} ;; *) p=$PWD/$f ;; esac
		while :; do
			case $f in */*) f=${f%%/*}-${f#*/} ;; *) break ;; esac
		done
		[ ! -f "$t/$f" ] || { echo "objects: two files would be ${f%.c}.o" >&2; exit 1; }
		printf '#include "%s"\n' "$p" >"$t/$f"
		set -- "$@" "$t/$f"
	done
	cc -c "$@" || exit 1
	for f in "$t"/*.c; do
		f=${f##*/}
		mv "${f%.c}.o" "$dir/" || exit 1
	done
	rm -rf "$t"
)

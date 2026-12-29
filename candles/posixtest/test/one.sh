# Builds & runs one of the tests, whose path from conformance/ is $1. Prints how it went & the path, then what it said. candle.sh starts it at the top of the source
# xargs runs it once for an empty list too
[ $# -gt 0 ] || exit 0
name=$1
t=conformance/$1
b=${t%.*}
said() { echo "$1 $name: $(tr -d '\000' <"$b.out" | tr -s '\n\t ' ' ' | cut -c 1-300)"; exit; }
case $t in
*.sh)
	# most run a program with a number. If that wasn't built, neither was this
	core=$(sed -n 's/^\(conformance.*-buildonly\)[.]test.*/\1/p' "$t")
	if [ "$core" ] && [ ! -f "$core.test" ]; then cp "$core.out" "$b.out"; said unbuilt; fi
	set -- sh "$t" ;;
*)
	# those with no main only have to compile
	if grep -q 'main *(' "$t"; then set -- -o "$b.test"; else set -- -c -o "$b.o"; fi
	grep -q _XOPEN_SOURCE "$t" || set -- -D _XOPEN_SOURCE=600 "$@"
	c17 -D _POSIX_C_SOURCE=200112L -I ../test/include -I include "$@" "$t" >"$b.out" 2>&1 || said unbuilt
	case $t in *-buildonly.c) said ok ;; esac
	[ -f "$b.test" ] || said ok
	set -- "$b.test" ;;
esac
st=0
timeout -k 5 45 "$@" >"$b.out" 2>&1 </dev/null || st=$?
# as include/posixtest.h has them
case $st in
0) said ok ;;
1) said fail ;;
2) said unresolved ;;
4) said unsupported ;;
5) said untested ;;
124 | 137) said hung ;;
*) said "exit$st" ;;
esac

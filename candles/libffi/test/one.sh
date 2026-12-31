# Builds & runs one of libffi's tests, whose path is $1. Prints how it went. candle.sh starts it in testsuite/
# xargs runs it once for an empty list too
[ $# -gt 0 ] || exit 0
b=${1%.c}
said() { echo "$1 $b: $(tr -d '\000' <"$b.out" | tr -s '\n\t ' ' ' | cut -c 1-200)"; exit; }
# with FFI_EXEC_STATIC_TRAMP they don't expect a closure's code to be in the closure
c17 -D FFI_EXEC_STATIC_TRAMP -I "${1%/*}" -I ../../include -I ../include -o "$b.test" "$1" -l ffi -l m >"$b.out" 2>&1 || said unbuilt
st=0
timeout -k 5 50 "$b.test" >"$b.out" 2>&1 </dev/null || st=$?
[ $st = 0 ] || said "exit$st"
# these print each result twice, by a call of C & by libffi
case $b in libffi.bhaible/*) [ -s "$b.out" ] && [ ! "$(LC_ALL=C uniq -u <"$b.out")" ] || said wrong ;; esac
# what it should print is a regex in the dg-output of its comments, of one line or more. Newlines are spaces here
awk '
	function flat(s) { gsub(/[ \t\r\n]+/, " ", s); return s }
	NR == FNR {
		if (/dg-output "/) {
			sub(/.*dg-output "/, "")
			sub(/" *(\{.*\} *)?\}.*/, "")
			gsub(/\\n/, " ")
			gsub(/\\"/, "\"")
			gsub(/\\\\/, "\\")
			want = want $0
		}
		next
	}
	{ got = got " " $0 }
	END { exit flat(" " got " ") !~ flat(want) }
' "$1" "$b.out" || said wrong
echo "ok $b"

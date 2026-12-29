# Runs top on some programs, once as for scripts & once on a terminal, where it types at it
tools="$tools posix-xsi waxwing" source=
build() {
	sleep 100 &
	idle=$!
	sh -c 'while :; do :; done' &
	loop=$!
	# the second time has what was used in between. The loop is first, with about all of a core
	top -b -d 2 -s 1 >out
	cat out
	grep -q '^Files: .* used, .* free' out
	awk -v loop=$loop -v idle=$idle '
		/^ *PID/ { times++; first = 1; next }
		times == 2 && first { first = 0; busy = $1 == loop && $5 == "run" && $7 + 0 > 50 }
		times == 2 && $1 == idle { idles = $5 == "sleep" && $7 + 0 < 5 && $8 == "sleep" }
		END { exit !(times == 2 && busy && idles) }' out
	top -b -c | grep -q 'sleep 100$'
	[ "$(top -b -o pid | awk 'on && NF { print $1 } /^ *PID/ { on = 1 }' | sort -n -c && echo sorted)" = sorted ]

	export TERM=xterm-256color
	rm -f keys
	mkfifo keys
	at=0
	pty -s 20x70 top -s 1 <keys >shown &
	pty=$!
	exec 3>keys
	seen "PID USERNAME"
	printf 'r5 %s\n' $idle >&3
	until_ "[ \$(ps -p $idle -o nice=) = 5 ]"
	printf 'k%s\n' $loop >&3
	until_ "! kill -0 $loop 2>/dev/null"
	printf h >&3
	seen More
	printf " " >&3
	seen "renice a process"
	printf ' ' >&3
	seen "PID USERNAME"
	printf q >&3
	exec 3>&-
	wait $pty
	kill $idle
}
# until_ COMMAND ..: runs it as sh would till it succeeds, for 10 seconds at most
until_() {
	n=0
	until eval "$*"; do
		n=$((n + 1))
		[ $n -lt 100 ] || { echo "waited for: $*"; exit 1; }
		sleep 0.1
	done
}
# waits till the terminal shows $1, then forgets what was shown up to now. What isn't plain text, as a move of the cursor, starts a line
seen() {
	n=0
	until tail -c +$((at + 1)) shown | tr -c " -~" "\n" | grep -qF -e "$1"; do
		n=$((n + 1))
		[ $n -lt 100 ] || { echo "waited for: $1"; tr -cs " -~" "\n" <shown; exit 1; }
		sleep 0.1
	done
	at=$(wc -c <shown)
}

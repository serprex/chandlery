# Types at a program that uses all 4 libraries, & looks at what it shows
tools="$tools posix-xsi waxwing" source=
build() {
	c17 -D _XOPEN_SOURCE=800 -o t t.c -l formw -l menuw -l panelw -l ncursesw
	export TERM=xterm-256color LC_ALL=C.UTF-8
	start draw
	seen "size 12x40 colors 256"
	type '\033OA'
	seen "key KEY_UP"
	type '\033[15~'
	seen "key KEY_F(5)"
	type '\177'
	seen "key KEY_BACKSPACE"
	type x
	seen "key x"
	type s
	seen "now 20x50"
	type q
	seen ended
	ends
	grep -qF "wide é中" shown
	grep -qF "a panel" shown
	# bold & red
	tr "\033" "\n" <shown | grep -q '^\[0;1m'
	tr "\033" "\n" <shown | grep -q '^\[31m'

	# without colors, & with the keys of a vt100
	export TERM=vt100
	start draw
	seen "colors 0"
	type '\033OB'
	seen "key KEY_DOWN"
	type q
	ends

	export TERM=xterm-kitty
	start choose
	seen three
	type '\033OB\033OB\n'
	seen "chose three"
	type q
	ends

	start fill
	type 'abc\t123\n'
	seen "good: abc,123"
	type q
	ends
	start fill
	type 'abc\tx\n'
	seen "bad: abc,x"
	type q
	ends

	# one it doesn't know
	export TERM=nothing
	if ./t draw 2>err; then exit 1; fi
	grep -q "cannot initialize terminal type.*nothing" err
}
# start HOW: runs it on a terminal with 12 rows & 40 columns
start() {
	rm -f keys
	mkfifo keys
	at=0
	pty -s 12x40 ./t $1 <keys >shown &
	exec 3>keys
}
type() { printf "$1" >&3; }
# ends: it quits, & with 0
ends() {
	exec 3>&-
	wait $!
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

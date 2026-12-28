# what's typed at a prompt, then upstream's tests, 12 at a time, each in a dir & a terminal of its own. It takes 2 minutes, as jobs sleeps a lot.
# differs.txt has how what they print differs from what upstream wants, which is for these reasons:
#   glob-bracket           wants a builtin that's loaded from a file, which can't be done here
#   execscript, glob-test, new-exp, redir & test    aren't for root, who can open all files
#   intl, glob-test        want locales that waxos doesn't have
#   printf                 the time zone is always UTC in waxos's C library, & there's no hexdump
#   posixexp               od -t a shows a space as itself, not as sp
#   shopt                  there's no mktemp
# & others have the words of an error, or the order of signals, as they are on Linux
tools="$tools waxwing port"
build() {
	typed
	cd ../bash-5.3
	for p in ../bash53-*; do patch -p0 <$p; done
	for p in recho zecho printenv xcase; do cc -o tests/$p support/$p.c; done
	cc -o tests/cat ../test/cat.c
	# heredoc only wants large files with these names
	cp y.tab.c config.h
	cp y.tab.c version.h
	# the only UTF-8 locale here is C.UTF-8
	for f in $(grep -l 'en_US\.UTF-8' tests/*.*); do
		sed 's/en_US\.UTF-8/C.UTF-8/g' $f >edited
		cat edited >$f
	done
	export top=$PWD
	unset version
	mkdir t
	ls tests | sed -n 's/^run-//p' | grep -Ev '^(all|minimal|gprof)$|[~.]' | xargs -n 1 -P 12 sh -c '
		mkdir -p t/$1/tmp && cp -R tests y.tab.c t/$1/ && cd t/$1/tests || exit
		export TMPDIR=$top/t/$1/tmp THIS_SH=/bin/bash BUILD_DIR=$top PATH=$PWD:$PATH
		export BASH_TSTOUT=$TMPDIR/out
		pty -s 24x80 sh -c "timeout 200 sh ./run-$1 >../said 2>../warned || echo status \$? >>../said" </dev/null >../shown' sh || :
	for d in t/*; do
		[ ! -s $d/said ] || { echo "== ${d#t/}"; cat $d/said; }
	done >fails
	echo "$(ls t | wc -l) ran"
	diff ../test/differs.txt fails
}
# what's typed at a prompt, as upstream only tests scripts
typed() {
	mkfifo keys
	at=0
	: >only-one.txt
	# without -m what's started with & has INT ignored, & so would all that bash starts
	set -m
	PS1='ready> ' LC_ALL=C.UTF-8 HOME=$PWD pty -s 24x80 bash --norc -i <keys >shown &
	set +m
	exec 3>keys
	seen 'ready> '
	# left, & backspace over 2 bytes
	type 'echo a\303\251c\033[D\177b\r'
	seen abc
	# up has the line before
	type '\033[A\001\033[C\033[C\033[C\033[C -n\005d\r'
	seen abcd
	# tab ends a name
	type 'echo is only-o\t\r'
	seen 'is only-one.txt'
	# ^C drops the line. What's typed right after it could go too
	type 'nothing\003'
	sleep 0.5
	type 'echo clea""red\r'
	seen cleared
	type 'sleep 30\r'
	sleep 0.5
	type '\032'
	seen Stopped
	type 'fg\r'
	sleep 0.5
	type '\003'
	sleep 0.5
	type 'echo it gave $?\r'
	seen 'it gave 130'
	type 'exit 7\r'
	exec 3>&-
	wait $! && return 1 || [ $? = 7 ]
}
type() { printf "$1" >&3; }
# waits till the terminal shows $1, then forgets what was shown up to now
seen() {
	n=0
	until tail -c +$((at + 1)) shown | tr -c ' -~' '\n' | grep -qF -e "$1"; do
		n=$((n + 1))
		[ $n -lt 100 ] || { echo "waited for: $1"; tr -cs ' -~' '\n' <shown; exit 1; }
		sleep 0.1
	done
	at=$(wc -c <shown)
}

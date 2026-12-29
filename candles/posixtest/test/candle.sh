# The Open POSIX Test Suite, as Bytecode Alliance has it for wasi-libc, for waxwing's C library. There's no candle to install, only this test.
# It fails if a test does that isn't in differs.txt, or one there doesn't. missing.txt has the names waxos lacks: tests that want them are skipped
only=/	# just those whose path has this in it, as /sem_. Then it only shows how each went
commit=d59ca0323d2ed0884cb104676986923abaaa84ca
version=20260312
source="https://github.com/bytecodealliance/open-posix-test-suite/archive/$commit.tar.gz 5aa73f05b5e6dbbcd9da1a22dd09995e9001187d20a2e15d00fdf9f2c97d5685"
tools=posix-xsi
build() {
	t=$PWD
	cd "../open-posix-test-suite-$commit"
	(cd conformance && find . -name '[0-9]*-*.c' -o -name '[0-9]*-[0-9]*.sh') | sed 's,^\./,,' | grep -F -e "$only" | sort >list
	run() { xargs -n 1 -P "$1" sh "$t/one.sh"; }
	# .sh files run these
	grep -e -buildonly list | run 16 >got
	# these slow all others down, or use up the room: 1000 programs, all files there can be open, & lots of mappings. So they go last, one by one
	big='^interfaces/(shm_open/(23|38)|mmap/(10|24))-1[.]c$'
	grep -v -e -buildonly list | grep -vE "$big" >rest || :
	# tests of semaphores & shared memory use the same names, so they run one at a time
	named='^interfaces/(sem|shm)_'
	# both at once. Not with &, as what that starts ignores SIGQUIT
	{ grep -E "$named" rest | run 1 >got.named; } |
		{ grep -vE "$named" rest | run 32 >got.rest; }
	{ grep -E "$big" list || :; } | run 1 >got.big
	cat got.* >>got
	if [ "$only" != / ]; then sort -k 2 got; return; fi
	report() { awk -f "$t/report.awk" file=1 "$t/missing.txt" file=2 "$t/differs.txt" file=3 got; }
	if report >said; then cat said; return; fi
	# some measure time, & fail when others keep the computer busy. So those that should pass get another try, by themselves
	sed -n 's/^[a-z0-9]* \([^ ]*[.][a-z]*\): .*/\1/p' said >again
	run 1 <again >got.again
	grep '^ok ' got.again | sed 's/^ok \([^:]*\).*/\1 only passed by itself/' || :
	awk 'again { new[$2] = $0; next } { print $2 in new ? new[$2] : $0 }' again=1 got.again again= got >got2
	mv got2 got
	report
}

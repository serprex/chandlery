# sabi compiles some programs, & they run. It says what's wrong with one that isn't right
tools="$tools waxwing"
build() {
	for t in hello panic error bad; do
		mkdir -p $t
		(set -ex; cd $t; $t) >$t.out 2>&1 &
		pids="$pids $t:$!"
	done
	failed=
	for p in $pids; do wait "${p#*:}" || { failed=1; echo "${p%:*}:"; cat "${p%:*}.out"; }; done
	[ -z "$failed" ]
}
# is STATUS COMMAND ..: whether it ends with that. What it writes goes to out & err
is() {
	want=$1 st=0
	shift
	"$@" >out 2>err || st=$?
	[ $st = "$want" ] || { echo "$* ended with $st"; cat out err; return 1; }
}
# more than one file, attributes for the crate, files, args, env, stdin, & a status from main
hello() {
	is 0 sabi hello.rs shapes.rs words.txt
	[ ! -s err ]
	export WHO=me
	printf 'a b\nc\n' | is 3 ./hello x "y z"
	printf '[("a", 1), ("b", 2)]\na square of 1.5\n2.25\n["x", "y z"] Ok("me")\nA B\nC\n' | diff - out
	echo 'Err(NotFound)' | diff - err
}
# in another dir, by another name & with other options. A panic is a trap, as this target can't unwind
panic() {
	mkdir src
	echo 'fn main() { let v: Vec<u8> = Vec::new(); println!("{}", v[v.len()]) }' >src/a-b.rs
	is 0 sabi -e 2021 -C opt-level=0 -o c src/a-b.rs
	is 1 ./c
	[ ! -s out ]
	cat err
	grep -q "^thread 'main' (1) panicked at src/a-b.rs:1:58:" err
}
error() {
	echo 'fn main() -> Result<(), String> { Err("no".into()) }' >e.rs
	is 0 sabi e.rs
	is 1 ./e
	echo 'Error: "no"' | diff - err
}
# the message shows the file as it is
bad() {
	echo 'fn main() { let x: u8 = "a"; }' >bad.rs
	is 1 sabi bad.rs
	[ ! -e bad ]
	cat err
	grep -q '^error\[E0308\]: mismatched types' err
	grep -q '^ *--> bad.rs:1:25' err
	grep -q '^1 | fn main() { let x: u8 = "a"; }' err
	is 2 sabi
}

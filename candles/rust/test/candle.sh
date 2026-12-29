# rustc compiles programs, with processes, libraries & threads, & they run
source=
tools="$tools posix"
build() {
	set -x
	rustc --version | grep -q "^rustc $version "
	cat >a.rs <<'END'
use std::process::Command;
fn main() {
    let o = Command::new("sh").args(["-c", "echo from sh; exit 3"]).output().unwrap();
    println!("{:?} {}", String::from_utf8(o.stdout).unwrap(), o.status);
    println!("{}", std::panic::catch_unwind(|| panic!("caught")).is_err());
    std::process::exit(4);
}
END
	rustc --edition 2024 -O a.rs
	st=0
	./a.wasm >out || st=$?
	[ $st = 4 ]
	printf '"from sh\\n" exit status: 3\ntrue\n' | diff - out
	echo 'pub fn two() -> i32 { 2 }' >two.rs
	echo 'fn main() { println!("{}", two::two()) }' >use.rs
	rustc --edition 2024 --crate-type rlib two.rs
	rustc --edition 2024 --extern two=libtwo.rlib use.rs
	[ "$(./use.wasm)" = 2 ]
	cat >t.rs <<'END'
fn main() {
    let all: Vec<_> = (1..=8).map(|i| std::thread::spawn(move || i)).collect();
    println!("{}", all.into_iter().map(|t| t.join().unwrap()).sum::<i32>());
}
END
	rustc --edition 2024 --target wasm32-wasip1-threads t.rs
	wasi-threads t.wasm t
	chmod +x t
	[ "$(./t)" = 36 ]
	echo 'fn main() { let x: u8 = "a"; }' >bad.rs
	st=0
	rustc --edition 2024 bad.rs 2>err || st=$?
	[ $st = 1 ]
	grep -q '^error\[E0308\]: mismatched types' err
}

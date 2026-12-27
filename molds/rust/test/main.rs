use std::collections::HashMap;
use std::process::Command;

mod other;

fn main() {
    let mut m = HashMap::new();
    for w in "a b a c a".split(' ') {
        *m.entry(w).or_insert(0) += 1;
    }
    println!("{} {}", m["a"], other::area(2.0));
    let o = Command::new("sh").args(["-c", "echo from sh; exit 3"]).output().unwrap();
    println!("{:?} {}", String::from_utf8(o.stdout), o.status);
    println!("{}", std::panic::catch_unwind(|| if m.len() == 3 { panic!("caught") }).is_err());
    println!("{}", std::fs::read_to_string("/nope").unwrap_err());
    // paths are from where it was started, & then from where it went
    std::fs::create_dir_all("sub").unwrap();
    std::fs::write("sub/in", "in sub").unwrap();
    println!("{:?}", std::env::current_dir().unwrap());
    std::env::set_current_dir("sub").unwrap();
    println!("{:?} {}", std::env::current_dir().unwrap(), std::fs::read_to_string("in").unwrap());
    let o = Command::new("pwd").output().unwrap();
    print!("{}", String::from_utf8(o.stdout).unwrap());
    std::process::exit(4);
}

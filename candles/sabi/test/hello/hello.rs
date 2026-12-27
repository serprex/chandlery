//! Docs of the crate
#![allow(dead_code)]
mod shapes;

use shapes::{Shape, Square};
use std::collections::HashMap;
use std::io::{BufRead, Write};
use std::process::ExitCode;
use std::{env, fs, io};

fn main() -> io::Result<ExitCode> {
    let mut count = HashMap::new();
    for word in include_str!("words.txt").split_whitespace() {
        *count.entry(word).or_insert(0) += 1;
    }
    let mut count: Vec<_> = count.into_iter().collect();
    count.sort();
    println!("{count:?}");
    let shapes: Vec<Box<dyn Shape>> = vec![Box::new(Square(1.5))];
    println!("{}", shapes[0].area());

    let args: Vec<String> = env::args().skip(1).collect();
    println!("{args:?} {:?}", env::var("WHO"));
    let mut file = fs::File::create("made")?;
    for line in io::stdin().lock().lines() {
        writeln!(file, "{}", line?.to_uppercase())?;
    }
    drop(file);
    print!("{}", fs::read_to_string("made")?);
    eprintln!("{:?}", fs::read("nosuch").map_err(|e| e.kind()));
    Ok(ExitCode::from(3))
}

//! waxos-std LIB CWD DIR    puts the .rlib files in LIB, what's in its self-contained, & CWD, an object, in DIR/store, & what lists them in DIR/lib/sabi.
//! build.sh has it be one of sabi-sysroot's programs, as only from there can it use how that reads an .rlib
#![allow(clippy::print_stderr, dead_code)]

#[path = "../archive.rs"]
mod archive;
#[path = "../pack.rs"]
mod pack;

use sabi_contracts::{NativeLibrary, Object, to_plain};
use sabi_store::Store;
use std::path::Path;
use std::process::ExitCode;
use std::{env, fs};

fn put(lib: &Path, cwd: &Path, dir: &Path) -> Result<(), String> {
    let read = |path: &Path| fs::read(path).map_err(|e| format!("{}: {e}", path.display()));
    let store = Store::at(dir.join("store"));
    let object = |bytes| store.put_kind(&Object(bytes)).map_err(|e| e.to_string());

    let mut crates = Vec::new();
    for entry in fs::read_dir(lib).map_err(|e| format!("{}: {e}", lib.display()))? {
        let path = entry.map_err(|e| e.to_string())?.path();
        if path.extension().is_some_and(|x| x == "rlib") {
            crates.push(pack::library(&store, &path, None)?);
        }
    }
    let set = store.put_kind(&pack::library_set(crates)).map_err(|e| e.to_string())?;

    // rustc gives these to the linker itself, for each program
    let start = "crt1-command.o";
    let own = lib.join("self-contained");
    let mut libc = Vec::new();
    let archive = read(&own.join("libc.a"))?;
    for member in archive::members(&archive)? {
        libc.push(object(member.bytes.to_vec())?);
    }
    let native = vec![
        NativeLibrary { name: start.to_owned(), objects: vec![object(read(&own.join(start))?)?], always: true },
        NativeLibrary { name: "cwd.o".to_owned(), objects: vec![object(read(cwd)?)?], always: true },
        NativeLibrary { name: "c".to_owned(), objects: libc, always: false },
    ];

    let write = |name: &str, bytes: &[u8]| fs::write(dir.join("lib/sabi").join(name), bytes).map_err(|e| format!("{name}: {e}"));
    write("std", format!("{}\n", set.digest()).as_bytes())?;
    write("native", &to_plain(&native))
}

fn main() -> ExitCode {
    let args: Vec<String> = env::args().skip(1).collect();
    let [lib, cwd, dir] = &args[..] else {
        eprintln!("usage: waxos-std lib cwd dir");
        return ExitCode::from(2);
    };
    match put(Path::new(lib), Path::new(cwd), Path::new(dir)) {
        Ok(()) => ExitCode::SUCCESS,
        Err(why) => {
            eprintln!("waxos-std: {why}");
            ExitCode::FAILURE
        }
    }
}

PATH=/rust/bin:/llvm/bin:$PATH
cd /test
rustc --version
rustc --edition 2024 -O main.rs && ./main.wasm
echo "main gave $?"
rustc --edition 2024 --target wasm32-wasip1-threads threads.rs && wasi-threads threads.wasm threads && chmod +x threads && ./threads
echo "threads gave $?"
echo 'fn main() { let x: u8 = "a"; }' >bad.rs
rustc bad.rs
echo "rustc gave $?"
# a library, & what uses it
echo 'pub fn two() -> i32 { 2 }' >lib.rs
echo 'fn main() { println!("{}", two::two()); }' >use.rs
rustc --crate-type rlib --crate-name two lib.rs && rustc --extern two=libtwo.rlib use.rs && ./use.wasm

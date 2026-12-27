use std::sync::{Arc, Mutex, mpsc};
use std::thread;

fn main() {
    let sum = Arc::new(Mutex::new(0));
    let (tx, rx) = mpsc::channel();
    let all: Vec<_> = (1..=8)
        .map(|i| {
            let (sum, tx) = (sum.clone(), tx.clone());
            thread::spawn(move || {
                *sum.lock().unwrap() += i;
                tx.send(i).unwrap();
            })
        })
        .collect();
    drop(tx);
    println!("{}", rx.iter().sum::<i32>());
    all.into_iter().for_each(|t| t.join().unwrap());
    println!("{}", sum.lock().unwrap());
}

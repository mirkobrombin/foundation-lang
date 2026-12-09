use std::env;
use std::fs;
use std::hint::black_box;
use std::mem;
use std::time::Instant;

fn main() {
    let args: Vec<_> = env::args().collect();
    let input = fs::read(format!("fixtures/{}.bin", args[1])).unwrap();
    let rounds: usize = args[2].parse().unwrap();
    let mut result = input.clone();
    assert_eq!(result, input);
    let start = Instant::now();
    for _ in 0..rounds {
        let copy = black_box(&input).clone();
        let mut previous = mem::replace(&mut result, copy);
        previous.fill(0);
        black_box(&mut previous);
    }
    let elapsed = start.elapsed();
    assert_eq!(result, input);
    println!("{}", elapsed.as_nanos());
}

use std::time::Instant;

fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let rounds: u64 = args[0].parse().unwrap();
    let expected: u64 = args[1].parse().unwrap();
    let mut checksum = 0u64;
    let start = Instant::now();
    for _ in 0..rounds {
        for value in &args[2..] {
            checksum ^= value.parse::<u64>().unwrap();
        }
    }
    let elapsed = start.elapsed();
    assert_eq!(checksum, expected);
    println!("{}", elapsed.as_nanos());
}

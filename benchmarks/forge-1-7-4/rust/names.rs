fn run(rounds: u64) -> u64 {
    let mut seen = std::collections::HashMap::<String, u64>::new();
    let mut seed = 42u64;
    for _ in 0..rounds {
        seed = (seed * 1103515245 + 12345) % 2147483648;
        let key = (seed / 8 % 50000).to_string();
        if let Some(times) = seen.get_mut(&key) { *times += 1; } else { seen.insert(key, 1); }
    }
    seen.len() as u64 * 1000 + seen["77"]
}

fn main() {
    let size: u64 = std::env::args().nth(1).unwrap().parse().unwrap();
    println!("{}", run(size));
}

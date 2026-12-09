use std::time::Instant;

fn read(path: &str) -> Vec<u64> {
    let raw = std::fs::read(path).expect("read fixture");
    assert_eq!(raw.len(), 800_000);
    raw.chunks_exact(8)
        .map(|bytes| u64::from_le_bytes(bytes.try_into().unwrap()))
        .collect()
}

fn main() {
    let name = std::env::args().nth(1).expect("profile");
    let input = read(&format!("fixtures/{name}.in"));
    let expected = read(&format!("fixtures/{name}.out"));
    let mut values = vec![0; input.len()];
    for _ in 0..13 {
        values.copy_from_slice(&input);
        let start = Instant::now();
        values.sort_unstable();
        let elapsed = start.elapsed();
        assert_eq!(values, expected);
        println!("{name} {}", elapsed.as_nanos());
    }
}

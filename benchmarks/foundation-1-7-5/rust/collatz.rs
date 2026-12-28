fn collatz_steps(start: i64) -> i64 {
    let mut n = start;
    let mut steps = 0;
    while n != 1 {
        n = if n % 2 == 0 { n / 2 } else { n * 3 + 1 };
        steps += 1;
    }
    steps
}

fn main() {
    let total: i64 = (1..=1_000_000).map(collatz_steps).sum();
    println!("{total}");
}

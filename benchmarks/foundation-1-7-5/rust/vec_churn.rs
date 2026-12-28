fn main() {
    let n = 1_000_000i64;
    let mut total = 0i64;
    for round in 0..500i64 {
        let mut values: Vec<i64> = Vec::with_capacity(1_000_000);
        for i in 0..n {
            values.push((i * 17 + round) % 997);
        }
        let mut sum = 0i64;
        for k in 0..values.len() {
            sum += values[k];
        }
        total += sum;
    }
    println!("{total}");
}

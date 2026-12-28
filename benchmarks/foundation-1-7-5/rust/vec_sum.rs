fn sum_passes(values: &[i64], passes: i64) -> i64 {
    let mut sum = 0i64;
    for _ in 0..passes {
        for i in 0..values.len() {
            sum += values[i];
        }
    }
    sum
}

fn main() {
    let mut values: Vec<i64> = Vec::new();
    for i in 0..1_000_000i64 {
        values.push((i * 17 + 3) % 997);
    }
    println!("{}", sum_passes(&values, 500));
}

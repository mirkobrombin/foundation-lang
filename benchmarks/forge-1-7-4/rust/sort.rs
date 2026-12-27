fn quick(items: &mut [u64], low: usize, high: usize) {
    let pivot = items[(low + high) / 2];
    let mut i = low;
    let mut j = high;
    loop {
        while items[i] < pivot { i += 1; }
        while items[j] > pivot { j -= 1; }
        if i >= j { break; }
        let value = items[i];
        items[i] = items[j];
        items[j] = value;
        i += 1;
        j -= 1;
    }
    if i > low + 1 { quick(items, low, i - 1); }
    if j + 1 < high { quick(items, j + 1, high); }
}

fn run(rounds: u64) -> u64 {
    let mut items = vec![0u64; 300000];
    let mut seed = 42u64;
    let mut sum = 0;
    for _ in 0..rounds {
        for index in 0..300000 {
            seed = (seed * 1103515245 + 12345) % 2147483648;
            items[index] = seed;
        }
        quick(&mut items, 0, 299999);
        sum += items[150000];
    }
    sum
}

fn main() {
    let size: u64 = std::env::args().nth(1).unwrap().parse().unwrap();
    println!("{}", run(size));
}

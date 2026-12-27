fn multiply(c: &mut [f64], a: &[f64], b: &[f64], n: usize) {
    for i in 0..n {
        for k in 0..n {
            let x = a[i * n + k];
            for j in 0..n {
                c[i * n + j] += x * b[k * n + j];
            }
        }
    }
}

fn run(rounds: u64) -> f64 {
    let mut a = vec![0.0f64; 90000];
    let mut b = vec![0.0f64; 90000];
    let mut c = vec![0.0f64; 90000];
    let mut value = 0.0;
    for index in 0..90000 {
        a[index] = value;
        b[index] = 1.0 - value;
        value += 0.00001;
    }
    for _ in 0..rounds { multiply(&mut c, &a, &b, 300); }
    c[45150]
}

fn main() {
    let size: u64 = std::env::args().nth(1).unwrap().parse().unwrap();
    println!("{}", run(size));
}

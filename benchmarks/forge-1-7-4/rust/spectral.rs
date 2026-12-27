fn product(into: &mut [f64], from: &[f64], flip: f64) {
    let mut r = 0.0;
    for row in 0..into.len() {
        let mut under = r * (r + 1.0) * 0.5 + r * flip + 1.0;
        let mut step = r + 2.0 - flip;
        let mut sum = 0.0;
        for column in 0..from.len() {
            sum += from[column] / under;
            under += step;
            step += 1.0;
        }
        into[row] = sum;
        r += 1.0;
    }
}

fn spectral(rounds: u64) -> f64 {
    let mut u = vec![1.0f64; 2000];
    let mut v = vec![0.0f64; 2000];
    let mut t = vec![0.0f64; 2000];
    for _ in 0..rounds {
        product(&mut t, &u, 1.0);
        product(&mut v, &t, 0.0);
        product(&mut t, &v, 1.0);
        product(&mut u, &t, 0.0);
    }
    let (mut uv, mut vv) = (0.0, 0.0);
    for index in 0..2000 {
        uv += u[index] * v[index];
        vv += v[index] * v[index];
    }
    uv / vv
}

fn main() {
    let size: u64 = std::env::args().nth(1).unwrap().parse().unwrap();
    println!("{}", spectral(size));
}

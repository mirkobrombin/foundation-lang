fn product(dst: &mut [f64], src: &[f64], transpose: bool) {
    for (row, result) in dst.iter_mut().enumerate() {
        let r = row as f64;
        let mut denominator = r * (r + 1.0) * 0.5 + if transpose { 0.0 } else { r } + 1.0;
        let mut delta = r + if transpose { 2.0 } else { 1.0 };
        let mut sum = 0.0;
        for &value in src {
            sum += value / denominator;
            denominator += delta;
            delta += 1.0;
        }
        *result = sum;
    }
}

fn gram(dst: &mut [f64], src: &[f64], scratch: &mut [f64]) {
    product(scratch, src, false);
    product(dst, scratch, true);
}

fn spectral_norm(size: usize) -> f64 {
    let mut u = vec![1.0; size];
    let mut v = vec![0.0; size];
    let mut scratch = vec![0.0; size];
    for _ in 0..10 {
        gram(&mut v, &u, &mut scratch);
        gram(&mut u, &v, &mut scratch);
    }
    let mut uv = 0.0;
    let mut vv = 0.0;
    for (&a, &b) in u.iter().zip(&v) {
        uv += a * b;
        vv += b * b;
    }
    (uv / vv).sqrt()
}

fn main() {
    let size: usize = std::env::args().nth(1).unwrap().parse().unwrap();
    assert!((1..=8192).contains(&size));
    println!("{:.16}", spectral_norm(size));
}

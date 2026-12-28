fn shorten(d: &mut [i64], n: usize) {
    for k in 0..n {
        for i in 0..n {
            let first = d[i * n + k];
            for j in 0..n {
                let through = first + d[k * n + j];
                if through < d[i * n + j] {
                    d[i * n + j] = through;
                }
            }
        }
    }
}

fn main() {
    let n = 700;
    let mut d: Vec<i64> = Vec::with_capacity(n * n);
    let mut state = 42i64;
    while d.len() < n * n {
        state = (state * 1103515245 + 12345) & 2147483647;
        d.push(state % 10000 + 1);
    }
    for i in 0..n {
        d[i * n + i] = 0;
    }
    shorten(&mut d, n);
    let total: i64 = d.iter().sum();
    println!("{total}");
}

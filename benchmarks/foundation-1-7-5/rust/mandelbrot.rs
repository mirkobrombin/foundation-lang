fn steps(cx: f64, cy: f64, limit: i64) -> i64 {
    let (mut x, mut y) = (0.0f64, 0.0f64);
    let mut n = 0;
    while n < limit {
        let xx = x * x;
        let yy = y * y;
        if xx + yy > 4.0 {
            return n;
        }
        y = 2.0 * x * y + cy;
        x = xx - yy + cx;
        n += 1;
    }
    n
}

fn main() {
    let size = 1200;
    let mut total = 0i64;
    let mut cy = -1.5f64;
    for _ in 0..size {
        let mut cx = -2.0f64;
        for _ in 0..size {
            total += steps(cx, cy, 400);
            cx += 0.0025;
        }
        cy += 0.0025;
    }
    println!("{total}");
}

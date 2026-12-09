fn finish(mut zr: f64, mut zi: f64, cr: f64, ci: f64, mut count: u64) -> u64 {
    while count < 60 && zr * zr + zi * zi <= 4.0 {
        let next = zr * zr - zi * zi + cr;
        zi = 2.0 * zr * zi + ci;
        zr = next;
        count += 1;
    }
    count
}

fn orbit(cr: f64, ci: f64) -> u64 {
    finish(cr * cr - ci * ci + cr, 2.0 * cr * ci + ci, cr, ci, 2)
}

fn pair(a: f64, b: f64, ci: f64) -> (u64, u64) {
    let (mut ar, mut ai) = (a * a - ci * ci + a, 2.0 * a * ci + ci);
    let (mut br, mut bi) = (b * b - ci * ci + b, 2.0 * b * ci + ci);
    let mut count = 2;
    while count < 60 && ar * ar + ai * ai <= 4.0 && br * br + bi * bi <= 4.0 {
        let next_a = ar * ar - ai * ai + a;
        let next_b = br * br - bi * bi + b;
        ai = 2.0 * ar * ai + ci;
        bi = 2.0 * br * bi + ci;
        ar = next_a;
        br = next_b;
        count += 1;
    }
    (finish(ar, ai, a, ci, count), finish(br, bi, b, ci, count))
}

fn interior(cr: f64, ci: f64) -> bool {
    let x = cr - 0.25;
    let yy = ci * ci;
    let q = x * x + yy;
    let bulb = cr + 1.0;
    q * (q + x) < yy * 0.25 - 1e-12 || bulb * bulb + yy < 0.0625 - 1e-12
}

fn main() {
    let mut total = 0;
    if std::env::args().nth(1).as_deref() == Some("verify") {
        for y in 0..900 {
            let ci = f64::from(y - 450) / 512.0;
            for x in (0..1200).step_by(2) {
                let a = f64::from(x - 770) / 512.0;
                let b = f64::from(x - 769) / 512.0;
                let (left, right) = pair(a, b, ci);
                assert_eq!(left, finish(0.0, 0.0, a, ci, 0));
                assert_eq!(right, finish(0.0, 0.0, b, ci, 0));
                assert!(!interior(a, ci) || left == 60);
                assert!(!interior(b, ci) || right == 60);
                total += left + right;
            }
        }
    } else {
        for y in 0..=450 {
            let ci = f64::from(y - 450) / 512.0;
            let mut row = 0;
            for x in (0..1200).step_by(2) {
                let a = f64::from(x - 770) / 512.0;
                let b = f64::from(x - 769) / 512.0;
                let (la, lb) = (interior(a, ci), interior(b, ci));
                row += if la || lb {
                    (if la { 60 } else { orbit(a, ci) }) + (if lb { 60 } else { orbit(b, ci) })
                } else {
                    let (left, right) = pair(a, b, ci);
                    left + right
                };
            }
            total += if y == 0 || y == 450 { row } else { 2 * row };
        }
    }
    println!("mandelbrot {total}");
}

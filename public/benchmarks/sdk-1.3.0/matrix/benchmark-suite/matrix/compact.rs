fn sieve() -> u64 {
    let limit = 8_000_000;
    let mut composite = vec![0u8; limit];
    let mut prime = 2;
    while prime * prime < limit {
        if composite[prime] == 0 {
            let mut multiple = prime * prime;
            while multiple < limit {
                composite[multiple] = 1;
                multiple += prime;
            }
        }
        prime += 1;
    }
    let mut count = 0;
    for &value in &composite[2..] {
        if value == 0 {
            count += 1;
        }
    }
    count
}

fn matrix() -> u64 {
    let size = 448;
    let mut left = vec![0u8; size * size];
    let mut right = vec![0u8; size * size];
    for index in 0..size * size {
        left[index] = (index % 29) as u8;
        right[index] = ((index * 3 + 7) % 31) as u8;
    }
    let mut total = 0;
    for row in 0..size {
        for column in 0..size {
            let mut dot = 0;
            for k in 0..size {
                dot += u64::from(left[row * size + k]) * u64::from(right[column * size + k]);
            }
            total += dot;
        }
    }
    total
}

fn mandelbrot() -> u64 {
    let mut total = 0;
    for y in 0..900 {
        let ci = f64::from(y - 450) / 512.0;
        for x in 0..1200 {
            let cr = f64::from(x - 770) / 512.0;
            let (mut zr, mut zi) = (0.0, 0.0);
            let mut count = 0;
            while count < 60 && zr * zr + zi * zi <= 4.0 {
                let next = zr * zr - zi * zi + cr;
                zi = 2.0 * zr * zi + ci;
                zr = next;
                count += 1;
            }
            total += count;
        }
    }
    total
}

fn decimal(path: &str) -> u64 {
    let input = std::fs::read(path).expect("cannot read decimal input");
    let (mut total, mut value) = (0, 0);
    for byte_value in input {
        if byte_value == 10 {
            total += value;
            value = 0;
        } else {
            value = value * 10 + u64::from(byte_value - 48);
        }
    }
    total
}

fn main() {
    let args: Vec<_> = std::env::args().skip(1).collect();
    let name = &args[0];
    let result = match name.as_str() {
        "sieve" => sieve(),
        "matrix" => matrix(),
        "mandelbrot" => mandelbrot(),
        "decimal" => decimal(&args[1]),
        _ => std::process::exit(2),
    };
    println!("{name} {result}");
}

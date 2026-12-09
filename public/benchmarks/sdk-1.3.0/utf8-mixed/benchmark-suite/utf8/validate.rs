fn main() {
    let args: Vec<_> = std::env::args().collect();
    let data = std::fs::read(&args[1]).expect("read input");
    let repeats: usize = args[2].parse().expect("parse iterations");
    let mut valid = 0;
    for _ in 0..repeats {
        if std::str::from_utf8(std::hint::black_box(&data)).is_ok() {
            valid += 1;
        }
    }
    println!("{valid}");
}

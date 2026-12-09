use sha2::{Digest, Sha256};
use std::{env, fs, hint::black_box, time::Instant};

fn main() {
    let mut args = env::args().skip(1);
    let size = args.next().expect("fixture size");
    let rounds: usize = args.next().expect("round count").parse().unwrap();
    assert!(args.next().is_none() && rounds > 0);
    let input = fs::read(format!("fixtures/{size}.bin")).unwrap();
    let expected = fs::read(format!("fixtures/{size}.sha")).unwrap();
    let mut digest = Sha256::digest(&input);
    assert_eq!(&digest[..], expected);

    let start = Instant::now();
    for _ in 0..rounds {
        digest = black_box(Sha256::digest(black_box(&input)));
    }
    let elapsed = start.elapsed();
    assert_eq!(&digest[..], expected);
    println!("{}", elapsed.as_nanos());
}

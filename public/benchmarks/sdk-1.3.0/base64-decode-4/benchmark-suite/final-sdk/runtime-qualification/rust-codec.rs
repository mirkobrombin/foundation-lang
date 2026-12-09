use base64::{Engine as _, engine::general_purpose::STANDARD};
use std::env;
use std::fs;
use std::hint::black_box;
use std::time::Instant;

fn main() {
    let args: Vec<_> = env::args().collect();
    let fixture = format!("fixtures/{}", args[2]);
    let raw = fs::read(format!("{fixture}.bin")).unwrap();
    let encoded = fs::read(format!("{fixture}.b64")).unwrap();
    let rounds: usize = args[3].parse().unwrap();
    if args[1] == "encode" {
        let mut result = STANDARD.encode(&raw);
        assert_eq!(result.as_bytes(), encoded);
        let start = Instant::now();
        for _ in 0..rounds {
            result = STANDARD.encode(black_box(&raw));
        }
        let elapsed = start.elapsed();
        assert_eq!(result.as_bytes(), encoded);
        println!("{}", elapsed.as_nanos());
        return;
    }
    assert_eq!(args[1], "decode");
    let mut result = STANDARD.decode(&encoded).unwrap();
    assert_eq!(result, raw);
    let start = Instant::now();
    for _ in 0..rounds {
        result = STANDARD.decode(black_box(&encoded)).unwrap();
    }
    let elapsed = start.elapsed();
    assert_eq!(result, raw);
    println!("{}", elapsed.as_nanos());
}

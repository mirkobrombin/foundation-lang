use serde_json::Value;
use std::{env, fs, hint::black_box, time::Instant};

fn score(value: Value) -> u64 {
    match value {
        Value::Null => 1,
        Value::Bool(flag) => if flag { 13 } else { 7 },
        Value::Number(raw) => raw.as_str().len() as u64,
        Value::String(text) => text.len() as u64,
        Value::Array(values) => values.into_iter().map(score).sum(),
        Value::Object(values) => values.into_iter().map(|(key, value)| key.len() as u64 + score(value)).sum(),
    }
}

fn collect(input: &[u8]) -> u64 {
    score(serde_json::from_slice(input).expect("invalid JSON fixture"))
}

fn main() {
    let args: Vec<_> = env::args().collect();
    assert_eq!(args.len(), 3);
    let base = format!("fixtures/{}", args[1]);
    let input = fs::read(format!("{base}.json")).unwrap();
    let expected: u64 = fs::read_to_string(format!("{base}.sum")).unwrap().trim().parse().unwrap();
    let rounds: u64 = args[2].parse().unwrap();
    assert_eq!(collect(&input), expected);
    let start = Instant::now();
    for _ in 0..rounds {
        assert_eq!(collect(black_box(&input)), expected);
    }
    println!("{}", start.elapsed().as_nanos());
}

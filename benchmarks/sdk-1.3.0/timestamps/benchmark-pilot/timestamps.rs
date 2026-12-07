fn convert(timestamp: u64, origin: u64, basis: u64) -> u64 {
    basis + ((timestamp - origin) * 48000) / 1000000000
}

fn main() {
    let mut checksum = 0u64;
    let mut timestamp = 1000000000000u64;
    for index in 0u64..120000000 {
        checksum ^= convert(timestamp, 999999000000, 7);
        timestamp += 20833 + (index & 7);
    }
    println!("timestamps {checksum}");
}

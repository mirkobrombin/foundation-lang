fn reverse_digits(digits: u64) -> u64 {
    let nibbles = ((digits & 0x0F0F0F0F0F0F0F0F) << 4) | ((digits >> 4) & 0x0F0F0F0F0F0F0F0F);
    nibbles.swap_bytes()
}

fn main() {
    let args: Vec<_> = std::env::args().collect();
    if args.len() != 2 {
        std::process::exit(2);
    }
    let Ok(size @ 2..=12) = args[1].parse::<usize>() else {
        std::process::exit(2);
    };
    let mut order: u64 = 0xBA9876543210;
    let mut rotations = [0u8; 12];
    let mut rank = size;
    let (mut maximum, mut checksum, mut sign) = (0i64, 0i64, 1i64);
    loop {
        while rank > 1 {
            rotations[rank - 1] = rank as u8;
            rank -= 1;
        }
        let mut flips = 0;
        let first = order & 15;
        if first != 0 {
            if ((order >> (first << 2)) & 15) == 0 {
                flips = 1;
            } else {
                let (mut work, mut head) = (order, first);
                while head != 0 {
                    let bits = (head + 1) << 2;
                    let mask = (1u64 << (bits & 63)) - 1;
                    let next = (work >> (head << 2)) & 15;
                    let reversed = reverse_digits(work) >> ((64 - bits) & 63);
                    work = (work & !mask) | reversed;
                    head = next;
                    flips += 1;
                }
            }
        }
        maximum = maximum.max(flips);
        checksum += sign * flips;
        sign = -sign;
        while rank < size {
            let shift = (rank << 2) & 63;
            let bits = (shift + 4) & 63;
            let mask = (1u64 << bits) - 1;
            let rotated = ((order & mask) >> 4) | ((order & 15) << shift);
            order = (order & !mask) | rotated;
            rotations[rank] -= 1;
            if rotations[rank] != 0 {
                break;
            }
            rank += 1;
        }
        if rank == size {
            break;
        }
    }
    println!("{checksum}\nPfannkuchen({size}) = {maximum}");
}

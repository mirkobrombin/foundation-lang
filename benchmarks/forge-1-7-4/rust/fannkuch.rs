fn fannkuch(n: usize) -> u64 {
    let mut order: [usize; 12] = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11];
    let mut turns = [0usize; 12];
    let mut rank = n;
    let mut best = 0u64;
    loop {
        while rank > 1 {
            turns[rank - 1] = rank;
            rank -= 1;
        }
        let mut work = order;
        let mut flips = 0u64;
        while work[0] != 0 {
            let mut left = 0;
            let mut right = work[0];
            while left < right {
                let value = work[left];
                work[left] = work[right];
                work[right] = value;
                left += 1;
                right -= 1;
            }
            flips += 1;
        }
        if flips > best { best = flips; }
        while rank < n {
            let first = order[0];
            let mut index = 0;
            while index < rank {
                order[index] = order[index + 1];
                index += 1;
            }
            order[rank] = first;
            turns[rank] -= 1;
            if turns[rank] != 0 { break; }
            rank += 1;
        }
        if rank == n { break; }
    }
    best
}

fn main() {
    let size: u64 = std::env::args().nth(1).unwrap().parse().unwrap();
    println!("{}", fannkuch(size as usize));
}

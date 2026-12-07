fn main() {
    let args: Vec<_> = std::env::args().collect();
    if args.len() != 2 {
        std::process::exit(2);
    }
    let n: usize = args[1].parse().unwrap();
    if !(2..=12).contains(&n) {
        std::process::exit(2);
    }
    let mut order: [usize; 12] = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11];
    let mut rotations = [0usize; 12];
    let mut rank = n;
    let mut maximum = 0i64;
    let mut checksum = 0i64;
    let mut sign = 1i64;
    loop {
        while rank > 1 {
            rotations[rank - 1] = rank;
            rank -= 1;
        }
        let mut work = order;
        let mut flips = 0i64;
        while work[0] != 0 {
            let mut left = 0;
            let mut right = work[0];
            while left < right {
                work.swap(left, right);
                left += 1;
                right -= 1;
            }
            flips += 1;
        }
        maximum = maximum.max(flips);
        checksum += sign * flips;
        sign = -sign;

        while rank < n {
            let first = order[0];
            for index in 0..rank {
                order[index] = order[index + 1];
            }
            order[rank] = first;
            rotations[rank] -= 1;
            if rotations[rank] != 0 {
                break;
            }
            rank += 1;
        }
        if rank == n {
            break;
        }
    }
    println!("{checksum}\nPfannkuchen({n}) = {maximum}");
}

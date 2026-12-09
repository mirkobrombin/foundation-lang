fn main() {
    let args: Vec<_> = std::env::args().collect();
    if args.len() != 2 {
        std::process::exit(2);
    }
    let n: usize = args[1].parse().unwrap();
    if !(2..=12).contains(&n) {
        std::process::exit(2);
    }
    let mut order: [u8; 12] = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11];
    let mut rotations = [0u8; 12];
    let mut rank = n;
    let mut maximum = 0i64;
    let mut checksum = 0i64;
    let mut sign = 1i64;
    loop {
        while rank > 1 {
            rotations[rank - 1] = rank as u8;
            rank -= 1;
        }
        let mut flips = 0i64;
        let first = usize::from(order[0]);
        if first != 0 {
            if order[first] == 0 {
                flips = 1;
            } else {
                let mut work = order;
                let mut head = order[0];
                while head != 0 {
                    let end = usize::from(head);
                    let next = work[end];
                    work[end] = head;
                    head = next;
                    let mut right = end - 1;
                    let mut left = 1;
                    while left < right {
                        work.swap(left, right);
                        left += 1;
                        right -= 1;
                    }
                    flips += 1;
                }
            }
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

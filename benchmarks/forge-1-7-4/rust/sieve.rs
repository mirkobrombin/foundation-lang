fn count(marks: &mut [u64]) -> u64 {
    let n = marks.len();
    for index in 0..n { marks[index] = 1; }
    let mut total = 0;
    let mut number = 2;
    while number < n {
        if marks[number] == 1 {
            total += 1;
            let mut multiple = number * number;
            while multiple < n {
                marks[multiple] = 0;
                multiple += number;
            }
        }
        number += 1;
    }
    total
}

fn run(rounds: u64) -> u64 {
    let mut marks = vec![1u64; 100000];
    let mut sum = 0;
    for _ in 0..rounds { sum += count(&mut marks); }
    sum
}

fn main() {
    let size: u64 = std::env::args().nth(1).unwrap().parse().unwrap();
    println!("{}", run(size));
}

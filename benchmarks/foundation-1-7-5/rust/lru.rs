use std::collections::HashMap;

fn unlink(next: &mut [usize], before: &mut [usize], at: usize) {
    let a = before[at];
    let b = next[at];
    next[a] = b;
    before[b] = a;
}

fn first(next: &mut [usize], before: &mut [usize], at: usize) {
    let b = next[0];
    next[0] = at;
    before[at] = 0;
    next[at] = b;
    before[b] = at;
}

fn main() {
    let room = 10_000;
    let mut next = vec![0usize; room + 1];
    let mut before = vec![0usize; room + 1];
    let mut keys = vec![0i64; room + 1];
    let mut values = vec![0i64; room + 1];
    let mut places: HashMap<i64, usize> = HashMap::with_capacity(room);
    let mut used = 0;
    let (mut hits, mut sum, mut state) = (0i64, 0i64, 42i64);
    for i in 0..5_000_000i64 {
        state = (state * 1103515245 + 12345) & 2147483647;
        let key = (state >> 8) % 15000;
        if let Some(&found) = places.get(&key) {
            hits += 1;
            sum += values[found];
            unlink(&mut next, &mut before, found);
            first(&mut next, &mut before, found);
        } else {
            let mut at = used + 1;
            if used < room {
                used += 1;
            } else {
                at = before[0];
                unlink(&mut next, &mut before, at);
                places.remove(&keys[at]);
            }
            keys[at] = key;
            values[at] = i & 1023;
            places.insert(key, at);
            first(&mut next, &mut before, at);
        }
    }
    println!("{}", hits * 1000003 + sum);
}

fn quick(a: &mut [i64], mut low: usize, mut high: usize) {
    while low < high {
        let pivot = a[low + ((high - low) >> 1)];
        let mut i = low;
        let mut j = high;
        while i <= j {
            while a[i] < pivot {
                i += 1;
            }
            while a[j] > pivot {
                j -= 1;
            }
            if i <= j {
                a.swap(i, j);
                i += 1;
                if j == 0 {
                    break;
                }
                j -= 1;
            }
        }
        if j < low + (high - i) {
            if low < j {
                quick(a, low, j);
            }
            low = i;
        } else {
            if i < high {
                quick(a, i, high);
            }
            high = j;
        }
    }
}

fn main() {
    let n = 2_000_000;
    let mut a: Vec<i64> = Vec::with_capacity(n);
    let mut state = 42i64;
    while a.len() < n {
        state = (state * 1103515245 + 12345) & 2147483647;
        a.push(state);
    }
    quick(&mut a, 0, n - 1);
    let mut checksum = 0i64;
    for i in 0..a.len() {
        if i > 0 && a[i - 1] > a[i] {
            std::process::exit(2);
        }
        checksum = (checksum * 31 + a[i]) & 2147483647;
    }
    println!("{checksum}");
}

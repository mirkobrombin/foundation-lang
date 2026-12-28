fn place(full: i64, columns: i64, left: i64, right: i64) -> i64 {
    if columns == full {
        return 1;
    }
    let mut free = full & !(columns | left | right);
    let mut found = 0;
    while free != 0 {
        let bit = free & (0 - free);
        free ^= bit;
        found += place(full, columns | bit, ((left | bit) << 1) & full, (right | bit) >> 1);
    }
    found
}

fn main() {
    println!("{}", place(8191, 0, 0, 0));
}

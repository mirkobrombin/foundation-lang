struct Node {
    left: Option<Box<Node>>,
    right: Option<Box<Node>>,
}

fn make_tree(depth: i64) -> Option<Box<Node>> {
    if depth <= 0 {
        return None;
    }
    let left = make_tree(depth - 1);
    let right = make_tree(depth - 1);
    Some(Box::new(Node { left, right }))
}

fn check_tree(tree: Option<Box<Node>>) -> i64 {
    let Some(node) = tree else { return 1 };
    let Node { left, right } = *node;
    1 + check_tree(left) + check_tree(right)
}

fn main() {
    let (least, most) = (4i64, 18i64);
    let mut total = check_tree(make_tree(most + 1));
    let kept = make_tree(most);
    let mut depth = least;
    while depth <= most {
        let rounds = 1i64 << (most - depth + least);
        for _ in 0..rounds {
            total += check_tree(make_tree(depth));
        }
        depth += 2;
    }
    total += check_tree(kept);
    println!("{total}");
}

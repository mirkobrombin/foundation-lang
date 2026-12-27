struct Node { left: Option<Box<Node>>, right: Option<Box<Node>> }

fn tree(depth: u64) -> Box<Node> {
    if depth == 0 { return Box::new(Node { left: None, right: None }); }
    Box::new(Node { left: Some(tree(depth - 1)), right: Some(tree(depth - 1)) })
}

fn count_tree(node: Box<Node>) -> u64 {
    let Node { left, right } = *node;
    1 + left.map_or(0, count_tree) + right.map_or(0, count_tree)
}

fn run(rounds: u64) -> u64 {
    let mut sum = 0;
    for _ in 0..rounds { sum += count_tree(tree(16)); }
    sum
}

fn main() {
    let size: u64 = std::env::args().nth(1).unwrap().parse().unwrap();
    println!("{}", run(size));
}

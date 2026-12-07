#[derive(Clone, Copy)]
struct Body { x: f64, y: f64, z: f64, vx: f64, vy: f64, vz: f64, mass: f64 }

include!("initial.rs");

fn offset(bodies: &mut [Body; 5]) {
    let (mut x, mut y, mut z) = (0.0, 0.0, 0.0);
    for item in bodies.iter() {
        x += item.vx * item.mass;
        y += item.vy * item.mass;
        z += item.vz * item.mass;
    }
    let sun = &mut bodies[0];
    sun.vx = -x / sun.mass;
    sun.vy = -y / sun.mass;
    sun.vz = -z / sun.mass;
}

fn advance(bodies: &mut [Body; 5]) {
    for i in 0..bodies.len() {
        let (first, rest) = bodies.split_at_mut(i + 1);
        let item = &mut first[i];
        for other in rest {
            let x = item.x - other.x;
            let y = item.y - other.y;
            let z = item.z - other.z;
            let squared = x * x + y * y + z * z;
            let factor = 0.01 / (squared * squared.sqrt());
            let left = other.mass * factor;
            let right = item.mass * factor;
            item.vx -= x * left;
            item.vy -= y * left;
            item.vz -= z * left;
            other.vx += x * right;
            other.vy += y * right;
            other.vz += z * right;
        }
        item.x += 0.01 * item.vx;
        item.y += 0.01 * item.vy;
        item.z += 0.01 * item.vz;
    }
}

fn energy(bodies: &[Body; 5]) -> f64 {
    let mut total = 0.0;
    for (i, item) in bodies.iter().enumerate() {
        total += 0.5 * item.mass * (item.vx * item.vx + item.vy * item.vy + item.vz * item.vz);
        for other in &bodies[i+1..] {
            let x = item.x - other.x;
            let y = item.y - other.y;
            let z = item.z - other.z;
            total -= item.mass * other.mass / (x * x + y * y + z * z).sqrt();
        }
    }
    total
}

fn main() {
    let args: Vec<_> = std::env::args().collect();
    if args.len() != 2 { std::process::exit(2); }
    let count: u64 = args[1].parse().unwrap();
    if !(1..=50000000).contains(&count) { std::process::exit(2); }
    let mut bodies = INITIAL;
    offset(&mut bodies);
    println!("{:.9}", energy(&bodies));
    for _ in 0..count { advance(&mut bodies); }
    println!("{:.9}", energy(&bodies));
}

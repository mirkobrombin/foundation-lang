#[derive(Clone, Copy)]
struct Body { x: f64, y: f64, z: f64, vx: f64, vy: f64, vz: f64, mass: f64 }

fn advance(bodies: &mut [Body; 5]) {
    for i in 0..5 {
        for j in i + 1..5 {
            let x = bodies[i].x - bodies[j].x;
            let y = bodies[i].y - bodies[j].y;
            let z = bodies[i].z - bodies[j].z;
            let squared = x * x + y * y + z * z;
            let factor = 0.01 / (squared * squared.sqrt());
            let left = bodies[j].mass * factor;
            let right = bodies[i].mass * factor;
            bodies[i].vx -= x * left;
            bodies[i].vy -= y * left;
            bodies[i].vz -= z * left;
            bodies[j].vx += x * right;
            bodies[j].vy += y * right;
            bodies[j].vz += z * right;
        }
        bodies[i].x += 0.01 * bodies[i].vx;
        bodies[i].y += 0.01 * bodies[i].vy;
        bodies[i].z += 0.01 * bodies[i].vz;
    }
}

fn run(steps: u64) -> f64 {
    let mut bodies = [
        Body { x: 0.0, y: 0.0, z: 0.0, vx: 0.0, vy: 0.0, vz: 0.0, mass: 39.47841760435743 },
        Body { x: 4.841431442464721, y: -1.1603200440274284, z: -0.10362204447112311, vx: 0.606326392995832, vy: 2.81198684491626, vz: -0.02521836165988763, mass: 0.03769367487038949 },
        Body { x: 8.34336671824458, y: 4.124798564124305, z: -0.4035234171143214, vx: -1.0107743461787924, vy: 1.8256623712304119, vz: 0.008415761376584154, mass: 0.011286326131968767 },
        Body { x: 12.894369562139131, y: -15.111151401698631, z: -0.22330757889265573, vx: 1.0827910064415354, vy: 0.8687130181696082, vz: -0.010832637401363636, mass: 0.0017237240570597112 },
        Body { x: 15.379697114850917, y: -25.919314609987964, z: 0.17925877295037118, vx: 0.979090732243898, vy: 0.5946989986476762, vz: -0.034755955504078104, mass: 0.0020336868699246304 }
    ];
    for _ in 0..steps { advance(&mut bodies); }
    bodies[1].x + bodies[2].y + bodies[3].z
}

fn main() {
    let size: u64 = std::env::args().nth(1).unwrap().parse().unwrap();
    println!("{}", run(size));
}

import { Trace } from './orbit-trace.fn';

let scene;
let physics;
let points;

export const sin = Math.sin;
export const cos = Math.cos;
export const abs = Math.abs;

export function planetCount() { return scene.planets.length; }
export function planetCoordinate(index, axis) { return scene.planets[index].at[axis]; }
export function planetMass(index) { return scene.planets[index].mass; }
export function planetRadius(index) { return scene.planets[index].radius; }
export function gate(axis) { return scene.gate[axis]; }

export function gravity(dx, dy, dz, mass) {
    return physics.orbit_gravity(dx, dy, dz, mass);
}

export function contact(dx, dy, dz, radius) {
    return physics.orbit_contact(dx, dy, dz, radius) !== 0;
}

export function addPoint(x, y, z) {
    points.push([x, y, z]);
}

export function trace(hole, start, controls, wasm) {
    scene = hole;
    physics = wasm;
    points = [];
    try {
        const result = Trace(...start, ...controls);
        return { points, result };
    } finally {
        scene = physics = points = undefined;
    }
}

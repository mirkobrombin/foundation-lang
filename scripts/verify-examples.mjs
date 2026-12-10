import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { holes, trace } from '../public/orbital-links.js';

const url = new URL('../dist/examples/runtime/examples.wasm', import.meta.url);
const { instance: { exports: wasm } } = await WebAssembly.instantiate(await readFile(url));

for (const value of ['Foundation', 'Mirko', 'María']) {
    const input = new TextEncoder().encode(value);
    new Uint8Array(wasm.memory.buffer, wasm.greeting_input(), input.length).set(input);
    const output = wasm.greeting_run(input.length);
    assert.equal(new TextDecoder().decode(new Uint8Array(wasm.memory.buffer, output, input.length + 8)),
        'Hello, ' + value + '!');
}

assert.equal(wasm.example_transition(0, 1), -1);
assert.equal(wasm.example_transition(0, 0), 1);
assert.equal(wasm.example_transition(1, 1), 2);
assert.equal(wasm.example_transition(2, 2), -1);
assert.equal(wasm.example_workflow(2, 0), 1);
assert.equal(wasm.example_workflow(2, 2), -1);
assert.equal(wasm.example_channel(4, 5, 4, 1), 10205);
assert.equal(wasm.example_http(1, 1, 0), 422);
assert.equal(wasm.example_http(1, 1, 2), 201);
assert.equal(wasm.example_http(0, -1, 0), 404);

const shots = [[6, -2, 14, 100], [0, -14, 9, 100], [0, 26, 13, 100]];
for (const [index, hole] of holes.entries()) {
    assert.equal(trace(hole, hole.tee, shots[index], wasm).result, 'Captured', hole.name);
}
assert.notEqual(trace(holes[0], holes[0].tee, [-60, 45, 14, 100], wasm).result, 'Captured');
console.log('Foundation Wasm examples and all three Orbital Links holes verified.');

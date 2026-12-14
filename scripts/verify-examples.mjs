import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { readFile } from 'node:fs/promises';
import { registerHooks } from 'node:module';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';

registerHooks({
    load(url, context, next) {
        if (!url.startsWith('file:') || !url.endsWith('.fn')) return next(url, context);
        const directory = mkdtempSync(join(tmpdir(), 'foundation-example-'));
        const output = join(directory, 'example.mjs');
        try {
            execFileSync(process.env.FOUNDATIONC || 'foundationc', [
                'emit-js', fileURLToPath(url), '-o', output,
            ]);
            return { format: 'module', source: readFileSync(output, 'utf8'), shortCircuit: true };
        } finally {
            rmSync(directory, { recursive: true, force: true });
        }
    },
});

const { holes, trace } = await import('../src/examples/orbital-links.js');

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

for (const phase of [0, 1.5, 3]) {
    const point = (u, v) => [0, 1, 2].map(axis => wasm.knot_project(u, v, phase, .4, .6, axis));
    for (let i = 0; i < 32; i++) {
        const t = 2 * Math.PI * i / 32;
        for (const [a, b] of [[point(0, t), point(2*Math.PI, t)], [point(t, 0), point(t, 2*Math.PI)]]) {
            assert.ok(a.every((value, axis) => Number.isFinite(value) && Math.abs(value - b[axis]) < .00001));
        }
    }
}

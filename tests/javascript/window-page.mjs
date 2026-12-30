// usage: node window-page.mjs PROGRAM.wasm
// Uses the page of tests/projects/ui-window without a browser, and reads the shapes it draws.
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { pathToFileURL } from 'node:url';

const module = await WebAssembly.compile(await readFile(process.argv[2]));
assert.deepEqual(WebAssembly.Module.imports(module).map((item) => `${item.module}.${item.name}`).sort(),
    ['page.draw', 'page.measure'], 'the program needs only the letters of the browser');
const unasked = () => assert.fail('the fonts of the package have all of these letters');
const page = (await WebAssembly.instantiate(module, { page: { draw: unasked, measure: unasked } })).exports;
const [down, move, up, wheel, write, key, theme, leave] = [2, 3, 4, 5, 6, 7, 9, 10];
const stride = 76;
let clock = 0;

function tell(kind, x = 0, y = 0, words = '') {
    const bytes = new TextEncoder().encode(words);
    if (bytes.length) new Uint8Array(page.memory.buffer, page.text(bytes.length), bytes.length).set(bytes);
    page.tell(kind, x, y, clock, bytes.length);
}

const shapes = () => Buffer.from(page.memory.buffer, page.shapes(), page.count() * stride).toString('hex');

// The width of the filled part of the progress bar, which starts at 24 and is 10 high.
function progress() {
    const values = new DataView(page.memory.buffer, page.shapes(), page.count() * stride);
    const widths = [];
    for (let at = 0; at < values.byteLength; at += stride) {
        const [x, y, width, height] = [0, 4, 8, 12].map((part) => values.getFloat32(at + part, true));
        if (x === 24 && y > 460 && y < 480 && height === 10) widths.push(width);
    }
    return Math.min(...widths);
}

function click(x, y) {
    tell(down, x, y);
    tell(up, x, y);
}

assert.equal(page.start(720, 760, 1, false, true), 1);
tell(0);
assert.ok(page.count() > 100, 'the first drawing has shapes');
assert.ok(page.letters() !== 0, 'the first drawing brings its letters');
assert.equal(page.letters(), 0, 'letters that did not change are not sent again');

const before = progress();
click(180, 88);
click(180, 88);
assert.ok(Math.abs(progress() - 3 * before) < 0.1, 'two clicks on the button fill three times as much');

const ada = shapes();
click(200, 388);
tell(write, 0, 0, 'm è');
assert.notEqual(shapes(), ada);
assert.equal(page.writes(), 1, 'a field with one line has the keyboard');
assert.equal(new TextDecoder().decode(new Uint8Array(page.memory.buffer, page.value(), page.valueSize())), 'Adam è');
for (let i = 0; i < 3; i++) tell(key, 0, 0, 'Backspace');
click(180, 700);
assert.equal(page.writes(), 0);
assert.equal(shapes(), ada, 'writing and erasing gives the same drawing');

tell(down, 204, 264);
tell(move, 60, 264);
tell(up, 60, 264);
assert.notEqual(shapes(), ada, 'the slider follows the pointer');

// Nothing moves for a page that says so, and otherwise a button rises under the pointer.
assert.equal(page.pause(), -1);
page.still(false);
tell(theme);
const lying = shapes();
tell(move, 440, 120);
assert.equal(page.pause(), 0, 'the page draws again as soon as it can');
for (let i = 0; i < 11; i++) {
    clock += 16;
    tell(0);
}
assert.equal(page.pause(), -1);
assert.notEqual(shapes(), lying);
tell(leave);
clock += 200;
tell(0);
assert.equal(shapes(), lying);
page.still(true);
tell(theme);

const light = page.color();
page.dark(true);
tell(theme);
assert.notEqual(page.color(), light);

// A long use takes no more memory than a short one.
for (let i = 0; i < 200; i++) click(48, 204);
const size = page.memory.buffer.byteLength;
for (let i = 0; i < 2000; i++) click(48, 204);
assert.equal(page.memory.buffer.byteLength, size);
page.resize(420, 300, 2);
tell(wheel, 0, -3);
assert.ok(page.count() > 100);
// The font for code comes from a file beside the program, with the bytes that a window has in itself.
const mono = await readFile(new URL('mono.ttf', pathToFileURL(process.argv[2])));
const included = await readFile(new URL('../../providers/sdl/native/vendor/dejavu_sans_mono.inc', import.meta.url), 'utf8');
const numbers = included.slice(included.indexOf('{') + 1, included.indexOf('}')).match(/\d+/g).map(Number);
assert.ok(mono.equals(Buffer.from(numbers)), 'mono.ttf is the font of the windows');
const room = page.monoRoom(mono.length);
assert.ok(room, 'the program has room for the font');
new Uint8Array(page.memory.buffer, room, mono.length).set(mono);
assert.ok(page.mono(), 'the program reads the font');

console.log('page ok');

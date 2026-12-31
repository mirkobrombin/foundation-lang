// usage: node window-picture.mjs BROWSER PAGE PROJECT PICTURES
// Opens the page of a project of tests/projects that was built in the folder PAGE in a browser of the
// Chromium family, and writes pictures of it to the folder PICTURES. Exits with 77 when the browser
// does not start.
import assert from 'node:assert/strict';
import { readFile, writeFile } from 'node:fs/promises';
import { join } from 'node:path';
import { start } from './chromium.mjs';

const [browser, folder, project, pictures] = process.argv.slice(2);
const fonts = new URL('../../providers/window/tests/fonts/', import.meta.url);
const files = ['arabic.ttf', 'hebrew.ttf', 'devanagari.ttf', 'thai.ttf', 'japanese.otf', 'emoji.ttf'];
const style = `<style>${files.map((file, at) => `@font-face { font-family: f${at}; src: url(${file}); }`).join('')}
    canvas { font-family: ${files.map((_, at) => `f${at}`).join(', ')}; }</style>`;
const read = async (name) => {
    if (files.includes(name)) return readFile(new URL(name, fonts));
    const body = await readFile(join(folder, name));
    return name === 'index.html' && project === 'ui-letters' ? String(body).replace('</style>', '</style>' + style) : body;
};
const size = project === 'ui-letters' ? { width: 480, height: 640, scale: 2 } : { width: 720, height: 760 };
const { ask, evaluate, press, finish, errors } = await start(browser, {
    read,
    ...size,
    // The page takes its time from here, so that the second picture is always of the same moment.
    before: `let now = 0;
        performance.now = () => now;
        window.pass = (time) => { now += time; };
        HTMLCanvasElement.prototype.setPointerCapture = () => {};`,
});
const save = async (name) => {
    await evaluate('new Promise((done) => setTimeout(done, 500))');
    const { data } = await ask('Page.captureScreenshot', { format: 'png' });
    await writeFile(join(pictures, name + '.png'), Buffer.from(data, 'base64'));
};
await evaluate(`new Promise((done) => {
    const look = () => document.querySelector('canvas')?.tabIndex === 0 ? done() : setTimeout(look, 50);
    look();
})`);

// A button is lit and another one is held.
async function use() {
    await evaluate(`{
        const canvas = document.querySelector('canvas');
        const point = (kind, x, y, button) => canvas.dispatchEvent(new PointerEvent(kind, {
            clientX: x, clientY: y, button, buttons: 1, pointerType: 'mouse' }));
        point('pointerdown', 180, 510, 0);
        point('pointermove', 440, 120, -1);
    }`);
    // A press counts only a part of a long pause, so the time goes on from frame to frame.
    await evaluate(`(async () => {
        const frame = () => new Promise((done) => requestAnimationFrame(done));
        for (let step = 0; step < 10; step += 1) {
            pass(40);
            await frame();
            await frame();
        }
    })()`);
    await save('used');
}

// What the field over the canvas has, which must be what the program shows.
async function written(what, value, from, to) {
    const found = await evaluate(`(() => {
        const box = document.querySelector('textarea:not([data-reads])');
        return box && [box.value, box.selectionStart, box.selectionEnd, document.activeElement === box];
    })()`);
    assert.deepEqual(found, value === null ? null : [value, from, to ?? from, true], what);
}

async function write() {
    const note = 'العربية abc 日本語\nשלום 🎉';
    for (const type of ['mousePressed', 'mouseReleased']) {
        await ask('Input.dispatchMouseEvent', { type, x: 300, y: 365, button: 'left', clickCount: 1 });
    }
    await written('a press in a field', '', 0);
    await ask('Input.insertText', { text: 'hello world' });
    await written('a text', 'hello world', 11);
    await press('ArrowLeft', 'cs');
    await written('a chosen word', 'hello world', 6, 11);
    await press('Backspace');
    await press('Backspace');
    await written('an erased word', 'hello', 5);
    await press('z', 'c');
    await press('z', 'c');
    await written('undo', 'hello world', 6, 11);
    await press('Tab');
    await written('the next field', note, note.length);
    await press('Enter');
    await ask('Input.insertText', { text: 'é' });
    await written('a new line', note + '\né', note.length + 2);
    await press('ArrowUp');
    await press('Home');
    await written('the start of the line above', note + '\né', note.indexOf('\n') + 1);
    await press('End', 'c');
    await ask('Input.imeSetComposition', { text: 'に', selectionStart: 1, selectionEnd: 1 });
    await ask('Input.imeSetComposition', { text: 'にほん', selectionStart: 3, selectionEnd: 3 });
    await written('an input method', note + '\néにほん', note.length + 5);
    await save('written');
    await ask('Input.insertText', { text: '日本' });
    await written('its words', note + '\né日本', note.length + 4);
    await press('z', 'c');
    await written('undo them at once', note + '\né', note.length + 2);
    await press('Tab', 's');
    await written('the field before', 'hello world', 0, 11);
    await press('Tab', 's');
    await written('a button', null);
}

await save('expected');
await (project === 'ui-letters' ? write() : use()).catch((error) => finish(1, String(error)));
await finish(errors.length ? 1 : 0, errors.join('\n') || 'pictures ok');

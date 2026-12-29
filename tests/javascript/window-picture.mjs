// usage: node window-picture.mjs BROWSER PAGE PROJECT PICTURES
// Opens the page of a project of tests/projects that was built in the folder PAGE in a browser of the
// Chromium family, and writes pictures of it to the folder PICTURES. Exits with 77 when the browser
// does not start.
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import { createServer } from 'node:http';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const [browser, folder, project, pictures] = process.argv.slice(2);
const fonts = new URL('../../providers/window/tests/fonts/', import.meta.url);
const files = ['arabic.ttf', 'hebrew.ttf', 'devanagari.ttf', 'thai.ttf', 'japanese.otf', 'emoji.ttf'];
const style = `<style>${files.map((file, at) => `@font-face { font-family: f${at}; src: url(${file}); }`).join('')}
    canvas { font-family: ${files.map((_, at) => `f${at}`).join(', ')}; }</style>`;
const types = { html: 'text/html', mjs: 'text/javascript', wasm: 'application/wasm', ttf: 'font/ttf', otf: 'font/otf' };
const server = createServer(async (request, response) => {
    const name = request.url === '/' ? 'index.html' : request.url.slice(1);
    const type = types[name.split('.').pop()];
    let body = null;
    if (files.includes(name)) body = await readFile(new URL(name, fonts));
    else if (type && !name.includes('/')) body = await readFile(join(folder, name)).catch(() => null);
    if (name === 'index.html' && project === 'ui-letters') body = String(body).replace('</style>', '</style>' + style);
    response.writeHead(body ? 200 : 404, body ? { 'content-type': type } : {}).end(body ?? '');
});
await new Promise((done) => server.listen(0, '127.0.0.1', done));

const profile = await mkdtemp(join(tmpdir(), 'window-picture-'));
const chrome = spawn(browser, [
    '--headless=new', '--no-sandbox', '--no-first-run', '--disable-dev-shm-usage', '--use-angle=swiftshader',
    '--enable-unsafe-swiftshader', `--user-data-dir=${profile}`, '--remote-debugging-pipe', 'about:blank',
], { stdio: ['ignore', 'ignore', 'ignore', 'pipe', 'pipe'] });
let ended = false;
const finish = async (code, words) => {
    if (ended) return;
    ended = true;
    console.log(words);
    chrome.kill('SIGKILL');
    server.close();
    await rm(profile, { recursive: true, force: true, maxRetries: 5 }).catch(() => {});
    process.exit(code);
};
chrome.on('error', (error) => finish(77, `the browser did not start: ${error.message}`));
chrome.on('exit', () => finish(77, 'the browser ended'));

// The commands and the answers go through two pipes, with a zero byte after each of them.
let last = 0, rest = '';
const waiting = new Map(), errors = [];
chrome.stdio[4].setEncoding('utf8').on('data', (data) => {
    const parts = (rest + data).split('\0');
    rest = parts.pop();
    for (const part of parts) {
        const message = JSON.parse(part);
        if (message.method === 'Runtime.exceptionThrown') errors.push(message.params.exceptionDetails.text);
        if (!waiting.has(message.id)) continue;
        const [done, failed] = waiting.get(message.id);
        waiting.delete(message.id);
        if (message.error) failed(new Error(message.error.message));
        else done(message.result);
    }
});
chrome.stdio[3].on('error', () => {});
let sessionId;
const ask = (method, params = {}) => new Promise((done, failed) => {
    waiting.set(++last, [done, failed]);
    chrome.stdio[3].write(JSON.stringify({ id: last, method, params, sessionId }) + '\0');
});
setTimeout(() => finish(1, 'the browser did not answer in time'), 90000).unref();

const { targetId } = await ask('Target.createTarget', { url: 'about:blank' });
({ sessionId } = await ask('Target.attachToTarget', { targetId, flatten: true }));
await ask('Runtime.enable');
await ask('Page.enable');
const size = project === 'ui-letters' ? [480, 640, 2] : [720, 760, 1];
await ask('Emulation.setDeviceMetricsOverride', { width: size[0], height: size[1], deviceScaleFactor: size[2], mobile: false });
await ask('Emulation.setEmulatedMedia', { features: [
    { name: 'prefers-color-scheme', value: 'light' }, { name: 'prefers-reduced-motion', value: 'no-preference' },
] });
// The page takes its time from here, so that the second picture is always of the same moment.
await ask('Page.addScriptToEvaluateOnNewDocument', { source: `let now = 0;
    performance.now = () => now;
    window.pass = (time) => { now += time; };
    HTMLCanvasElement.prototype.setPointerCapture = () => {};` });
const evaluate = async (expression) => {
    const { result, exceptionDetails } = await ask('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true });
    if (exceptionDetails) await finish(1, `the page failed: ${JSON.stringify(exceptionDetails)}`);
    return result.value;
};
const save = async (name) => {
    await evaluate('new Promise((done) => setTimeout(done, 500))');
    const { data } = await ask('Page.captureScreenshot', { format: 'png' });
    await writeFile(join(pictures, name + '.png'), Buffer.from(data, 'base64'));
};
await ask('Page.navigate', { url: `http://127.0.0.1:${server.address().port}/` });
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
        pass(400);
    }`);
    await save('used');
}

// The keys that somebody holds, as the browser wants them, and what they do in it.
async function press(key, held = '') {
    const modifiers = (held.includes('a') ? 1 : 0) + (held.includes('c') ? 2 : 0) + (held.includes('s') ? 8 : 0);
    const code = { Tab: 9, Enter: 13, End: 35, Home: 36, ArrowLeft: 37, ArrowUp: 38, Backspace: 8 }[key] ?? key.toUpperCase().charCodeAt(0);
    const event = { key, code: key.length === 1 ? `Key${key.toUpperCase()}` : key, windowsVirtualKeyCode: code, modifiers };
    await ask('Input.dispatchKeyEvent', { type: 'rawKeyDown', ...event });
    await ask('Input.dispatchKeyEvent', { type: 'keyUp', ...event });
}

// What the field over the canvas has, which must be what the program shows.
async function written(what, value, from, to) {
    const found = await evaluate(`(() => {
        const box = document.querySelector('textarea');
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

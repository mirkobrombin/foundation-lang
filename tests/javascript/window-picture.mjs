// usage: node window-picture.mjs BROWSER FOLDER EXPECTED USED
// Opens the page of tests/projects/ui-window that was built in FOLDER in a browser of the Chromium
// family, and writes a picture of it and one with a button lit and another one held. Exits with 77
// when the browser does not start.
import { spawn } from 'node:child_process';
import { mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import { createServer } from 'node:http';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const [browser, folder, expected, used] = process.argv.slice(2);
const types = { html: 'text/html', mjs: 'text/javascript', wasm: 'application/wasm' };
const server = createServer(async (request, response) => {
    const name = request.url === '/' ? 'index.html' : request.url.slice(1);
    const type = types[name.split('.').pop()];
    const body = type && !name.includes('/') ? await readFile(join(folder, name)).catch(() => null) : null;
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
await ask('Emulation.setDeviceMetricsOverride', { width: 720, height: 760, deviceScaleFactor: 1, mobile: false });
await ask('Emulation.setEmulatedMedia', { features: [
    { name: 'prefers-color-scheme', value: 'light' }, { name: 'prefers-reduced-motion', value: 'no-preference' },
] });
// The page takes its time from here, so that the second picture is always of the same moment.
await ask('Page.addScriptToEvaluateOnNewDocument', { source: `let now = 0;
    performance.now = () => now;
    window.pass = (time) => { now += time; };
    HTMLCanvasElement.prototype.setPointerCapture = () => {};` });
const evaluate = async (expression) => {
    const { result, exceptionDetails } = await ask('Runtime.evaluate', { expression, awaitPromise: true });
    if (exceptionDetails) await finish(1, `the page failed: ${JSON.stringify(exceptionDetails)}`);
    return result.value;
};
const save = async (file) => {
    await evaluate('new Promise((done) => setTimeout(done, 500))');
    const { data } = await ask('Page.captureScreenshot', { format: 'png' });
    await writeFile(file, Buffer.from(data, 'base64'));
};
await ask('Page.navigate', { url: `http://127.0.0.1:${server.address().port}/` });
await evaluate(`new Promise((done) => {
    const look = () => document.querySelector('canvas')?.tabIndex === 0 ? done() : setTimeout(look, 50);
    look();
})`);
await save(expected);
await evaluate(`{
    const canvas = document.querySelector('canvas');
    const point = (kind, x, y, button) => canvas.dispatchEvent(new PointerEvent(kind, {
        clientX: x, clientY: y, button, buttons: 1, pointerType: 'mouse' }));
    point('pointerdown', 180, 510, 0);
    point('pointermove', 440, 120, -1);
    pass(400);
}`);
await save(used);
await finish(errors.length ? 1 : 0, errors.join('\n') || 'pictures ok');

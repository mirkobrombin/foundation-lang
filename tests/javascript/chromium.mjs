// Starts a browser of the Chromium family for a test, with a page of files that the test gives.
import { spawn } from 'node:child_process';
import { mkdtemp, rm } from 'node:fs/promises';
import { createServer } from 'node:http';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const types = { html: 'text/html', mjs: 'text/javascript', css: 'text/css', wasm: 'application/wasm', ttf: 'font/ttf', otf: 'font/otf' };

// The page is width pixels wide and height high. The function read gives the bytes of a file, or null.
// Finish ends the test, with 77 when the browser does not start.
export async function start(browser, { read, width, height, scale = 1, still = false, before = '' }) {
    const server = createServer(async (request, response) => {
        const name = request.url === '/' ? 'index.html' : request.url.slice(1);
        const type = types[name.split('.').pop()];
        const body = type && !name.includes('/') ? await read(name).catch(() => null) : null;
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
        if (code !== null) process.exit(code);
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
    await ask('Emulation.setDeviceMetricsOverride', { width, height, deviceScaleFactor: scale, mobile: false });
    await ask('Emulation.setEmulatedMedia', { features: [
        { name: 'prefers-color-scheme', value: 'light' }, { name: 'prefers-reduced-motion', value: still ? 'reduce' : 'no-preference' },
    ] });
    if (before) await ask('Page.addScriptToEvaluateOnNewDocument', { source: before });
    const evaluate = async (expression) => {
        const { result, exceptionDetails } = await ask('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true });
        if (exceptionDetails) await finish(1, `the page failed: ${JSON.stringify(exceptionDetails)}`);
        return result.value;
    };
    await ask('Page.navigate', { url: `http://127.0.0.1:${server.address().port}/` });
    // The shortcuts of macOS with Command, and what they do in a field. A browser that gets its keys
    // from a test does not know the second part.
    const shortcuts = process.platform === 'darwin'
        ? { a: ['a', 'selectAll'], z: ['z', 'undo'], End: ['ArrowDown', 'moveToEndOfDocument'] } : {};
    // The keys that somebody holds are c for Control, or Command in a shortcut of macOS, a for Alt and
    // s for Shift.
    const press = async (wanted, held = '') => {
        const [key, command] = (held === 'c' && shortcuts[wanted]) || [wanted];
        const modifiers = (held.includes('a') ? 1 : 0) + (held.includes('c') ? (command ? 4 : 2) : 0) + (held.includes('s') ? 8 : 0);
        const code = { ' ': 32, Tab: 9, Enter: 13, Escape: 27, PageUp: 33, PageDown: 34, End: 35, Home: 36, ArrowLeft: 37, ArrowUp: 38,
            ArrowRight: 39, ArrowDown: 40, Backspace: 8 }[key] ?? key.toUpperCase().charCodeAt(0);
        const name = key === ' ' ? 'Space' : key.length === 1 ? `Key${key.toUpperCase()}` : key;
        const event = { key, code: name, windowsVirtualKeyCode: code, modifiers };
        const text = held.includes('c') || held.includes('a') ? '' : key === 'Enter' ? '\r' : key.length === 1 ? key : '';
        await ask('Input.dispatchKeyEvent', { type: text ? 'keyDown' : 'rawKeyDown', ...event, ...(text ? { text } : {}), ...(command ? { commands: [command] } : {}) });
        await ask('Input.dispatchKeyEvent', { type: 'keyUp', ...event });
    };
    return { ask, evaluate, press, finish, errors };
}

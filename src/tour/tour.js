import { lessons, sdkSource } from './lessons.mjs';
import { paintSource } from './syntax.js';

const byId = id => document.getElementById(id);
const editor = byId('tour-code');
const source = byId('tour-source');
const copy = byId('tour-copy');
const copyStatus = byId('tour-copy-status');
const output = byId('tour-output');
const mode = byId('tour-mode');
const run = byId('tour-run');
const download = byId('tour-download');
const command = byId('tour-command');
const edits = new Map();
let current;
let revision = 0;
let compiler;
let pending = false;
let downloadUrl;

function syncScroll() {
    source.parentElement.scrollTo(editor.scrollLeft, editor.scrollTop);
}

function refreshSource() {
    paintSource(source, editor.value);
    syncScroll();
    copyStatus.textContent = '';
    if (downloadUrl) URL.revokeObjectURL(downloadUrl);
    downloadUrl = URL.createObjectURL(new Blob([sdkSource(current, editor.value)], {type:'text/plain'}));
    download.href = downloadUrl;
}

function navigation(id, lesson, prefix, suffix) {
    const link = byId(id);
    link.hidden = !lesson;
    if (!lesson) return;
    link.href = '#' + lesson.id;
    link.textContent = prefix + lesson.title + suffix;
}

function select() {
    const requested = location.hash.slice(1);
    const index = Math.max(0, lessons.findIndex(lesson => lesson.id === requested));
    current = lessons[index];
    revision++;
    const filename = current.id + '.fn';
    byId('tour-title').textContent = current.title;
    byId('tour-explanation').textContent = current.explanation;
    byId('tour-exercise').textContent = current.exercise;
    byId('tour-filename').textContent = filename;
    editor.value = edits.get(current.id) ?? current.source;
    editor.scrollTo(0, 0);
    download.download = filename;
    refreshSource();
    run.hidden = !current.browser;
    run.disabled = pending;
    command.hidden = current.browser;
    byId('tour-command-text').textContent = 'foundationc ' + current.command + ' ' + filename;
    mode.textContent = current.browser ? 'Runs in the browser' : 'Runs with the Foundation SDK';
    output.textContent = current.browser ? 'Run the program to see its output.' : current.expected;
    for (const link of document.querySelectorAll('[data-lesson]')) {
        if (link.dataset.lesson === current.id) link.setAttribute('aria-current', 'step');
        else link.removeAttribute('aria-current');
    }
    navigation('tour-back', lessons[index - 1], '← ', '');
    navigation('tour-next', lessons[index + 1], '', ' →');
}

function request(worker, data, timeout) {
    return new Promise((resolve, reject) => {
        function finish(callback, result) {
            clearTimeout(timer);
            worker.onmessage = null;
            worker.onerror = null;
            callback(result);
        }
        const timer = setTimeout(() => finish(reject, new Error('The operation timed out.')), timeout);
        worker.onmessage = ({ data: result }) => finish(resolve, result);
        worker.onerror = event => finish(reject, new Error(event.message || 'The worker failed.'));
        worker.postMessage(data);
    });
}

async function execute() {
    if (pending || !current.browser) return;
    pending = true;
    run.disabled = true;
    const generation = revision;
    mode.textContent = 'Compiling Foundation';
    output.textContent = '';
    let runtime;
    try {
        compiler ??= new Worker(new URL('../port/compile-worker.js', import.meta.url), {type:'module'});
        const build = await request(compiler, {mode:'tour', source:editor.value}, 90000);
        if (generation !== revision) return;
        if (build.diagnostics) {
            mode.textContent = 'Compiler diagnostics';
            output.textContent = build.diagnostics.replaceAll('lesson.fn', current.id + '.fn');
            return;
        }
        if (build.error) throw new Error(build.error);
        runtime = new Worker(new URL('../port/run.js', import.meta.url));
        const result = await request(runtime, {bytes:build.bytes, lines:['']}, 5000);
        if (result.error) throw new Error(result.error);
        if (generation !== revision) return;
        mode.textContent = 'Output';
        output.textContent = result.lines[0];
    } catch (error) {
        compiler?.terminate();
        compiler = undefined;
        if (generation === revision) {
            mode.textContent = 'Run failed';
            output.textContent = error.message;
        }
    } finally {
        runtime?.terminate();
        pending = false;
        run.disabled = false;
    }
}

editor.addEventListener('input', () => {
    revision++;
    edits.set(current.id, editor.value);
    if (pending) mode.textContent = 'Source changed. Run again to check it.';
    refreshSource();
});
editor.addEventListener('scroll', syncScroll);
copy.addEventListener('click', async () => {
    try {
        await navigator.clipboard.writeText(sdkSource(current, editor.value));
        copyStatus.textContent = 'Copied';
    } catch {
        copyStatus.textContent = 'Copy unavailable. Use Download.';
    }
});
editor.addEventListener('keydown', event => {
    if ((event.ctrlKey || event.metaKey) && event.key === 'Enter' && current.browser) {
        event.preventDefault();
        void execute();
    }
});
byId('tour-reset').addEventListener('click', () => {
    edits.delete(current.id);
    select();
    editor.focus();
});
run.addEventListener('click', execute);
window.addEventListener('hashchange', () => {
    select();
    byId('tour-title').focus();
});
select();
editor.parentElement.classList.add('is-highlighted');

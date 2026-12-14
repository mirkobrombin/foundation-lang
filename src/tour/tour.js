import { lessons, sdkSource } from './lessons.mjs';
import { paintSource } from './syntax.js';
import { Edit, Finish, InstallTour, Run, SelectLesson } from './tour.fn';

const byId = id => document.getElementById(id);
const editor = byId('tour-code');
const source = byId('tour-source');
const edits = new Map();
const state = new Map();
let compiler;
let downloadUrl;

export function readState(name) { return state.get(name) ?? 0; }
export function writeState(name, value) { state.set(name, value); }
export function lessonCount() { return lessons.length; }
export function lessonField(index, field) { return lessons[index]?.[field] ?? ''; }
export function browserLesson(index) { return Boolean(lessons[index]?.browser); }
export function requestedLesson() { return location.hash.slice(1); }
export function editorValue() { return editor.value; }

export function setEditor(index) {
    const lesson = lessons[index];
    editor.value = edits.get(lesson.id) ?? lesson.source;
    editor.scrollTo(0, 0);
}

export function saveEdit(index, value) {
    edits.set(lessons[index].id, value);
}

function syncScroll() {
    source.parentElement.scrollTo(editor.scrollLeft, editor.scrollTop);
}

export function refreshSource(index) {
    paintSource(source, editor.value);
    syncScroll();
    if (downloadUrl) URL.revokeObjectURL(downloadUrl);
    const lesson = lessons[index];
    downloadUrl = URL.createObjectURL(new Blob([sdkSource(lesson, editor.value)], { type: 'text/plain' }));
    byId('tour-download').download = lesson.id + '.fn';
    byId('tour-download').href = downloadUrl;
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

export async function execute(generation, index, input) {
    let runtime;
    try {
        compiler ??= new Worker(new URL('../port/compile-worker.js', import.meta.url), { type: 'module' });
        const build = await request(compiler, { mode: 'tour', source: input }, 90000);
        if (generation !== readState('revision')) {
            Finish(generation, 'stale', '');
            return;
        }
        if (build.diagnostics) {
            Finish(generation, 'diagnostic', build.diagnostics.replaceAll('lesson.fn', lessons[index].id + '.fn'));
            return;
        }
        if (build.error) throw new Error(build.error);
        runtime = new Worker(new URL('../port/run.js', import.meta.url));
        const result = await request(runtime, { bytes: build.bytes, lines: [''] }, 5000);
        if (result.error) throw new Error(result.error);
        Finish(generation, 'output', result.lines[0] ?? '');
    } catch (error) {
        compiler?.terminate();
        compiler = undefined;
        Finish(generation, 'error', error.message);
    } finally {
        runtime?.terminate();
    }
}

editor.addEventListener('input', () => Edit(editor.value));
editor.addEventListener('scroll', syncScroll);
byId('tour-copy').addEventListener('click', async () => {
    const status = byId('tour-copy-status');
    try {
        await navigator.clipboard.writeText(sdkSource(lessons[readState('current')], editor.value));
        status.textContent = 'Copied';
    } catch {
        status.textContent = 'Copy unavailable. Use Download.';
    }
});
editor.addEventListener('keydown', event => {
    if ((event.ctrlKey || event.metaKey) && event.key === 'Enter' && Run()) event.preventDefault();
});
byId('tour-reset').addEventListener('click', () => {
    edits.delete(lessons[readState('current')].id);
    SelectLesson();
    editor.focus();
});
byId('tour-run').addEventListener('click', Run);
window.addEventListener('hashchange', () => {
    SelectLesson();
    byId('tour-title').focus();
});
InstallTour();
editor.parentElement.classList.add('is-highlighted');

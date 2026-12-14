import { fileIcon } from '../language-icons.mjs';
import './lab.css';
import './docs.js';
import { attachTerminal } from './terminal.js';
import { FindHint, FirstMismatch, RecordsChange } from './lab-policy.fn';
import js from '../../examples/port/notes.js?raw';
import ts from '../../examples/port/notes.ts?raw';
import rs from '../../examples/port/notes.rs?raw';
import py from '../../examples/port/notes.py?raw';
import go from '../../examples/port/notes.go?raw';
import goMain from '../../examples/port/main.go?raw';
import solution from '../../examples/port/notes.fn?raw';
import main from '../../examples/port/main.fn?raw';

const $ = selector => document.querySelector(selector);
const editor = $('#editor textarea');
const log = $('#log');
const run = $('#run');
const status = $('#status');
const help = $('#help');
const fnPrompt = $('#log').parentElement.querySelector('.prompt');
const manual = 'write TEXT · list · read ID · edit ID TEXT · publish ID';
const saved = JSON.parse(localStorage.getItem('notes-journal') || '[]');
const fixtures = ['list','write Design review','read 1','publish 1','publish 1','edit 1 Updated','write Next release','list','read 8','publish 2'];
const cases = fixtures.map((_, i) => fixtures.slice(0, i + 1).join('\n'));
let compiled;
const fixes = [
    ['on Publish from Draft to Published', 'on Publish from Draft to Live', 'The target of Publish must be a declared state. Look at the two names above.'],
    ['item.status.Publish() else { return "Already published." }', 'item.status.Publish()\n', 'Publish can fail. Handle a repeated publish with else and return "Already published.".'],
    ['on Edit from Draft, Published to Draft', 'on Edit from Draft, Published to Published', 'Editing needs to return the note to Draft, even if it was previously published.'],
];
export function hintPattern(index) { return fixes[index][1]; }
export function hintCount() { return fixes.length; }
let latestOutput;
export function hasDifferentRow(index) {
    return latestOutput[0][index] !== latestOutput[1][index];
}

const starter = () => fixes.reduce((text,[right,wrong]) => text.replace(right,wrong.trim()), solution);

function paint(root, text) {
    const pre = root.querySelector('.source');
    const lines = root.querySelector('.lines');
    const pattern = /\/\/[^\n]*|"(?:\\.|[^"\\])*"|\b(?:function|class|async|await|struct|def|from|in|pub|impl|use|elif|for|True|False|not|None|self|mut|str|string|number|boolean|interface|state_machine|state|on|from|to|match|enum|case|ref|default|switch|type|mut|break|fn|func|if|else|while|return|const|var|let|static|int|i32|bool|Note|Publication|true|false|command|apply|show|String|struct|import|Some|None|while)\b|\b\d+\b/g;
    pre.replaceChildren();
    let start = 0;
    for (const match of text.matchAll(pattern)) {
        pre.append(text.slice(start, match.index));
        const token = document.createElement('span');
        token.textContent = match[0];
        token.className = /^(command|apply|show|String|struct|import|Some|None|while)$/.test(match[0]) ? 'function' : /^\d/.test(match[0]) ? 'num' :
            /^(int|i32|bool|Note|Publication)$/.test(match[0]) ? 'type' : /^[/"]/.test(match[0]) ? 'comment' : 'kw';
        pre.append(token);
        start = match.index + match[0].length;
    }
    pre.append(text.slice(start) + '\n');
    lines.textContent = text.split('\n').map((_, i) => i + 1).join('\n');
}

function syncScroll() {
    $('#editor .source').style.transform = 'translate(' + -editor.scrollLeft + 'px,' + -editor.scrollTop + 'px)';
    $('#editor .lines').style.transform = 'translateY(' + -editor.scrollTop + 'px)';
}
function cursor() {
    const lines = editor.value.slice(0, editor.selectionStart).split('\n');
    $('#cursor').textContent = 'Ln ' + lines.length + ', Col ' + (lines.at(-1).length + 1);
}
function jump(line, col) {
    const lines = editor.value.split('\n');
    const start = lines.slice(0, line - 1).join('\n').length + (line > 1 ? 1 : 0) + col - 1;
    editor.focus();
    editor.setSelectionRange(start, start);
    editor.scrollTop = Math.max(0, (line - 4) * 21);
    cursor();
}
function edit() {
    paint($('#editor'), editor.value);
    localStorage.setItem('notes-draft', editor.value);
    cursor();
    syncScroll();
    compiled = null;
    fnPrompt.hidden = true;
    help.hidden = true;
    status.textContent = 'Ready';
    log.textContent = 'Run your port or open Solution for a working CLI.\nClick a compiler message to jump to the line.';
}
const goProgram = go.replace('import (', 'import (\n    "bufio"\n    "fmt"\n    "os"') + '\n' + goMain;
const programs = {go: goProgram, js, ts, rs, py};
const language = $('#language');
const remembered = localStorage.getItem('notes-language');
if (Object.hasOwn(programs, remembered)) language.value = remembered;
editor.value = localStorage.getItem('notes-draft') ?? starter();
editor.setSelectionRange(0,0);
edit();
editor.oninput = edit;
editor.onscroll = syncScroll;
editor.onselectionchange = cursor;
editor.onkeyup = cursor;
editor.onclick = cursor;
editor.onkeydown = event => {
    if (event.key === 'Tab' && !event.shiftKey) {
        event.preventDefault();
        editor.setRangeText('    ', editor.selectionStart, editor.selectionEnd, 'end');
        edit();
    }
};
document.addEventListener('keydown', event => {
    if (!$('.lab').hidden && (event.ctrlKey || event.metaKey) && event.key === 'Enter') {
        event.preventDefault();
        run.click();
    }
});
$('#restart').onclick = () => {
    if (!confirm('Replace your current port with the starter code?')) return;
    editor.value = starter();
    edit();
};
$('#solution').onclick = () => {
    if (editor.value !== starter() && editor.value !== solution && !confirm('Replace your code with the solution?')) return;
    editor.value = solution;
    edit();
    run.click();
};
function save(name, value) {
    const link = document.createElement('a');
    link.download = name;
    link.href = URL.createObjectURL(new Blob([value], {type:'text/plain'}));
    link.click();
    setTimeout(() => URL.revokeObjectURL(link.href), 5000);
}
$('#download').onclick = () => save('notes.fn', 'import std.io\n' + editor.value + '\n' + main);

$('#hint').onclick = () => {
    const fix = fixes[FindHint(editor.value)];
    help.hidden = false;
    $('#help span').textContent = fix?.[2] || 'Try write, publish and edit in the terminal. Check the state after each command.';
    $('#repair').hidden = !fix;
    if (!fix) return;
    $('#repair').onclick = () => {
        const offset = editor.value.indexOf(fix[1]);
        editor.setRangeText(fix[0], offset, offset + fix[1].trim().length, 'select');
        editor.focus();
        edit();
    };
};

let runtime;
let pending;
function execute(lines, bytes) {
    if (!bytes && pending) return pending.then(() => execute(lines));
    const worker = bytes ? new Worker(new URL('./run.js', import.meta.url)) :
        (runtime ??= new Worker(new URL('./run.js', import.meta.url)));
    const task = new Promise((resolve, reject) => {
        const timer = setTimeout(() => finish(null, 'Execution timed out.'), bytes ? 5000 : 30000);
        function finish(data, error) {
            clearTimeout(timer);
            if (bytes || error) worker.terminate();
            if (!bytes && runtime === worker) {
                pending = undefined;
                if (error) runtime = undefined;
            }
            if (error) reject(new Error(error));
            else resolve(data);
        }
        worker.onmessage = ({data}) => finish(data.lines, data.error);
        worker.onerror = event => finish(null, event.message || 'Worker failed.');
        worker.postMessage({bytes, lines, language:language.value, source:bytes ? undefined : programs[language.value]});
    });
    if (!bytes) pending = task;
    return task;
}

function append(pane, text) {
    pane.append(document.createTextNode(text + '\n'));
    pane.parentElement.scrollTop = pane.parentElement.scrollHeight;
}
const reference = $('#reference');
let original;
async function switchLanguage() {
    const key = language.value;
    const name = language.selectedOptions[0].textContent;
    language.disabled = true;
    localStorage.setItem('notes-language', key);
    const filename = 'notes.' + key;
    $('#original-tab span').textContent = filename;
    $('#original-tab img').src = fileIcon(filename);
    $('#from-lang').textContent = name;
    $('#runtime-name').textContent = name;
    reference.parentElement.setAttribute('aria-label', name + ' terminal');
    paint($('#original'), programs[key].trimEnd());
    runtime?.terminate();
    runtime = undefined;
    pending = undefined;
    reference.textContent = 'Starting ' + name + '...';
    original = execute([...cases, [...saved, 'list'].join('\n')]);
    try {
        const rows = await original;
        reference.textContent = '';
        append(reference, '$ list\n' + rows.at(-1));
        if (compiled) run.click();
    } catch (error) {
        reference.textContent = error.message;
    } finally {
        language.disabled = false;
    }
}
language.onchange = switchLanguage;
switchLanguage();

let running = false;
async function submit(line) {
    if (running) return;
    if (line === 'clear' || line === 'erase') {
        if (line === 'erase') {
            if (!confirm('Delete all local notes and their history?')) return;
            saved.length = 0;
            localStorage.removeItem('notes-journal');
        }
        reference.replaceChildren();
        if (compiled) log.replaceChildren();
        return;
    }
    const transcript = [...saved, line].join('\n');
    if (new TextEncoder().encode(transcript).length > 16384) {
        append(reference, 'Local history limit reached (16 KiB).');
        return;
    }
    running = true;
    language.disabled = true;
    const bytes = compiled;
    append(reference, '$ ' + line);
    if (bytes) append(log, '$ ' + line);
    try {
        const [result] = line === 'help' ? [manual] : await execute([transcript]);
        append(reference, result);
        if (RecordsChange(line, result)) {
            saved.push(line);
            localStorage.setItem('notes-journal', JSON.stringify(saved));
        }
        if (bytes && bytes === compiled) {
            const [answer] = line === 'help' ? [manual] : await execute([transcript], bytes);
            if (bytes === compiled) append(log, answer);
        }
    } catch (error) {
        append(reference, error.message);
    } finally { running = false; language.disabled = false; }
}
for (const screen of document.querySelectorAll('.console')) attachTerminal(screen, submit);

function diagnostics(text) {
    status.textContent = 'Build failed';
    const rows = text.split('\n').map(line => line.match(/notes\.fn:(\d+):(\d+): (.+)/)).filter(Boolean);
    if (!rows.length) {
        log.textContent = text.includes('bridge.fn') ? 'Check the entry point. Expected fn command(&notes collections.Queue<Note>, line String) String.\n' + text : text;
        return;
    }
    log.replaceChildren(...rows.map(([,row,col,message]) => {
        const button = document.createElement('button');
        const line = Math.max(1, Number(row));
        button.textContent = 'notes.fn:' + line + ':' + col + '  ' + message;
        button.onclick = () => jump(line, Number(col));
        return button;
    }));
}

let compilerWorker;
function compile(source) {
    const worker = compilerWorker ??= new Worker(new URL('./compile-worker.js', import.meta.url), {type:'module'});
    return new Promise((resolve, reject) => {
        const timer = setTimeout(() => fail('The browser build timed out.'), 90000);
        function fail(message) {
            clearTimeout(timer);
            worker.terminate();
            compilerWorker = undefined;
            reject(new Error(message));
        }
        worker.onmessage = ({data}) => {
            if (data.error) return fail(data.error);
            clearTimeout(timer);
            resolve(data);
        };
        worker.onerror = event => fail(event.message || 'The compiler worker failed.');
        worker.postMessage(source);
    });
}

run.onclick = async () => {
    const source = editor.value;
    const referenceRun = original;
    const stale = () => source !== editor.value || referenceRun !== original;
    run.disabled = true;
    compiled = null;
    fnPrompt.hidden = true;
    status.textContent = 'Building...';
    log.textContent = 'foundationc · wasm32-unknown-unknown';
    try {
        const result = await compile(source);
        if (result.diagnostics) {
            if (!stale()) diagnostics(result.diagnostics);
            return;
        }
        const bytes = result.bytes;
        const lines = [...cases, [...saved, 'list'].join('\n')];
        const [expected, actual] = await Promise.all([referenceRun, execute(lines, bytes)]);
        if (stale()) return;
        compiled = bytes;
        fnPrompt.hidden = false;
        latestOutput = [expected, actual];
        const mismatch = FirstMismatch(cases.length);
        latestOutput = undefined;
        if (mismatch < 0) {
            status.textContent = 'Port complete';
            log.textContent = '10 checks passed · notes.fn\n$ list\n' + actual.at(-1) + '\n';
        } else {
            status.textContent = 'Output differs';
            log.textContent = '$ ' + fixtures[mismatch] + '\n' + actual[mismatch] + '\nExpected: ' + expected[mismatch] + '\n';
        }
    } catch (error) {
        if (!stale()) {
            status.textContent = 'Run failed';
            log.textContent = error.message;
        }
    } finally { run.disabled = false; log.parentElement.scrollTop = log.parentElement.scrollHeight; }
};

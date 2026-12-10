import { highlight } from './reference.js';

const output = key => document.querySelector('[data-output="' + key + '"]');
const demo = key => document.querySelector('[data-demo="' + key + '"]');
let modulePromise;
function engine() {
    modulePromise ??= fetch('/examples/runtime/examples.wasm')
        .then(response => {
            if (!response.ok) throw new Error('Example runtime unavailable');
            return response.arrayBuffer();
        })
        .then(bytes => WebAssembly.instantiate(bytes))
        .then(module => module.instance.exports)
        .catch(error => {
            modulePromise = undefined;
            throw error;
        });
    return modulePromise;
}

function form(name, run) {
    demo(name).addEventListener('submit', async event => {
        event.preventDefault();
        try {
            await run(new FormData(demo(name)), output(name));
        } catch {
            output(name).textContent = 'This example could not run. Try again.';
        }
    });
}

for (const code of document.querySelectorAll('[data-foundation]')) highlight(code, code.textContent);

form('hello', async (data, result) => {
    const wasm = await engine();
    const name = new TextEncoder().encode(data.get('name') || 'Foundation');
    new Uint8Array(wasm.memory.buffer, wasm.greeting_input(), name.length).set(name);
    const address = wasm.greeting_run(name.length);
    result.textContent = new TextDecoder().decode(new Uint8Array(wasm.memory.buffer, address, name.length + 8));
});

let order = 0;
const states = ['Draft', 'Submitted', 'Paid', 'Cancelled'];
demo('order').addEventListener('click', async event => {
    const button = event.target.closest('button');
    if (!button) return;
    try {
        const wasm = await engine();
        const value = Number(button.value);
        const next = value < 0 ? 0 : wasm.example_transition(order, value);
        if (next < 0) {
            output('order').textContent = button.textContent + ' is invalid in ' + states[order] + '.';
            return;
        }
        order = next;
        for (const state of document.querySelectorAll('[data-order-state]')) {
            if (Number(state.dataset.orderState) === order) state.setAttribute('aria-current', 'step');
            else state.removeAttribute('aria-current');
        }
        output('order').textContent = 'State: ' + states[order];
    } catch {
        output('order').textContent = 'The state machine could not run.';
    }
});

form('workflow', async (data, result) => {
    const wasm = await engine();
    const steps = ['Reserve stock', 'Charge payment', 'Dispatch order'];
    const undo = ['Release stock reservation', 'Refund payment', 'Cancel dispatch'];
    const lines = [];
    const failure = Number(data.get('failure'));
    for (let step = 0; step < steps.length; step++) {
        const status = wasm.example_workflow(failure, step);
        if (status === 1) lines.push(steps[step] + ' succeeded.');
        if (status === -1) {
            lines.push(steps[step] + ' failed.');
            for (let previous = step - 1; previous >= 0; previous--) {
                lines.push('Compensate: ' + undo[previous] + '.');
            }
            break;
        }
    }
    result.replaceChildren(...lines.map(line => {
        const row = document.createElement('li');
        row.textContent = line;
        return row;
    }));
});

let ownershipVersion = 0;
form('ownership', async (data, result) => {
    const version = ++ownershipVersion;
    const moved = data.has('reuse');
    const template = document.getElementById(moved ? 'ownership-moved' : 'ownership-valid');
    highlight(document.getElementById('ownership-source'), template.content.textContent);
    if (!moved) {
        result.textContent = 'valid.fn passed foundationc check.';
        return;
    }
    result.textContent = '';
    const diagnostic = await fetch('/examples/runtime/ownership.txt');
    if (!diagnostic.ok) throw new Error('Diagnostic unavailable');
    const message = await diagnostic.text();
    if (version === ownershipVersion) result.textContent = message;
});

let queued = 0;
const occupancy = document.querySelector('#channel meter');
form('channel', async (data, result) => {
    const wasm = await engine();
    const capacity = Number(data.get('capacity'));
    const produced = Number(data.get('producer'));
    if (queued > capacity) {
        result.textContent = 'Drain the queued items or reset before lowering capacity below ' + queued + '.';
        return;
    }
    const packed = wasm.example_channel(queued, capacity, produced, Number(data.get('consumer')));
    queued = packed % 100;
    const accepted = Math.floor(packed / 100) % 100;
    const consumed = Math.floor(packed / 10000);
    occupancy.max = capacity;
    occupancy.value = queued;
    result.textContent = 'Queued ' + queued + '/' + capacity + ' · Accepted ' + accepted +
        ' · Consumed ' + consumed + ' · Waiting ' + (produced - accepted);
});
document.querySelector('[data-channel-reset]').addEventListener('click', () => {
    queued = 0;
    occupancy.value = 0;
    output('channel').textContent = 'Queue empty.';
});

form('http', async (data, result) => {
    const wasm = await engine();
    const method = data.get('method');
    const path = data.get('route');
    const quantity = Number(data.get('quantity'));
    const code = wasm.example_http(method === 'GET' ? 0 : 1, ['/health', '/orders'].indexOf(path), quantity);
    const replies = {
        200: ['OK', { status: 'ok' }],
        201: ['Created', { id: 1, quantity }],
        404: ['Not Found', { error: 'Route not found' }],
        405: ['Method Not Allowed', { error: 'Method not allowed' }],
        422: ['Unprocessable Content', { error: 'Quantity must be between 1 and 10' }],
    };
    const [label, body] = replies[code];
    result.textContent = method + ' ' + path + '\nHTTP ' + code + ' ' + label + '\n' + JSON.stringify(body, null, 2);
});

const shell = demo('shell');
const console = output('shell');
const command = shell.elements.command;
const files = {
    '/work': ['examples/', 'README.md'],
    '/work/examples': ['hello.fn'],
};
const contents = {
    '/work/README.md': 'Foundation examples workspace',
    '/work/examples/hello.fn': 'fn main() i32 {\n    print("Hello, Foundation!")\n    0\n}',
};
let cwd = '/work';
let historyCursor = 0;
const history = [];
function pathFor(value) {
    const parts = value.startsWith('/') ? [] : cwd.split('/').filter(Boolean);
    for (const part of value.split('/')) {
        if (part === '..') parts.pop();
        else if (part && part !== '.') parts.push(part);
    }
    return '/' + parts.join('/');
}
shell.addEventListener('submit', event => {
    event.preventDefault();
    const line = command.value.trim();
    if (!line) return;
    history.push(line);
    historyCursor = history.length;
    const before = cwd;
    let reply = 'Try pwd(), ls(), cd("examples"), cat("README.md"), or clear().';
    const invoke = /^(cd|cat)\("([^"]*)"\)$/.exec(line);
    if (line === 'clear()') {
        console.textContent = '';
        command.value = '';
        return;
    }
    if (line === 'pwd()') reply = cwd;
    if (line === 'ls()') reply = (files[cwd] || ['work/']).join('  ');
    if (invoke) {
        const path = pathFor(invoke[2]);
        if (invoke[1] === 'cd' && (path === '/' || Object.hasOwn(files, path))) {
            cwd = path;
            reply = 'true';
        } else if (invoke[1] === 'cat' && Object.hasOwn(contents, path)) reply = contents[path];
        else reply = 'Path unavailable in the example workspace.';
    }
    console.append(before + '> ' + line + '\n' + reply + '\n');
    while (console.childNodes.length > 30) console.firstChild.remove();
    console.scrollTop = console.scrollHeight;
    command.value = '';
});
command.addEventListener('keydown', event => {
    if (event.key === 'ArrowUp' || event.key === 'ArrowDown') {
        event.preventDefault();
        historyCursor = Math.max(0, Math.min(history.length, historyCursor + (event.key === 'ArrowUp' ? -1 : 1)));
        command.value = history[historyCursor] || '';
    }
    if (event.key === 'Tab') {
        const start = /^(cd|cat)\("([^"]*)$/.exec(command.value.slice(0, command.selectionStart));
        if (!start) return;
        const entry = (files[cwd] || ['work/']).find(name => name.startsWith(start[2]) &&
            (start[1] === 'cd') === name.endsWith('/'));
        if (!entry) return;
        event.preventDefault();
        command.value = start[1] + '("' + entry.replace(/\/$/, '') + '")';
    }
});

const start = document.querySelector('#orbit-start');
start.addEventListener('click', async () => {
    start.disabled = true;
    try {
        const [{ play }, wasm] = await Promise.all([import('./orbital-links.js'), engine()]);
        play(document.querySelector('#orbital-links'), wasm);
        start.parentElement.hidden = true;
    } catch {
        start.textContent = 'Could not start. Try again.';
        start.disabled = false;
    }
});

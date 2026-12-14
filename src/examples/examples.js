import './shell.js';
import { engine } from './order.js';
import { highlight } from '../reference/render.js';
import { RunChannel, ResetChannel, RunHttp, RunWorkflow } from './lab.fn';

const output = key => document.querySelector('[data-output="' + key + '"]');
const demo = key => document.querySelector('[data-demo="' + key + '"]');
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

let wasm;

async function startEngine() {
    wasm ??= await engine();
}

export function workflowStatus(failure, step) {
    return wasm.example_workflow(failure, step);
}

export function workflowLine(value) {
    const row = document.createElement('li');
    row.textContent = value;
    output('workflow').append(row);
}

form('workflow', async data => {
    await startEngine();
    RunWorkflow(Number(data.get('failure')));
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

const occupancy = document.querySelector('#channel meter');

export function queuedItems() { return occupancy.value; }

export function setQueue(capacity, queued) {
    if (capacity > 0) occupancy.max = capacity;
    occupancy.value = queued;
}

export function channelStatus(queued, capacity, produced, wanted) {
    return wasm.example_channel(queued, capacity, produced, wanted);
}

export function httpStatus(method, route, quantity) {
    return wasm.example_http(method, route, quantity);
}

form('channel', async data => {
    await startEngine();
    RunChannel(Number(data.get('capacity')), Number(data.get('producer')), Number(data.get('consumer')));
});
document.querySelector('[data-channel-reset]').addEventListener('click', ResetChannel);

form('http', async data => {
    await startEngine();
    RunHttp(data.get('method'), data.get('route'), Number(data.get('quantity')));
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

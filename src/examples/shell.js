import { CompleteShell, MoveHistory, SubmitShell } from './shell.fn';

const shell = document.querySelector('[data-demo=shell]');
const command = shell.elements.command;
const output = document.querySelector('[data-output=shell]');
let cwd = '/work';
let cursor = 0;
const history = [];

export function directory() { return cwd; }
export function changeDirectory(value) { cwd = value; }
export function historySize() { return history.length; }
export function historyCursor() { return cursor; }
export function setHistoryCursor(value) { cursor = value; }
export function historyAt(index) { return history[index] ?? ''; }
export function record(value) { history.push(value); }

export function invocation(line, partial) {
    const pattern = partial ? /^(cd|cat)\("([^"]*)$/ : /^(cd|cat)\("([^"]*)"\)$/;
    const match = pattern.exec(line);
    if (!match) return '';
    return match[1];
}

export function argument(line, partial) {
    return line.slice(line.indexOf('"') + 1, partial ? line.length : -2);
}

export function part(value, index) { return value.split('/')[index] ?? ''; }
export function partCount(value) { return value.split('/').length; }
export function parent(value) { return value.slice(0, value.lastIndexOf('/')); }
export function input(value) { command.value = value; }

export function append(command, result, cwd) {
    output.append(cwd + '> ' + command + '\n' + result + '\n');
    while (output.childNodes.length > 30) output.firstChild.remove();
    output.scrollTop = output.scrollHeight;
}

shell.addEventListener('submit', event => {
    event.preventDefault();
    SubmitShell(command.value);
});
command.addEventListener('keydown', event => {
    if (event.key === 'ArrowUp' || event.key === 'ArrowDown') {
        event.preventDefault();
        MoveHistory(event.key === 'ArrowUp');
    }
    if (event.key === 'Tab' && CompleteShell(command.value.slice(0, command.selectionStart))) {
        event.preventDefault();
    }
});

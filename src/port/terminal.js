import { InsertText, TerminalKey } from './terminal.fn';

const terminals = [];

export function terminalText(id, field) {
    return terminals[id][field];
}

export function setTerminalText(id, field, text) {
    terminals[id][field] = text;
}

export function terminalIndex(id, field) {
    return terminals[id][field];
}

export function setTerminalIndex(id, field, value) {
    terminals[id][field] = value;
}

export function historySize(id) {
    return terminals[id].history.length;
}

export function historyLine(id, index) {
    return terminals[id].history[index] ?? '';
}

export function saveHistory(id, line) {
    terminals[id].history.push(line);
}

export function clearHistory(id) {
    terminals[id].history.length = 0;
}

export function size(text) {
    return Array.from(text).length;
}

export function slice(text, start, end) {
    return Array.from(text).slice(start, end).join('');
}

export function startsWith(text, prefix) {
    return text.startsWith(prefix);
}

export function drawTerminal(id) {
    const { screen, prompt, line, position } = terminals[id];
    const characters = Array.from(line);
    const caret = document.createElement('span');
    caret.className = 'block-cursor';
    caret.textContent = characters[position] || ' ';
    prompt.replaceChildren(characters.slice(0, position).join(''), caret, characters.slice(position + 1).join(''));
    screen.scrollTop = screen.scrollHeight;
}

export function sendTerminal(id, text) {
    const state = terminals[id];
    if (text === 'clear') {
        state.submit(text);
        return;
    }
    state.busy = true;
    Promise.resolve(state.submit(text)).finally(() => {
        state.busy = false;
        drawTerminal(id);
    });
}

export function attachTerminal(screen, submit) {
    const prompt = screen.querySelector('.prompt');
    const id = terminals.push({
        screen, prompt, submit, history: [], line: '', position: 0, index: 0, scratch: '', busy: false,
    }) - 1;

    screen.onpaste = event => {
        if (terminals[id].busy) return;
        event.preventDefault();
        InsertText(id, event.clipboardData.getData('text/plain').replace(/[\r\n\t]+/g, ' '));
    };
    screen.onkeydown = event => {
        if (event.target !== screen || prompt.hidden || event.metaKey || event.altKey || event.isComposing) return;
        const key = event.ctrlKey ? 'Ctrl+' + event.key.toLowerCase() : event.key;
        if (event.shiftKey && event.key === 'Tab') return;
        if (key === 'Ctrl+c' && !window.getSelection().isCollapsed) return;
        if (terminals[id].busy) return;
        if (TerminalKey(id, key)) event.preventDefault();
    };
    screen.oncompositionend = event => InsertText(id, event.data);
    drawTerminal(id);
}

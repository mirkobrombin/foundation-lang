const commands = ['write', 'list', 'read', 'edit', 'publish', 'help', 'clear', 'erase'];

export function attachTerminal(screen, submit) {
    const prompt = screen.querySelector('.prompt');
    const history = [];
    let line = [];
    let position = 0;
    let index = 0;
    let scratch = '';
    let busy = false;

    function redraw() {
        const caret = document.createElement('span');
        caret.className = 'block-cursor';
        caret.textContent = line[position] || ' ';
        prompt.replaceChildren(line.slice(0, position).join(''), caret, line.slice(position + 1).join(''));
        screen.scrollTop = screen.scrollHeight;
    }
    function replace(text) {
        line = Array.from(text);
        position = line.length;
    }
    function insert(text) {
        const chars = Array.from(text).slice(0, 512 - line.length);
        line.splice(position, 0, ...chars);
        position += chars.length;
        redraw();
    }
    async function enter() {
        const text = line.join('').trim();
        if (!text || busy) return;
        busy = true;
        if (text === 'erase') history.length = 0;
        else if (history.at(-1) !== text) history.push(text);
        index = history.length;
        replace('');
        redraw();
        try { await submit(text); }
        finally { busy = false; redraw(); }
    }
    screen.onpaste = event => {
        if (busy) return;
        event.preventDefault();
        insert(event.clipboardData.getData('text/plain').replace(/[\r\n\t]+/g, ' '));
    };
    screen.onkeydown = event => {
        if (event.target !== screen || prompt.hidden || event.metaKey || event.altKey || event.isComposing) return;
        const key = event.ctrlKey ? 'Ctrl+' + event.key.toLowerCase() : event.key;
        if (event.shiftKey && event.key === 'Tab') return;
        if (key === 'Ctrl+c' && !window.getSelection().isCollapsed) return;
        if (busy) return;
        switch (key) {
            case 'Enter': enter(); break;
            case 'ArrowLeft': position = Math.max(0, position - 1); break;
            case 'ArrowRight': position = Math.min(line.length, position + 1); break;
            case 'Home': case 'Ctrl+a': position = 0; break;
            case 'End': case 'Ctrl+e': position = line.length; break;
            case 'Ctrl+c': case 'Ctrl+u': replace(''); break;
            case 'Ctrl+k': line.length = position; break;
            case 'Ctrl+l': submit('clear'); break;
            case 'Backspace': if (position) line.splice(--position, 1); break;
            case 'Delete': line.splice(position, 1); break;
            case 'ArrowUp': case 'ArrowDown':
                if (index === history.length) scratch = line.join('');
                index = Math.min(history.length, Math.max(0, index + (key === 'ArrowUp' ? -1 : 1)));
                replace(history[index] ?? scratch);
                break;
            case 'Tab': {
                const matches = commands.filter(command => command.startsWith(line.join('')));
                if (matches.length !== 1) return;
                replace(matches[0] + ' ');
                break;
            }
            default:
                if (Array.from(key).length !== 1) return;
                insert(key);
        }
        event.preventDefault();
        redraw();
    };
    screen.oncompositionend = event => insert(event.data);
    redraw();
}

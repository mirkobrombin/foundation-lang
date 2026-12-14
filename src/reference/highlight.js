import { Highlight } from './highlight.fn';

let target;

export function codeUnit(source, index) {
    return source.charCodeAt(index) || 0;
}

export function codeLength(source) {
    return source.length;
}

export function segment(source, start, end) {
    return source.slice(start, end);
}

export function appendToken(source, start, end, kind) {
    if (start === end) return;
    const value = source.slice(start, end);
    if (!kind) {
        target.append(value);
        return;
    }
    const token = document.createElement('span');
    token.className = kind;
    token.textContent = value;
    target.append(token);
}

export function paint(source, newline = false) {
    const fragment = document.createDocumentFragment();
    target = fragment;
    try {
        Highlight(source);
    } finally {
        target = undefined;
    }
    if (newline) fragment.append('\n');
    return fragment;
}

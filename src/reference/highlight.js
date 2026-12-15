import { Highlight } from './highlight.fn';

let target;

export function appendToken(value, kind) {
    if (!value) return;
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

export function paintCode(selector, index, source) {
    document.querySelectorAll(selector)[index].replaceChildren(paint(source));
}

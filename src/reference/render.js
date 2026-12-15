import { paint } from './highlight.js';
import { GetReferenceHeading, RenderBlocks, RenderInline } from './render.fn';

export function highlight(code, source, foundation = true) {
    if (!foundation) {
        code.textContent = source;
        return;
    }
    code.replaceChildren(paint(source));
}

let inlineTarget;

export function appendInlineText(value) {
    if (value) inlineTarget.append(value);
}

export function appendInlineCode(value) {
    const code = document.createElement('code');
    code.textContent = value;
    inlineTarget.append(code);
}

export function appendInlineLink(value, url) {
    const link = document.createElement('a');
    link.textContent = value;
    link.href = url;
    inlineTarget.append(link);
}

function inline(node, source) {
    inlineTarget = node;
    try {
        RenderInline(source);
    } finally {
        inlineTarget = undefined;
    }
}

let current;

export function nextLine() {
    return current.lines[current.position++] ?? '';
}

export function ahead(distance) {
    return current.lines[current.position + distance] ?? '';
}

export function endOfReference() {
    return current.position >= current.lines.length;
}

export function paragraphText(line) {
    current.paragraph.push(line);
}

export function commitParagraph() {
    if (!current.paragraph.length) return;
    const node = document.createElement('p');
    inline(node, current.paragraph.join(' '));
    current.article.append(node);
    current.paragraph.length = 0;
}

export function endList() {
    current.list = null;
}

export function beginItem(line) {
    if (!current.list) {
        current.list = document.createElement('ul');
        current.article.append(current.list);
    }
    const node = document.createElement('li');
    inline(node, line.slice(2));
    current.list.append(node);
    current.item = node;
}

export function addDetail(content) {
    const node = document.createElement('p');
    inline(node, content);
    current.item.append(node);
}

export function heading(line, level) {
    const text = line.slice(level + 1);
    const { Label: label, Slug: part } = GetReferenceHeading(text);
    let id = 'ref-' + part;
    let number = 2;
    while (current.used.has(id)) id = 'ref-' + part + '-' + number++;
    current.used.add(id);
    const title = document.createElement('h' + level);
    title.id = id;
    inline(title, text);
    current.article.append(title);
    const entry = document.createElement('li');
    entry.dataset.level = level;
    const anchor = document.createElement('a');
    anchor.href = '#' + id;
    anchor.textContent = label;
    entry.append(anchor);
    current.links.append(entry);
}

export function codeLine(line) {
    current.code.push(line);
}

export function renderCode(foundation) {
    const pre = document.createElement('pre');
    const code = document.createElement('code');
    highlight(code, current.code.join('\n'), foundation);
    pre.append(code);
    current.article.append(pre);
    current.code.length = 0;
}

export function renderReference(source, reference, contents) {
    const article = document.createDocumentFragment();
    const links = document.createDocumentFragment();
    current = {
        article, links, used: new Set(), paragraph: [], code: [],
        lines: source.split(/\r?\n/), position: 0,
    };
    try {
        RenderBlocks();
        reference.replaceChildren(article);
        contents.replaceChildren(links);
    } finally {
        current = undefined;
    }
}

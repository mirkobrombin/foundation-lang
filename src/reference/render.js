import { paint } from './highlight.js';
import { RenderBlocks } from './render.fn';

export function highlight(code, source, foundation = true) {
    if (!foundation) {
        code.textContent = source;
        return;
    }
    code.replaceChildren(paint(source));
}

function inline(node, source) {
    let offset = 0;
    for (const token of source.matchAll(/\x60([^\x60]+)\x60|\[([^\]]+)\]\(([^ )]+)\)/g)) {
        node.append(source.slice(offset, token.index));
        if (token[1]) {
            const code = document.createElement('code');
            code.textContent = token[1];
            node.append(code);
        } else if (/^(?:https?:\/\/|#[\w-]+)/.test(token[3])) {
            const link = document.createElement('a');
            link.textContent = token[2];
            link.href = token[3];
            node.append(link);
        } else {
            node.append(token[2]);
        }
        offset = token.index + token[0].length;
    }
    node.append(source.slice(offset));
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

export function headingLevel(line) {
    return /^(#{1,6}) (.+)$/.exec(line)?.[1].length ?? 0;
}

export function fenceLanguage(line) {
    const fence = /^\s*\x60\x60\x60(\w+)?\s*$/.exec(line);
    if (!fence) return '';
    return fence[1] || 'foundation';
}

export function detailLine(line) {
    return /^ {2}\S/.test(line);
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
    const label = text.replaceAll('\x60', '');
    const part = label.toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '') || 'section';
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

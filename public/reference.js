const keywords = new Set(('action as bool break capture const continue contract ctor defer else enum export extern false fn for if import in match methods next own package print return service spawn state state_machine struct task true type var view void while workflow on from to').split(' '));

export function highlight(code, source, foundation = true) {
    code.replaceChildren();
    if (!foundation) {
        code.textContent = source;
        return;
    }
    const tokens = /\/\/[^\n]*|"(?:\\.|[^"\\])*"|@[\w.]+|\b(?:[ui](?:8|16|32|64|size)|f(?:32|64))\b|\b\d+(?:\.\d+)?\b|\b[A-Za-z_]\w*\b/g;
    let offset = 0;
    for (const match of source.matchAll(tokens)) {
        const word = match[0];
        code.append(source.slice(offset, match.index));
        const type = word.startsWith('//') ? 'comment' : word.startsWith('"') ? 'string' :
            word.startsWith('@') ? 'attribute' : /^\d/.test(word) ? 'number' :
            keywords.has(word) || /^(?:[ui](?:8|16|32|64|size)|f(?:32|64))$/.test(word) ? 'keyword' : '';
        if (type) {
            const span = document.createElement('span');
            span.className = type;
            span.textContent = word;
            code.append(span);
        } else {
            code.append(word);
        }
        offset = match.index + word.length;
    }
    code.append(source.slice(offset));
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

export function renderReference(source, reference, contents) {
    const article = document.createDocumentFragment();
    const links = document.createDocumentFragment();
    const used = new Set();
    let paragraph = [];
    let list;

    function flush() {
        if (!paragraph.length) return;
        const p = document.createElement('p');
        inline(p, paragraph.join(' '));
        article.append(p);
        paragraph = [];
    }

    const lines = source.split(/\r?\n/);
    for (let i = 0; i < lines.length; i++) {
        const line = lines[i];
        const heading = /^(#{1,6}) (.+)$/.exec(line);
        const fence = /^\s*\x60\x60\x60(\w+)?\s*$/.exec(line);
        const item = /^- (.+)$/.exec(line);
        if (heading) {
            flush();
            list = null;
            if (heading[1].length === 1) continue;
            const label = heading[2].replaceAll('\x60', '');
            const part = label.toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '') || 'section';
            let id = 'ref-' + part;
            let number = 2;
            while (used.has(id)) id = 'ref-' + part + '-' + number++;
            used.add(id);
            const title = document.createElement('h' + heading[1].length);
            title.id = id;
            inline(title, heading[2]);
            article.append(title);
            const entry = document.createElement('li');
            entry.dataset.level = heading[1].length;
            const anchor = document.createElement('a');
            anchor.href = '#' + id;
            anchor.textContent = label;
            entry.append(anchor);
            links.append(entry);
        } else if (fence) {
            flush();
            list = null;
            const values = [];
            while (++i < lines.length && !/^\s*\x60\x60\x60\s*$/.test(lines[i])) values.push(lines[i]);
            const pre = document.createElement('pre');
            const code = document.createElement('code');
            highlight(code, values.join('\n'), !fence[1] || /^(?:foundation|fn)$/.test(fence[1]));
            pre.append(code);
            article.append(pre);
        } else if (item) {
            flush();
            if (!list) {
                list = document.createElement('ul');
                article.append(list);
            }
            const entry = document.createElement('li');
            inline(entry, item[1]);
            while (/^ {2}\S/.test(lines[i + 1] || '') || (!lines[i + 1] && /^ {2}\S/.test(lines[i + 2] || ''))) {
                if (!lines[i + 1]) i++;
                const detail = document.createElement('p');
                const continuation = [];
                while (/^ {2}\S/.test(lines[i + 1] || '')) continuation.push(lines[++i].trim());
                inline(detail, continuation.join(' '));
                entry.append(detail);
            }
            list.append(entry);
        } else if (!line.trim()) {
            flush();
            if (!/^- /.test(lines[i + 1] || '')) list = null;
        } else {
            list = null;
            paragraph.push(line.trim());
        }
    }
    flush();
    reference.replaceChildren(article);
    contents.replaceChildren(links);
}

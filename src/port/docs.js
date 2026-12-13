const find = selector => document.querySelector(selector);
const pages = new Map();
const files = find('#files');
const search = find('#lookup');
const tabs = find('#documents');
const original = find('#original-tab');
const browse = find('#docs-tab');

function activate(button, pane) {
    for (const tab of [browse, ...files.querySelectorAll('[aria-pressed]')]) {
        tab.setAttribute('aria-pressed', String(tab === button));
    }
    for (const item of tabs.children) item.hidden = item !== pane;
    if (files.contains(button)) files.scrollLeft = button.offsetLeft - 8;
}

export function showOriginal() {
    activate(original, find('#original'));
}

async function openPage(href) {
    const url = new URL(href, location.origin);
    const path = url.pathname;
    if (!pages.has(path)) {
        const pane = document.createElement('article');
        pane.className = 'lab-doc';
        pane.tabIndex = 0;
        pane.textContent = 'Opening documentation...';
        tabs.append(pane);
        const group = document.createElement('div');
        const button = document.createElement('button');
        button.textContent = path.split('/').filter(Boolean).pop();
        button.setAttribute('aria-pressed', 'false');
        const close = document.createElement('button');
        close.textContent = '×';
        close.setAttribute('aria-label', 'Close ' + button.textContent);
        group.append(button, close);
        files.append(group);
        button.onclick = () => activate(button, pane);
        close.onclick = () => {
            if (!pane.hidden) showOriginal();
            pane.remove();
            group.remove();
            pages.delete(path);
        };
        const ready = fetch(path).then(async response => {
            if (!response.ok) throw Error();
            const doc = new DOMParser().parseFromString(await response.text(), 'text/html');
            const article = doc.querySelector('.docs-copy');
            for (const anchor of article.querySelectorAll('a[href]')) {
                const target = new URL(anchor.getAttribute('href'), url);
                anchor.href = target.href;
                if (target.origin === location.origin && target.pathname.startsWith('/docs/')) {
                    anchor.onclick = event => {
                        event.preventDefault();
                        openPage(target.href);
                    };
                } else {
                    anchor.target = '_blank';
                    anchor.rel = 'noopener';
                }
            }
            for (const heading of article.querySelectorAll('[id]')) {
                heading.dataset.section = heading.id;
                heading.removeAttribute('id');
            }
            pane.replaceChildren(...article.childNodes);
        }).catch(() => {
            pane.textContent = 'Could not load this page. Close the tab and try again.';
        });
        pages.set(path, {button, pane, ready});
    }
    const {button, pane, ready} = pages.get(path);
    activate(button, pane);
    await ready;
    const target = Array.from(pane.querySelectorAll('[data-section]')).find(el => el.dataset.section === decodeURIComponent(url.hash.slice(1)));
    if (!pane.hidden) pane.scrollTop = target ? target.offsetTop - 15 : 0;
}

const quick = [
    ['State machines', '/docs/framework/fsm/'],
    ['Enums and match', '/docs/language/#algebraic-enums-and-match'],
    ['Syntax · Bindings and control flow', '/docs/language/#bindings-and-control-flow'],
    ['Functions and return values', '/docs/language/#entry-point-and-functions'],
    ['Machine and managed types', '/docs/language/#machine-and-managed-types'],
    ['Executable grammar', '/docs/language/#executable-grammar'],
    ['Ownership', '/docs/language/#ownership-representation'],
    ['Standard library', '/docs/stdlib/'],
    ['All documentation', '/docs/'],
];

let index;
async function results() {
    const container = find('#results');
    const term = search.value.toLowerCase().trim();
    let items = quick;
    if (term) {
        try {
            index ??= fetch('/docs/search.json').then(response => response.json());
            const all = await index;
            if (term !== search.value.toLowerCase().trim()) return;
            items = [...quick, ...all].filter(([title]) => title.toLowerCase().includes(term)).slice(0, 60);
        } catch {
            index = null;
            container.textContent = 'Search unavailable. Clear the query to browse syntax.';
            return;
        }
    }
    container.replaceChildren(...items.map(([name, path]) => {
        const button = document.createElement('button');
        button.textContent = name;
        button.onclick = () => openPage(path);
        return button;
    }));
    if (!items.length) container.textContent = 'No matching sections.';
}

find('#readme-tab').onclick = () => activate(find('#readme-tab'), find('#readme'));
original.onclick = showOriginal;
browse.onclick = () => {
    activate(browse, find('#browse'));
    results();
    search.focus();
};
search.oninput = results;
find('#syntax').onclick = () => openPage(quick[2][1]);

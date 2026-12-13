import { highlight } from './reference.js';

for (const code of document.querySelectorAll('.docs-copy pre code:is(.language-foundation,.language-fn)')) {
    highlight(code, code.textContent);
}
const query = document.querySelector('#docs-query');
const results = document.querySelector('.docs-results');
const groups = document.querySelector('.docs-groups');
let index;
query.addEventListener('input', async () => {
    const term = query.value.toLowerCase().trim();
    groups.hidden = !!term;
    results.hidden = !term;
    if (!term) return;
    try {
        index ??= fetch('/docs/search.json').then(response => response.json());
        const entries = await index;
        if (term !== query.value.toLowerCase().trim()) return;
        const matches = entries.filter(([title]) => title.toLowerCase().includes(term)).slice(0, 40);
        results.replaceChildren(...matches.map(([title, href]) => {
            const link = document.createElement('a');
            link.textContent = title;
            link.href = href;
            return link;
        }));
        if (!matches.length) results.textContent = 'No matching pages or sections.';
    } catch {
        index = undefined;
        results.textContent = 'Search unavailable.';
        groups.hidden = false;
    }
});

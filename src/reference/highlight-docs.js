import { highlight } from './render.js';

for (const code of document.querySelectorAll('.docs-copy pre code:is(.language-foundation,.language-fn)')) {
    highlight(code, code.textContent);
}

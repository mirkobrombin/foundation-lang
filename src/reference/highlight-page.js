import { paint } from './highlight.js';

const block = /(?:^|\n)\s*(?:@[A-Za-z_][\w.]*\(|(?:pub\s+)?(?:fn|state_machine|contract|methods|struct|enum|task|pipeline|saga|service)\s+[A-Za-z_]|(?:print|discard)\s*\()/;
const inline = /^(?:@[A-Za-z_][\w.]*|(?:String|bool|void|i(?:8|16|32|64|128|size)|u(?:8|16|32|64|128|size)|f(?:32|64)|Option|Result|Shared)(?:$|[<([])|(?:fn|state_machine|contract|methods|struct|enum|task|pipeline|saga|unsafe|const|var|view|own|discard|match|select|spawn|else|extern)(?:$|\s)|[&$][A-Za-z_]\w*\s+\w+)/;

for (const code of document.querySelectorAll('main code, article code')) {
    if (code.hasAttribute('data-foundation-highlight')) continue;
    const value = code.textContent;
    const explicit = code.matches('[data-foundation], .language-foundation, .language-fn');
    const otherLanguage = code.matches('[class*="language-"]:not(.language-foundation,.language-fn)');
    if (!explicit && (otherLanguage || !(code.closest('pre') ? block : inline).test(value))) continue;
    code.replaceChildren(paint(value));
    code.setAttribute('data-foundation-highlight', '');
}

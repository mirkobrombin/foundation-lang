import { ApplySearch, SearchUnavailable } from './search.fn';

let request;
let entries = [];

export function search(term) {
    request ??= fetch('/docs/search.json').then(response => {
        if (!response.ok) throw new Error('Search index unavailable');
        return response.json();
    });
    request.then(index => {
        entries = index;
        ApplySearch(term);
    }).catch(() => {
        request = undefined;
        SearchUnavailable(term);
    });
}

export function queryValue() {
    return document.querySelector('#docs-query').value;
}

export function entriesCount() {
    return entries.length;
}

export function titleAt(index) {
    return entries[index][0];
}

export function appendMatch(index) {
    const [title, href] = entries[index];
    const link = document.createElement('a');
    link.textContent = title;
    link.href = href;
    document.querySelector('.docs-results').append(link);
}

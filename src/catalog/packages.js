import { renderReference } from '../reference/render.js';
import {
    CatalogOrder, CatalogTotal, CategoryName, CompareCatalogOrder, CompareVersion,
    LinksForRelease, ReleasePriority, RenderCatalog, ValidRelease, VersionDetails, VersionLabel,
} from './packages.fn';

const indexUrl = 'https://raw.githubusercontent.com/mirkobrombin/foundation-registry/catalog/index.json';
const status = document.querySelector('#package-status');

function element(tag, content) {
    const node = document.createElement(tag);
    node.textContent = content;
    return node;
}

function link(label, href) {
    const anchor = element('a', label);
    anchor.href = href;
    return anchor;
}

function linksFor(release) {
    return LinksForRelease(release.name, release.version, release.repository, release.commit, release.directory);
}

function releaseDetails(release, versionCount = 0, onPackagePage = false) {
    const details = document.createElement('p');
    const links = document.createElement('span');
    const urls = linksFor(release);
    details.className = 'package-details';
    links.className = 'package-links';
    links.append(link(onPackagePage ? 'Markdown' : 'Documentation', onPackagePage ? urls.Markdown : urls.Documentation),
        ' · ', link('Source', urls.Source));
    details.append(element('span', VersionDetails(versionCount, release.license)), links);
    return details;
}

// The registry writes `std.map` for a module and `Name` for code.
function richText(source) {
    return source.split('`').map((part, index) => index % 2 ? element('code', part) : part);
}

function replacementLinks(source) {
    return source.split(/\b(std\.[a-z0-9]+)/).map((part, index) =>
        index % 2 ? link(part, '/docs/stdlib/' + part.slice(4) + '/') : part);
}

function deprecationNotice({ reason, replacement }) {
    const notice = document.createElement('aside');
    notice.className = 'package-deprecated';
    notice.append(element('h2', 'This package is deprecated'));
    if (replacement) {
        const use = element('p', 'Use ');
        use.className = 'package-replacement';
        use.append(...replacementLinks(replacement), ' instead.');
        notice.append(use);
    }
    const text = document.createElement('p');
    text.append(...richText(reason));
    notice.append(text, element('p', 'The published versions stay available, so projects that use them still build.'));
    return notice;
}

function catalogRelease(release) {
    const fields = ['name', 'version', 'repository', 'commit', 'directory', 'description', 'license'];
    if (release?.schema !== 'foundation.github.catalog-release/v1' ||
        !fields.every(key => typeof release[key] === 'string')) return false;
    const { deprecated } = release;
    if (deprecated !== undefined && (typeof deprecated?.reason !== 'string' ||
        !['string', 'undefined'].includes(typeof deprecated.replacement))) return false;
    return ValidRelease(release.name, release.version, release.repository, release.commit, release.directory);
}

const groups = Array.from({ length: 8 }, (_, index) => CategoryName(index));

function packageRow(versions) {
    const latest = versions.find(release => !release.yanked);
    const row = document.createElement('li');
    const title = element('h2', '');
    title.append(link(latest.name, '/package/?name=' + encodeURIComponent(latest.name)),
        element('span', latest.version));
    const details = releaseDetails(latest, versions.length);
    const platforms = element('div', '');
    platforms.className = 'platform-tags';
    for (const [key, name] of Object.entries({ linux: 'Linux', macos: 'macOS', windows: 'Windows' })) {
        if (latest.targets?.includes(key)) platforms.append(element('span', name));
    }
    row.append(title, element('p', latest.description));
    if (latest.deprecated) {
        const note = element('p', 'Deprecated');
        note.className = 'package-replaced';
        if (latest.deprecated.replacement) note.append(': use ', ...replacementLinks(latest.deprecated.replacement));
        row.append(note);
    }
    row.append(platforms, details);
    return row;
}

let catalogView;

export function catalogEntryCount() {
    return catalogView.entries.length;
}

export function catalogEntryName(index) {
    return catalogView.entries[index].latest.name;
}

export function catalogEntryText(index) {
    return catalogView.entries[index].search;
}

export function catalogEntryHasTarget(index, target) {
    return Boolean(catalogView.entries[index].latest.targets?.includes(target));
}

export function addCatalogRow(index) {
    catalogView.fragment.append(packageRow(catalogView.entries[index].versions));
}

export function setCategoryTotal(index, count, selected) {
    const button = catalogView.buttons[index];
    button.setAttribute('aria-pressed', String(selected));
    button.lastElementChild.textContent = count;
}

function showCatalog(releases) {
    const query = document.querySelector('#package-query');
    const results = document.querySelector('#package-results');
    const filters = document.querySelector('#catalog-filters');
    const sort = document.querySelector('#package-sort');
    const clear = document.querySelector('#catalog-clear');
    const params = new URLSearchParams(location.search);
    const packages = new Map();
    for (const release of releases) {
        if (!packages.has(release.name)) packages.set(release.name, []);
        packages.get(release.name).push(release);
    }
    const entries = Array.from(packages.values(), versions => ({
        versions,
        latest: versions.find(release => !release.yanked),
        search: versions.map(({ name, description, version }) => [name, description, version].join(' '))
            .join(' ').toLowerCase(),
    })).filter(entry => entry.latest);
    const buttons = groups.map(group => {
        const button = element('button', group);
        button.type = 'button';
        button.append(element('span', ''));
        button.addEventListener('click', () => {
            selected = group;
            render();
        });
        document.querySelector('#catalog-topics').append(button);
        return button;
    });
    let selected = groups.find(group => group === params.get('category')) || groups[0];
    query.value = params.get('q') || '';
    sort.value = CatalogOrder(params.get('sort') ?? '');
    const targets = Array.from(filters.querySelectorAll('input'));
    for (const input of targets) input.checked = params.getAll('target').includes(input.value);
    const render = () => {
        const terms = query.value.trim().toLowerCase();
        const platforms = targets.filter(input => input.checked).map(input => input.value);
        const ordered = entries.slice().sort((a, b) =>
            CompareCatalogOrder(a.versions.length, b.versions.length, a.latest.name.localeCompare(b.latest.name), sort.value));
        const fragment = document.createDocumentFragment();
        catalogView = { buttons, entries: ordered, fragment };
        try {
            status.textContent = RenderCatalog(terms, groups.indexOf(selected),
                platforms.includes('linux'), platforms.includes('macos'), platforms.includes('windows'));
            results.replaceChildren(fragment);
        } finally {
            catalogView = undefined;
        }
        const url = new URL(location.href);
        url.search = '';
        if (query.value) url.searchParams.set('q', query.value);
        if (selected !== groups[0]) url.searchParams.set('category', selected);
        for (const target of platforms) url.searchParams.append('target', target);
        clear.hidden = !url.search;
        if (sort.value !== 'name') url.searchParams.set('sort', sort.value);
        if (url.href !== location.href) history.replaceState(null, '', url);
    };
    document.querySelector('#catalog-total').textContent = CatalogTotal(entries.length, releases.length);
    document.querySelector('#package-search').hidden = filters.hidden = sort.hidden = false;
    clear.addEventListener('click', () => {
        selected = groups[0];
        query.value = '';
        for (const target of targets) target.checked = false;
        render();
        query.focus();
    });
    filters.addEventListener('change', render);
    sort.addEventListener('change', render);
    query.addEventListener('input', render);
    render();
}

function showPackage(releases) {
    const name = new URLSearchParams(location.search).get('name');
    const versions = releases.filter(release => release.name === name);
    if (!versions.length) {
        status.textContent = 'Package not found.';
        return;
    }

    const latest = versions.find(release => !release.yanked);
    const selector = document.querySelector('#package-version');
    const description = document.querySelector('#package-description');
    const details = document.querySelector('#package-release-details');
    const outline = document.querySelector('#package-doc-outline');
    const reference = document.querySelector('#package-reference');
    const layout = document.querySelector('#package-doc-layout');
    let pending;
    document.title = name + ' | Foundation Lang';
    document.querySelector('#package-name').textContent = name;
    selector.replaceChildren(...versions.map(release => {
        const option = element('option', VersionLabel(release.version, release === latest, Boolean(release.yanked)));
        option.value = release.version;
        return option;
    }));
    description.hidden = false;
    if (versions[0].deprecated) description.after(deprecationNotice(versions[0].deprecated));
    document.querySelector('#package-version-controls').hidden = false;

    async function showVersion() {
        const requested = new URLSearchParams(location.search).get('version') ?? '';
        let release = versions[0];
        let priority = ReleasePriority(release.version, requested, Boolean(release.yanked));
        for (const candidate of versions.slice(1)) {
            const rank = ReleasePriority(candidate.version, requested, Boolean(candidate.yanked));
            if (rank > priority) {
                priority = rank;
                release = candidate;
            }
        }
        selector.value = release.version;
        description.textContent = release.description;
        details.replaceChildren(releaseDetails(release, 0, true));
        pending?.abort();
        const request = new AbortController();
        pending = request;
        layout.hidden = true;
        status.textContent = 'Loading reference...';
        const markdown = linksFor(release).Markdown;
        const url = markdown.replace('https://github.com/mirkobrombin/foundation-registry/blob/',
            'https://raw.githubusercontent.com/mirkobrombin/foundation-registry/');
        try {
            const response = await fetch(url, { signal: request.signal });
            if (!response.ok) throw new Error('Reference unavailable');
            const source = await response.text();
            if (request.signal.aborted) return;
            if (source.length > 2000000) throw new Error('Reference exceeds the display limit');
            renderReference(source, reference, outline);
            status.textContent = release.yanked ? 'This version has been withdrawn.' : '';
            layout.hidden = false;
            if (location.hash.startsWith('#ref-')) document.getElementById(location.hash.slice(1))?.scrollIntoView();
        } catch {
            if (request.signal.aborted) return;
            status.replaceChildren('The reference could not be loaded. ', link('Open the Markdown on GitHub', markdown));
        }
    }

    selector.addEventListener('change', () => {
        const url = new URL(location.href);
        url.searchParams.set('version', selector.value);
        url.hash = '';
        history.pushState(null, '', url);
        showVersion();
    });
    window.addEventListener('popstate', () => {
        const params = new URLSearchParams(location.search);
        const version = params.get('version') || (latest || versions[0]).version;
        if (selector.value !== version) showVersion();
    });
    showVersion();
}

async function loadCatalog() {
    status.textContent = 'Loading packages...';
    try {
        const response = await fetch(indexUrl);
        if (!response.ok) throw new Error('Catalog unavailable');
        const releases = await response.json();
        if (!Array.isArray(releases) || !releases.every(catalogRelease)) throw new Error('Invalid catalog');

        releases.sort((a, b) => CompareVersion(b.version, a.version));
        if (document.querySelector('#package-results')) showCatalog(releases);
        else showPackage(releases);
    } catch {
        status.textContent = 'The catalog could not be loaded. Browse it on GitHub below.';
    }
}

loadCatalog();

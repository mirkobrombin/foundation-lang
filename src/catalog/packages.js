import { renderReference } from '../reference/render.js';
import { Category, CompareVersion, SearchMatches, SearchStatus } from './packages.fn';

const catalog = 'https://github.com/mirkobrombin/foundation-registry/blob/catalog';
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

function releaseDetails(release, versionCount = '', onPackagePage = false) {
    const details = document.createElement('p');
    const links = document.createElement('span');
    const path = [release.name, release.version].map(encodeURIComponent).join('/');
    const source = 'https://github.com/' + release.repository + '/tree/' + release.commit;
    const directory = release.directory === '.' ? '' : '/' + release.directory.split('/').map(encodeURIComponent).join('/');
    details.className = 'package-details';
    links.className = 'package-links';
    const documentation = onPackagePage ? catalog + '/packages/' + path + '/documentation.md' :
        '/package/?name=' + encodeURIComponent(release.name) + '&version=' + encodeURIComponent(release.version);
    links.append(link(onPackagePage ? 'Markdown' : 'Documentation', documentation),
        ' · ', link('Source', source + directory));
    details.append(element('span', versionCount + release.license), links);
    return details;
}

function catalogRelease(release) {
    const fields = ['name', 'version', 'repository', 'commit', 'directory', 'description', 'license'];
    if (release?.schema !== 'foundation.github.catalog-release/v1' ||
        !fields.every(key => typeof release[key] === 'string')) return false;
    const component = part => /^[\w.-]+$/.test(part) && part !== '.' && part !== '..';
    const repository = release.repository.split('/');
    return component(release.name) && /^\d+\.\d+\.\d+(?:-[\w-]+(?:\.[\w-]+)*)?(?:\+[\w-]+(?:\.[\w-]+)*)?$/.test(release.version) &&
        repository.length === 2 && repository.every(component) && /^[a-f0-9]{40}$/.test(release.commit) &&
        (release.directory === '.' || release.directory.split('/').every(component));
}

function compareIdentifier(left, right) {
    const leftNumeric = /^\d+$/.test(left);
    const rightNumeric = /^\d+$/.test(right);
    if (leftNumeric && rightNumeric) {
        const a = BigInt(left);
        const b = BigInt(right);
        return a === b ? 0 : a < b ? -1 : 1;
    }
    if (leftNumeric !== rightNumeric) return leftNumeric ? -1 : 1;
    return left === right ? 0 : left < right ? -1 : 1;
}

const versionParts = new Map();

function partsFor(version, prerelease) {
    let parts = versionParts.get(version);
    if (!parts) {
        const [core, extra] = version.split('+', 1)[0].match(/^([^-]+)(?:-(.+))?$/).slice(1);
        parts = [core.split('.'), extra?.split('.') ?? []];
        versionParts.set(version, parts);
    }
    return parts[prerelease ? 1 : 0];
}

export function partCount(version, prerelease) {
    return partsFor(version, prerelease).length;
}

export function comparePart(left, right, prerelease, index) {
    return compareIdentifier(partsFor(left, prerelease)[index], partsFor(right, prerelease)[index]);
}

const termsByQuery = new Map();

function termsFor(query) {
    if (!termsByQuery.has(query)) {
        termsByQuery.clear();
        termsByQuery.set(query, query.split(/\s+/).filter(Boolean));
    }
    return termsByQuery.get(query);
}

export function termCount(query) {
    return termsFor(query).length;
}

export function termAt(query, index) {
    return termsFor(query)[index];
}

const groups = [
    'All packages', 'Desktop and UI', 'Networking', 'Security',
    'Data and files', 'Media', 'Tools', 'System',
];

function packageRow(versions) {
    const latest = versions.find(release => !release.yanked);
    const row = document.createElement('li');
    const title = element('h2', '');
    title.append(link(latest.name, '/package/?name=' + encodeURIComponent(latest.name)),
        element('span', latest.version));
    const details = releaseDetails(latest, versions.length + (versions.length === 1 ? ' version' : ' versions') + ' · ');
    const platforms = element('div', '');
    platforms.className = 'platform-tags';
    for (const [key, name] of Object.entries({ linux: 'Linux', macos: 'macOS', windows: 'Windows' })) {
        if (latest.targets?.includes(key)) platforms.append(element('span', name));
    }
    row.append(title, element('p', latest.description), platforms, details);
    return row;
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
    const entries = [...packages.values()]
        .filter(versions => versions.some(release => !release.yanked))
        .sort((a, b) => a[0].name.localeCompare(b[0].name));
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
    sort.value = ['reverse', 'versions'].includes(params.get('sort')) ? params.get('sort') : 'name';
    const targets = Array.from(filters.querySelectorAll('input'));
    for (const input of targets) input.checked = params.getAll('target').includes(input.value);
    const render = () => {
        const terms = query.value.trim().toLowerCase();
        const platforms = targets.filter(input => input.checked).map(input => input.value);
        const available = entries.filter(versions => {
            const latest = versions.find(release => !release.yanked);
            if (!platforms.every(key => latest.targets?.includes(key))) return false;
            const text = versions.map(({ name, description, version }) => [name, description, version].join(' '))
                .join(' ').toLowerCase();
            return SearchMatches(text, terms);
        });
        const inGroup = (versions, group) => group === groups[0] || Category(versions[0].name.split('.', 1)[0]) === group;
        buttons.forEach((button, index) => {
            button.setAttribute('aria-pressed', String(groups[index] === selected));
            button.lastElementChild.textContent = available.filter(item => inGroup(item, groups[index])).length;
        });
        const matches = available.filter(item => inGroup(item, selected));
        if (sort.value === 'reverse') matches.reverse();
        if (sort.value === 'versions') matches.sort((a, b) => b.length - a.length);
        results.replaceChildren(...matches.map(packageRow));
        status.textContent = SearchStatus(entries.length, matches.length);
        const url = new URL(location.href);
        url.search = '';
        if (query.value) url.searchParams.set('q', query.value);
        if (selected !== groups[0]) url.searchParams.set('category', selected);
        for (const target of platforms) url.searchParams.append('target', target);
        clear.hidden = !url.search;
        if (sort.value !== 'name') url.searchParams.set('sort', sort.value);
        if (url.href !== location.href) history.replaceState(null, '', url);
    };
    document.querySelector('#catalog-total').textContent = entries.length + ' packages · ' + releases.length + ' releases';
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
        const option = element('option', release.version + (release === latest ? ' (latest)' : release.yanked ? ' (withdrawn)' : ''));
        option.value = release.version;
        return option;
    }));
    description.hidden = false;
    document.querySelector('#package-version-controls').hidden = false;

    async function showVersion() {
        const requested = new URLSearchParams(location.search).get('version');
        const release = versions.find(item => item.version === requested) || latest || versions[0];
        selector.value = release.version;
        description.textContent = release.description;
        details.replaceChildren(releaseDetails(release, '', true));
        pending?.abort();
        const request = new AbortController();
        pending = request;
        layout.hidden = true;
        status.textContent = 'Loading reference...';
        const path = [name, release.version].map(encodeURIComponent).join('/');
        const url = new URL('packages/' + path + '/documentation.md', indexUrl);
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
            status.replaceChildren('The reference could not be loaded. ', link('Open the Markdown on GitHub', catalog + '/packages/' + path + '/documentation.md'));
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

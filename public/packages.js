import { renderReference } from './reference.js';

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

function compareVersion(left, right) {
    const parts = version => version.split('+', 1)[0].match(/^([^-]+)(?:-(.+))?$/).slice(1);
    const [leftCore, leftPre] = parts(left);
    const [rightCore, rightPre] = parts(right);
    const a = leftCore.split('.');
    const b = rightCore.split('.');
    for (let i = 0; i < a.length; i++) {
        const order = compareIdentifier(a[i], b[i]);
        if (order) return order;
    }
    if (leftPre === rightPre) return 0;
    if (!leftPre || !rightPre) return leftPre ? -1 : 1;
    const leftParts = leftPre.split('.');
    const rightParts = rightPre.split('.');
    for (let i = 0; i < Math.min(leftParts.length, rightParts.length); i++) {
        const order = compareIdentifier(leftParts[i], rightParts[i]);
        if (order) return order;
    }
    return leftParts.length - rightParts.length;
}

function packageRow(versions) {
    const latest = versions.find(release => !release.yanked);
    const row = document.createElement('li');
    const title = element('h2', '');
    title.append(link(latest.name, '/package/?name=' + encodeURIComponent(latest.name)),
        element('span', latest.version));
    const count = versions.length;
    const details = releaseDetails(latest, count + (count === 1 ? ' version' : ' versions') + ' · ');
    row.append(title, element('p', latest.description), details);
    return row;
}

function showCatalog(releases) {
    const search = document.querySelector('#package-search');
    const query = document.querySelector('#package-query');
    const results = document.querySelector('#package-results');
    const packages = new Map();
    for (const release of releases) {
        if (!packages.has(release.name)) packages.set(release.name, []);
        packages.get(release.name).push(release);
    }
    const entries = [...packages.values()]
        .filter(versions => versions.some(release => !release.yanked))
        .sort((a, b) => a[0].name.localeCompare(b[0].name));
    const render = () => {
        const terms = query.value.trim().toLowerCase().split(/\s+/).filter(Boolean);
        const matches = entries.filter(versions => {
            const text = versions.map(({name, description, version}) => [name, description, version].join(' '))
                .join(' ').toLowerCase();
            return terms.every(term => text.includes(term));
        });
        results.replaceChildren(...matches.map(packageRow));
        status.textContent = !entries.length ? 'No packages have been published yet.' :
            !matches.length ? 'No packages match your search.' :
                matches.length + (matches.length === 1 ? ' package' : ' packages');
    };
    search.hidden = false;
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

        releases.sort((a, b) => compareVersion(b.version, a.version));
        if (document.querySelector('#package-results')) showCatalog(releases);
        else showPackage(releases);
    } catch {
        status.textContent = 'The catalog could not be loaded. Browse it on GitHub below.';
    }
}

loadCatalog();

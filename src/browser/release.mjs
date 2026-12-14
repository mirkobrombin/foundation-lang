import { ApplyRelease } from './release.fn';

let assets = new Map();

export function fetchRelease() {
    fetch('https://api.github.com/repos/mirkobrombin/foundation-lang/releases/latest')
        .then(response => response.ok ? response.json() : null)
        .then(release => {
            if (!release || typeof release.tag_name !== 'string' || !Array.isArray(release.assets)) return;
            assets = new Map(release.assets.map(({ name, browser_download_url }) => [name, browser_download_url]));
            ApplyRelease(release.tag_name, release.draft === false, release.prerelease === false);
        })
        .catch(() => {});
}

export function assetURL(name) {
    return assets.get(name) ?? '';
}

export function stableTag(tag) {
    return /^v\d+\.\d+\.\d+$/.test(tag);
}

export function versionOf(tag) {
    return tag.slice(1);
}

export function referenceURL(path, tag) {
    const slash = path.indexOf('/');
    return path.slice(0, slash + 1) + tag + '/' + path.slice(slash + 1);
}

(() => {
    const repository = 'https://github.com/mirkobrombin/foundation-lang';
    const versions = document.querySelectorAll('[data-sdk-version]');
    const downloads = [...document.querySelectorAll('[data-sdk-asset]')];
    const releases = document.querySelectorAll('[data-sdk-release]');
    const references = document.querySelectorAll('[data-sdk-ref]');
    if (!versions.length && !references.length) return;

    async function update() {
        const response = await fetch('https://api.github.com/repos/mirkobrombin/foundation-lang/releases/latest');
        if (!response.ok) return;
        const release = await response.json();
        const tag = release?.tag_name;
        if (typeof tag !== 'string' || !/^v\d+\.\d+\.\d+$/.test(tag) ||
            release.draft !== false || release.prerelease !== false || !Array.isArray(release.assets)) return;

        const assets = new Map(release.assets.map(({ name, browser_download_url }) => [name, browser_download_url]));
        const version = tag.slice(1);
        const urls = downloads.map(link => {
            const name = 'foundation-' + version + '-' + link.dataset.sdkAsset;
            const url = repository + '/releases/download/' + tag + '/' + name;
            return assets.get(name) === url && assets.get(name + '.sha256') === url + '.sha256' ? url : null;
        });
        if (urls.some(url => url === null)) return;

        for (const element of versions) element.textContent = version;
        downloads.forEach((link, index) => { link.href = urls[index]; });
        for (const link of releases) link.href = repository + '/releases/tag/' + tag;
        for (const link of references) {
            const [kind, ...path] = link.dataset.sdkRef.split('/');
            link.href = repository + '/' + kind + '/' + tag + '/' + path.join('/');
        }
    }

    update().catch(() => {});
})();

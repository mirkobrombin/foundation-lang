const icons = {
    fn: '/assets/foundation.svg',
    ts: '/assets/languages/typescript.svg',
    tsx: '/assets/languages/typescript.svg',
    js: '/assets/languages/javascript.svg',
    mjs: '/assets/languages/javascript.svg',
    html: '/assets/languages/html5.svg',
    css: '/assets/languages/css3.svg',
    json: '/assets/languages/json.svg',
    md: '/assets/languages/markdown.svg',
    go: '/assets/go-gopher.svg',
    rs: '/assets/languages/rust.svg',
    py: '/assets/languages/python.svg',
    astro: '/assets/frameworks/astro-dark.svg',
    vue: '/assets/frameworks/vue.svg',
    svelte: '/assets/frameworks/svelte.svg',
};

export function fileIcon(name) {
    return icons[name.split('.').at(-1)];
}

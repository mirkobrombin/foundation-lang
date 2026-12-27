import { execFileSync } from 'node:child_process';
import { mkdirSync, existsSync } from 'node:fs';
import { join } from 'node:path';
import { createSatteriMarkdownProcessor } from '@astrojs/markdown-satteri';
import javascriptWebGuide from './reference/javascript-web.md?raw';
import { origin, repository, sdkVersion, sdkPath } from './site.mjs';

const tag = 'v' + sdkVersion;
const ref = 'refs/tags/' + tag;
const cache = join(process.cwd(), 'node_modules/.cache/foundation-docs', tag);
function git(dir, ...args) {
    return execFileSync('git', ['-C', dir, ...args], { encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] });
}

function sourceTree() {
    try {
        git('.', 'cat-file', '-e', ref + ':docs');
        return '.';
    } catch {
        if (!existsSync(join(cache, 'HEAD'))) {
            mkdirSync(cache, { recursive: true });
            git(cache, 'init', '--bare');
        }
        if (!git(cache, 'tag', '--list', tag).trim()) {
            git(cache, 'fetch', '--depth=1', '--no-tags', repository + '.git', ref + ':' + ref);
        }
        return cache;
    }
}

export const groups = {
    '': 'Documentation',
    stdlib: 'Standard library',
    framework: 'Application framework',
    migrations: 'Migration guides',
    proposals: 'Language proposals',
};

export function docsPath(file) {
    return '/' + file.replace(/\.md$/, '').replace(/\/README$/, '').replace(/\/$/, '') + '/';
}

function resolveLink(file, href) {
    const url = new URL(href, origin + '/' + file);
    if (url.origin !== origin) return href;
    if (url.pathname.startsWith('/docs/')) return docsPath(url.pathname.slice(1)) + url.hash;
    if (url.pathname === '/packages.html') return '/packages/' + url.hash;
    return sdkPath('blob', url.pathname) + url.hash;
}

async function load() {
    const dir = sourceTree();
    const files = git(dir, 'ls-tree', '-r', '--name-only', ref, 'docs').trim().split('\n');
    const renderer = await createSatteriMarkdownProcessor({ syntaxHighlight: false });
    const pages = {};
    for (const [group, title] of Object.entries(groups)) {
        const path = docsPath('docs/' + group);
        pages[path] = { path, group, title, description: title + ' for Foundation SDK ' + sdkVersion + '.' };
    }
    for (const file of files.filter(path => path.endsWith('.md'))) {
        const markdown = git(dir, 'show', ref + ':' + file);
        const { code, metadata } = await renderer.render(markdown);
        const path = docsPath(file);
        const group = file.split('/').length === 3 ? file.split('/')[1] : '';
        const title = metadata.headings.find(item => item.depth === 1)?.text || file.split('/').pop().slice(0, -3);
        const body = code.replace(/href="([^"]+)"/g, (_, href) => 'href="' + resolveLink(file, href) + '"');
        const headings = metadata.headings.filter(item => item.depth === 2);
        const description = title + ' · Foundation SDK ' + sdkVersion + ' · ' + (groups[group] || groups['']);
        pages[path] = { path, group, title, description, file, body, headings };
    }
    const guidePath = '/docs/javascript-web/';
    const guideFile = 'src/reference/javascript-web.md';
    const guide = await renderer.render(javascriptWebGuide);
    pages[guidePath] = {
        path: guidePath,
        group: '',
        title: 'Build for JavaScript with Foundation',
        description: 'Set up Foundation in Vite or Astro, call JavaScript, and debug Foundation source.',
        file: guideFile,
        source: repository + '/blob/website/' + guideFile,
        body: guide.code,
        headings: guide.metadata.headings.filter(item => item.depth === 2),
    };
    return pages;
}

export const docs = await load();

/** The writing guide of this SDK, without its header. Releases before it have none. */
export function writingGuide() {
    try {
        const text = git(sourceTree(), 'show', ref + ':skills/foundation/SKILL.md').replace(/^---\n[\s\S]*?\n---\n/, '');
        return text.includes('# Writing Foundation') ? text.trim() : '';
    } catch {
        return '';
    }
}

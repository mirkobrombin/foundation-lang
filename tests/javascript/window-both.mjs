// The pages of a project of tests/projects, as HTML and on the canvas of the page that was built in a
// folder, for a test that does the same with both.
import { execFileSync } from 'node:child_process';
import { mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = fileURLToPath(new URL('../../', import.meta.url));

export async function pagesOf(project, folder, compiler, { width, height, mount = 'Mount' }) {
    const work = await mkdtemp(join(tmpdir(), 'window-both-'));
    const source = await readFile(join(root, 'tests/projects', project, 'src/app.fn'), 'utf8');
    await writeFile(join(work, 'app.fn'), source.replace(/^package .*\n/, '') + `\nfn Show() void {\n    ui.${mount}<app>("#app", newApp(), draw)\n}\n`);
    execFileSync(compiler, ['emit-js', join(work, 'app.fn'), '-o', join(work, 'app.mjs')], { stdio: ['ignore', 'pipe', 'inherit'] });
    const script = (await readFile(join(work, 'app.mjs'), 'utf8')).replace(/(['"])@foundation\/browser\1/, "'./browser.mjs'");
    await rm(work, { recursive: true });
    return {
        html: async (name) => ({
            'index.html': '<!doctype html><meta charset="utf-8"><link rel="stylesheet" href="ui.css"><button id="before">Before</button>' +
                `<div id="app" style="width:${width}px"></div><button id="after">After</button><script type="module">import { Show } from "./app.mjs"; Show();</script>`,
            'app.mjs': script,
        })[name] ?? readFile(join(root, 'runtime/js', name)),
        canvas: async (name) => (name === 'index.html' ? '<!doctype html><meta charset="utf-8"><button id="before">Before</button>' +
            `<div style="position:relative"><canvas style="display:block;width:${width}px;height:${height}px"></canvas></div><button id="after">After</button>` +
            '<script type="module">import { show } from "./window.mjs"; await show(document.querySelector("canvas"), "program.wasm");</script>'
            : readFile(join(folder, name))),
    };
}

// Reads until the value is the wanted one: the canvas of a program can change with the next picture,
// and a computer without a graphics card can need half a second for each of them.
export async function until(what, read, wanted) {
    let found;
    for (let turn = 0; turn < 800; turn++) {
        found = await read();
        if (found === wanted) return;
        await new Promise((done) => setTimeout(done, 25));
    }
    throw new Error(`${what}: ${JSON.stringify(found)} and not ${JSON.stringify(wanted)}`);
}

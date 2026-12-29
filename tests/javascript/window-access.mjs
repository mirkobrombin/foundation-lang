// usage: node window-access.mjs BROWSER PAGE FOUNDATIONC
// Uses tests/projects/ui-access with nothing but the keyboard, as HTML and on the canvas of the page
// that was built in the folder PAGE. Both have to do the same, and a screen reader has to find the
// same components in them. Exits with 77 when the browser does not start.
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { start } from './chromium.mjs';

const [browser, folder, compiler] = process.argv.slice(2);
const root = fileURLToPath(new URL('../../', import.meta.url));
const work = await mkdtemp(join(tmpdir(), 'window-access-'));
const source = await readFile(join(root, 'tests/projects/ui-access/src/app.fn'), 'utf8');
await writeFile(join(work, 'app.fn'), source.replace(/^package .*\n/, '') + '\nfn Show() void {\n    ui.Mount<app>("#app", newApp(), draw)\n}\n');
execFileSync(compiler, ['emit-js', join(work, 'app.fn'), '-o', join(work, 'app.mjs')], { stdio: ['ignore', 'pipe', 'inherit'] });
const script = (await readFile(join(work, 'app.mjs'), 'utf8')).replace(/(['"])@foundation\/browser\1/, "'./browser.mjs'");
await rm(work, { recursive: true });

const pages = {
    html: async (name) => ({
        'index.html': '<!doctype html><meta charset="utf-8"><link rel="stylesheet" href="ui.css"><button id="before">Before</button>' +
            '<div id="app" style="width:560px"></div><button id="after">After</button><script type="module">import { Show } from "./app.mjs"; Show();</script>',
        'app.mjs': script,
    })[name] ?? readFile(join(root, 'runtime/js', name)),
    canvas: async (name) => (name === 'index.html' ? '<!doctype html><meta charset="utf-8"><button id="before">Before</button>' +
        '<div style="position:relative"><canvas style="display:block;width:560px;height:1100px"></canvas></div><button id="after">After</button>' +
        '<script type="module">import { show } from "./window.mjs"; await show(document.querySelector("canvas"), "program.wasm");</script>'
        : readFile(join(folder, name))),
};

// The keys, what the program then says, and where the keyboard is.
const steps = [
    ['Tab', '', 'Buy', 'nothing'], ['Enter', '', 'Buy', 'bought'],
    ['Tab', '', 'Gift', 'bought'], [' ', '', 'Gift', 'gift true'], ['Enter', '', 'Gift', 'gift false'],
    ['Tab', '', 'Fast', 'gift false'], [' ', '', 'Fast', 'fast true'],
    ['Tab', '', 'Share', 'fast true'], ['ArrowRight', '', 'Share', 'share 51'], ['PageUp', '', 'Share', 'share 61'],
    ['Home', '', 'Share', 'share 0'], ['End', '', 'Share', 'share 100'],
    ['Tab', '', 'Name', 'share 100'], ['x', '', 'Name', 'name x'], ['z', 'c', 'Name', 'name Ada'],
    ['Tab', '', 'Note', 'name Ada'], ['Enter', '', 'Note', 'note'],
    ['Tab', '', 'Middle', 'note'], ['ArrowRight', '', 'Large', 'size 2'], ['ArrowDown', '', 'Small', 'size 0'],
    ['Tab', '', 'Days', 'size 0'],
    ['Tab', '', '12', 'size 0'], ['ArrowDown', '', '19', 'size 0'], ['ArrowLeft', '', '18', 'size 0'], ['Enter', '', '18', 'day 18'],
    ['Tab', 's', 'Days', 'day 18'], ['ArrowRight', '', 'Sales', 'page 1'],
    ['Tab', '', 'May, 3', 'page 1'], ['End', '', 'July, 4', 'bar 2'],
    ['Tab', '', 'Month', 'bar 2'], ['Enter', '', 'Month', 'by month'], ['Tab', '', 'Sold', 'by month'], [' ', '', 'Sold', 'by number'],
    ['Tab', '', 'More', 'by number'], ['ArrowDown', '', 'Copy', 'by number'], ['p', '', 'Paste', 'by number'], ['p', '', 'Print', 'by number'],
    ['Enter', '', 'More', 'command 2'], [' ', '', 'Copy', 'command 2'], ['Escape', '', 'More', 'command 2'],
    ['ArrowUp', '', 'Print', 'command 2'], ['Tab', '', 'First', 'command 2'],
    ['Enter', '', 'First', 'first'], ['ArrowDown', '', 'Second', 'first'], [' ', '', 'Second', 'second'],
    ['Tab', '', 'Delete', 'second'], ['Enter', '', 'Delete', 'second'], ['hold', '', 'Delete', 'deleted'],
    ['Tab', '', 'Ask', 'deleted'], ['Enter', '', 'Yes', 'deleted'], ['Tab', '', 'No', 'deleted'], ['Tab', '', 'Yes', 'deleted'],
    ['Tab', 's', 'No', 'deleted'], ['Escape', '', 'Ask', 'deleted'], ['Enter', '', 'Yes', 'deleted'], ['Enter', '', 'Ask', 'said yes'],
];
const trees = {};
let finished;
for (const [kind, read] of Object.entries(pages)) {
    const { ask, evaluate, press, finish, errors } = await start(browser, { read, width: 720, height: 1200, still: true });
    finished = finish;
    const said = () => evaluate(`document.querySelector('[role="status"], output')?.textContent ?? ''`);
    const focused = () => evaluate(`(() => {
        const at = document.activeElement;
        return at.getAttribute('aria-label') || at.firstChild?.textContent || at.localName;
    })()`);
    // The program answers at once, and a drawing of the canvas can come with the next picture.
    const wait = async (what, read, wanted) => {
        let found;
        for (let turn = 0; turn < 60; turn++) {
            found = await read();
            if (found === wanted) return;
            await new Promise((done) => setTimeout(done, 25));
        }
        assert.equal(found, wanted, what);
    };
    // The components as the browser gives them to a screen reader, each one before those in it. With a
    // dialog open, only what is in it.
    const tree = async () => {
        const { nodes } = await ask('Accessibility.getFullAXTree');
        const named = new Map(nodes.map((node) => [node.nodeId, node]));
        const skipped = ['none', 'generic', 'RootWebArea', 'InlineTextBox', 'StaticText', 'LineBreak', 'Canvas', 'application', 'paragraph', 'rowgroup'];
        const kept = ['checked', 'pressed', 'selected', 'expanded', 'hasPopup', 'modal', 'multiline', 'valuemin', 'valuemax', 'level'];
        const walk = (node, depth) => {
            const role = node.role?.value, name = node.name?.value ?? '';
            const shown = !node.ignored && !skipped.includes(role) && !(role === 'button' && ['Before', 'After'].includes(name));
            const states = (node.properties ?? []).filter(({ name }) => kept.includes(name)).map(({ name, value }) => `${name}=${value.value}`).sort();
            const line = ['  '.repeat(depth) + role, name, role === 'button' ? '' : node.value?.value ?? '', ...states].join(' | ');
            const inside = (node.childIds ?? []).map((id) => named.get(id)).filter(Boolean).flatMap((child) => walk(child, depth + shown));
            return shown ? [line, ...inside] : inside;
        };
        const dialog = nodes.find((node) => node.role?.value === 'dialog' && !node.ignored);
        return walk(dialog ?? nodes[0], 0);
    };
    try {
        await ask('Accessibility.enable');
        await wait(`${kind} starts`, said, 'Last: nothing');
        await evaluate(`document.getElementById('before').focus()`);
        trees[kind] = [await tree()];
        for (const [key, held, name, words] of steps) {
            if (key === 'hold') {
                await ask('Input.dispatchKeyEvent', { type: 'rawKeyDown', key: ' ', code: 'Space', windowsVirtualKeyCode: 32 });
                await new Promise((done) => setTimeout(done, 1200));
                await ask('Input.dispatchKeyEvent', { type: 'keyUp', key: ' ', code: 'Space', windowsVirtualKeyCode: 32 });
            } else await press(key, held);
            const step = `${kind}: ${held}${key} to ${name}`;
            // On the canvas nothing is there besides a dialog that is open.
            if (!['Yes', 'No'].includes(name)) await wait(step + ', what the program says', said, 'Last: ' + words);
            await wait(step + ', where the keyboard is', focused, name);
            if (['Paste', 'Yes', 'Sold'].includes(name)) trees[kind].push(await tree());
        }
        // The keyboard leaves the program at both ends.
        await press('Tab');
        await wait(`${kind}: Tab leaves`, focused, 'After');
        await press('Tab', 's');
        await wait(`${kind}: Shift and Tab come back`, focused, 'Ask');
        for (let turn = 0; turn < 40 && await focused() !== 'Buy'; turn++) await press('Tab', 's');
        await press('Tab', 's');
        await wait(`${kind}: Shift and Tab leave`, focused, 'Before');
        assert.deepEqual(errors, []);
    } catch (error) {
        await finish(1, String(error));
    }
    if (kind === 'html') await finish(null, 'the page of elements is ok');
}
try {
    assert.deepEqual(trees.canvas, trees.html, 'a screen reader finds the same');
} catch (error) {
    await finished(1, String(error));
}
await finished(0, `${steps.length} steps and ${trees.html.length} trees are the same, access ok`);

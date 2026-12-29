// usage: node window-tools.mjs BROWSER PAGE FOUNDATIONC
// Uses the tools next to tests/projects/ui-tools, as HTML and on the canvas of the page that was built
// in the folder PAGE. Exits with 77 when the browser does not start.
import assert from 'node:assert/strict';
import { start } from './chromium.mjs';
import { pagesOf, until } from './window-both.mjs';

const [browser, folder, compiler] = process.argv.slice(2);
const pages = await pagesOf('ui-tools', folder, compiler, { width: 1000, height: 1200, mount: 'MountWithTools' });
let finished;
for (const [kind, read] of Object.entries(pages)) {
    const { ask, evaluate, press, finish, errors } = await start(browser, { read, width: 1000, height: 1300, still: true });
    finished = finish;
    const words = () => evaluate(`[...document.querySelectorAll('#app *, canvas ~ * *')].map((one) =>
        one.children.length ? '' : /^(input|textarea)$/.test(one.localName) ? one.value : (one.textContent || one.getAttribute('aria-label') || '')).join('|')`);
    const shows = (what, value, there = true) => until(`${kind}: ${what}`, async () => (await words()).includes(value), there);
    // The middle of the first component with this name, or of the last one.
    const place = async (name, last) => {
        const read = `(() => {
            let found;
            for (const one of document.querySelectorAll('#app *, canvas ~ * *')) {
                const box = one.getBoundingClientRect();
                const words = one.getAttribute('aria-label') ?? one.firstChild?.data ?? one.getAttribute('data-name');
                if (words === ${JSON.stringify(name)} && box.width > 0) {
                    found = [box.x + box.width / 2, box.y + box.height / 2];
                    if (!${last}) break;
                }
            }
            return found;
        })()`;
        for (let turn = 0; turn < 60; turn++) {
            const found = await evaluate(read);
            if (found) return found;
            await new Promise((done) => setTimeout(done, 25));
        }
        throw new Error(`${kind}: there is no ${name}`);
    };
    const click = async (name, last = false) => {
        const [x, y] = await place(name, last);
        for (const type of ['mouseMoved', 'mousePressed', 'mouseReleased']) {
            await ask('Input.dispatchMouseEvent', { type, x, y, button: type === 'mouseMoved' ? 'none' : 'left', buttons: type === 'mousePressed' ? 1 : 0, clickCount: 1 });
        }
    };
    try {
        await shows('it starts', 'Cakes: 1');
        await click('Choose on the program');
        await shows('it waits for a press', 'Press a part of the program');
        await click('Add one');
        await shows('the kind of the part', '#C10052');
        await shows('the part is only chosen', 'Cakes: 1');
        await click('Add one');
        await shows('the program works again', 'Cakes: 2');
        await click('Look');
        await click('Accent', true);
        await press('a', 'c');
        await ask('Input.insertText', { text: '#0B66C3' });
        await shows('the look as text', 'accent #0B66C3');
        await click('Undo all');
        await shows('the look of the program', 'accent #C10052');
        await click('Add one');
        await press('F9');
        await shows('the tools are closed', 'Undo all', false);
        await press('F9');
        await shows('the tools are open', 'Undo all');
        assert.deepEqual(errors, []);
    } catch (error) {
        await finish(1, `${error}\n${await words()}`);
    }
    if (kind === 'html') await finish(null, 'the page of elements is ok');
}
await finished(0, 'tools ok');

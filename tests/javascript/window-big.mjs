// usage: node window-big.mjs BROWSER PAGE FOUNDATIONC
// Uses tests/projects/ui-big with the wheel, the pointer, a finger and the keyboard, as HTML and on the
// canvas of the page that was built in the folder PAGE. Both have to do the same. Exits with 77 when the
// browser does not start.
import assert from 'node:assert/strict';
import { start } from './chromium.mjs';
import { pagesOf, until } from './window-both.mjs';

const [browser, folder, compiler] = process.argv.slice(2);
const pages = await pagesOf('ui-big', folder, compiler, { width: 900, height: 820 });
let finished;
for (const [kind, read] of Object.entries(pages)) {
    const { ask, evaluate, press, finish, errors } = await start(browser, { read, width: 940, height: 900, still: true });
    finished = finish;
    const said = () => evaluate(`document.querySelector('[role="status"], output')?.textContent ?? ''`);
    const written = () => evaluate(`document.querySelector('textarea')?.value ?? ''`);
    // The middle of a component, by its name or by the text that it begins with.
    const place = async (name) => {
        const read = `(() => {
            for (const one of document.querySelectorAll('#app *, canvas ~ * *')) {
                const box = one.getBoundingClientRect();
                const words = one.getAttribute('aria-label') ?? one.firstChild?.data ?? one.getAttribute('data-name');
                if (words === ${JSON.stringify(name)} && box.width > 0) return [box.x + box.width / 2, box.y + box.height / 2];
            }
        })()`;
        for (let turn = 0; turn < 60; turn++) {
            const found = await evaluate(read);
            if (found) return found;
            await new Promise((done) => setTimeout(done, 25));
        }
        throw new Error(`${kind}: there is no ${name}`);
    };
    const mouse = (type, [x, y], more = {}) => ask('Input.dispatchMouseEvent', { type, x, y, button: 'left', buttons: type === 'mouseReleased' ? 0 : 1, clickCount: 1, ...more });
    const click = async (at) => {
        await mouse('mouseMoved', at, { button: 'none', buttons: 0 });
        await mouse('mousePressed', at);
        await mouse('mouseReleased', at);
    };
    const wheel = (at, deltaY) => mouse('mouseWheel', at, { button: 'none', buttons: 0, deltaX: 0, deltaY });
    const says = (what, words) => until(`${kind}: ${what}`, said, words);
    try {
        await says('it starts', 'nothing');
        // The line under the middle, and the one there after the wheel has gone 24 rows down.
        const middle = await place('Files'), files = [middle[0], middle[1] + 10];
        await until(`${kind}: the wheel moves the list`, async () => {
            await click(files);
            return said();
        }, 'file 3');
        await wheel(files, 41.6 * 24);
        await new Promise((done) => setTimeout(done, 300));
        await click(files);
        await says('the wheel', 'file 27');
        await press('ArrowDown');
        await press('Enter');
        await says('the keyboard goes on from there', 'file 28');
        await press('End');
        await press('Enter');
        await says('the last line', 'file 99999');
        // A finger moves the list back by about four rows, and not the page. The browser does it for HTML.
        if (kind === 'canvas') {
            await ask('Emulation.setTouchEmulationEnabled', { enabled: true });
            const finger = (type, y) => ask('Input.dispatchTouchEvent', { type, touchPoints: y === undefined ? [] : [{ x: files[0], y }] });
            await finger('touchStart', middle[1] - 80);
            for (let step = 1; step <= 17; step++) await finger('touchMove', middle[1] - 80 + step * 10);
            await new Promise((done) => setTimeout(done, 200));
            await finger('touchEnd');
            await ask('Emulation.setTouchEmulationEnabled', { enabled: false });
            await new Promise((done) => setTimeout(done, 300));
            await click(files);
            await new Promise((done) => setTimeout(done, 100));
            const line = Number((await said()).replace('file ', ''));
            assert(line >= 99991 && line <= 99994, `a finger moved the list to ${line}`);
            assert.equal(await evaluate('scrollY'), 0);
        }
        await click(await place('Seats'));
        await says('the head of a column', 'sorted by Seats');
        await click(await place('Pictures'));
        await says('a branch of the tree', 'folder Pictures');
        await place('Pictures two');
        await click(await place('Apr, 61'));
        await says('a point of the chart', 'month 3');
        // From one card to the other with the pointer, and back with the keyboard.
        const [from, to] = [await place('Print'), await place('Done')];
        await mouse('mouseMoved', from, { button: 'none', buttons: 0 });
        await mouse('mousePressed', from);
        await mouse('mouseMoved', [from[0] + 20, from[1]]);
        await mouse('mouseMoved', to);
        await mouse('mouseReleased', to);
        await says('dragging', 'Print to Done');
        await click(await place('Print'));
        await says('a press does not drag', 'pressed Print');
        await press('ArrowUp', 'a');
        await says('dragging with the keyboard', 'Print to To do');
        // Three lines at the end of the program. What opens a block puts the next line further in.
        const code = await place('Program');
        await click(code);
        await press('a', 'c');
        await press('End', 'c');
        for (const key of 'if a {') await press(key);
        await press('Enter');
        await press('b');
        const program = '// Says hello.\nfn main() i32 {\n    const many = 3\n    for turn in 0..many {\n        print("hello")\n    }\n    0\n}\n';
        await until(`${kind}: the program`, written, program + 'if a {\n    b');
        await press('Tab', 's');
        await until(`${kind}: a line goes back`, written, program + 'if a {\nb');
        await press('z', 'c');
        await until(`${kind}: undo`, written, program + 'if a {\n    b');
        assert.deepEqual(errors, []);
    } catch (error) {
        await finish(1, String(error));
    }
    if (kind === 'html') await finish(null, 'the page of elements is ok');
}
await finished(0, 'big components ok');

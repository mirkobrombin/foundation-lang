// usage: node window-access.mjs BROWSER PAGE FOUNDATIONC
// Uses tests/projects/ui-access with nothing but the keyboard, as HTML and on the canvas of the page
// that was built in the folder PAGE. Both have to do the same, and a screen reader has to find the
// same components in them. Exits with 77 when the browser does not start.
import assert from 'node:assert/strict';
import { start } from './chromium.mjs';
import { pagesOf, until as wait } from './window-both.mjs';

const [browser, folder, compiler] = process.argv.slice(2);
const pages = await pagesOf('ui-access', folder, compiler, { width: 560, height: 1300 });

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
    // A list, a table and a tree have one place for Tab, and the arrows go between their rows.
    ['Tab', 's', 'Delete', 'said yes'], ['Tab', 's', 'Second', 'said yes'], ['Tab', 's', 'First', 'said yes'], ['Tab', 's', 'More', 'said yes'], ['Tab', 's', 'Sold', 'said yes'],
    ['Tab', 's', 'Month', 'said yes'], ['Tab', 's', 'July, 4', 'said yes'], ['Tab', 's', 'Sales', 'said yes'], ['ArrowRight', '', 'Files', 'page 2'],
    ['Tab', '', 'Letter 0', 'page 2'], ['ArrowDown', '', 'Letter 1', 'page 2'], ['ArrowDown', '', 'Letter 2', 'page 2'], ['Enter', '', 'Letter 2', 'letter 2'],
    ['End', '', 'Letter 999', 'letter 2'], [' ', '', 'Letter 999', 'letter 999'], ['Home', '', 'Letter 0', 'letter 999'], ['PageDown', '', 'Letter 2', 'letter 999'],
    ['Tab', '', 'City 0', 'letter 999'], ['ArrowDown', '', 'City 1', 'letter 999'], ['Enter', '', 'City 1', 'flight 1'],
    ['Tab', '', 'City', 'flight 1'], ['Tab', '', 'Gate', 'flight 1'], ['Enter', '', 'Gate', 'by gate'],
    ['Tab', '', 'Source', 'by gate'], ['ArrowRight', '', 'Source', 'source'], ['ArrowRight', '', 'Source one', 'source'], ['Enter', '', 'Source one', 'source one'],
    ['ArrowLeft', '', 'Source', 'source one'], ['End', '', 'Letters', 'source one'], ['Enter', '', 'Letters', 'letters'], ['Tab', '', 'More', 'letters'],
    ['Tab', '', 'First', 'letters'], ['Tab', '', 'Second', 'letters'], ['Tab', '', 'Delete', 'letters'], ['Tab', '', 'Ask', 'letters'],
];
const trees = {};
let finished;
for (const [kind, read] of Object.entries(pages)) {
    const { ask, evaluate, press, finish, errors } = await start(browser, { read, width: 720, height: 1400, still: true });
    finished = finish;
    const said = () => evaluate(`document.querySelector('[role="status"], output')?.textContent ?? ''`);
    const focused = () => evaluate(`(() => {
        const own = document.activeElement, at = document.getElementById(own.getAttribute('aria-activedescendant')) ?? own;
        return at.getAttribute('aria-label') || at.firstChild?.textContent || at.localName;
    })()`);
    // The components as the browser gives them to a screen reader, each one before those in it. With a
    // dialog open, only what is in it.
    const tree = async () => {
        const { nodes } = await ask('Accessibility.getFullAXTree');
        const named = new Map(nodes.map((node) => [node.nodeId, node]));
        const skipped = ['none', 'generic', 'RootWebArea', 'InlineTextBox', 'StaticText', 'LineBreak', 'Canvas', 'application', 'paragraph', 'rowgroup'];
        const kept = ['checked', 'pressed', 'selected', 'expanded', 'hasPopup', 'modal', 'multiline', 'valuemin', 'valuemax', 'level', 'posinset', 'setsize'];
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
                await wait(`${kind}: holding ${name}`, said, 'Last: ' + words);
                await ask('Input.dispatchKeyEvent', { type: 'keyUp', key: ' ', code: 'Space', windowsVirtualKeyCode: 32 });
            } else await press(key, held);
            const step = `${kind}: ${held}${key} to ${name}`;
            // On the canvas nothing is there besides a dialog that is open.
            if (!['Yes', 'No'].includes(name)) await wait(step + ', what the program says', said, 'Last: ' + words);
            await wait(step + ', where the keyboard is', focused, name);
            if (['Paste', 'Yes', 'Sold', 'Letter 999', 'City 1', 'Source one', 'Letters'].includes(name)) trees[kind].push(await tree());
        }
        // The keyboard leaves the program at both ends.
        await press('Tab');
        await wait(`${kind}: Tab leaves`, focused, 'After');
        await press('Tab', 's');
        await wait(`${kind}: Shift and Tab come back`, focused, 'Ask');
        for (let turn = 0; turn < 40 && await focused() !== 'Buy'; turn++) await press('Tab', 's');
        await press('Tab', 's');
        await wait(`${kind}: Shift and Tab leave`, focused, 'Before');
        // An open menu stays in the window: moved to the side, and above its button when it is at the end.
        if (kind === 'html') {
            const more = `[...document.querySelectorAll('#app button')].find((one) => one.firstChild?.data === 'More')`;
            await evaluate(`(() => {
                const box = ${more}.parentElement;
                box.style.cssText = 'position:fixed;right:0;bottom:0;z-index:9';
                ${more}.click();
            })()`);
            const where = `(() => {
                const menu = document.querySelector('.ui-menu:not([hidden])')?.getBoundingClientRect(), button = ${more}.getBoundingClientRect();
                return menu ? [menu.left >= 8, menu.right <= innerWidth - 8, menu.top >= 8, menu.bottom < button.top].join() : '';
            })()`;
            await wait('html: a menu in the corner', () => evaluate(where), 'true,true,true,true');
            // A finger that goes up on a slider scrolls the page and leaves the value alone.
            const slider = `document.querySelector('#app input[type="range"]')`;
            await evaluate(`document.body.style.paddingBottom = '2000px'; ${slider}.scrollIntoView({ block: 'center' })`);
            const [x, y, before, top] = await evaluate(`(() => {
                const box = ${slider}.getBoundingClientRect();
                return [box.x + box.width * (${slider}.value > 50 ? .2 : .8), box.y + box.height / 2, ${slider}.value, scrollY];
            })()`);
            await ask('Emulation.setTouchEmulationEnabled', { enabled: true });
            const finger = (type, ...touchPoints) => ask('Input.dispatchTouchEvent', { type, touchPoints });
            await finger('touchStart', { x, y });
            for (let step = 1; step <= 12; step++) await finger('touchMove', { x, y: y - step * 15 });
            await finger('touchEnd');
            await ask('Emulation.setTouchEmulationEnabled', { enabled: false });
            await wait('html: a finger scrolls the page', () => evaluate(`scrollY > ${top}`), true);
            await wait('html: the slider under the finger', () => evaluate(`${slider}.value`), before);
        }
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

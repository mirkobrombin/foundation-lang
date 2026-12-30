// usage: node window-number.mjs BROWSER PAGE FOUNDATIONC
// Uses the number, the color and the tip of tests/projects/ui-number, as HTML and on the canvas of the
// page that was built in the folder PAGE. Exits with 77 when the browser does not start.
import assert from 'node:assert/strict';
import { start } from './chromium.mjs';
import { pagesOf, until } from './window-both.mjs';

const [browser, folder, compiler] = process.argv.slice(2);
const pages = await pagesOf('ui-number', folder, compiler, { width: 460, height: 640 });
const tip = 'Puts another lamp with this color in the room';
let finished;
for (const [kind, read] of Object.entries(pages)) {
    const { ask, evaluate, press, finish, errors } = await start(browser, { read, width: 500, height: 760, still: true });
    finished = finish;
    // The components as elements: those of the page, or those over the canvas for a screen reader. The
    // field that somebody writes in on a canvas is another one.
    const find = (name) => `(() => {
        const all = [...document.querySelectorAll('#app *, canvas ~ *, canvas ~ * *')].filter((one) => one.getBoundingClientRect().width > 0);
        return all.find((one) => one.getAttribute('aria-label') === ${JSON.stringify(name)}) ?? all.find((one) => one.firstChild?.data === ${JSON.stringify(name)});
    })()`;
    const value = (name) => () => evaluate(`${find(name)}?.value ?? ''`);
    const place = async (name) => {
        const read = `(() => { const box = ${find(name)}?.getBoundingClientRect(); return box && [box.x + box.width / 2, box.y + box.height / 2]; })()`;
        await until(`${kind}: ${name} is there`, async () => Boolean(await evaluate(read)), true);
        return evaluate(read);
    };
    const mouse = (type, [x, y], held = type !== 'mouseReleased') => ask('Input.dispatchMouseEvent', { type, x, y, button: held ? 'left' : type === 'mouseReleased' ? 'left' : 'none', buttons: held ? 1 : 0, clickCount: 1 });
    const click = async (name) => {
        const at = await place(name);
        await mouse('mouseMoved', at, false);
        await mouse('mousePressed', at);
        await mouse('mouseReleased', at);
    };
    const is = (what, name, wanted) => until(`${kind}: ${what}`, value(name), wanted);
    try {
        await is('it starts', 'Height', '1.5');
        const at = await place('Height');
        await mouse('mouseMoved', at, false);
        await mouse('mousePressed', at);
        await mouse('mouseMoved', [at[0] + 21, at[1]]);
        await mouse('mouseMoved', [at[0] + 40, at[1]]);
        await mouse('mouseReleased', [at[0] + 40, at[1]]);
        await is('ten steps to the right', 'Height', '2.5');
        await click('Height');
        await ask('Input.insertText', { text: '3.2' });
        await is('written over the old one', 'Height', '3.2');
        await press('ArrowUp');
        await is('a step up', 'Height', '3.3');
        await press('ArrowDown', 's');
        await is('ten steps down', 'Height', '2.3');
        await click('Color #F47A20');
        await is('the parts of the color', 'Hue', '25');
        await press('Tab');
        await press('ArrowRight');
        await is('another one with the keyboard', 'Hue', '26');
        await is('its code', 'Code', '#F57C20');
        const help = `document.querySelector('[aria-description]')?.getAttribute('aria-description')`;
        assert.equal(await evaluate(help), tip, `${kind}: what a screen reader says`);
        await mouse('mouseMoved', await place('Add'), false);
        if (kind === 'html') {
            const shown = () => evaluate(`document.querySelector('.ui-tip')?.textContent ?? ''`);
            await until('html: the tip shows', shown, tip);
            await press('Escape');
            await until('html: Escape hides the tip', shown, '');
        }
        assert.deepEqual(errors, []);
    } catch (error) {
        await finish(1, `${error}`);
    }
    if (kind === 'html') await finish(null, 'the page of elements is ok');
}
await finished(0, 'numbers ok');

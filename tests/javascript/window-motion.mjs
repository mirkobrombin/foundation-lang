// usage: node window-motion.mjs BROWSER PAGE FOUNDATIONC
// Uses tests/projects/ui-motion as HTML and on the canvas of the page that was built in the folder PAGE.
// Both have to move what the program moves, and to do no work after it. Exits with 77 when the browser
// does not start.
import assert from 'node:assert/strict';
import { start } from './chromium.mjs';
import { pagesOf, until } from './window-both.mjs';

const [browser, folder, compiler] = process.argv.slice(2);
const pages = await pagesOf('ui-motion', folder, compiler, { width: 480, height: 520 });
// Counts the pictures and the pauses that a page asks for.
const before = `{ let asked = 0; const { requestAnimationFrame: frame, setTimeout: wait } = window;
    window.requestAnimationFrame = (call) => { ++asked; return frame.call(window, call); };
    window.setTimeout = (call, ...rest) => { ++asked; return wait.call(window, call, ...rest); };
    window.askedFor = () => asked; }`;
let finished;
for (const [kind, read] of Object.entries(pages)) {
    for (const still of [false, true]) {
        const { ask, evaluate, finish, errors } = await start(browser, { read, width: 520, height: 600, still, before });
        finished = finish;
        const share = () => evaluate(`document.querySelector('[role="progressbar"]')?.getAttribute('aria-valuenow') ?? ''`);
        const place = (name) => evaluate(`(() => {
            for (const one of document.querySelectorAll('#app *, canvas ~ * *')) {
                const box = one.getBoundingClientRect();
                const words = one.getAttribute('aria-label') ?? one.firstChild?.data ?? one.getAttribute('data-name');
                if (words === ${JSON.stringify(name)} && box.width > 0) return [box.x + box.width / 2, box.y + box.height / 2];
            }
        })()`);
        const click = async (name) => {
            const [x, y] = await place(name);
            for (const type of ['mouseMoved', 'mousePressed', 'mouseReleased']) {
                await ask('Input.dispatchMouseEvent', { type, x, y, button: type === 'mouseMoved' ? 'none' : 'left', buttons: type === 'mousePressed' ? 1 : 0, clickCount: 1 });
            }
        };
        const rest = (milliseconds) => new Promise((done) => setTimeout(done, milliseconds));
        const what = `${kind}${still ? ' without movement' : ''}`;
        try {
            await until(`${what}: it starts`, share, '10');
            await rest(600);
            const one = await evaluate('askedFor()');
            await click('Wave');
            await until(`${what}: the spring`, share, '90');
            await click('Burst');
            await click('Count 1');
            await until(`${what}: the button counts`, async () => Boolean(await place('Count 2')), true);
            await click('Turn');
            await until(`${what}: the first name goes to the end`, async () => {
                const [ada, grace] = [await place('Ada'), await place('Grace')];
                return Boolean(ada && grace) && ada[1] > grace[1];
            }, true);
            // A slow computer needs longer for the pictures of a movement, but they have to end.
            let two = await evaluate('askedFor()'), more = 1;
            for (let turn = 0; turn < 20 && more > 0; turn++) {
                await rest(1000);
                const now = await evaluate('askedFor()');
                [more, two] = [now - two, now];
            }
            assert.equal(more, 0, `${what}: a page that is still asks for nothing`);
            if (!still) assert(two - one > 5, `${what}: it moved with ${two - one} pictures`);
            assert.equal(await evaluate(`document.querySelectorAll('.ui-wave, .ui-was, body > i').length`), 0, `${what}: nothing is left`);
            assert.deepEqual(errors, []);
        } catch (error) {
            await finish(1, String(error));
        }
        if (kind === 'html' || !still) await finish(null, `${what}: ok`);
    }
}
await finished(0, 'motion ok');

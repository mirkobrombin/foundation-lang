import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const compiler = process.argv[2];
if (!compiler) throw new Error('usage: node ui.test.mjs FOUNDATIONC');
const here = dirname(fileURLToPath(import.meta.url));
const directory = mkdtempSync(join(tmpdir(), 'foundation-ui-'));

// The part of a page that the adapter uses.
class Element extends EventTarget {
    constructor(tag) {
        super();
        this.tag = this.localName = tag;
        this.attributes = new Map();
        this.childNodes = [];
        this.words = '';
        this.value = '';
        const properties = new Map(), names = new Set();
        this.style = { setProperty: (name, value) => properties.set(name, value), removeProperty: name => properties.delete(name), properties };
        this.classList = { add: name => names.add(name), remove: name => names.delete(name), contains: name => names.has(name) };
        const element = this;
        this.dataset = { get effect() { return element.attributes.get('data-effect'); } };
    }
    get firstElementChild() { return this.childNodes[0] ?? null; }
    get nextSibling() { return this.parentElement.childNodes[this.parentElement.childNodes.indexOf(this) + 1] ?? null; }
    set textContent(value) { this.childNodes = []; this.words = value; }
    setAttribute(name, value) { this.attributes.set(name, value); }
    removeAttribute(name) { this.attributes.delete(name); }
    replaceChildren(...children) { this.childNodes = []; for (const child of children) this.insertBefore(child, null); }
    insertBefore(child, next) {
        child.remove();
        const at = next ? this.childNodes.indexOf(next) : this.childNodes.length;
        assert.notEqual(at, -1);
        this.childNodes.splice(at, 0, child);
        child.parentElement = this;
    }
    remove() {
        const siblings = this.parentElement?.childNodes;
        if (siblings?.includes(this)) siblings.splice(siblings.indexOf(this), 1);
        this.parentElement = null;
    }
    contains(other) { return this === other || this.childNodes.some(child => child.contains(other)); }
    querySelectorAll() { return this.childNodes.flatMap(child => [child, ...child.querySelectorAll()]); }
    closest(selector) {
        if (this.tag === 'button' && (!selector.includes('hold') || this.dataset.effect === 'hold')) return this;
        return this.parentElement?.closest(selector) ?? null;
    }
    html() {
        const style = [...this.style.properties].map(([name, value]) => name + ':' + value).join(';');
        const attributes = [...this.attributes].concat(style ? [['style', style]] : []).sort(([left], [right]) => left < right ? -1 : 1);
        const open = '<' + this.tag + attributes.map(([name, value]) => ` ${name}="${escaped(value)}"`).join('') + '>';
        const words = this.tag === 'textarea' ? '\n' + this.value : this.words;
        return this.tag === 'input' ? open : open + escaped(words) + this.childNodes.map(child => child.html()).join('') + '</' + this.tag + '>';
    }
}

const escaped = text => text.replaceAll('&', '&amp;').replaceAll('<', '&lt;').replaceAll('>', '&gt;').replaceAll('"', '&quot;');
// The same HTML with attributes and style in one order.
const settled = html => html.replace(/<(\w+)((?: [\w-]+="[^"]*")+)>/g, (_, tag, all) => '<' + tag +
    all.match(/ [\w-]+="[^"]*"/g).map(item => item.replace(/style="([^"]*)"/, (_, style) => `style="${style.split(';').filter(Boolean).sort().join(';')}"`))
        .sort((left, right) => left.split('=')[0] < right.split('=')[0] ? -1 : 1).join('') + '>');

const places = { '#items': new Element('main'), '#order': new Element('main') };
const media = new EventTarget();
media.matches = false;
globalThis.document = Object.assign(new EventTarget(), {
    activeElement: null,
    createElement: tag => new Element(tag),
    querySelectorAll: selector => places[selector] ? [places[selector]] : [],
    querySelector: selector => places[selector] ?? null,
});
globalThis.window = Object.assign(new EventTarget(), { matchMedia: () => media });

const send = (root, target, type, more = {}) => {
    const event = Object.assign(new Event(type), more);
    Object.defineProperty(event, 'target', { value: target });
    root.dispatchEvent(event);
};
const find = (root, test) => root.querySelectorAll().find(test);
const labelled = (root, label) => find(root, item => item.words === label || item.attributes.get('aria-label') === label);

try {
    const output = join(directory, 'ui.mjs');
    execFileSync(compiler, ['emit-js', join(here, 'ui.fn'), '-o', output], { stdio: ['ignore', 'pipe', 'inherit'] });
    const adapter = pathToFileURL(join(here, '../../runtime/js/browser.mjs')).href;
    writeFileSync(output, readFileSync(output, 'utf8').replace(/(['"])@foundation\/browser\1/, JSON.stringify(adapter)));
    const app = await import(pathToFileURL(output).href);

    // Only the differences reach the page, and the page must still end up as a whole new drawing.
    app.MountItems();
    const items = places['#items'], view = items.firstElementChild;
    const pressed = [];
    let random = 7;
    for (let step = 0; step < 300; ++step) {
        random = random * 1103515245 % 2147483648 + 12345;
        const button = Math.floor(random / 64) % 11;
        const label = button === 10 ? 'next' : (button < 5 ? 'swap ' : 'hide ') + button % 5;
        const kept = find(view, item => item.words === 'item 2');
        send(view, labelled(view, label), 'click');
        await null;
        pressed.push(label);
        // The new drawing starts from the first press each time, so later steps check one in ten.
        if (step < 60 || step % 10 === 9) assert.equal(settled(items.childNodes[0].html()), settled(app.ItemsAfter(pressed)), 'after ' + pressed.join(', '));
        const now = find(view, item => item.words === 'item 2');
        if (kept && now) assert.equal(now, kept, 'an item with a key keeps its element');
    }

    app.MountOrder();
    const order = places['#order'].firstElementChild;
    assert.equal(settled(order.html()), settled(app.OrderHtml(false)));
    // A build without a page makes the same HTML.
    const alone = `import(${JSON.stringify(pathToFileURL(output).href)}).then(app => process.stdout.write(app.OrderHtml(false)))`;
    assert.equal(execFileSync(process.execPath, ['-e', alone], { encoding: 'utf8' }), app.OrderHtml(false));
    send(order, labelled(order, '+'), 'click');
    assert.ok(labelled(order, 'Buy for $24'));
    const field = labelled(order, 'Name');
    field.value = 'A';
    send(order, field, 'input');
    assert.ok(labelled(order, 'Hello A'));
    assert.equal(labelled(order, 'Name'), field);

    // A field with more lines keeps its text between its tags, and a key has the names of those held with it.
    const card = labelled(order, 'Card');
    assert.equal(card.value, 'one\ntwo');
    card.value = 'three\nfour';
    send(order, card, 'input');
    send(document, card, 'keydown', { key: 'x' });
    send(document, card, 'keydown', { key: 'x', ctrlKey: true });
    assert.equal(card.value, 'three\nfour');
    send(document, card, 'keydown', { key: 'X', ctrlKey: true, shiftKey: true });
    assert.equal(card.value, '');

    // Something that the page puts on an element stays there.
    const buy = labelled(order, 'Buy for $24');
    buy.style.setProperty('--x', '10px');
    send(order, buy, 'click');
    assert.equal(buy.style.properties.get('--x'), '10px');
    assert.equal(buy.style.properties.get('--height'), '64px');
    await new Promise(done => setTimeout(done, 1100));
    assert.equal(buy.style.properties.get('--height'), '48px');

    // The colors follow the system, and a second mount takes the place of the first.
    media.dispatchEvent(Object.assign(new Event('change'), { matches: true }));
    assert.equal(view.style.properties.get('--look-accent'), 'rgb(17 34 51)');
    media.dispatchEvent(Object.assign(new Event('change'), { matches: false }));
    assert.equal(view.style.properties.size, 0);
    app.MountOrder();
    assert.equal(places['#order'].childNodes.length, 1);
    assert.notEqual(places['#order'].firstElementChild, order);

    // Programs without a page do the same as natively, letter by letter.
    for (const name of ['ui-session', 'ui-writing', 'ui-keys', 'ui-long', 'ui-drag', 'ui-code', 'ui-spring', 'ui-tools', 'ui-number', 'ui-own', 'ui-again']) {
        const source = join(here, '../cases/accept', name), made = join(directory, `${name}.mjs`);
        execFileSync(compiler, ['emit-js', `${source}.fn`, '-o', made], { stdio: ['ignore', 'pipe', 'inherit'] });
        writeFileSync(made, readFileSync(made, 'utf8').replace(/(['"])@foundation\/browser\1/, JSON.stringify(adapter)));
        const log = console.log, lines = [];
        console.log = (line) => lines.push(`${line}\n`);
        try {
            const program = await import(pathToFileURL(made).href);
            await program.main([]);
        } finally {
            console.log = log;
        }
        assert.equal(lines.join(''), readFileSync(`${source}.out`, 'utf8'), name);
    }
    console.log('ui ok');
} finally {
    rmSync(directory, { recursive: true, force: true });
}

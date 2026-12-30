// Shows a Foundation UI program that was compiled to WebAssembly on a canvas, with WebGL 2.
import { frag, vert } from './shaders.mjs';

const kinds = {
    down: 2, move: 3, up: 4, wheel: 5, key: 7, changed: 8, theme: 9, leave: 10, drag: 11, extend: 12,
    active: 14, away: 15, write: 16, mark: 17, keyUp: 18, press: 19, focus: 20, value: 21,
};
const atlas = 1024, stride = 76, cursors = ['default', 'pointer', 'text', 'ew-resize'];
const encoder = new TextEncoder(), decoder = new TextDecoder();

function program(gl) {
    const linked = gl.createProgram();
    for (const [type, source] of [[gl.VERTEX_SHADER, vert], [gl.FRAGMENT_SHADER, frag]]) {
        const shader = gl.createShader(type);
        gl.shaderSource(shader, source);
        gl.compileShader(shader);
        if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(shader));
        gl.attachShader(linked, shader);
    }
    gl.linkProgram(linked);
    if (!gl.getProgramParameter(linked, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(linked));
    return linked;
}

function painter(canvas) {
    const gl = canvas.getContext('webgl2', { alpha: false, antialias: false });
    if (!gl) throw new Error('This browser has no WebGL 2.');
    const linked = program(gl);
    gl.useProgram(linked);
    gl.bindVertexArray(gl.createVertexArray());
    const shapes = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, shapes);
    for (let i = 0; i < 7; i++) {
        gl.enableVertexAttribArray(i);
        gl.vertexAttribDivisor(i, 1);
    }
    const draw = (first, count) => {
        if (count <= 0) return;
        for (let i = 0; i < 7; i++) {
            if (i < 4) gl.vertexAttribPointer(i, 4, gl.FLOAT, false, stride, first * stride + i * 16);
            else gl.vertexAttribPointer(i, 4, gl.UNSIGNED_BYTE, true, stride, first * stride + 64 + (i - 4) * 4);
        }
        gl.drawArraysInstanced(gl.TRIANGLES, 0, 6, count);
    };
    gl.bindTexture(gl.TEXTURE_2D, gl.createTexture());
    gl.texStorage2D(gl.TEXTURE_2D, 1, gl.R8, atlas, atlas);
    for (const side of [gl.TEXTURE_WRAP_S, gl.TEXTURE_WRAP_T]) gl.texParameteri(gl.TEXTURE_2D, side, gl.CLAMP_TO_EDGE);
    for (const size of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, size, gl.LINEAR);
    gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1);
    const target = gl.createBuffer();
    gl.bindBufferBase(gl.UNIFORM_BUFFER, 0, target);
    gl.uniformBlockBinding(linked, gl.getUniformBlockIndex(linked, 'Target'), 0);
    gl.enable(gl.BLEND);
    gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
    return (page) => {
        const memory = page.memory.buffer, count = page.count(), color = page.color(), letters = page.letters();
        if (letters) gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, atlas, atlas, gl.RED, gl.UNSIGNED_BYTE, new Uint8Array(memory, letters, atlas * atlas));
        gl.viewport(0, 0, canvas.width, canvas.height);
        gl.bufferData(gl.UNIFORM_BUFFER, new Float32Array([canvas.width, canvas.height, 0, 0]), gl.DYNAMIC_DRAW);
        gl.bufferData(gl.ARRAY_BUFFER, new Uint8Array(memory, page.shapes(), count * stride), gl.DYNAMIC_DRAW);
        gl.clearColor((color & 255) / 255, (color >> 8 & 255) / 255, (color >> 16 & 255) / 255, 1);
        gl.clear(gl.COLOR_BUFFER_BIT);
        // Each part of the shapes shows only in its own area, and the first ones everywhere.
        const parts = new Int32Array(memory, page.parts(), page.partCount() * 5);
        draw(0, parts.length ? parts[0] : count);
        for (let at = 0; at < parts.length; at += 5) {
            const [first, x, y, width, height] = parts.subarray(at, at + 5);
            if (width >= 0) {
                gl.enable(gl.SCISSOR_TEST);
                gl.scissor(x, canvas.height - y - height, width, height);
            }
            draw(first, (at + 5 < parts.length ? parts[at + 5] : count) - first);
            gl.disable(gl.SCISSOR_TEST);
        }
    };
}

// Writes what the fonts of the package cannot, with the fonts of the browser. The canvas of the program
// can ask for some of them in its CSS.
function writer(canvas, other) {
    const pen = document.createElement('canvas').getContext('2d', { willReadFrequently: true });
    const widths = new Map();
    let page, own, monoAsked, monoHere = false;
    const wordsAt = (from, size) => decoder.decode(new Uint8Array(page.memory.buffer, from, size));
    const fontOf = (size, weight, mono) => {
        own ??= getComputedStyle(canvas).fontFamily;
        if (mono) monoAsked ??= bringMono().catch((error) => console.error(error));
        const name = mono ? 'mono' : weight >= 600 ? 'heavy' : 'normal';
        return `${weight} ${size}px foundation-${name}, ${mono && !monoHere ? 'monospace, ' : ''}${own}`;
    };
    const ready = (font, left) => {
        pen.font = font;
        pen.direction = left ? 'rtl' : 'ltr';
        pen.textAlign = 'left';
        pen.fillStyle = '#fff';
        // Without this the letters go to whole pixels, and a line has another width when it is larger.
        pen.textRendering = 'geometricPrecision';
    };
    const measure = (from, size, height, weight, mono) => {
        const words = wordsAt(from, size), font = fontOf(height, weight, mono), key = font + words;
        let width = widths.get(key);
        if (width === undefined) {
            if (widths.size > 8192) widths.clear();
            ready(font, false);
            width = pen.measureText(words).width;
            widths.set(key, width);
        }
        return width;
    };
    const draw = (from, size, height, weight, mono, left, move, answer) => {
        const words = wordsAt(from, size), font = fontOf(height, weight, mono);
        ready(font, left);
        const box = pen.measureText(words);
        const x = Math.floor(move - box.actualBoundingBoxLeft) - 1, y = Math.floor(-box.actualBoundingBoxAscent) - 1;
        const width = Math.ceil(move + box.actualBoundingBoxRight) + 1 - x, high = Math.ceil(box.actualBoundingBoxDescent) + 1 - y;
        if (!(width > 2 && high > 2)) return 0;
        // Another size of the canvas clears it and what it was told.
        if (pen.canvas.width < width || pen.canvas.height < high) {
            pen.canvas.width = Math.max(pen.canvas.width, width);
            pen.canvas.height = Math.max(pen.canvas.height, high);
            ready(font, left);
        }
        pen.clearRect(0, 0, pen.canvas.width, pen.canvas.height);
        pen.fillText(words, move - x, -y);
        const pixels = pen.getImageData(0, 0, width, high).data;
        let colors = false;
        for (let at = 0; at < pixels.length && !colors; at += 4) {
            colors = pixels[at + 3] > 15 && Math.min(pixels[at], pixels[at + 1], pixels[at + 2]) < 230;
        }
        const count = width * high, bytes = page.room(colors ? count * 4 : count);
        if (!bytes) return 0;
        const to = new Uint8Array(page.memory.buffer, bytes, colors ? count * 4 : count);
        for (let at = 0; at < count; at++) {
            const alpha = pixels[at * 4 + 3];
            if (!colors) {
                to[at] = alpha;
                continue;
            }
            for (let part = 0; part < 3; part++) to[at * 4 + part] = Math.round(pixels[at * 4 + part] * alpha / 255);
            to[at * 4 + 3] = alpha;
        }
        new Float32Array(page.memory.buffer, answer, 5).set([width, high, x, y, colors ? 1 : 0]);
        return bytes;
    };
    const add = async (name, file) => {
        document.fonts.add(await new FontFace(`foundation-${name}`, file, { weight: '1 1000' }).load());
    };
    // Code has letters of one width. They are in a file beside this one, which comes with the first text
    // that needs them, and until then the browser writes that text with its own.
    const bringMono = async () => {
        const answer = await fetch(new URL('mono.ttf', import.meta.url));
        if (!answer.ok) throw new Error(`The page has no mono.ttf: ${answer.status}`);
        const file = new Uint8Array(await answer.arrayBuffer());
        await add('mono', file.slice());
        const to = page.monoRoom(file.length);
        if (!to) return;
        new Uint8Array(page.memory.buffer, to, file.length).set(file);
        monoHere = page.mono();
        other();
    };
    const mono = () => monoAsked;
    // The letters of the package are in the program, and a word can have some of them too.
    const open = async (program) => {
        page = program;
        await Promise.all(['normal', 'heavy'].map((name, at) =>
            add(name, new Uint8Array(page.memory.buffer, page.font(at), page.fontSize(at)).slice())));
        await document.fonts.ready;
    };
    const again = () => {
        own = undefined;
        widths.clear();
    };
    return { measure, draw, open, again, mono };
}

// The name of a key as the program knows it, such as "Control+Shift+z" or "Shift+ArrowLeft".
function keyName(event) {
    const { ctrlKey: control, altKey: alt, shiftKey: shift, metaKey: meta } = event;
    let { key } = event;
    const letter = [...key].length === 1, held = control || alt || meta;
    // The key AltGr writes letters, and Windows says that it is Control and Alt.
    if (letter && control && alt && event.getModifierState('AltGraph')) return key;
    // With another alphabet, a shortcut has the letter that is on the same key.
    if (letter && held) key = key > '~' && /^Key[A-Z]$/.test(event.code) ? event.code.slice(3).toLowerCase() : key.toLowerCase();
    const names = [['Control', control], ['Alt', alt], ['Shift', shift && (!letter || held)], ['Meta', meta]];
    return names.filter(([name, on]) => on && name !== key).map(([name]) => name + '+').join('') + key;
}

// The place in bytes of UTF-8 of a place in a text of the page, and the other way.
const toBytes = (words, at) => encoder.encode(words.slice(0, at)).length;
const fromBytes = (bytes, at) => decoder.decode(bytes.subarray(0, at)).length;

// The field where the browser writes: the keyboard of a phone, an input method and the clipboard need
// one. It has the text of the field of the program, stays over it, and nobody sees it.
function field(canvas, tell) {
    const box = document.createElement('textarea');
    box.tabIndex = -1;
    box.setAttribute('autocapitalize', 'sentences');
    box.setAttribute('aria-label', canvas.getAttribute('aria-label') ?? '');
    // A phone makes the page larger around a field with smaller letters.
    box.style.cssText = 'position:absolute;margin:0;padding:0;border:0;outline:0;opacity:0;resize:none;' +
        'overflow:hidden;white-space:pre;pointer-events:none;width:1px;font:16px sans-serif';
    let writes = 0, from = 0, composes = false, sent = '', held = false, touched = false;
    const state = () => `${box.selectionStart} ${box.selectionEnd} ${box.selectionDirection} ${box.value}`;
    const send = () => {
        const words = box.value, back = box.selectionDirection === 'backward';
        const [low, high] = [toBytes(words, box.selectionStart), toBytes(words, box.selectionEnd)];
        sent = state();
        tell(kinds.write, back ? low : high, back ? high : low, words);
    };
    box.addEventListener('compositionstart', () => {
        composes = true;
        from = toBytes(box.value, box.selectionStart);
    });
    box.addEventListener('compositionend', () => {
        composes = false;
        tell(kinds.mark, 0, 0);
        send();
    });
    box.addEventListener('beforeinput', (event) => {
        const goes = { historyUndo: 'Control+z', historyRedo: 'Control+y' }[event.inputType];
        const ends = event.inputType === 'insertLineBreak' && writes === 1;
        if (!goes && !ends) return;
        event.preventDefault();
        tell(kinds.key, 0, 0, goes ?? 'Enter');
    });
    box.addEventListener('input', (event) => {
        if (composes) tell(kinds.mark, from, from + encoder.encode(event.data ?? '').length);
        send();
    });
    // The keyboard of a phone can move the caret too.
    document.addEventListener('selectionchange', () => {
        if (document.activeElement === box && !composes && state() !== sent) send();
    });
    return {
        box,
        hold(on, touch) {
            held = on;
            touched = touch;
        },
        composes: () => composes,
        // Makes the field equal to that of the program after everything that happens.
        follow(page) {
            writes = page.writes();
            if (!writes) {
                if (document.activeElement === box) canvas.focus({ preventScroll: true });
                if (box.isConnected) box.remove();
                return;
            }
            if (!box.isConnected) canvas.after(box);
            box.style.left = `${canvas.offsetLeft + page.caretX()}px`;
            box.style.top = `${canvas.offsetTop + page.caretY()}px`;
            box.style.height = `${page.caretHeight()}px`;
            box.enterKeyHint = writes === 1 ? 'done' : 'enter';
            // The keyboard comes only when a finger goes up, because one that goes down can move the page.
            if (!held && document.activeElement !== box && (canvas === document.activeElement || document.activeElement?.closest('[data-reads]'))) {
                // The keyboard of a phone covers a part of the page, which moves to keep the caret in sight.
                box.focus({ preventScroll: !touched });
            }
            // An input method loses its text when the page changes the field.
            if (composes) return;
            const bytes = new Uint8Array(page.memory.buffer, page.value(), page.valueSize()), words = decoder.decode(bytes);
            const caret = fromBytes(bytes, page.caret()), anchor = fromBytes(bytes, page.anchor());
            if (box.value !== words) box.value = words;
            const [low, high, way] = caret < anchor ? [caret, anchor, 'backward'] : [anchor, caret, 'forward'];
            if (box.selectionStart !== low || box.selectionEnd !== high || box.selectionDirection === 'backward' !== (way === 'backward')) {
                box.setSelectionRange(low, high, way);
            }
            sent = state();
        },
    };
}

// What each kind of component is for a screen reader, in the order of ui.Reads: a tag and a role.
const reads = [
    ['div', 'application'], ['section', 'group'], ['h3'], ['p'], ['p', 'status'], ['button'], ['button'], ['button', 'switch'],
    ['button', 'checkbox'], ['input'], ['textarea'], ['textarea'], ['div', 'radiogroup'], ['button', 'radio'], ['div', 'tablist'],
    ['button', 'tab'], ['div', 'tabpanel'], ['div', 'menu'], ['button', 'menuitem'], ['div', 'dialog'], ['div', 'progressbar'],
    ['div', 'table'], ['div', 'row'], ['div', 'columnheader'], ['div', 'cell'], ['button'], ['button'],
    ['div', 'listbox'], ['div', 'option'], ['div', 'tree'], ['div', 'treeitem'],
];
const [menuButton, toggle, check, slider, line, area, radio, tab, item, dialog, progress, stays] = [6, 7, 8, 9, 10, 11, 13, 15, 25, 19, 20, 26];
const [table, row, cell, list, option, tree, branch] = [21, 22, 24, 27, 28, 29, 30];

// Elements over the canvas that a screen reader finds there: they have the names, the values and the
// places of the components, and nobody sees them. The one with the focus has the keyboard, so a screen
// reader says what it is.
function mirror(canvas, tell) {
    const over = document.createElement('div');
    over.style.cssText = 'position:absolute;margin:0;padding:0;border:0;overflow:hidden;opacity:0;pointer-events:none;white-space:pre-wrap';
    const elements = new Map();
    const number = (element) => Number(element.dataset.element);
    const set = (element, name, value) => {
        if (value === null) element.removeAttribute(name);
        else if (element.getAttribute(name) !== String(value)) element.setAttribute(name, value);
    };
    // A screen reader clicks, changes and focuses these as it does with any other element.
    over.addEventListener('click', (event) => {
        const pressed = event.target.closest('button, [data-row]');
        if (pressed) tell(kinds.press, number(pressed));
    });
    over.addEventListener('input', (event) => tell(kinds.value, number(event.target), 0, event.target.value));
    let quiet = false;
    over.addEventListener('focusin', (event) => {
        if (!quiet && event.target.dataset.element) tell(kinds.focus, number(event.target));
    });
    const make = (kind) => {
        const [tag, role] = reads[kind], made = document.createElement(tag);
        made.dataset.reads = kind;
        made.style.cssText = 'position:absolute;margin:0;padding:0;border:0;font:16px sans-serif;overflow:hidden';
        if (role) made.setAttribute('role', role);
        if (tag === 'button') made.type = 'button';
        if (kind === slider) made.type = 'range';
        if (kind === dialog) made.setAttribute('aria-modal', 'true');
        if (kind === menuButton) made.setAttribute('aria-haspopup', 'menu');
        if (kind === option || kind === branch || kind === row) made.dataset.row = '';
        if (kind === list || kind === tree || kind === option || kind === branch || /^(button|input|textarea)$/.test(tag)) made.tabIndex = -1;
        return made;
    };
    const fill = (made, one) => {
        const { kind, name, value, help, on, wrong, low, high, now, at, of } = one;
        const writes = kind === line || kind === area, listed = kind === item || kind === option || kind === branch;
        set(made, 'aria-description', help || null);
        const holds = !listed && kind !== cell && (kind === slider || writes || made.localName === 'div' || made.localName === 'section');
        if (holds) set(made, 'aria-label', name || null);
        else if (listed) {
            if (made.textContent !== (value ? `${name} ${value}` : name)) made.replaceChildren(name, value && ` ${value}`);
        } else {
            // Its own text comes before the components in it.
            if (made.firstChild?.nodeType !== Node.TEXT_NODE) made.prepend('');
            if (made.firstChild.data !== name) made.firstChild.data = name;
        }
        if (kind === menuButton) set(made, 'aria-expanded', on);
        if (kind === toggle || kind === check || kind === radio) set(made, 'aria-checked', on);
        if (kind === stays) set(made, 'aria-pressed', on);
        if (kind === tab) set(made, 'aria-selected', on);
        if (writes) set(made, 'aria-invalid', wrong);
        if (writes && made.value !== value) made.value = value;
        if (kind === line) set(made, 'aria-multiline', 'false');
        if (kind === slider) {
            set(made, 'min', low);
            set(made, 'max', high);
            if (made.value !== String(now)) made.value = now;
        }
        if (kind === progress) for (const [part, number] of [['min', 0], ['max', 100], ['now', now]]) set(made, `aria-value${part}`, number);
        // A long table says how many rows it has with those that are not drawn, and its first one has the heads.
        // The keyboard goes between its rows, as in a grid.
        if ((kind === table || kind === cell) && of) set(made, 'role', kind === table ? 'grid' : 'gridcell');
        if (kind === table) {
            set(made, 'aria-rowcount', of ? of + 1 : null);
            if (of) made.tabIndex = -1;
        }
        if (kind === row) {
            set(made, 'aria-rowindex', of ? at + 1 : null);
            set(made, 'aria-selected', of && at && high ? on : null);
            if (of && at) made.tabIndex = -1;
        }
        if (kind === branch) {
            set(made, 'aria-level', low);
            set(made, 'aria-expanded', high ? on : null);
        }
        // A line that is not marked says nothing about it.
        if (kind === option || kind === branch) set(made, 'aria-selected', now ? now === 2 : null);
        const counts = of && kind !== toggle && kind !== table && kind !== row && kind !== cell && kind !== list && kind !== tree && kind !== branch;
        set(made, 'aria-posinset', counts ? at : null);
        set(made, 'aria-setsize', counts ? of : null);
    };
    return {
        over,
        has: (element) => over.contains(element),
        // Makes the elements equal to the components of the program.
        follow(page, box) {
            const count = page.readingCount(), view = new DataView(page.memory.buffer, page.readings(), count * 76);
            const wordsAt = (at) => decoder.decode(new Uint8Array(page.memory.buffer, page.spoken() + view.getUint32(at, true), view.getUint32(at + 4, true)));
            if (!over.isConnected) canvas.after(over);
            over.style.left = `${canvas.offsetLeft}px`;
            over.style.top = `${canvas.offsetTop}px`;
            over.style.width = `${canvas.clientWidth}px`;
            over.style.height = `${canvas.clientHeight}px`;
            const seen = new Set(), last = new Map(), places = new Map([[0, [0, 0]]]), field = page.field();
            let focused;
            quiet = true;
            for (let at = 0; at < count * 76; at += 76) {
                const [element, parent, kind, flags] = [0, 4, 8, 12].map((part) => view.getInt32(at + part, true));
                const [x, y, width, height] = [16, 20, 24, 28].map((part) => view.getFloat32(at + part, true));
                const [low, high, now, spot, of] = [32, 36, 40, 44, 48].map((part) => view.getInt32(at + part, true));
                if (kind === 0) continue;
                let made = elements.get(element);
                if (made && made.dataset.reads !== String(kind)) {
                    made.remove();
                    made = undefined;
                }
                if (!made) {
                    made = make(kind);
                    made.dataset.element = element;
                    elements.set(element, made);
                }
                seen.add(element);
                places.set(element, [x, y]);
                const one = { kind, name: wordsAt(at + 52), value: wordsAt(at + 60), help: wordsAt(at + 68), on: (flags & 4) !== 0, wrong: (flags & 8) !== 0, low, high, now, at: spot, of };
                fill(made, one);
                const [left, top] = places.get(parent) ?? [0, 0];
                made.style.left = `${x - left}px`;
                made.style.top = `${y - top}px`;
                made.style.width = `${width}px`;
                made.style.height = `${height}px`;
                // The field that somebody writes in is another one, over this one.
                made.hidden = element === field;
                if (element === field) {
                    set(box, 'aria-label', one.name || null);
                    set(box, 'aria-description', one.help || null);
                    set(box, 'aria-invalid', one.wrong);
                    set(box, 'aria-multiline', kind === area);
                }
                const holder = elements.get(parent) ?? over, before = last.get(parent);
                const next = before ? before.nextElementSibling : holder.firstElementChild;
                if (made.parentElement !== holder || next !== made) holder.insertBefore(made, next);
                last.set(parent, made);
                if (flags & 2 && element !== field) focused = made;
            }
            for (const [element, made] of elements) if (!seen.has(element)) {
                if (made.contains(document.activeElement)) canvas.focus({ preventScroll: true });
                made.remove();
                elements.delete(element);
            }
            // The keyboard is on the canvas, in its field or here, and goes where the program has it.
            const active = document.activeElement;
            if (focused && active !== focused && (active === canvas || active === box || over.contains(active))) focused.focus({ preventScroll: true });
            if (!focused && !field && over.contains(active)) canvas.focus({ preventScroll: true });
            quiet = false;
        },
    };
}

// Starts a program. The canvas keeps the size that the page gives it.
export async function show(canvas, source) {
    const letters = writer(canvas, () => otherFonts());
    const { instance } = await WebAssembly.instantiateStreaming(fetch(source), { page: letters });
    const page = instance.exports, paint = painter(canvas);
    await letters.open(page);
    const theme = matchMedia('(prefers-color-scheme: dark)'), still = matchMedia('(prefers-reduced-motion: reduce)');
    let shown = -1, timer, frame, stopped = false;

    const fit = () => {
        const { clientWidth: width, clientHeight: height } = canvas, scale = devicePixelRatio;
        canvas.width = Math.round(width * scale);
        canvas.height = Math.round(height * scale);
        return [width, height, scale];
    };
    const guard = (work) => {
        if (stopped) return;
        try {
            work();
        } catch (error) {
            stopped = true;
            const words = new Uint8Array(page.memory.buffer, page.failure(), page.failureSize());
            throw new Error(decoder.decode(words) || error.message);
        }
    };
    let writing, spoken;
    // Returns whether the program used a key.
    const tell = (kind, x = 0, y = 0, words = '') => {
        let used = false;
        guard(() => { used = send(kind, x, y, words); });
        return used;
    };
    const send = (kind, x, y, words) => {
        const bytes = encoder.encode(words);
        if (bytes.length) new Uint8Array(page.memory.buffer, page.text(bytes.length), bytes.length).set(bytes);
        page.tell(kind, x, y, performance.now(), bytes.length);
        const used = page.used();
        if (page.drawings() !== shown) {
            shown = page.drawings();
            paint(page);
            canvas.style.cursor = cursors[page.cursor()];
            writing?.follow(page);
            spoken?.follow(page, writing.box);
        }
        clearTimeout(timer);
        cancelAnimationFrame(frame);
        // While something moves, the program draws once for every picture of the screen.
        if (page.pause() === 0) frame = requestAnimationFrame(() => tell(0));
        else if (page.pause() > 0) timer = setTimeout(tell, page.pause(), 0);
        return used;
    };

    guard(() => {
        if (!page.start(...fit(), theme.matches, still.matches)) throw new Error('The program shows no page.');
    });
    writing = field(canvas, tell);
    spoken = mirror(canvas, tell);
    tell(0);
    canvas.tabIndex = 0;
    // A finger that goes up or down moves the page, and one that goes sideways moves a slider.
    canvas.style.touchAction = 'pan-y';
    const at = (event) => [event.offsetX, event.offsetY];
    let pressing = false, holds = false;
    // Tab comes to the canvas from the page around it, and goes on to the first component or the last.
    canvas.addEventListener('focus', ({ relatedTarget: from }) => {
        if (pressing || !from || from === writing.box || spoken.has(from)) return;
        const back = canvas.compareDocumentPosition(from) & Node.DOCUMENT_POSITION_FOLLOWING;
        tell(kinds.key, 0, 0, back ? 'Shift+Tab' : 'Tab');
    });
    canvas.addEventListener('pointerdown', (event) => {
        if (event.button !== 0) return;
        canvas.setPointerCapture(event.pointerId);
        holds = false;
        writing.hold(event.pointerType !== 'mouse', event.pointerType === 'touch');
        pressing = true;
        canvas.focus({ preventScroll: true });
        pressing = false;
        tell(event.shiftKey ? kinds.extend : kinds.down, ...at(event));
    });
    // The browser would take the keyboard from the field after this.
    canvas.addEventListener('mousedown', (event) => event.preventDefault());
    canvas.addEventListener('pointermove', (event) => {
        if (event.pointerType !== 'touch') tell(kinds.move, ...at(event));
        else if (event.buttons) holds = tell(kinds.drag, ...at(event));
    });
    // The page stays where it is while the finger moves a list or something that it has taken.
    canvas.addEventListener('touchmove', (event) => { if (holds && event.cancelable) event.preventDefault(); }, { passive: false });
    canvas.addEventListener('contextmenu', (event) => { if (event.pointerType === 'touch') event.preventDefault(); });
    canvas.addEventListener('pointerleave', () => tell(kinds.leave));
    canvas.addEventListener('pointerup', (event) => {
        if (event.button !== 0) return;
        writing.hold(false, event.pointerType === 'touch');
        tell(kinds.up, ...at(event));
        guard(() => writing.follow(page));
    });
    canvas.addEventListener('pointercancel', () => {
        writing.hold(false, false);
        tell(kinds.up, -1, -1);
    });
    canvas.addEventListener('wheel', (event) => {
        const before = shown;
        tell(kinds.wheel, 0, -event.deltaY / (event.deltaMode ? 1 : 48));
        // When the program has nothing to move, the page around it moves.
        if (shown !== before) event.preventDefault();
    }, { passive: false });
    let active = false;
    const press = (event) => {
        // An input method has the key 229, and the keyboard of a phone often gives no name.
        if (event.isComposing || event.keyCode === 229 || event.key === 'Unidentified') return;
        const name = keyName(event), writes = page.writes() !== 0;
        if (writes && [...name].length === 1) return;
        // The browser copies, cuts and pastes in the field.
        if (writes && /^(Control|Meta)\+[cxv]$|^Shift\+(Insert|Delete)$|^Control\+Insert$/.test(name)) return;
        if (tell(kinds.key, 0, 0, name)) event.preventDefault();
    };
    const release = (event) => {
        if (tell(kinds.keyUp, 0, 0, keyName(event))) event.preventDefault();
    };
    const here = () => document.activeElement === canvas || document.activeElement === writing.box || spoken.has(document.activeElement);
    for (const part of [canvas, writing.box, spoken.over]) {
        part.addEventListener('keydown', press);
        part.addEventListener('keyup', release);
        // The keyboard goes from the canvas to its field and back, which is not away.
        part.addEventListener('focusin', () => {
            if (!active) tell(kinds.active);
            active = true;
        });
        part.addEventListener('focusout', () => queueMicrotask(() => {
            if (here() || !active) return;
            active = false;
            tell(kinds.away);
        }));
    }
    for (const asked of [theme, still]) asked.addEventListener('change', () => {
        page.dark(theme.matches);
        page.still(still.matches);
        tell(kinds.theme);
    });
    const changed = () => {
        page.resize(...fit());
        tell(kinds.changed);
    };
    new ResizeObserver(changed).observe(canvas);
    // A font that comes later gives other widths.
    const otherFonts = () => {
        letters.again();
        page.forget();
        changed();
    };
    document.fonts.addEventListener('loadingdone', otherFonts);
    await letters.mono();
}

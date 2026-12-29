// Shows a Foundation UI program that was compiled to WebAssembly on a canvas, with WebGL 2.
import { frag, vert } from './shaders.mjs';

const kinds = {
    down: 2, move: 3, up: 4, wheel: 5, key: 7, changed: 8, theme: 9, leave: 10, drag: 11, extend: 12,
    active: 14, away: 15, write: 16, mark: 17,
};
const atlas = 1024, stride = 76, cursors = ['default', 'pointer', 'text'];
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
        if (i < 4) gl.vertexAttribPointer(i, 4, gl.FLOAT, false, stride, i * 16);
        else gl.vertexAttribPointer(i, 4, gl.UNSIGNED_BYTE, true, stride, 64 + (i - 4) * 4);
        gl.vertexAttribDivisor(i, 1);
    }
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
        gl.drawArraysInstanced(gl.TRIANGLES, 0, 6, count);
    };
}

// Writes what the fonts of the package cannot, with the fonts of the browser. The canvas of the program
// can ask for some of them in its CSS.
function writer(canvas) {
    const pen = document.createElement('canvas').getContext('2d', { willReadFrequently: true });
    const widths = new Map();
    let page, own;
    const wordsAt = (from, size) => decoder.decode(new Uint8Array(page.memory.buffer, from, size));
    const fontOf = (size, weight, mono) => {
        own ??= getComputedStyle(canvas).fontFamily;
        return `${weight} ${size}px foundation-${mono ? 'mono' : weight >= 600 ? 'heavy' : 'normal'}, ${own}`;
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
    // The letters of the package are in the program, and a word can have some of them too.
    const open = async (program) => {
        page = program;
        await Promise.all(['normal', 'heavy', 'mono'].map(async (name, at) => {
            const file = new Uint8Array(page.memory.buffer, page.font(at), page.fontSize(at)).slice();
            document.fonts.add(await new FontFace(`foundation-${name}`, file, { weight: '1 1000' }).load());
        }));
        await document.fonts.ready;
    };
    const again = () => {
        own = undefined;
        widths.clear();
    };
    return { measure, draw, open, again };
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
            if (!held && document.activeElement !== box && canvas.contains(document.activeElement)) {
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

// Starts a program. The canvas keeps the size that the page gives it.
export async function show(canvas, source) {
    const letters = writer(canvas);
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
    let writing;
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
    tell(0);
    canvas.tabIndex = 0;
    // A finger that goes up or down moves the page, and one that goes sideways moves a slider.
    canvas.style.touchAction = 'pan-y';
    const at = (event) => [event.offsetX, event.offsetY];
    canvas.addEventListener('pointerdown', (event) => {
        if (event.button !== 0) return;
        canvas.setPointerCapture(event.pointerId);
        writing.hold(event.pointerType !== 'mouse', event.pointerType === 'touch');
        canvas.focus({ preventScroll: true });
        tell(event.shiftKey ? kinds.extend : kinds.down, ...at(event));
    });
    // The browser would take the keyboard from the field after this.
    canvas.addEventListener('mousedown', (event) => event.preventDefault());
    canvas.addEventListener('pointermove', (event) => {
        if (event.pointerType !== 'touch') tell(kinds.move, ...at(event));
        else if (event.buttons) tell(kinds.drag, ...at(event));
    });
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
    const press = (event) => {
        // An input method has the key 229, and the keyboard of a phone often gives no name.
        if (event.isComposing || event.keyCode === 229 || event.key === 'Unidentified') return;
        const name = keyName(event), writes = page.writes() !== 0;
        if (writes && [...name].length === 1) return;
        // The browser copies, cuts and pastes in the field.
        if (writes && /^(Control|Meta)\+[cxv]$|^Shift\+(Insert|Delete)$|^Control\+Insert$/.test(name)) return;
        if (tell(kinds.key, 0, 0, name)) event.preventDefault();
    };
    for (const part of [canvas, writing.box]) {
        part.addEventListener('keydown', press);
        // The keyboard goes from the canvas to its field and back, which is not away.
        part.addEventListener('focus', () => tell(kinds.active));
        part.addEventListener('blur', () => queueMicrotask(() => {
            if (![canvas, writing.box].includes(document.activeElement)) tell(kinds.away);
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
    document.fonts.addEventListener('loadingdone', () => {
        letters.again();
        page.forget();
        changed();
    });
}

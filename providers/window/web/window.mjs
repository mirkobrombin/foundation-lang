// Shows a Foundation UI program that was compiled to WebAssembly on a canvas, with WebGL 2.
import { frag, vert } from './shaders.mjs';

const kinds = { down: 2, move: 3, up: 4, wheel: 5, text: 6, key: 7, changed: 8, theme: 9, leave: 10, drag: 11 };
const atlas = 1024, room = 256, stride = 76;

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

// Starts a program. The canvas keeps the size that the page gives it.
export async function show(canvas, source) {
    const { instance } = await WebAssembly.instantiateStreaming(fetch(source), {});
    const page = instance.exports, paint = painter(canvas);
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
            throw new Error(new TextDecoder().decode(words) || error.message);
        }
    };
    const tell = (kind, x = 0, y = 0, words = '') => guard(() => {
        const bytes = new TextEncoder().encode(words).subarray(0, room);
        new Uint8Array(page.memory.buffer, page.text(), room).set(bytes);
        page.tell(kind, x, y, performance.now(), bytes.length);
        if (page.drawings() !== shown) {
            shown = page.drawings();
            paint(page);
        }
        clearTimeout(timer);
        cancelAnimationFrame(frame);
        // While something moves, the program draws once for every picture of the screen.
        if (page.pause() === 0) frame = requestAnimationFrame(() => tell(0));
        else if (page.pause() > 0) timer = setTimeout(tell, page.pause(), 0);
    });

    // A program can ask for a text that is longer than the room for one event.
    const write = (words) => {
        let part = '';
        for (const letter of words) {
            if (new TextEncoder().encode(part + letter).length > room) {
                tell(kinds.text, 0, 0, part);
                part = '';
            }
            part += letter;
        }
        if (part) tell(kinds.text, 0, 0, part);
    };

    guard(() => {
        if (!page.start(...fit(), theme.matches, still.matches)) throw new Error('The program shows no page.');
    });
    tell(0);
    canvas.tabIndex = 0;
    // A finger that goes up or down moves the page, and one that goes sideways moves a slider.
    canvas.style.touchAction = 'pan-y';
    const at = (event) => [event.offsetX, event.offsetY];
    canvas.addEventListener('pointerdown', (event) => {
        if (event.button !== 0) return;
        canvas.setPointerCapture(event.pointerId);
        tell(kinds.down, ...at(event));
    });
    canvas.addEventListener('pointermove', (event) => {
        if (event.pointerType !== 'touch') tell(kinds.move, ...at(event));
        else if (event.buttons) tell(kinds.drag, ...at(event));
    });
    canvas.addEventListener('pointerleave', () => tell(kinds.leave));
    canvas.addEventListener('pointerup', (event) => { if (event.button === 0) tell(kinds.up, ...at(event)); });
    canvas.addEventListener('pointercancel', () => tell(kinds.up, -1, -1));
    canvas.addEventListener('wheel', (event) => {
        const before = shown;
        tell(kinds.wheel, 0, -event.deltaY / (event.deltaMode ? 1 : 48));
        // When the program has nothing to move, the page around it moves.
        if (shown !== before) event.preventDefault();
    }, { passive: false });
    canvas.addEventListener('keydown', (event) => {
        if (event.ctrlKey || event.metaKey || event.altKey || event.isComposing) return;
        if (event.key.length === 1) write(event.key);
        else tell(kinds.key, 0, 0, event.key);
        if (['Backspace', ' ', 'ArrowUp', 'ArrowDown', 'PageUp', 'PageDown'].includes(event.key)) event.preventDefault();
    });
    canvas.addEventListener('paste', (event) => write(event.clipboardData.getData('text/plain')));
    for (const asked of [theme, still]) asked.addEventListener('change', () => {
        page.dark(theme.matches);
        page.still(still.matches);
        tell(kinds.theme);
    });
    new ResizeObserver(() => {
        page.resize(...fit());
        tell(kinds.changed);
    }).observe(canvas);
}

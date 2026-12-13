import { engine } from './order.js';
import { highlight } from './reference.js';

const root = document.querySelector('.model');
const canvas = root.querySelector('canvas');
const ctx = canvas.getContext('2d');
const code = root.querySelector('pre code');
const show = root.querySelector('.flip-model');
const play = root.querySelector('.play-model');
const reduced = matchMedia('(prefers-reduced-motion: reduce)');
const dark = matchMedia('(prefers-color-scheme: dark)');
const tau = 2 * Math.PI;
const rings = 108;
const sides = 16;
const points = Array.from({ length: rings * sides }, () => [0, 0, 0]);
const faces = points.map((a, i) => {
    const next = i % sides === sides - 1 ? i - sides + 1 : i + 1;
    return { a, b: points[(i + sides) % points.length],
        c: points[(next + sides) % points.length], d: points[next], depth: 0, index: i };
});
let wasm;
let frame;
let visible = false;
let paused = reduced.matches;
let elapsed = paused ? 3 : 0;
let last = 0;
let offset = 0;
let tilt = 0;
let targetX = 0;
let targetY = 0;

function render() {
    if (!wasm) return;
    const turn = .48 + elapsed * .18 + offset;
    const angle = .48 + .19 * Math.sin(elapsed * .48) + tilt;
    let left = Infinity, top = Infinity, right = -Infinity, bottom = -Infinity;
    for (let i = 0; i < points.length; i++) {
        const u = tau * Math.floor(i / sides) / rings;
        const v = tau * (i % sides) / sides;
        const p = points[i];
        for (let axis = 0; axis < 3; axis++) {
            p[axis] = wasm.knot_project(u, v, elapsed, turn, angle, axis);
        }
        left = Math.min(left, p[0]);
        right = Math.max(right, p[0]);
        top = Math.min(top, p[1]);
        bottom = Math.max(bottom, p[1]);
    }
    const scale = Math.min(544 / (right - left), 422 / (bottom - top));
    ctx.setTransform(canvas.width / 640, 0, 0, canvas.height / 490, 0, 0);
    ctx.clearRect(0, 0, 640, 490);
    ctx.translate(320, 245);
    for (const p of points) {
        p[0] = (p[0] - (right + left) / 2) * scale;
        p[1] = (p[1] - (bottom + top) / 2) * scale;
    }
    for (const f of faces) f.depth = (f.a[2] + f.b[2] + f.c[2] + f.d[2]) / 4;
    faces.sort((a, b) => a.depth - b.depth);
    ctx.lineJoin = 'round';
    for (const { a, b, c, d, depth, index } of faces) {
        const phase = elapsed * 1.2 - index / points.length;
        if (phase < 0) {
            ctx.fillStyle = dark.matches ? '#ff80af' : '#c10052';
            ctx.fillRect(a[0], a[1], 1.7, 1.7);
            continue;
        }
        const shade = Math.min(1, Math.max(0, (depth + 1.8) / 3.6));
        const surface = Math.min(1, Math.max(0, phase - .55));
        ctx.beginPath();
        ctx.moveTo(a[0], a[1]);
        ctx.lineTo(b[0], b[1]);
        ctx.lineTo(c[0], c[1]);
        ctx.lineTo(d[0], d[1]);
        ctx.closePath();
        if (surface > 0) {
            const light = 16 + 44 * shade + 6 * Math.sin(tau * (index % sides) / sides);
            ctx.fillStyle = 'hsl(337 90% ' + light + '% / ' + surface + ')';
            ctx.fill();
        }
        ctx.lineWidth = 1;
        ctx.strokeStyle = dark.matches ? 'rgba(255,191,217,' + (.2 + shade * .54) + ')' :
            'rgba(114,0,50,' + (.26 + shade * .56) + ')';
        ctx.stroke();
    }
}

function tick(now) {
    frame = 0;
    const delta = last ? Math.min((now - last) / 1000, .05) : 0;
    last = now;
    elapsed += delta;
    offset += (targetX - offset) * (1 - Math.exp(-delta * 5));
    tilt += (targetY - tilt) * (1 - Math.exp(-delta * 5));
    render();
    schedule();
}

function schedule() {
    if (!visible || paused || !wasm || root.classList.contains('flipped')) {
        cancelAnimationFrame(frame);
        frame = last = 0;
    } else if (!frame) frame = requestAnimationFrame(tick);
}

function setPaused(value) {
    paused = value;
    play.textContent = paused ? '▷' : 'Ⅱ';
    play.setAttribute('aria-label', paused ? 'Play animation' : 'Pause animation');
    schedule();
}

highlight(code, code.textContent);
const copy = root.querySelector('.copy-model');
copy.addEventListener('click', async () => {
    try {
        await navigator.clipboard.writeText(code.textContent);
        copy.textContent = 'Copied';
    } catch {
        window.getSelection()?.selectAllChildren(code);
        copy.textContent = 'Selected';
    }
    setTimeout(() => copy.textContent = 'Copy', 1500);
});
show.addEventListener('click', () => {
    const flipped = root.classList.toggle('flipped');
    show.setAttribute('aria-pressed', String(flipped));
    show.querySelector('span').textContent = flipped ? 'View model' : 'View source';
    root.querySelector('.model-source').inert = !flipped;
    play.hidden = flipped || !wasm;
    schedule();
});
play.addEventListener('click', () => setPaused(!paused));
canvas.addEventListener('pointermove', event => {
    const box = canvas.getBoundingClientRect();
    targetX = (event.clientX - box.left) / box.width - .5;
    targetY = (event.clientY - box.top) / box.height - .5;
});
canvas.addEventListener('pointerleave', () => { targetX = targetY = 0; });
new ResizeObserver(() => {
    canvas.width = Math.round(canvas.clientWidth * Math.min(2, devicePixelRatio));
    canvas.height = Math.round(canvas.clientHeight * Math.min(2, devicePixelRatio));
    render();
}).observe(canvas);
new IntersectionObserver(([entry]) => {
    visible = entry.isIntersecting;
    schedule();
}).observe(root);
dark.addEventListener('change', render);
reduced.addEventListener('change', () => setPaused(reduced.matches));
engine().then(exports => {
    wasm = exports;
    render();
    play.hidden = root.classList.contains('flipped');
    setPaused(paused);
}).catch(() => { if (!root.classList.contains('flipped')) show.click(); });

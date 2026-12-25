import { paintSource } from '../tour/syntax.js';

const flip = document.querySelector('.flip');
const [front, back] = flip.children;
const turn = document.querySelector('.turn');
const tabs = [...back.querySelectorAll('.file-list button')];
const touch = matchMedia('(pointer: coarse)').matches;
let frame;

function open(tab) {
    for (const other of tabs) {
        const active = other === tab;
        const source = document.getElementById(other.getAttribute('aria-controls'));
        other.setAttribute('aria-pressed', String(active));
        source.hidden = !active;
        const code = source.firstElementChild;
        if (active && !code.dataset.painted) {
            code.dataset.painted = 'true';
            paintSource(code, code.textContent);
        }
    }
}
for (const tab of tabs) tab.addEventListener('click', () => open(tab));

turn.addEventListener('click', () => {
    const code = flip.dataset.side !== 'code';
    flip.dataset.side = code ? 'code' : 'game';
    front.inert = code;
    back.inert = !code;
    turn.textContent = code ? 'Back to the game' : 'See the code';
    turn.setAttribute('aria-pressed', String(code));
    if (code) open(tabs.find((tab) => tab.getAttribute('aria-pressed') === 'true'));
});

// The game runs in its place with a mouse. A phone gives it the whole screen.
front.querySelector('.play').addEventListener('click', (event) => {
    if (touch) return;
    event.preventDefault();
    frame = document.createElement('iframe');
    frame.src = '/play/snowfight/';
    frame.title = 'Snowfight';
    frame.allow = 'fullscreen; autoplay; clipboard-write; web-share';
    front.replaceChildren(frame);
    frame.addEventListener('load', () => frame.focus());
});

const canvas = document.querySelector('.snowfall');
const ink = canvas.getContext('2d');
const still = matchMedia('(prefers-reduced-motion: reduce)');
const pixel = 3;
let flakes = [];
let ground = [];
let last = 0;

function fit() {
    canvas.width = Math.ceil(canvas.clientWidth / pixel);
    canvas.height = Math.ceil(canvas.clientHeight / pixel);
    const count = Math.min(420, Math.round(canvas.width * canvas.height / 900));
    flakes = Array.from({ length: count }, () => ({
        x: Math.random() * canvas.width,
        y: Math.random() * canvas.height,
        size: Math.random() < .2 ? 2 : 1,
        speed: 9 + Math.random() * 16,
        sway: Math.random() * 6.3
    }));
    ground = Array.from({ length: canvas.width }, (_, x) =>
        Math.round(30 + 7 * Math.sin(x / 41) + 4 * Math.sin(x / 17 + 2) + 2 * Math.sin(x / 7)));
    draw(0, 0);
}

function draw(now, seconds) {
    ink.clearRect(0, 0, canvas.width, canvas.height);
    for (const flake of flakes) {
        flake.y += flake.speed * seconds;
        if (flake.y > canvas.height) flake.y = -2;
        const x = flake.x + Math.sin(now / 1400 + flake.sway) * 5;
        ink.fillStyle = flake.size === 2 ? '#ffffffd9' : '#c9d4ff99';
        ink.fillRect(Math.floor(x), Math.floor(flake.y), flake.size, flake.size);
    }
    for (let x = 0; x < ground.length; x++) {
        const top = canvas.height - ground[x];
        ink.fillStyle = '#ffffff';
        ink.fillRect(x, top, 1, 3);
        ink.fillStyle = '#dbe5ff';
        ink.fillRect(x, top + 3, 1, 9);
        ink.fillStyle = '#b9c8f2';
        ink.fillRect(x, top + 12, 1, ground[x]);
    }
}

function fall(now) {
    requestAnimationFrame(fall);
    // Leave the time to the game while it runs.
    if (still.matches || document.hidden || frame && flip.dataset.side === 'game') return;
    if (now - last < 32) return;
    draw(now, Math.min(.1, (now - last) / 1000));
    last = now;
}

new ResizeObserver(fit).observe(canvas);
requestAnimationFrame(fall);

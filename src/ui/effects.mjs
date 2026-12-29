const still = matchMedia('(prefers-reduced-motion: reduce)');
const clamp = (value, low = 0, high = 1) => Math.min(high, Math.max(low, value));
const ease = value => value * value * (3 - 2 * value);
const span = (value, from, to) => ease(clamp((value - from) / (to - from)));

const themes = [
    { Accent: '#c10052', Surface: '#ffffff', Text: '#241e25', Line: '#e6d8e0', Radius: 8, Cut: 26 },
    { Accent: '#b84300', Surface: '#fffaf6', Text: '#331503', Line: '#ecd2c0', Radius: 26, Cut: 0 },
    { Accent: '#ff5fa2', Surface: '#1d181f', Text: '#fdf4f8', Line: '#4a3d50', Radius: 2, Cut: 16 },
];
const own = '#cf430c';

const channels = color => [1, 3, 5].map(at => parseInt(color.slice(at, at + 2), 16));
const mixed = (from, to, amount) => typeof from === 'number' ? from + (to - from) * amount
    : `rgb(${channels(from).map((value, at) => Math.round(value + (channels(to)[at] - value) * amount)).join(' ')})`;

function installScene() {
    const scene = document.querySelector('.scene');
    if (!scene) return;
    const stick = scene.querySelector('.scene-stick');
    const lamp = scene.querySelector('.lamp');
    const words = [...scene.querySelectorAll('.scene-word')];
    const parts = [...scene.querySelectorAll('.part')];
    const tokens = [...scene.querySelectorAll('.tok')];
    const flights = [];
    for (const part of parts) for (const back of [false, true]) {
        const token = tokens.find(item => item.dataset.token === part.dataset.uses);
        const chip = document.createElement('i');
        chip.className = 'flight';
        chip.setAttribute('aria-hidden', 'true');
        stick.append(chip);
        flights.push({ part, token, back, chip });
    }
    const setTheme = (node, from, to, amount, keepsOwn) => {
        for (const name of ['Accent', 'Surface', 'Text', 'Line']) {
            const goal = keepsOwn && name === 'Accent' ? own : to[name];
            node.style.setProperty('--' + name.toLowerCase(), mixed(from[name], goal, amount));
        }
        // The cut closes before the round corner opens, so the two never mix.
        const same = Boolean(from.Cut) === Boolean(to.Cut);
        const cut = same ? mixed(from.Cut, to.Cut, amount) : from.Cut ? from.Cut * clamp(1 - amount * 2) : to.Cut * clamp(amount * 2 - 1);
        const round = same ? (to.Cut ? 0 : mixed(from.Radius, to.Radius, amount)) : from.Cut ? to.Radius * clamp(amount * 2 - 1) : from.Radius * clamp(1 - amount * 2);
        node.style.setProperty('--radius', mixed(from.Radius, to.Radius, amount) + 'px');
        node.style.setProperty('--cut', cut + 'px');
        node.style.setProperty('--round', round + 'px');
        node.style.setProperty('--slant', mixed(from.Cut ? 1 : 0, to.Cut ? 1 : 0, amount));
    };
    let shown = -1;
    const draw = () => {
        const box = scene.getBoundingClientRect();
        const progress = still.matches ? 0 : clamp(-box.top / (box.height - innerHeight));
        const bones = Math.max(span(progress, .06, .24) - span(progress, .5, .62), .8 * (span(progress, .68, .76) - span(progress, .88, .96)));
        const second = progress >= .65;
        const from = themes[second ? 1 : 0], to = themes[second ? 2 : 1];
        const start = second ? .74 : .27, length = second ? .1 : .2;
        lamp.style.setProperty('--bones', bones.toFixed(4));
        const arrive = index => {
            const at = start + index / parts.length * length * .55;
            return clamp((progress - at) / (length * .45));
        };
        parts.forEach((part, index) => setTheme(part, from, to, span(arrive(index), .72, 1), second && part.classList.contains('save')));
        tokens.forEach((token, index) => {
            const name = token.dataset.token;
            const changed = span(progress, start + index * length * .06, start + index * length * .06 + length * .2);
            const value = mixed(from[name], to[name], changed);
            const text = typeof value === 'number' ? String(Math.round(value)) : changed < .5 ? from[name] : to[name];
            token.lastElementChild.textContent = text;
            token.style.setProperty('--chip', typeof value === 'number' ? 'transparent' : value);
            token.classList.toggle('hot', changed > 0 && changed < 1);
        });
        const home = stick.getBoundingClientRect();
        flights.forEach(({ part, token, back, chip }, index) => {
            const amount = arrive(index >> 1);
            const visible = amount > 0 && amount < 1;
            chip.style.opacity = visible ? Math.min(1, amount * 6, (1 - amount) * 6) : 0;
            if (!visible) return;
            const a = token.firstElementChild.getBoundingClientRect(), b = part.getBoundingClientRect();
            const near = [a.left + a.width / 2, a.top + a.height / 2], far = [b.left + b.width / 2, b.top + b.height / 2];
            const along = ease(back ? 1 - amount : amount);
            const lift = Math.sin(along * Math.PI) * (back ? 90 : -90);
            const x = near[0] + (far[0] - near[0]) * along - home.left, y = near[1] + (far[1] - near[1]) * along + lift - home.top;
            const name = part.dataset.uses;
            chip.style.background = !back && second && part.classList.contains('save') ? own : (back ? from : to)[name];
            chip.style.transform = `translate(${x}px, ${y}px) rotate(${along * 270}deg)`;
        });
        const word = progress < .26 ? 0 : second ? 2 : 1;
        if (word !== shown) {
            shown = word;
            words.forEach((item, index) => item.classList.toggle('on', index === word));
        }
    };
    let waiting = false;
    const ask = () => {
        if (waiting) return;
        waiting = true;
        requestAnimationFrame(() => { waiting = false; draw(); });
    };
    addEventListener('scroll', ask, { passive: true });
    addEventListener('resize', ask);
    still.addEventListener('change', ask);
    draw();
}

function burst(button) {
    const box = button.getBoundingClientRect();
    const color = getComputedStyle(button).getPropertyValue('--fill');
    for (let index = 0; index < 26; ++index) {
        const shard = document.createElement('i');
        shard.className = 'shard';
        const angle = index / 26 * Math.PI * 2, reach = 90 + Math.random() * 130;
        const size = 8 + Math.random() * 16;
        shard.style.cssText = `left:${box.left + box.width * (.5 + Math.cos(angle) * .4)}px;top:${box.top + box.height * (.5 + Math.sin(angle) * .3)}px;` +
            `width:${size}px;height:${size}px;background:${index % 3 ? color : '#fff'}`;
        document.body.append(shard);
        shard.animate([
            { transform: 'rotate(0deg) scale(.4)', opacity: 1 },
            { transform: `translate(${Math.cos(angle) * reach}px, ${Math.sin(angle) * reach - 30}px) rotate(${Math.random() * 300}deg)`, opacity: 1, offset: .55 },
            { transform: `translate(${Math.cos(angle) * reach * 1.1}px, ${Math.sin(angle) * reach + 110}px) rotate(${Math.random() * 600}deg) scale(.5)`, opacity: 0 },
        ], { duration: 850 + Math.random() * 350, easing: 'cubic-bezier(.12,.7,.4,1)' }).finished.finally(() => shard.remove());
    }
}

function wave(button, event) {
    const box = button.getBoundingClientRect(), ring = document.createElement('span');
    ring.className = 'wave';
    const inside = event.detail > 0;
    ring.style.setProperty('--at-x', (inside ? event.clientX - box.left : box.width / 2) + 'px');
    ring.style.setProperty('--at-y', (inside ? event.clientY - box.top : box.height / 2) + 'px');
    ring.style.setProperty('--reach', Math.hypot(box.width, box.height) * 2.1 + 'px');
    button.append(ring);
    ring.addEventListener('animationend', () => ring.remove());
}

function fold(button) {
    if (button.dataset.busy) return;
    button.dataset.busy = 'true';
    const front = button.textContent;
    const turn = async text => {
        await button.animate([{ transform: 'perspective(500px) rotateX(0)' }, { transform: 'perspective(500px) rotateX(-90deg)' }],
            { duration: still.matches ? 0 : 170, easing: 'ease-in' }).finished;
        button.textContent = text;
        await button.animate([{ transform: 'perspective(500px) rotateX(90deg)' }, { transform: 'perspective(500px) rotateX(-12deg)', offset: .7 }, { transform: 'none' }],
            { duration: still.matches ? 0 : 340, easing: 'ease-out' }).finished;
    };
    turn(button.dataset.back || front).then(() => new Promise(done => setTimeout(done, 1300))).then(() => turn(front))
        .finally(() => delete button.dataset.busy);
}

function installHold() {
    let held, timer;
    const begin = button => {
        if (held || button.dataset.busy) return;
        held = button;
        button.classList.add('holding');
        timer = setTimeout(() => {
            const front = button.textContent;
            end();
            button.dataset.busy = 'true';
            button.textContent = button.dataset.back || front;
            setTimeout(() => { button.textContent = front; delete button.dataset.busy; }, 1500);
        }, 1000);
    };
    const end = () => { clearTimeout(timer); held?.classList.remove('holding'); held = undefined; };
    const target = event => event.target.closest?.('[data-effect="hold"]');
    addEventListener('pointerdown', event => { const button = target(event); if (button) begin(button); });
    for (const name of ['pointerup', 'pointercancel', 'blur']) addEventListener(name, end);
    addEventListener('keydown', event => { const button = target(event); if (button && (event.key === ' ' || event.key === 'Enter') && !event.repeat) begin(button); });
    addEventListener('keyup', end);
    addEventListener('contextmenu', event => { if (target(event)) event.preventDefault(); });
}

const vertex = 'attribute vec2 p; void main(){ gl_Position = vec4(p, 0., 1.); }';
const paper = `precision highp float;
uniform vec2 size; uniform float time; uniform vec2 at; uniform vec3 paperLight, paperDeep;
float hash(float n){ return fract(sin(n * 91.7) * 4371.3); }
void main(){
    vec2 uv = gl_FragCoord.xy / size.y;
    vec2 lean = uv + (at - .5) * .06;
    float across = dot(lean, normalize(vec2(1., 1.18))) * 3.4 + time * .035;
    float lane = floor(across), side = fract(across);
    float along = dot(lean, normalize(vec2(1.18, -1.))) * 1.1 + hash(lane) * 4. + time * (.05 + hash(lane + 7.) * .05);
    float tile = floor(along), end = fract(along);
    float tone = hash(lane * 13. + tile * 5.);
    float edge = fwidthless(side);
    vec3 light = paperLight, deep = paperDeep;
    vec3 color = mix(light, deep, tone * .62 + side * .30);
    color += .07 * smoothstep(.985, 1., side) - .06 * edge;
    color -= .05 * smoothstep(.0, .5, end) * tone;
    gl_FragColor = vec4(color, 1.);
}`.replace('fwidthless(side)', '(1. - smoothstep(0., .22, side))');

// The browser gives a color as rgb(), also while it changes.
const paint = color => color.match(/[\d.]+/g).slice(0, 3).map(value => value / 255);

function installPaper(ground) {
    const canvas = document.createElement('canvas');
    canvas.className = 'paper';
    canvas.setAttribute('aria-hidden', 'true');
    const gl = canvas.getContext('webgl', { alpha: false, antialias: false, powerPreference: 'low-power' });
    if (!gl) return;
    const program = gl.createProgram();
    for (const [kind, source] of [[gl.VERTEX_SHADER, vertex], [gl.FRAGMENT_SHADER, paper]]) {
        const shader = gl.createShader(kind);
        gl.shaderSource(shader, source);
        gl.compileShader(shader);
        gl.attachShader(program, shader);
    }
    gl.linkProgram(program);
    if (!gl.getProgramParameter(program, gl.LINK_STATUS)) return;
    gl.useProgram(program);
    gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 3, -1, -1, 3]), gl.STATIC_DRAW);
    gl.enableVertexAttribArray(0);
    gl.bindAttribLocation(program, 0, 'p');
    gl.vertexAttribPointer(gl.getAttribLocation(program, 'p'), 2, gl.FLOAT, false, 0, 0);
    const [size, time, at, paperLight, paperDeep] = ['size', 'time', 'at', 'paperLight', 'paperDeep'].map(name => gl.getUniformLocation(program, name));
    ground.prepend(canvas);
    const pointer = [.5, .5], shown = [.5, .5];
    let visible = false, last = 0;
    const draw = now => {
        if (!visible) return;
        if (now - last > 30 || still.matches) {
            last = now;
            const width = Math.max(1, Math.round(ground.clientWidth * .75)), height = Math.max(1, Math.round(ground.clientHeight * .75));
            if (canvas.width !== width || canvas.height !== height) { canvas.width = width; canvas.height = height; gl.viewport(0, 0, width, height); }
            shown[0] += (pointer[0] - shown[0]) * .06;
            shown[1] += (pointer[1] - shown[1]) * .06;
            gl.uniform2f(size, width, height);
            gl.uniform1f(time, still.matches ? 0 : now / 1000);
            gl.uniform2f(at, ...shown);
            const style = getComputedStyle(ground);
            for (const [place, name] of [[paperLight, '--fold-light'], [paperDeep, '--fold-deep']]) gl.uniform3f(place, ...paint(style.getPropertyValue(name)));
            gl.drawArrays(gl.TRIANGLES, 0, 3);
        }
        if (!still.matches) requestAnimationFrame(draw);
    };
    ground.addEventListener('pointermove', event => { pointer[0] = event.clientX / innerWidth; pointer[1] = 1 - event.clientY / innerHeight; });
    new IntersectionObserver(([entry]) => {
        const was = visible;
        visible = entry.isIntersecting;
        if (visible && !was) requestAnimationFrame(draw);
    }).observe(ground);
    addEventListener('resize', () => { if (still.matches) requestAnimationFrame(draw); });
}

function installCarousel() {
    const section = document.querySelector('.ui-carousel');
    if (!section) return;
    const frame = section.querySelector('iframe');
    const say = message => frame.contentWindow?.postMessage(message, location.origin);
    const looks = [...section.querySelectorAll('.carousel-looks button')], kinds = [...section.querySelectorAll('.carousel-effect')];
    const only = (buttons, chosen) => buttons.forEach(button => button.setAttribute('aria-pressed', String(button === chosen)));
    kinds.forEach((button, choose) => button.addEventListener('click', () => { only(kinds, button); say({ choose, play: true }); }));
    looks.forEach((button, dress) => button.addEventListener('click', () => { only(looks, button); say({ dress }); }));
    section.querySelectorAll('.carousel-turn').forEach(button => button.addEventListener('click', () => say({ turn: Number(button.dataset.by) })));
    let seen = false;
    addEventListener('message', event => { if (event.source === frame.contentWindow && event.data?.carousel) { section.classList.add('ready'); say({ show: seen }); } });
    // The program loads when the cards come into view, and rests while nobody sees it.
    new IntersectionObserver(([entry]) => { if (entry.isIntersecting && !frame.src) frame.src = frame.dataset.src; }, { threshold: .05 }).observe(section);
    new IntersectionObserver(([entry]) => { seen = entry.isIntersecting; say({ show: seen }); }).observe(section);
}

// Only for choosing the colors on this computer. It goes away with the choice.
function installColorPick() {
    const names = { white: 'White', pink: 'Pink', dark: 'Dark' };
    const box = document.createElement('div');
    box.className = 'color-pick';
    const set = chosen => {
        document.body.dataset.color = chosen;
        localStorage.setItem('ui-color', chosen);
        for (const button of box.children) button.setAttribute('aria-pressed', String(button.dataset.color === chosen));
    };
    for (const [name, text] of Object.entries(names)) {
        const button = document.createElement('button');
        button.type = 'button'; button.dataset.color = name; button.textContent = text;
        button.addEventListener('click', () => set(name));
        box.append(button);
    }
    document.body.append(box);
    set(new URLSearchParams(location.search).get('color') || localStorage.getItem('ui-color') || 'white');
}

// The new look spreads from the button that chose it. A second choice starts from the look that is there.
function installSpread() {
    if (!document.startViewTransition || still.matches) return;
    const root = document.documentElement;
    root.classList.add('can-spread');
    let passing = false, running;
    addEventListener('click', event => {
        const button = event.target.closest?.('.themes .theme-choice, .color-pick button');
        if (!button || passing || still.matches) return;
        event.stopImmediatePropagation();
        running?.skipTransition();
        const box = button.getBoundingClientRect(), x = box.left + box.width / 2, y = box.top + box.height / 2;
        root.style.setProperty('--from-x', x + 'px');
        root.style.setProperty('--from-y', y + 'px');
        root.style.setProperty('--spread-to', Math.hypot(Math.max(x, innerWidth - x), Math.max(y, innerHeight - y)) + 360 + 'px');
        root.classList.add('spreading');
        const mine = running = document.startViewTransition(() => { passing = true; button.click(); passing = false; });
        mine.ready.catch(() => {});
        mine.finished.finally(() => { if (running === mine) { root.classList.remove('spreading'); running = undefined; } });
    }, true);
}

export function installEffects() {
    installSpread();
    installColorPick();
    installCarousel();
    document.querySelectorAll('.ui-fold').forEach(installPaper);
    installScene();
    installHold();
    addEventListener('click', event => {
        const button = event.target.closest?.('[data-effect]');
        if (!button) return;
        const effect = button.dataset.effect;
        if (effect === 'fold') fold(button);
        if (still.matches) return;
        if (effect === 'burst') burst(button);
        if (effect === 'wave') wave(button, event);
    });
    addEventListener('pointermove', event => {
        if (event.pointerType === 'touch' || still.matches) return;
        const button = event.target.closest?.('.ui-button');
        if (button) {
            const box = button.getBoundingClientRect();
            button.style.setProperty('--x', event.clientX - box.left + 'px');
            button.style.setProperty('--y', event.clientY - box.top + 'px');
        }
        const stage = document.querySelector('.order-stage');
        if (stage && stage.closest('section').contains(event.target)) {
            const box = stage.getBoundingClientRect();
            stage.style.setProperty('--turn-y', clamp((event.clientX - box.left - box.width / 2) / innerWidth, -.5, .5) * 14 + 'deg');
            stage.style.setProperty('--turn-x', clamp((box.top + box.height / 2 - event.clientY) / innerHeight, -.5, .5) * 12 + 'deg');
        }
    }, { passive: true });
    document.querySelectorAll('input[type="range"]').forEach(input => {
        const fill = () => input.style.setProperty('--at', (input.value - input.min) / (input.max - input.min) * 100 + '%');
        input.addEventListener('input', fill);
        fill();
    });
}

export const holes = [
    { name: 'First Orbit', par: 2, tee: [-10, 0, 0], gate: [10, 0, 0], planets: [
        { at: [-1, 0, -3.4], radius: 2.45, mass: 130, color: '#b572e8', shade: '#321451' },
    ] },
    { name: 'Binary Pass', par: 3, tee: [-11, -1, 1], gate: [11, 1, -2], planets: [
        { at: [-3, .3, -2.6], radius: 2.6, mass: 132, color: '#ef828d', shade: '#4d1f4a' },
        { at: [3.8, 1.8, 2.9], radius: 2.1, mass: 100, color: '#697eff', shade: '#252851' },
    ] },
    { name: 'The Lantern', par: 3, tee: [-11, 0, 0], gate: [11, 4, 0], planets: [
        { at: [-2.4, -.1, 0], radius: 2.8, mass: 155, color: '#f0a773', shade: '#532340' },
        { at: [4, -.8, -3.5], radius: 2.3, mass: 117, color: '#aa7bee', shade: '#261f52' },
        { at: [5, .3, 5], radius: 1.45, mass: 47, color: '#85abd9', shade: '#162f4b' },
    ] },
];

const radians = degrees => degrees * Math.PI / 180;
const offset = (a, b) => a.map((value, i) => value - b[i]);
const clamp = (value, min, max) => Math.max(min, Math.min(max, value));

export function trace(hole, start, controls, wasm) {
    const [direction, elevation, power, mass] = controls;
    const aim = radians(direction);
    const pitch = radians(elevation);
    const speed = [Math.cos(aim) * Math.cos(pitch) * power, Math.sin(pitch) * power,
        Math.sin(aim) * Math.cos(pitch) * power];
    let position = start.slice();
    const points = [position];
    const dt = 1 / 48;
    let result = 'Resting';
    for (let i = 0; i < 432; i++) {
        for (const planet of hole.planets) {
            const delta = offset(planet.at, position);
            const intensity = wasm.orbit_gravity(...delta, planet.mass * mass / 100);
            for (let axis = 0; axis < 3; axis++) speed[axis] += delta[axis] * intensity * dt;
        }
        position = position.map((value, axis) => value + speed[axis] * dt);
        points.push(position);
        if (wasm.orbit_contact(...offset(position, hole.gate), 1.10)) {
            result = 'Captured';
            break;
        }
        if (hole.planets.some(planet => wasm.orbit_contact(...offset(position, planet.at), planet.radius))) {
            result = 'Impact';
            break;
        }
        if (Math.abs(position[0]) > 17 || Math.abs(position[1]) > 12 || Math.abs(position[2]) > 14) {
            result = 'Out of bounds';
            break;
        }
        if (i > 120 && i % 2 === 0) {
            for (let axis = 0; axis < 3; axis++) speed[axis] *= .985;
        }
    }
    return { points, result };
}

function camera(width, height, rotation) {
    const ca = Math.cos(rotation);
    const sa = Math.sin(rotation);
    const tilt = .72;
    const ct = Math.cos(tilt);
    const st = Math.sin(tilt);
    const focal = Math.min(width * 1.12, height * 1.7);
    return ([x, y, z]) => {
        const lateral = x * ca - z * sa;
        const depth = x * sa + z * ca;
        const scale = focal / (28 + depth * ct + y * st);
        return [width / 2 + lateral * scale, height * .48 + (depth * st - y * ct) * scale, scale];
    };
}

function drawPath(ctx, project, points, color, dashed = false) {
    if (points.length < 2) return;
    ctx.beginPath();
    for (const [index, point] of points.entries()) {
        const [x, y] = project(point);
        if (index === 0) ctx.moveTo(x, y);
        else ctx.lineTo(x, y);
    }
    ctx.lineWidth = 1.6;
    ctx.strokeStyle = color;
    ctx.setLineDash(dashed ? [3, 5] : []);
    ctx.stroke();
    ctx.setLineDash([]);
}

function sphere(ctx, position, planet) {
    const [x, y, scale] = position;
    const radius = scale * planet.radius;
    const atmosphere = ctx.createRadialGradient(x, y, radius * .55, x, y, radius * 1.45);
    atmosphere.addColorStop(0, planet.color + '60');
    atmosphere.addColorStop(1, planet.color + '00');
    ctx.fillStyle = atmosphere;
    ctx.fillRect(x - radius * 1.5, y - radius * 1.5, radius * 3, radius * 3);

    const light = ctx.createRadialGradient(x - radius * .37, y - radius * .48, radius * .06,
        x + radius * .29, y + radius * .19, radius * 1.22);
    light.addColorStop(0, '#fce5ff');
    light.addColorStop(.28, planet.color);
    light.addColorStop(.82, planet.shade);
    light.addColorStop(1, '#0f1024');
    ctx.save();
    ctx.beginPath();
    ctx.arc(x, y, radius, 0, Math.PI * 2);
    ctx.clip();
    ctx.fillStyle = light;
    ctx.fillRect(x - radius, y - radius, radius * 2, radius * 2);
    for (let band = -2; band <= 2; band++) {
        ctx.beginPath();
        ctx.ellipse(x, y + band * radius * .29, radius * 1.16, radius * .19, -.3, 0, Math.PI * 2);
        ctx.strokeStyle = band % 2 ? '#0d113720' : '#f5e1ff18';
        ctx.lineWidth = radius * .09;
        ctx.stroke();
    }
    ctx.restore();
}

function marker(ctx, point, color, radius, filled = false) {
    const [x, y, scale] = point;
    ctx.save();
    ctx.shadowColor = color;
    ctx.shadowBlur = 12;
    ctx.strokeStyle = color;
    ctx.fillStyle = color;
    ctx.lineWidth = 2;
    ctx.beginPath();
    ctx.ellipse(x, y, Math.max(radius * scale, 2), Math.max(radius * scale * .73, 2), -.22, 0, Math.PI * 2);
    if (filled) ctx.fill(); else ctx.stroke();
    ctx.restore();
}

export function play(section, wasm) {
    const canvas = section.querySelector('canvas');
    const ctx = canvas.getContext('2d');
    if (!ctx) throw new Error('Canvas unavailable');
    const element = id => section.querySelector('#orbit-' + id);
    const status = element('status');
    const controlNames = ['aim', 'elevation', 'power', 'gravity'];
    const inputs = controlNames.map(element);
    const reduced = matchMedia('(prefers-reduced-motion: reduce)').matches;
    const stars = Array.from({ length: 155 }, (_, i) => [
        (Math.sin((i + 1) * 55.318) * 10000 % 1 + 1) % 1,
        (Math.sin((i + 1) * 99.271) * 10000 % 1 + 1) % 1, i % 17 === 0,
    ]);
    let current = 0;
    let strokes = 0;
    let total = 0;
    let landed = false;
    let tilt = .09;
    let flight;
    let preview;
    let position = holes[current].tee;
    let index = 0;
    let raf = 0;
    let active = false;
    let start;
    let drag;
    const selected = () => inputs.map(input => Number(input.value));
    const message = text => {
        const hole = holes[current];
        status.textContent = 'Hole ' + (current + 1) + '/3 · ' + hole.name + ' · Par ' + hole.par +
            ' · Strokes ' + strokes + (text ? ' · ' + text : '');
    };

    function draw() {
        const width = canvas.clientWidth;
        const height = canvas.clientHeight;
        if (!width || !height) return;
        const ratio = Math.min(devicePixelRatio || 1, 2);
        if (canvas.width !== Math.round(width * ratio) || canvas.height !== Math.round(height * ratio)) {
            canvas.width = Math.round(width * ratio);
            canvas.height = Math.round(height * ratio);
        }
        ctx.setTransform(ratio, 0, 0, ratio, 0, 0);
        const nebula = ctx.createRadialGradient(width * .68, height * .35, 0, width * .47, height * .5, width * .63);
        nebula.addColorStop(0, '#342047');
        nebula.addColorStop(.48, '#14182c');
        nebula.addColorStop(1, '#060a16');
        ctx.fillStyle = nebula;
        ctx.fillRect(0, 0, width, height);
        for (const [x, y, bright] of stars) {
            ctx.fillStyle = bright ? '#f6d5f7bc' : '#bbbed46b';
            ctx.fillRect(x * width, y * height, bright ? 2 : 1, bright ? 2 : 1);
        }

        const project = camera(width, height, tilt);
        const hole = holes[current];
        for (let line = -12; line <= 12; line += 3) {
            drawPath(ctx, project, [[-14, -3, line], [14, -3, line]], '#9a88d226');
            if (line % 3 === 0) drawPath(ctx, project, [[line, -3, -12], [line, -3, 12]], '#9a88d226');
        }
        marker(ctx, project(hole.tee), '#8fbaff', .42);
        marker(ctx, project(hole.gate), landed ? '#d9ffbc' : '#81fac5', .92);
        marker(ctx, project(hole.gate), '#81fac560', 1.24);
        if (flight && index > 1) drawPath(ctx, project, flight.points.slice(0, index + 1), '#fbe5ff');
        if (preview && !active && !landed) drawPath(ctx, project, preview.points.slice(0, 47), '#c3e1ffb0', true);
        const probe = active ? flight.points[index] : position;
        const objects = hole.planets.map(planet => ({ pos: project(planet.at), planet }));
        objects.push({ pos: project(probe) });
        objects.sort((a, b) => a.pos[2] - b.pos[2]);
        for (const { pos, planet } of objects) {
            if (planet) sphere(ctx, pos, planet);
            else marker(ctx, pos, '#fbf7ff', .18, true);
        }
    }

    function aim() {
        for (const input of inputs) {
            const unit = input.id.endsWith('gravity') ? '%' : input.id.endsWith('power') ? '' : '°';
            input.previousElementSibling.value = input.value + unit;
        }
        preview = active || landed ? null : trace(holes[current], position, selected(), wasm);
        draw();
    }

    function updateButtons() {
        element('shoot').disabled = active || landed;
        element('replay').disabled = active || !flight;
        element('next').hidden = !landed || current === holes.length - 1;
    }

    function animate(replay) {
        let began;
        active = true;
        index = 0;
        updateButtons();
        function frame(now) {
            began ??= now;
            index = reduced ? flight.points.length - 1 :
                Math.min(Math.floor((now - began) * .072), flight.points.length - 1);
            draw();
            if (index < flight.points.length - 1) {
                raf = requestAnimationFrame(frame);
                return;
            }
            active = false;
            if (replay) {
                message('Replay ended.');
            } else if (flight.result === 'Captured') {
                position = flight.points[index];
                landed = true;
                const score = wasm.orbit_score(strokes, holes[current].par);
                total += strokes;
                message(current === holes.length - 1 ? 'Course complete in ' + total + ' strokes.' :
                    'Gate captured. ' + (score === 0 ? 'Par.' : score < 0 ? 'Under par.' : 'Over par.'));
            } else if (flight.result === 'Resting') {
                position = flight.points[index];
                message('Probe at rest. Take the next shot here.');
            } else {
                position = start;
                message(flight.result + '. Back to the last launch point.');
            }
            updateButtons();
            aim();
        }
        raf = requestAnimationFrame(frame);
    }

    function shoot() {
        if (active || landed) return;
        strokes++;
        start = position;
        flight = trace(holes[current], position, selected(), wasm);
        message('Probe in flight.');
        animate(false);
    }

    function reset() {
        cancelAnimationFrame(raf);
        if (landed) total -= strokes;
        active = false;
        landed = false;
        flight = null;
        strokes = 0;
        position = holes[current].tee;
        for (const input of inputs) input.value = input.defaultValue;
        updateButtons();
        message('Aim for the green gate.');
        aim();
    }

    for (const input of inputs) input.addEventListener('input', aim);
    element('shoot').addEventListener('click', shoot);
    element('replay').addEventListener('click', () => { if (flight && !active) animate(true); });
    element('camera').addEventListener('click', () => { tilt += .42; draw(); });
    element('reset').addEventListener('click', reset);
    element('next').addEventListener('click', () => {
        if (!landed || current >= holes.length - 1) return;
        current++;
        landed = false;
        reset();
    });
    canvas.addEventListener('pointerdown', event => {
        if (active || landed || event.button !== 0) return;
        drag = [event.clientX, event.clientY, Number(inputs[0].value), Number(inputs[1].value)];
        canvas.setPointerCapture(event.pointerId);
    });
    canvas.addEventListener('pointermove', event => {
        if (!drag) return;
        inputs[0].value = clamp(drag[2] + (event.clientX - drag[0]) * .35, -60, 60);
        inputs[1].value = clamp(drag[3] - (event.clientY - drag[1]) * .35, -45, 45);
        aim();
    });
    for (const event of ['pointerup', 'pointercancel', 'lostpointercapture']) {
        canvas.addEventListener(event, () => { drag = undefined; });
    }
    canvas.addEventListener('keydown', event => {
        if (event.code !== 'Space') return;
        event.preventDefault();
        shoot();
    });
    new ResizeObserver(draw).observe(canvas);
    element('controls').hidden = false;
    status.hidden = false;
    canvas.dataset.playing = '';
    reset();
}

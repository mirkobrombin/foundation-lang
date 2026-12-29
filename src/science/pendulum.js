const second = 1 / Math.sqrt(9.80665);
const { instance } = await WebAssembly.instantiateStreaming(fetch('/science/pendulum.wasm'), {
    env: { system_sin: Math.sin, system_cos: Math.cos }
});
const { pendulum_advance: advance, pendulum_point: point, pendulum_fold: fold } = instance.exports;
const bits = value => new BigUint64Array(new Float64Array([value]).buffer)[0].toString();
const moved = (state, steps, system) => [0, 1, 2, 3].map(which => advance(...state, steps, system, which));
// The next number: the same digits with the last one changed.
const next = value => {
    const held = new Float64Array([value]);
    new BigUint64Array(held.buffer)[0] += 1n;
    return held[0];
};
const calm = matchMedia('(prefers-reduced-motion: reduce)').matches;

function pair(root) {
    const canvas = root.querySelector('canvas');
    const paint = canvas.getContext('2d');
    const status = root.querySelector('[role=status]');
    const pause = root.querySelector('.pause');
    const clock = root.querySelector('time');
    const names = root.querySelectorAll('.names span');
    let start = [2.5, 2.5], sides, steps, apart, running = false, visible = false, last = 0, owed = 0;

    function reset(from = start) {
        start = from;
        sides = [start, [start[0], next(start[1])]].map(from => ({ state: [...from, 0, 0], trail: [] }));
        steps = 0; apart = 0;
        [start[1], next(start[1])].forEach((value, i) => names[i].textContent = 'Starts at ' + value);
        status.textContent = '';
        draw();
    }
    function step() {
        steps++;
        sides.forEach(side => {
            side.state = moved(side.state, 1, 0);
            const [a, b] = side.state;
            side.trail.push([Math.sin(a) + Math.sin(b), Math.cos(a) + Math.cos(b)]);
            if (side.trail.length > 260) side.trail.shift();
        });
        if (!apart && Math.hypot(...[0, 1].map(i => sides[0].trail.at(-1)[i] - sides[1].trail.at(-1)[i])) > .2) {
            apart = steps;
            status.textContent = `They went different ways after ${(apart / 32 * second).toFixed(0)} seconds.`;
        }
    }
    function draw() {
        const ratio = devicePixelRatio || 1, width = canvas.clientWidth, height = canvas.clientHeight;
        if (canvas.width !== Math.round(width * ratio) || canvas.height !== Math.round(height * ratio)) {
            canvas.width = Math.round(width * ratio); canvas.height = Math.round(height * ratio);
        }
        const style = getComputedStyle(canvas), heading = style.getPropertyValue('--heading'), accent = style.getPropertyValue('--accent');
        paint.setTransform(ratio, 0, 0, ratio, 0, 0);
        paint.clearRect(0, 0, width, height);
        paint.lineCap = paint.lineJoin = 'round';
        const size = Math.min(width / 4, height / 2) / 2.12;
        sides.forEach(({ state: [a, b], trail }, index) => {
            const x = width * (index ? .75 : .25), y = height / 2;
            const place = ([dx, dy]) => [x + dx * size, y + dy * size];
            paint.strokeStyle = accent;
            paint.lineWidth = 1.5;
            for (let i = 1; i < trail.length; i++) {
                paint.globalAlpha = i / trail.length * .8;
                paint.beginPath(); paint.moveTo(...place(trail[i - 1])); paint.lineTo(...place(trail[i])); paint.stroke();
            }
            paint.globalAlpha = 1;
            const elbow = [Math.sin(a), Math.cos(a)], end = [elbow[0] + Math.sin(b), elbow[1] + Math.cos(b)];
            paint.strokeStyle = heading; paint.lineWidth = Math.max(2, size / 28);
            paint.beginPath(); paint.moveTo(x, y); paint.lineTo(...place(elbow)); paint.lineTo(...place(end)); paint.stroke();
            [[elbow, heading], [end, accent]].forEach(([spot, color]) => {
                paint.fillStyle = color; paint.beginPath(); paint.arc(...place(spot), size / 12, 0, 7); paint.fill();
            });
        });
        clock.textContent = (steps / 32 * second).toFixed(1) + ' s';
    }
    function frame(now) {
        if (!running || !visible) { last = 0; return; }
        if (last) owed += Math.min(now - last, 100) / 1000 / second * 32;
        last = now;
        for (; owed >= 1; owed--) step();
        draw();
        requestAnimationFrame(frame);
    }
    function run(on) {
        running = on;
        pause.textContent = on ? 'Pause' : 'Play';
        if (on) requestAnimationFrame(frame);
    }
    pause.addEventListener('click', () => run(!running));
    root.querySelector('.again').addEventListener('click', () => { reset(); if (!running) run(true); });
    new IntersectionObserver(([entry]) => {
        const seen = entry.isIntersecting;
        if (seen && !visible && running) requestAnimationFrame(frame);
        visible = seen;
    }).observe(canvas);
    new ResizeObserver(draw).observe(canvas);
    matchMedia('(prefers-color-scheme: dark)').addEventListener('change', draw);
    reset();
    root.querySelector('.controls').hidden = false;
    run(!calm);
    return from => { reset(from); run(true); };
}

function result(row) {
    const from = [2, 2, 0, 0];
    [0, 1].forEach(system => {
        const cell = row.querySelector(system ? '.system' : '.package');
        cell.textContent = moved(from, 32000, system)[0];
        if (!system) row.classList.add(cell.textContent === row.dataset.expected ? 'same' : 'different');
    });
    row.querySelector('.verdict').textContent = row.classList.contains('same') ? 'Same number' : 'Another number';
}

const stops = [[255, 236, 228], [255, 140, 166], [230, 36, 118], [132, 22, 128], [58, 22, 96], [22, 14, 44]];
export function shade(steps, most) {
    if (!steps) return [21, 18, 23];
    const at = Math.log(steps / 36) / Math.log(most / 36) * (stops.length - 1), low = Math.min(Math.max(Math.floor(at), 0), stops.length - 2);
    const part = Math.min(Math.max(at - low, 0), 1);
    return stops[low].map((value, i) => value + (stops[low + 1][i] - value) * part);
}

function map(root, send) {
    const canvas = root.querySelector('canvas'), paint = canvas.getContext('2d'), size = canvas.width;
    const button = root.querySelector('button'), status = root.querySelector('[role=status]');
    const known = JSON.parse(root.dataset.rows), most = Number(root.dataset.steps);
    canvas.addEventListener('click', event => {
        const box = canvas.getBoundingClientRect();
        const at = (value, start, length) => (value - start) / length - .5;
        send([at(event.clientX, box.left, box.width) * 2 * Math.PI, -at(event.clientY, box.top, box.height) * 2 * Math.PI]);
        document.getElementById('pair').scrollIntoView({ behavior: calm ? 'auto' : 'smooth', block: 'center' });
    });
    button.hidden = false;
    button.addEventListener('click', () => {
        button.disabled = true;
        paint.clearRect(0, 0, size, size);
        let row = 0, column = 0, sum = 1, same = 0, line = paint.createImageData(size, 1);
        const begun = performance.now();
        const work = () => {
            const until = performance.now() + 14;
            while (performance.now() < until && row < size) {
                const steps = point(column, row, size, most);
                sum = fold(sum, steps);
                line.data.set([...shade(steps, most), 255], column * 4);
                if (++column < size) continue;
                paint.putImageData(line, 0, row);
                if (bits(sum) === known[row]) same++;
                row++; column = 0; sum = 1;
            }
            const time = ((performance.now() - begun) / 1000).toFixed(0);
            status.textContent = row < size ? `Row ${row} of ${size}` : same === size
                ? `All ${size} rows are the same as on my computer. It took ${time} seconds here.`
                : `${same} of ${size} rows are the same as on my computer.`;
            if (row < size) setTimeout(work); else button.disabled = false;
        };
        work();
    });
}

const send = pair(document.getElementById('pair'));
result(document.getElementById('here'));
map(document.getElementById('map'), send);

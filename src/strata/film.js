/* The controls of the film. `wish` passes what the visitor wants on to the scene. */
export function film(section, wish) {
    const find = (name) => section.querySelector(name);
    const finder = find('.finder'), line = find('.line'), clock = find('time'), play = find('.play');
    const caption = find('.caption');
    /* What the waves in the jump leave of the picture, and when. */
    const parts = [[9.4, 'Without light'], [10.8, 'Without color'], [12.2, 'Only the direction of each face'], [13.6, 'Only the edges'], [15, '']];
    const still = matchMedia('(prefers-reduced-motion: reduce)').matches;
    let playing = !still, held = false, pulled = null, shown;

    const stamp = (time) => {
        clock.textContent = `00:${String(Math.floor(time)).padStart(2, '0')}:${String(Math.floor(time % 1 * 24)).padStart(2, '0')}`;
        const words = parts.findLast(([start]) => start <= time)?.[1] ?? '';
        if (words) caption.textContent = words;
        caption.classList.toggle('told', words !== '');
    };
    const run = (on) => {
        playing = on;
        play.classList.toggle('paused', !on);
        play.setAttribute('aria-label', on ? 'Pause' : 'Play');
        wish({ playing: on });
    };
    const seek = (time) => { line.value = time; stamp(time); wish({ seek: time }); };

    play.hidden = still;
    play.addEventListener('click', () => run(!playing));
    line.addEventListener('pointerdown', () => { held = true; wish({ playing: false }); });
    addEventListener('pointerup', () => { if (held) { held = false; wish({ playing }); } });
    addEventListener('pointercancel', () => { if (held) { held = false; wish({ playing }); } });
    line.addEventListener('input', () => seek(Number(line.value)));
    find('.zoom').addEventListener('input', (event) => wish({ zoom: 2 ** Number(event.target.value) }));

    /* Pulling at the picture moves the camera around what it films. It goes back when it is let go. */
    const picture = find('.picture');
    picture.addEventListener('pointerdown', (event) => {
        if (event.button) return;
        pulled = { id: event.pointerId, x: event.clientX, y: event.clientY };
        picture.setPointerCapture(event.pointerId);
        finder.classList.add('pulled');
    });
    picture.addEventListener('pointermove', (event) => {
        if (pulled?.id !== event.pointerId) return;
        wish({ x: (pulled.x - event.clientX) / picture.clientWidth * 4.5, y: (event.clientY - pulled.y) / picture.clientHeight * 1.6 });
    });
    const drop = () => { if (pulled) { pulled = null; wish({ x: 0, y: 0 }); } };
    for (const name of ['pointerup', 'pointercancel', 'lostpointercapture']) picture.addEventListener(name, drop);

    if (still) seek(12);
    run(playing);
    return {
        section,
        at(time) { if (!held) line.value = time; stamp(time); },
        show(on) {
            if (on === shown) return;
            shown = on;
            finder.classList.toggle('rolling', on);
            finder.inert = !on;
            if (!on) drop();
        }
    };
}

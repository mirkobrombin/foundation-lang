/* The player of the series: it covers the page, and its button at the top right fills the screen. */
/* A dialog itself may not fill the screen, so its content does. */
const player = document.querySelector('.player'), box = player.querySelector('.screen'), video = player.querySelector('video'), full = player.querySelector('.full');
const out = 'M8 4h2v6H4V8h4zM14 4h2v4h4v2h-6zM4 14h6v6H8v-4H4zM14 14h6v2h-4v4h-2z', into = full.querySelector('path').getAttribute('d');
const filled = () => document.fullscreenElement ?? document.webkitFullscreenElement;
const leave = () => (document.exitFullscreen ?? document.webkitExitFullscreen)?.call(document);
let resting;

const wake = () => {
    player.classList.remove('quiet');
    clearTimeout(resting);
    resting = setTimeout(() => { if (!video.paused) player.classList.add('quiet'); }, 2500);
};
/* What was watched stays in this browser: the episode to go on with, and how far each one got. */
const main = document.querySelector('[data-go]'), count = document.querySelectorAll('.episodes [data-play]').length;
let kept = { next: 1, at: {} };
try { kept = { ...kept, ...JSON.parse(localStorage.getItem('hold-on')) }; } catch { /* The browser may keep nothing. */ }
const name = () => {
    const { next, at } = kept, seen = next > count, begun = next > 1 || at[next] > 0;
    main.dataset.play = seen ? 1 : next;
    main.querySelector('span').textContent = seen ? 'Watch again' : begun ? `Continue episode ${next}` : 'Play episode 1';
};
const keep = () => {
    const number = Number(video.dataset.number);
    if (!number || video.readyState < 1) return;
    /* The titles at the end count as seen. */
    const over = video.duration - video.currentTime < 5;
    if (!over && video.currentTime < 1) return;
    kept.at[number] = over ? 0 : video.currentTime;
    kept.next = over ? number + 1 : number;
    try { localStorage.setItem('hold-on', JSON.stringify(kept)); } catch { /* The same. */ }
    name();
};
for (const button of document.querySelectorAll('[data-play]')) button.addEventListener('click', () => {
    const number = button.dataset.play, episode = `/strata/hold-on/episode-${number}`;
    if (video.dataset.number !== number) {
        video.poster = episode + '.jpg?v=2';
        video.src = episode + '.mp4?v=2';
        video.dataset.number = number;
        const from = kept.at[number];
        if (from) video.addEventListener('loadedmetadata', () => { video.currentTime = from; }, { once: true });
    }
    player.setAttribute('aria-label', `Episode ${number}`);
    player.showModal(); video.play().catch(() => {}); wake();
});
let saved = 0;
video.addEventListener('timeupdate', () => { if (Math.abs(video.currentTime - saved) > 3) { saved = video.currentTime; keep(); } });
for (const event of ['pause', 'ended']) video.addEventListener(event, keep);
name();
/* A link such as #episode-2 opens that episode. */
const linked = location.hash.match(/^#episode-(\d+)$/);
if (linked) document.querySelector(`.episodes [data-play="${linked[1]}"]`)?.click();
player.querySelector('.back').addEventListener('click', () => player.close());
player.addEventListener('close', () => { video.pause(); if (filled()) leave(); });

full.addEventListener('click', async () => {
    if (filled()) return leave();
    const ask = box.requestFullscreen ?? box.webkitRequestFullscreen;
    /* iPhones only fill the screen with the video itself. */
    if (!ask) return video.webkitEnterFullscreen?.();
    try { await ask.call(box); await screen.orientation?.lock?.('landscape'); } catch { /* A computer does not turn its screen. */ }
});
const show = () => {
    const on = Boolean(filled());
    full.setAttribute('aria-pressed', String(on));
    full.setAttribute('aria-label', on ? 'Leave full screen' : 'Full screen');
    full.querySelector('path').setAttribute('d', on ? out : into);
};
for (const name of ['fullscreenchange', 'webkitfullscreenchange']) document.addEventListener(name, show);
for (const name of ['pointermove', 'pointerdown', 'keydown']) player.addEventListener(name, wake);
for (const name of ['play', 'pause', 'ended']) video.addEventListener(name, wake);

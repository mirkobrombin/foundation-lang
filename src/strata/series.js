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
for (const button of document.querySelectorAll('[data-play]')) button.addEventListener('click', () => {
    const episode = `/strata/hold-on/episode-${button.dataset.play}`;
    /* The same episode goes on from where it was. */
    if (video.getAttribute('src') !== episode + '.mp4') { video.poster = episode + '.jpg'; video.src = episode + '.mp4'; }
    player.setAttribute('aria-label', button.getAttribute('aria-label') ?? button.textContent.trim());
    player.showModal(); video.play().catch(() => {}); wake();
});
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

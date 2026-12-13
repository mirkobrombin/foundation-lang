import './intro.css';

const intro = document.querySelector('#lessons');
const lab = document.querySelector('.lab');
const steps = [...intro.querySelectorAll('.reel-story section')];
const progress = [...intro.querySelectorAll('.reel-progress button')];
const pause = intro.querySelector('#pause-lessons');
const back = intro.querySelector('#previous-lesson');
const next = intro.querySelector('#next-lesson');
const replay = document.querySelector('#intro-again');
const reduce = matchMedia('(prefers-reduced-motion: reduce)');
let current = 0;
let elapsed = 0;
let paused = reduce.matches;
let changing = false;
let timer;

function slide(i) {
    if (changing) return;
    if (i >= steps.length) return flip(false);
    current = Math.max(0, i);
    elapsed = 0;
    steps.forEach((step, index) => {
        step.hidden = index !== current;
        progress[index].setAttribute('aria-current', index === current ? 'step' : 'false');
        progress[index].style.setProperty('--played', index < current ? '100%' : '0%');
    });
    back.disabled = current === 0;
    next.textContent = current === steps.length - 1 ? 'Open editor →' : 'Next →';
}

function play(value) {
    paused = !value;
    pause.textContent = paused ? 'Play' : 'Pause';
    intro.classList.toggle('paused', paused);
}

function start() {
    slide(0);
    play(!reduce.matches);
    clearInterval(timer);
    timer = setInterval(() => {
        if (document.hidden || paused || changing) return;
        elapsed += 50;
        progress[current].style.setProperty('--played', elapsed / 120 + '%');
        if (elapsed >= 12000) slide(current + 1);
    }, 50);
}

async function flip(open) {
    if (changing) return;
    changing = true;
    clearInterval(timer);
    const [from, to] = open ? [lab, intro] : [intro, lab];
    const pose = angle => 'perspective(1400px) rotateY(' + angle + 'deg)';
    const sign = open ? -1 : 1;
    const duration = reduce.matches ? 0 : 240;
    from.inert = true;
    window.scrollTo(0, 0);
    await from.animate({ transform: [pose(0), pose(-90 * sign)] }, {duration,easing:'ease-in'}).finished;
    from.hidden = true;
    to.hidden = false;
    to.inert = false;
    await to.animate({ transform: [pose(90 * sign), pose(0)] }, {duration,easing:'ease-out'}).finished;
    changing = false;
    if (open) start();

    (open ? pause : document.querySelector('#readme-tab')).focus({preventScroll:true});
}

progress.forEach((button, i) => button.onclick = () => slide(i));
pause.onclick = () => play(paused);
next.onclick = () => slide(current + 1);
back.onclick = () => slide(current - 1);
intro.querySelector('#skip-lessons').onclick = () => flip(false);
replay.onclick = () => flip(true);
document.addEventListener('keydown', event => {
    if (intro.hidden || changing) return;
    if (event.key === 'ArrowRight') slide(current + 1);
    if (event.key === 'ArrowLeft') slide(current - 1);
    if (event.key === 'Escape') flip(false);
});
let touch;
intro.ontouchstart = event => touch = event.touches[0].clientX;
intro.ontouchend = event => {
    const distance = event.changedTouches[0].clientX - touch;
    if (Math.abs(distance) > 60) slide(current + Math.sign(distance));
};
start();

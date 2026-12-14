import './intro.css';
import { Flipped, InstallReels, ReelKey, SlideBy } from './intro.fn';

const intro = document.querySelector('#lessons');
const lab = document.querySelector('.lab');
const reduce = matchMedia('(prefers-reduced-motion: reduce)');
const integers = new Map();
const flags = new Map();

export function readIndex(name) { return integers.get(name) ?? 0; }
export function writeIndex(name, value) { integers.set(name, value); }
export function readFlag(name) { return flags.get(name) ?? false; }
export function writeFlag(name, value) { flags.set(name, value); }
export function isDocumentHidden() { return document.hidden; }
export function reducedMotion() { return reduce.matches; }

export function setElapsed(index, elapsed) { setProgress(index, elapsed / 120); }
export function setProgress(index, value) {
    intro.querySelectorAll('.reel-progress button')[index].style.setProperty('--played', value + '%');
}

export function setPaused(paused) {
    intro.classList.toggle('paused', paused);
}

export async function showReels(open) {
    const [from, to] = open ? [lab, intro] : [intro, lab];
    const pose = angle => 'perspective(1400px) rotateY(' + angle + 'deg)';
    const sign = open ? -1 : 1;
    const duration = reduce.matches ? 0 : 240;
    from.inert = true;
    window.scrollTo(0, 0);
    await from.animate({ transform: [pose(0), pose(-90 * sign)] }, { duration, easing: 'ease-in' }).finished;
    from.hidden = true;
    to.hidden = false;
    to.inert = false;
    await to.animate({ transform: [pose(90 * sign), pose(0)] }, { duration, easing: 'ease-out' }).finished;
    Flipped(open);
    document.querySelector(open ? '#pause-lessons' : '#readme-tab').focus({ preventScroll: true });
}

document.addEventListener('keydown', event => ReelKey(event.key));
let touch = 0;
intro.ontouchstart = event => { touch = event.touches[0].clientX; };
intro.ontouchend = event => SlideBy(event.changedTouches[0].clientX - touch);

InstallReels();

import { mount } from './scene.js';
import { film } from './film.js';
import { land, walk } from './walk.js';

const page = document.querySelector('.strata-page');
const tell = mount(page.querySelector('.stage'), (word) => { if (word === 'failed') { page.classList.remove('films'); ask(); } else cinema.at(word.time); });
const cinema = film(page.querySelector('.cinema'), (wish) => tell({ film: wish }));
page.classList.add('films');
/* The section of the film was hidden until now, so the browser could not go there by itself. */
if (location.hash === '#film') scrollTo({ top: scrollY + cinema.section.getBoundingClientRect().top + innerHeight * 0.4, behavior: 'instant' });
const packages = [...document.querySelectorAll('.packages li')];
let held = -1, chosen = -1;

const ask = walk(page, tell, cinema);

/* Each package is a layer of the last figure. The first of the list is the highest. */
function hold(at) {
    if (held === at) return;
    held = at;
    packages.forEach((item, i) => item.classList.toggle('held', i === at));
    tell({ held: at < 0 ? -1 : packages.length - 1 - at });
}
packages.forEach((item, i) => {
    item.addEventListener('pointerenter', () => hold(chosen = i));
    item.addEventListener('pointerleave', () => hold(chosen = -1));
    item.addEventListener('focusin', () => hold(chosen = i));
    item.addEventListener('focusout', () => hold(chosen = -1));
});

const calm = matchMedia('(prefers-reduced-motion: reduce)').matches;
if (!calm) {
    let turn = 0;
    setInterval(() => { if (chosen < 0) hold(turn++ % packages.length); }, 1700);
}

land(page);

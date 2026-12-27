import { mount } from './scene.js';

const tell = mount(document.querySelector('.strata-page .stage'));
const sections = [...document.querySelectorAll('.strata-page [data-aside]')];
const narrow = matchMedia('(max-width: 56rem)');
const packages = [...document.querySelectorAll('.packages li')];
const last = sections.length - 1;
let asked = false, held = -1, chosen = -1;

/* The figure follows the scroll: it stays while a section is in the middle and changes on the way to the next one. */
function follow() {
    asked = false;
    const middle = innerHeight / 2;
    const middles = sections.map((section) => { const box = section.getBoundingClientRect(); return box.top + box.height / 2; });
    let from = middles.findLastIndex((at) => at <= middle);
    from = Math.max(0, Math.min(from, last));
    const to = Math.min(from + 1, last);
    const way = to === from ? 0 : (middle - middles[from]) / (middles[to] - middles[from]);
    const step = Math.min(1, Math.max(0, (way - 0.25) / 0.5));
    const part = step * step * (3 - 2 * step);
    const aside = (at) => Number(sections[at].dataset.aside);
    tell({ progress: from + part, aside: narrow.matches ? 0 : aside(from) + (aside(to) - aside(from)) * part, raise: narrow.matches ? 0.46 : 0 });
}
const ask = () => { if (!asked) { asked = true; requestAnimationFrame(follow); } };
addEventListener('scroll', ask, { passive: true });
addEventListener('resize', ask);
follow();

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
    const seen = new IntersectionObserver((entries) => {
        for (const entry of entries) if (entry.isIntersecting) { entry.target.classList.add('landed'); seen.unobserve(entry.target); }
    }, { threshold: 0.12 });
    for (const block of document.querySelectorAll('.strata-page .block')) { block.classList.add('falls'); seen.observe(block); }
}

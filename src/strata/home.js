import { mount } from './scene.js';

const stage = document.querySelector('.strata-home .stage');
const tell = mount(stage);
const narrow = matchMedia('(max-width: 56rem)');
const lay = () => tell(narrow.matches ? { aside: 0, raise: 0.42 } : { aside: 0.44, raise: 0 });
lay();
narrow.addEventListener('change', lay);

/* The logo, the hills and the car take turns. */
if (!matchMedia('(prefers-reduced-motion: reduce)').matches) {
    const turns = [0, 1, 2, 1];
    let at = 0;
    setInterval(() => {
        if (!stage.classList.contains('live') || document.hidden) return;
        at = (at + 1) % turns.length;
        tell({ progress: turns[at] });
    }, 5200);
}

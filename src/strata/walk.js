const mix = (a, b, part) => a + (b - a) * part;

/* Ties the figure of the scene to the scroll: it stays while a section is in the middle and changes on the way to the next one.
   A section with `data-long` holds its figure while it fills the window. The film, if the page has one, is entered through the lens. */
export function walk(page, tell, cinema) {
    const sections = [...page.querySelectorAll('[data-aside]')];
    const narrow = matchMedia('(max-width: 56rem)');
    const last = sections.length - 1;
    let asked = false;

    function follow() {
        asked = false;
        const middle = innerHeight / 2;
        const holds = sections.map((section) => {
            const box = section.getBoundingClientRect();
            const half = section === cinema?.section ? middle : 'long' in section.dataset ? Math.min(middle, box.height / 2) : box.height / 2;
            return [box.top + half, box.bottom - half];
        });
        let from = holds.findLastIndex(([first]) => first <= middle);
        from = Math.max(0, Math.min(from, last));
        const to = Math.min(from + 1, last);
        const way = to === from ? 0 : Math.max(0, (middle - holds[from][1]) / (holds[to][0] - holds[from][1]));
        /* The way into the lens waits until the text is gone. */
        const filmed = cinema && sections[to] === cinema.section;
        const step = Math.min(1, Math.max(0, (way - (filmed ? 0.55 : 0.25)) / (filmed ? 0.4 : 0.5)));
        const part = step * step * (3 - 2 * step);
        const aside = (at) => Number(sections[at].dataset.aside);
        if (cinema) {
            const frame = cinema.section.getBoundingClientRect();
            cinema.show(page.classList.contains('films') && frame.top < 2 && frame.bottom > innerHeight - 2);
        }
        tell({ progress: from + part, aside: narrow.matches ? 0 : mix(aside(from), aside(to), part), raise: narrow.matches ? 0.46 : 0 });
    }
    const ask = () => { if (!asked) { asked = true; requestAnimationFrame(follow); } };
    addEventListener('scroll', ask, { passive: true });
    addEventListener('resize', ask);
    follow();
    return ask;
}

/* Blocks land when they come into view. */
export function land(page) {
    if (matchMedia('(prefers-reduced-motion: reduce)').matches) return;
    const seen = new IntersectionObserver((entries) => {
        for (const entry of entries) if (entry.isIntersecting) { entry.target.classList.add('landed'); seen.unobserve(entry.target); }
    }, { threshold: 0.12 });
    for (const block of page.querySelectorAll('.block')) { block.classList.add('falls'); seen.observe(block); }
}

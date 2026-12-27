const place = '/strata/scene/';

/* Shows the blocks on a canvas. `stage` gets the class "live" with the first picture. Returns the function that tells the scene what changed. `hear` gets the time of the film, or "failed". */
export function mount(stage, hear = () => {}) {
    const still = matchMedia('(prefers-reduced-motion: reduce)');
    let canvas, send, failed = false, seen = false;
    const kept = {};

    const heard = (word) => {
        if (word.time !== undefined || word === 'failed') hear(word);
        if (word === 'shown') stage.classList.add('live');
        if (word === 'failed') { failed = true; canvas.remove(); stage.classList.remove('live'); }
    };
    const tell = (news) => { Object.assign(kept, news, news.film && { film: { ...kept.film, ...news.film } }); if (send) send(news); };

    const start = async () => {
        canvas = document.createElement('canvas');
        canvas.setAttribute('aria-hidden', 'true');
        stage.prepend(canvas);
        const early = [];
        send = (news) => early.push(news);
        try {
            if (canvas.transferControlToOffscreen && window.Worker) {
                const worker = new Worker(place + 'worker.js', { type: 'module' });
                worker.onmessage = ({ data }) => heard(data);
                worker.onerror = () => heard('failed');
                const drawn = canvas.transferControlToOffscreen();
                worker.postMessage({ ...kept, canvas: drawn }, [drawn]);
                send = (news) => worker.postMessage(news);
            } else {
                const source = place + 'run.js';
                const { run } = await import(/* @vite-ignore */ source);
                send = await run(canvas, heard);
                send(kept);
            }
        } catch {
            heard('failed');
        }
    };

    const size = () => {
        const box = stage.getBoundingClientRect();
        const sharp = Math.min(devicePixelRatio || 1, 2, Math.sqrt(2600000 / Math.max(1, box.width * box.height)));
        tell({ width: Math.round(box.width * sharp), height: Math.round(box.height * sharp), still: still.matches });
    };
    new ResizeObserver(size).observe(stage);
    still.addEventListener('change', size);
    new IntersectionObserver(([entry]) => {
        seen = entry.isIntersecting;
        tell({ running: seen });
        if (seen && !canvas && !failed) start();
    }, { rootMargin: '10%' }).observe(stage);
    if (matchMedia('(hover: hover)').matches) {
        addEventListener('pointermove', (event) => {
            if (!seen) return;
            const box = stage.getBoundingClientRect();
            tell({ x: (event.clientX - box.left) / box.width * 2 - 1, y: 1 - (event.clientY - box.top) / box.height * 2 });
        }, { passive: true });
        document.documentElement.addEventListener('pointerleave', () => tell({ x: 9, y: 9 }));
    }
    return tell;
}

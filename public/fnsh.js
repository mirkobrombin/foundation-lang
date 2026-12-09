const demo = document.querySelector("[data-shell-demo]");

if (demo) {
    const controls = demo.querySelector(".shell-demo-controls");
    const buttons = Array.from(controls.querySelectorAll("[aria-controls]"));
    const panels = buttons.map(button => document.getElementById(button.getAttribute("aria-controls")));
    const replay = controls.querySelector(".shell-replay");
    const reducedMotion = window.matchMedia("(prefers-reduced-motion: reduce)");
    let active = 0;
    let timer;

    function clearPlayback() {
        window.clearTimeout(timer);
        demo.querySelectorAll("[data-pending]").forEach(line => line.removeAttribute("data-pending"));
        demo.querySelectorAll(".shell-line").forEach(line => {
            const frames = Array.from(line.querySelectorAll("[data-shell-frame]"));
            frames.forEach((frame, position) => frame.hidden = position !== frames.length - 1);
        });
        replay.textContent = "Replay";
    }

    buttons.forEach((button, index) => {
        button.addEventListener("click", () => {
            clearPlayback();
            active = index;
            buttons.forEach((scene, position) => {
                const selected = position === index;
                scene.setAttribute("aria-pressed", String(selected));
                panels[position].hidden = !selected;
            });
        });
    });

    replay.addEventListener("click", () => {
        const playing = replay.textContent === "Stop";
        clearPlayback();
        if (playing || reducedMotion.matches) return;
        const lines = Array.from(panels[active].querySelectorAll(".shell-line"));
        lines.forEach(line => line.setAttribute("data-pending", ""));
        replay.textContent = "Stop";
        let index = 0;
        function showLine() {
            const line = lines[index++];
            line.removeAttribute("data-pending");
            const frames = Array.from(line.querySelectorAll("[data-shell-frame]"));
            if (frames.length) {
                playFrame(frames, 0);
                return;
            }
            advance(line.matches(".shell-command, .shell-external") ? 380 : 230);
        }
        function advance(delay) {
            if (index === lines.length) clearPlayback();
            else timer = window.setTimeout(showLine, delay);
        }
        function playFrame(frames, step) {
            frames.forEach((frame, position) => frame.hidden = position !== step);
            if (step + 1 === frames.length) advance(450);
            else timer = window.setTimeout(() => playFrame(frames, step + 1), 720);
        }
        showLine();
    });
    controls.hidden = false;
    if (reducedMotion.matches) replay.hidden = true;
    reducedMotion.addEventListener("change", () => {
        clearPlayback();
        replay.hidden = reducedMotion.matches;
    });
}

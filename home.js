const carousel = document.querySelector(".example-carousel");
const hero = carousel.closest(".intro");
const controls = carousel.querySelector(".example-controls");
const indicators = Array.from(controls.querySelectorAll(".example-progress"));
const slides = indicators.map(button => document.getElementById(button.getAttribute("aria-controls")));
const playback = controls.querySelector(".example-playback");
let current = 0;

function showExample(next) {
    if (next === current) return;

    slides[current].hidden = true;
    slides[next].hidden = false;
    current = next;

    indicators.forEach((button, index) => {
        if (index === current) button.setAttribute("aria-current", "true");
        else button.removeAttribute("aria-current");
        button.classList.toggle("is-viewed", index < current);
    });
}

indicators.forEach((button, index) => {
    button.addEventListener("click", () => showExample(index));
    button.addEventListener("animationend", event => {
        if (event.animationName === "example-progress" && index === current) {
            showExample((current + 1) % slides.length);
        }
    });
});

playback.addEventListener("click", () => {
    const paused = controls.classList.toggle("is-paused");
    playback.textContent = paused ? "Play" : "Pause";
});

hero.addEventListener("pointerenter", event => {
    if (event.pointerType === "mouse") hero.classList.add("is-hovered");
});

hero.addEventListener("pointerleave", event => {
    if (event.pointerType === "mouse") hero.classList.remove("is-hovered");
});

controls.hidden = false;

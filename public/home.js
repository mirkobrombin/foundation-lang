const files = document.querySelectorAll(".file-list button");
for (const file of files) {
    file.addEventListener("click", () => {
        for (const other of files) {
            other.setAttribute("aria-pressed", String(file === other));
            document.getElementById(other.getAttribute("aria-controls")).hidden = other !== file;
        }
    });
}

for (const button of document.querySelectorAll(".source-code .copy")) {
    const icon = button.firstElementChild;
    let timer;
    button.addEventListener("click", async () => {
        const code = button.previousElementSibling;
        try {
            await navigator.clipboard.writeText(code.textContent);
            button.textContent = "Copied";
        } catch {
            window.getSelection().selectAllChildren(code);
            button.textContent = "Selected";
        }
        clearTimeout(timer);
        timer = setTimeout(() => button.replaceChildren(icon), 1600);
    });
}

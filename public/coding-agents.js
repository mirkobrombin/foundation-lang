const button = document.querySelector('#copy-task');
const task = document.querySelector('#task-text');
const status = document.querySelector('#copy-status');

if (navigator.clipboard) {
    button.hidden = false;
    button.addEventListener('click', async () => {
        try {
            await navigator.clipboard.writeText(task.textContent);
            status.textContent = 'Task copied.';
        } catch {
            status.textContent = 'Select the task text to copy it.';
        }
    });
}

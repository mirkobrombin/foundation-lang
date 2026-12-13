let modulePromise;
export function engine() {
    modulePromise ??= fetch('/examples/runtime/examples.wasm')
        .then(response => {
            if (!response.ok) throw new Error('Example runtime unavailable');
            return response.arrayBuffer();
        })
        .then(bytes => WebAssembly.instantiate(bytes))
        .then(module => module.instance.exports)
        .catch(error => {
            modulePromise = undefined;
            throw error;
        });
    return modulePromise;
}

export function bindOrder(root) {
    const status = root.querySelector('[data-output="order"]');
    let order = 0;
    const states = ['Draft', 'Submitted', 'Paid', 'Cancelled'];
    root.querySelector('[data-demo=order]').addEventListener('click', async event => {
        const button = event.target.closest('button');
        if (!button) return;
        try {
            const wasm = await engine();
            const value = Number(button.value);
            const next = value < 0 ? 0 : wasm.example_transition(order, value);
            if (next < 0) {
                status.textContent = button.textContent.trim() + ' is invalid in ' + states[order] + '.';
                return;
            }
            order = next;
            for (const state of root.querySelectorAll('[data-order-state]')) {
                if (Number(state.dataset.orderState) === order) state.setAttribute('aria-current', 'step');
                else state.removeAttribute('aria-current');
            }
            status.textContent = 'State: ' + states[order];
        } catch {
            status.textContent = 'The state machine could not run.';
        }
    });
}

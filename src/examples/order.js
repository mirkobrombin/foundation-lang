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

async function loadGo() {
    importScripts('/port-runtime/wasm_exec.js');
    const go = new self.Go();
    const response = await fetch('/port-runtime/notes.wasm');
    const { instance } = await WebAssembly.instantiateStreaming(response, go.importObject);
    go.run(instance);
    return self.note;
}

async function loadWasm(bytes) {
    const { instance } = await WebAssembly.instantiate(bytes);
    const wasm = instance.exports;
    const encoder = new TextEncoder();
    const decoder = new TextDecoder();
    return line => {
        const input = encoder.encode(line);
        if (input.length > 16384) throw Error('The notebook exceeds 16 KiB.');
        new Uint8Array(wasm.memory.buffer, wasm.input(), input.length).set(input);
        const start = wasm.render(input.length);
        return decoder.decode(new Uint8Array(wasm.memory.buffer, start, wasm.length()));
    };
}

async function loadSource(language, source) {
    if (language === 'go') return loadGo();
    if (language === 'rs') {
        const response = await fetch('/port-runtime/rust.wasm');
        return loadWasm(await response.arrayBuffer());
    }
    if (language === 'py') {
        importScripts('/port-runtime/py/pyodide.js');
        const python = await loadPyodide({indexURL: self.location.origin + '/port-runtime/py/'});
        python.FS.writeFile('notes.py', source);
        return python.runPython([
            'from notes import command',
            'def render(transcript):',
            '    notes = []',
            '    for line in transcript.split("\\n"):',
            '        result = command(notes, line)',
            '    return result',
            'render',
        ].join('\n'));
    }
    if (language === 'ts') {
        importScripts('/port-runtime/ts/lib/typescript.js');
        source = ts.transpileModule(source, {
            compilerOptions: {target: ts.ScriptTarget.ES2022, module: ts.ModuleKind.None},
        }).outputText;
    }
    const script = URL.createObjectURL(new Blob([source], {type:'text/javascript'}));
    try {
        importScripts(script);
    } finally {
        URL.revokeObjectURL(script);
    }
    return transcript => {
        const notes = [];
        let result;
        for (const line of transcript.split('\n')) result = self.command(notes, line);
        return result;
    };
}

let sourceRuntime;
self.onmessage = async ({ data }) => {
    try {
        const render = data.bytes ? await loadWasm(data.bytes) : await (sourceRuntime ??= loadSource(data.language, data.source));
        let total = 0;
        const lines = data.lines.map(line => {
            const entry = render(line);
            total += entry.length;
            if (total > 262144) throw Error('Output exceeds the browser limit.');
            return entry;
        });
        self.postMessage({lines});
    } catch (error) {
        self.postMessage({error: error.message});
    }
};

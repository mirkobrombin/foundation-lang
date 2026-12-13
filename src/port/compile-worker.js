const root = new URL('/port-runtime/', self.location.origin);

async function asset(name) {
    const response = await fetch(new URL(name, root));
    if (!response.ok) throw new Error('Could not load ' + name + '.');
    return response;
}

async function unpack(name) {
    const response = await asset(name);
    return new Response(response.body.pipeThrough(new DecompressionStream('gzip'))).arrayBuffer();
}

async function loader(name) {
    const url = new URL(name, root).href;
    return (await import(/* @vite-ignore */ url)).default;
}

function populate(fs, files) {
    for (const [path, content] of Object.entries(files)) {
        fs.mkdirTree(path.slice(0, path.lastIndexOf('/')));
        fs.writeFile(path, content);
    }
}

async function loadFoundation() {
    const [create, wasmBinary, files] = await Promise.all([
        loader('foundation.mjs'), unpack('foundation.wasm.gz'), asset('sources.json').then(response => response.json()),
    ]);
    return async (source, report, tour) => {
        const compiler = await create({
            wasmBinary,
            noInitialRun: true,
            printErr: report,
            preRun: [engine => { engine.ENV.FOUNDATION_SDK_ROOT = '/sdk'; }],
        });
        compiler.FS.mkdirTree('/sdk/foundation');
        populate(compiler.FS, files);
        const file = tour ? 'lesson.fn' : 'notes.fn';
        if (tour) {
            compiler.FS.unlink('/app/src/list.fn');
            compiler.FS.unlink('/app/src/queue.fn');
            compiler.FS.writeFile('/app/src/bridge.fn', `package website.examples

extern c fn Render(input String) String as render_note {
    discard input
    Lesson()
}
`);
        }
        const program = tour ? source : source.replace(/^import std\.(collections|format)[ \t]*$/gm, '')
            .replaceAll('collections.Queue', 'Queue').replaceAll('format.I32', 'decimal');
        compiler.FS.writeFile('/app/src/' + file, 'package website.examples\n\n' + program);
        compiler.FS.chdir('/app');
        if (compiler.callMain(['.', 'out.c']) !== 0) return null;
        return compiler.FS.readFile('/app/out.c');
    };
}

async function loadLinker() {
    const [create, wasmBinary, data, files] = await Promise.all([
        loader('llvm.mjs'), unpack('llvm.wasm.gz'), asset('Compiler.data').then(response => response.arrayBuffer()),
        asset('runtime.json').then(response => response.json()),
    ]);
    let diagnostics = [];
    const engine = await create({
        wasmBinary,
        getPreloadedPackage: () => data,
        stderr: byte => diagnostics.push(byte),
    });
    const flags = '--target=wasm32-unknown-unknown -resource-dir=/lib/clang/23 -O2 -std=c11 ' +
        '-ffreestanding -DFOUNDATION_FREESTANDING=1 -DFOUNDATION_LIBRARY_STATIC=1 -I/build/include';
    function call(command) {
        diagnostics = [];
        if (engine.ccall('run_command', 'number', ['string'], [command]) !== 0) {
            throw new Error(new TextDecoder().decode(Uint8Array.from(diagnostics)).trim() || 'The Wasm build failed.');
        }
    }
    function object(name) {
        call('clang ' + flags + ' -c /build/' + name + '.c -o /build/' + name + '.o');
    }
    populate(engine.FS, files);
    for (const unit of ['host', 'core', 'core_print']) object(unit);
    return source => {
        engine.FS.writeFile('/build/app.c', source);
        object('app');
        call('wasm-ld --no-entry --export-memory --max-memory=4194304 /build/app.o /build/host.o ' +
            '/build/core.o /build/core_print.o -o /build/notes.wasm');
        return engine.FS.readFile('/build/notes.wasm');
    };
}

let foundation;
let linker;

self.onmessage = async ({ data }) => {
    try {
        const tour = data?.mode === 'tour';
        const source = tour ? data.source : data;
        if (typeof source !== 'string' || new TextEncoder().encode(source).length > 16384) {
            throw new Error('Keep the program under 16 KiB.');
        }
        const diagnostics = [];
        const compile = await (foundation ??= loadFoundation());
        const generated = await compile(source, line => diagnostics.push(line), tour);
        if (!generated) {
            const error = diagnostics.join('\n').replace(/(notes|lesson)\.fn:(\d+):/g, (_, file, line) =>
                file + '.fn:' + Math.max(1, Number(line) - 2) + ':');
            self.postMessage({diagnostics: error || 'Foundation could not compile the program.'});
            return;
        }
        const link = await (linker ??= loadLinker());
        const bytes = link(generated);
        self.postMessage({bytes: bytes.buffer}, [bytes.buffer]);
    } catch (error) {
        self.postMessage({error: error.message});
    }
};

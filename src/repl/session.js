import { BuildSubmission, Classify } from './submission.fn';

export function createSession() {
    const imports = [];
    const functions = [];
    const statements = [];
    let busy = false;

    async function evaluate(input) {
        if (busy) throw new Error('A submission is already running.');
        const command = input.trim();
        if (!command) return { lines: [] };
        if (command === ':reset') {
            imports.length = 0;
            functions.length = 0;
            statements.length = 0;
            return { lines: ['Session reset.'] };
        }
        const kind = Classify(command);
        const marker = 'foundation-repl-' + crypto.randomUUID();
        const lines = values => values.length ? values.join('\n') + '\n' : '';
        const program = BuildSubmission(lines(imports), lines(functions), lines(statements), command, marker, kind);
        busy = true;
        try {
            const response = await fetch('/__foundation/repl', {
                method: 'POST',
                headers: { 'Content-Type': 'text/plain; charset=utf-8' },
                body: program,
            });
            const result = await response.json();
            if (!response.ok) throw new Error(result.error);
            const execution = await run(result.code, marker);
            if (!execution.error) {
                if (kind === 1) imports.push(command);
                else if (kind === 2) functions.push(command);
                else if (kind === 3) statements.push(command);
            }
            return execution;
        } finally {
            busy = false;
        }
    }

    return { evaluate };
}

function run(code, marker) {
    return new Promise((resolve, reject) => {
        const worker = new Worker(new URL('./run.js', import.meta.url), { type: 'module' });
        const timeout = setTimeout(() => finish(reject, new Error('Execution timed out.')), 2000);
        function finish(callback, result) {
            clearTimeout(timeout);
            worker.terminate();
            callback(result);
        }
        worker.onmessage = ({ data }) => finish(resolve, data);
        worker.onerror = event => finish(reject, new Error(event.message || 'The REPL worker failed.'));
        worker.postMessage({ code, marker });
    });
}

import { Classify, NewSession, PrepareSubmission, RecordSubmission } from './submission.fn';

export function createSession() {
    let session = NewSession();
    let busy = false;

    async function evaluate(input) {
        if (busy) throw new Error('A submission is already running.');
        const command = input.trim();
        if (!command) return { lines: [] };
        if (command === ':reset') {
            session = NewSession();
            return { lines: ['Session reset.'] };
        }
        const kind = Classify(command);
        const marker = 'foundation-repl-' + crypto.randomUUID();
        const program = PrepareSubmission(session, command, marker, kind);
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
            if (!execution.error && kind >= 1 && kind <= 3) {
                session = RecordSubmission(session, command, kind);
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

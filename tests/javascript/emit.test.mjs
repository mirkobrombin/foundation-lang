import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { SourceMap } from 'node:module';
import { tmpdir } from 'node:os';
import { basename, join } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const [compiler] = process.argv.slice(2);
const work = mkdtempSync(join(tmpdir(), 'foundation-emit-js-'));

function emit(name, output, ...options) {
    const source = fileURLToPath(new URL(name + '.fn', import.meta.url));
    return spawnSync(compiler, ['emit-js', source, '-o', output, ...options], { encoding: 'utf8' });
}

try {
    const output = join(work, 'module.mjs');
    const declarations = join(work, 'module.d.mts');
    const result = emit('module', output, '--declarations', declarations, '--source-map');
    assert.equal(result.status, 0, result.stderr || String(result.error));
    const types = readFileSync(declarations, 'utf8');
    assert.match(types, /export function Greeting\(v\d+: string, v\d+: number\): string;/);
    assert.match(types, /export function Twice\(v\d+: bigint\): bigint;/);
    const generated = readFileSync(output, 'utf8').split('\n');
    const mapped = generated.findIndex(line => line.includes('return fdnWhole32('));
    const payload = JSON.parse(readFileSync(output + '.map', 'utf8'));
    const position = new SourceMap(payload).findEntry(mapped, 1);
    assert.ok(position.originalSource.endsWith('module.fn'));
    assert.equal(payload.sourcesContent[0].split('\n')[position.originalLine].trim(), 'count + 1');
    const { Greeting, Next, Twice, SumTo, Allowed, Round32, Scale64, CheckValue, TextByte, TextSlice, CompareText, ValidUUID } = await import(pathToFileURL(output));
    assert.equal(Greeting('Ada', 3), 'Hello, Ada 3 times');
    assert.equal(Greeting('🌸', 0), 'Hello, 🌸 0 times');
    assert.equal(TextByte('A🌸é', 1n), 240n);
    assert.equal(TextByte('A🌸é', 7n), 256n);
    assert.equal(TextSlice('A🌸é', 1n, 5n), '🌸');
    assert.equal(TextSlice('A🌸é', 2n, 5n), 'invalid');
    assert.equal(TextSlice('A🌸é', 2n, 2n), 'invalid');
    assert.equal(TextSlice('\uFEFFa', 0n, 3n), '\uFEFF');
    assert.equal(CompareText('\uE000', '𐀀'), -1);
    assert.equal(CompareText('café', 'café'), 0);
    assert.equal(ValidUUID('01890F47-9B5A-7CC1-98F2-B6B9C317D28A'), true);
    assert.equal(ValidUUID('01890f47-9b5a-7cc1-98f2-b6b9c317d28g'), false);
    assert.equal(ValidUUID('01890f47-9b5a-7cc1-98f2-b6b9c317d2é'), false);
    assert.equal(Next(20), 21);
    assert.throws(() => Next(2147483647), RangeError);
    assert.equal(Twice(123456789012345678n), 246913578024691356n);
    assert.throws(() => Twice(9223372036854775807n), RangeError);
    assert.equal(SumTo(5), 15);
    assert.equal(Allowed('Draft', 'Publish'), true);
    assert.equal(Allowed('Published', 'Publish'), false);

    assert.equal(Round32(0.00000001), 0);
    assert.equal(Scale64(10.5), -1.3125);
    assert.throws(() => Scale64('10.5'), /Expected a Foundation number/);
    const limits = { Minimum: 2, Maximum: 5 };
    assert.deepEqual(CheckValue(limits, 4), { tag: 'Accepted', value: 4 });
    assert.deepEqual(CheckValue(limits, 7), { tag: 'Rejected' });
    assert.deepEqual(limits, { Minimum: 2, Maximum: 5 });
    assert.throws(() => CheckValue({ Minimum: 2 }, 3), /Expected a Foundation integer/);
    assert.match(types, /CheckValue.*"Minimum": number.*"Maximum": number.*tag: "Accepted"; value: number/);

    const session = join(work, 'session.mjs');
    const interactive = emit('repl', session, '--repl', '--source-map');
    assert.equal(interactive.status, 0, interactive.stderr || String(interactive.error));
    assert.equal((await import(pathToFileURL(session))).Evaluate(), 84);

    const ordinary = join(work, 'ordinary.mjs');
    const ordinaryResult = emit('repl', ordinary);
    assert.equal(ordinaryResult.status, 0, ordinaryResult.stderr || String(ordinaryResult.error));
    assert.equal((await import(pathToFileURL(ordinary))).Evaluate(), undefined);

    const owners = join(work, 'ownership.mjs');
    const compiled = emit('ownership', owners);
    assert.equal(compiled.status, 0, compiled.stderr || String(compiled.error));
    const { main } = await import(pathToFileURL(owners));
    const { Repeat } = await import(pathToFileURL(owners).href + '?cold');
    const log = console.log;
    const lines = [];
    try {
        console.log = value => lines.push(value);
        assert.equal(main(), 0);
    } finally {
        console.log = log;
    }
    assert.deepEqual(lines, [
        'early-second', 'early-first', 'early-first result', 'borrowed', 'borrowed read',
        'previous', 'pair-second', 'pair-first', 'array-second', 'array-first', '6', 'current',
    ]);

    const array = globalThis.Array;
    let allocations = 0;
    try {
        globalThis.Array = new Proxy(array, {
            construct(target, argumentsList, receiver) {
                allocations++;
                return Reflect.construct(target, argumentsList, receiver);
            },
        });
        assert.equal(Repeat(10000), 49995000);
        assert.equal(allocations, 1, '10,000 sequential owners share one storage slot');
        assert.equal(Repeat(10000), 49995000);
        assert.equal(allocations, 1, 'the warmed ownership pool reuses its array storage');
    } finally {
        globalThis.Array = array;
    }

    const cases = [
        ['state-machine', ['invalid transition', 'paid', 'cancelled']],
        ['state-machine-timeout', ['state timeout ok']],
        ['generic-state-machine', ['generic state machine ok']],
        ['closures', ['value!']],
        ['closure-var-capture', ['18', '10', 'log.0', 'log.0.1', 'log.0.1.2', '2']],
        ['owned-places', ['marker', 'firstsecondinsidechangedleftupdatedoldtoken-newpayload']],
        ...[
            'contract-inheritance', 'contract-constraints', 'methods-contracts',
            'workflows', 'tasks', 'task-suspension', 'task-function-value', 'task-group',
            'channels', 'channel-operations', 'channel-sender-clone', 'channel-select',
            'channel-select-match', 'channel-else', 'channel-close-cancel',
            'for-sequences', 'for-iterators', 'shift-operators', 'nested-call-temporary', 'option-let-else',
            'enum-equality', 'edit-scalar-read', 'collection-at', 'else-fallback', 'channel-else-fallback',
            'numeric-literal-context', 'shared-owner',
            'aggregate-call-temporary', 'array', 'array-limits', 'branch-values', 'call-words-floats',
            'compound-self', 'counted-loops', 'errors', 'float-loops', 'float-operands',
            'float-pairs', 'frame-calls', 'index-opens-late', 'known-choices', 'loan-choice',
            'list-copies', 'loop-stack-slots', 'map', 'paired-rounds', 'process-command-line',
            'raw-pointer-field', 'shared-values', 'text-builder-format', 'text-lengths',
            'text-parts', 'text-path', 'wide-loops', 'word-loops',
        ].map(name => [
            name,
            readFileSync(new URL('../cases/accept/' + name + '.out', import.meta.url), 'utf8').trimEnd().split('\n'),
        ]),
    ].map(([name, expected]) => ['accept/' + name, expected]);
    for (const name of ['once-closure', 'local-counters', 'thread-local-variable', 'task-local-variable']) {
        const output = new URL('../cases/selfhost/' + name + '.out', import.meta.url);
        cases.push(['selfhost/' + name, readFileSync(output, 'utf8').trimEnd().split('\n')]);
    }
    for (const [name, expected] of cases) {
        const output = join(work, basename(name) + '.mjs');
        const result = emit('../cases/' + name, output);
        assert.equal(result.status, 0, result.stderr || String(result.error));
        const fixture = await import(pathToFileURL(output));
        const captured = [];
        try {
            console.log = value => captured.push(String(value));
            assert.equal(await fixture.main([]), 0, name);
        } finally {
            console.log = log;
        }
        if (name === 'selfhost/task-local-variable') {
            assert.deepEqual([...captured].sort(), [...expected].sort());
            for (const id of ['a', 'b']) {
                const drop = captured.indexOf('drop request ' + id);
                assert.ok(captured.indexOf(id + ' child saw unset') < drop);
                assert.ok(drop < captured.indexOf(id));
            }
            assert.deepEqual(captured.slice(-4), ['a', 'b', 'root', 'drop request root']);
        } else {
            assert.deepEqual(captured, expected);
        }
    }

    const interop = join(work, 'interop.mjs');
    writeFileSync(join(work, 'host.mjs'), `
        export const decorate = value => value === 'bad' ? 0 : '[' + value + ']';
        export const adjust = ({ Base, Extra }) => Base === 0
            ? { tag: 'Unknown' }
            : Extra < 0 ? { tag: 'Err', value: 'extra' } : { tag: 'Ok', value: Base + Extra };
    `);
    const bridged = emit('interop', interop, '--source-map');
    assert.equal(bridged.status, 0, bridged.stderr);
    const { Caption, Adjust } = await import(pathToFileURL(interop));
    assert.equal(Caption('Foundation'), '[Foundation]');
    assert.throws(() => Caption(42), /Expected a Foundation string/);
    assert.throws(() => Caption('bad'), /Expected a Foundation string/);
    assert.deepEqual(Adjust(3, 5), { tag: 'Ok', value: 8 });
    assert.deepEqual(Adjust(3, -1), { tag: 'Err', value: 'extra' });
    assert.throws(() => Adjust(0, 1), /Invalid Foundation enum tag/);

    const listsOutput = join(work, 'lists.mjs');
    const listsTypes = join(work, 'lists.d.mts');
    const listsResult = emit('lists', listsOutput, '--declarations', listsTypes);
    assert.equal(listsResult.status, 0, listsResult.stderr || String(listsResult.error));
    assert.match(readFileSync(listsTypes, 'utf8'),
        /function CountWords\(v\d+: ReadonlyArray<string>\): ReadonlyArray<\{ "Name": string; "Count": number; \}>;/);
    const lists = await import(pathToFileURL(listsOutput));
    assert.deepEqual(lists.Sorted([5, -3, 9, 0]), [-3, 0, 5, 9]);
    assert.deepEqual(lists.Sorted(Array.from({ length: 200 }, (_, i) => (i * 73) % 200)),
        Array.from({ length: 200 }, (_, i) => i));
    assert.deepEqual(lists.Sorted([]), []);
    assert.deepEqual(lists.Repeated(4, 7), [8, 7, 7, 7]);
    assert.deepEqual(lists.Repeated(0, 7), []);
    assert.throws(() => lists.Sorted([1.5]), RangeError);
    assert.throws(() => lists.Sorted('text'), /Expected a Foundation list/);
    assert.deepEqual(lists.CountWords(['to', 'be', 'or', 'not', 'to', 'be']), [
        { Name: 'to', Count: 2 }, { Name: 'be', Count: 2 }, { Name: 'or', Count: 1 }, { Name: 'not', Count: 1 },
    ]);
    const many = lists.CountWords(Array.from({ length: 5000 }, (_, i) => 'w' + (i % 1250)));
    assert.equal(many.length, 1250);
    assert.ok(many.every(({ Name, Count }, i) => Name === 'w' + i && Count === 4));
    assert.equal(lists.Total([0.1, 0.2, 2.345]), '2.65');
    assert.deepEqual(lists.Longest(['a', 'été', 'four']), { tag: 'Some', value: 'été' });
    assert.deepEqual(lists.Longest([]), { tag: 'None' });
    assert.deepEqual(lists.Half('0.3'), { tag: 'Ok', value: '0.15' });
    assert.deepEqual(lists.Half('4x'), { tag: 'Err', value: 'not a number: 4x' });
    lines.length = 0;
    try {
        console.log = value => lines.push(value);
        assert.equal(lists.Greet('Mia'), 'cat Mia!');
        assert.deepEqual(lines, ['bye Mia']);
    } finally {
        console.log = log;
    }

    const rejectedOutput = join(work, 'unsupported.mjs');
    const rejected = emit('unsupported', rejectedOutput);
    assert.equal(rejected.status, 1, rejected.stderr || String(rejected.error));
    assert.match(rejected.stderr, /FDN4150.*unsupported/);
    assert.equal(existsSync(rejectedOutput), false);
    for (const [fixture, message] of [
        ['local-variable-reentrant', /Count is already being accessed/],
        ['local-variable-initializer', /Count was accessed during its own initialization/],
    ]) {
        const path = join(work, fixture + '.mjs');
        const result = emit('../cases/panic/' + fixture, path);
        assert.equal(result.status, 0, result.stderr);
        const program = await import(pathToFileURL(path));
        await assert.rejects(program.main(), message);
    }

    const crossed = join(work, 'local-cross.mjs');
    const crossResult = emit('local-cross', crossed);
    assert.equal(crossResult.status, 0, crossResult.stderr);
    assert.equal(await (await import(pathToFileURL(crossed))).main(), 6);

    const dropOutput = join(work, 'local-drop.mjs');
    const dropResult = emit('local-drop', dropOutput);
    assert.equal(dropResult.status, 0, dropResult.stderr);
    const dropping = await import(pathToFileURL(dropOutput));
    assert.deepEqual(Object.keys(dropping), ['main']);
    lines.length = 0;
    try {
        console.log = value => lines.push(value);
        assert.equal(await dropping.main(), 42);
        assert.deepEqual(lines, ['child dropped', 'joined']);
    } finally {
        console.log = log;
    }

    const entry = join(work, 'local-main.mjs');
    const entryTypes = join(work, 'local-main.d.mts');
    const entryResult = emit('local-main', entry, '--declarations', entryTypes);
    assert.equal(entryResult.status, 0, entryResult.stderr || String(entryResult.error));
    assert.match(readFileSync(entryTypes, 'utf8'), /main\(\): Promise<number>/);
    const success = await import(pathToFileURL(entry));
    const failure = await import(pathToFileURL(entry).href + '?failure');
    lines.length = 0;
    try {
        console.log = value => lines.push(value);
        assert.equal(await success.main(), 42);
        assert.deepEqual(lines, ['thread open', 'root open', 'child', 'root resumed', 'root', 'thread']);
        lines.length = 0;
        const receiver = { pending: new Set() };
        await failure.Fail.call(receiver);
        assert.equal(receiver.locals, undefined);
        await assert.rejects(failure.main(), /visitor failed/);
        assert.deepEqual(lines, ['thread open', 'failed', 'thread']);
    } finally {
        console.log = log;
    }

    const localsOutput = join(work, 'locals.mjs');
    const localsResult = emit('locals', localsOutput);
    assert.equal(localsResult.status, 0, localsResult.stderr || String(localsResult.error));
    const locals = await import(pathToFileURL(localsOutput));
    assert.equal(await locals.Bump(), 1);
    assert.equal(await locals.Bump(), 2);
    assert.equal(await locals.Scoped(), 101102);
    const { Worker } = await import('node:worker_threads');
    const isolated = await new Promise((resolve, reject) => {
        const code = `import { parentPort } from 'node:worker_threads';\n` +
            `import { Bump } from ${JSON.stringify(pathToFileURL(localsOutput).href)};\n` +
            `parentPort.postMessage(await Bump());\n`;
        const worker = new Worker(new URL('data:text/javascript,' + encodeURIComponent(code)));
        worker.once('message', resolve);
        worker.once('error', reject);
    });
    assert.equal(isolated, 1);
    assert.equal(await locals.Bump(), 3);

    const constantsOutput = join(work, 'constant-lists.mjs');
    const constantsResult = emit('constant-lists', constantsOutput);
    assert.equal(constantsResult.status, 0, constantsResult.stderr || String(constantsResult.error));
    assert.equal(readFileSync(constantsOutput, 'utf8').match(/^const fdnList\d+ = Object\.freeze/gm).length, 3);
    const constants = await import(pathToFileURL(constantsOutput));
    assert.equal(constants.Changed(), 'Gennaio January');
    assert.equal(constants.Changed(), 'Gennaio January');
    assert.equal(constants.Code('euro'), 8364);
    assert.equal(constants.Code('lt'), 0);
    assert.equal(constants.Size(2n), 3n);
    assert.throws(() => constants.Size(3n), RangeError);
} finally {
    rmSync(work, { recursive: true, force: true });
}

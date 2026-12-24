import { readFileSync } from 'node:fs';
export const load = (name) => {
    const [header, ...lines] = readFileSync('public/verifiability/' + name + '.csv', 'utf8').trim().split(/\r?\n/);
    const fields = header.split(',');
    return lines.map(line => Object.fromEntries(line.split(',').map((value, i) => [fields[i], value]))).filter(row => +row.round > 0);
};

function series(rows, key, names, rounds) {
    return names.map(lang => {
        const samples = rows.filter(row => row.compiler === lang);
        const ids = samples.map(row => +row.round).sort((a,b) => a-b);
        if (ids.length !== rounds || ids.some((id,i) => id !== i + 1)) throw new Error('Invalid rounds for ' + lang);
        const times = samples.map(row => Number(row[key])).sort((a,b) => a-b);
        if (!times.every(Number.isFinite)) throw new Error('Incomplete series for ' + lang);
        const middle = Math.floor(rounds / 2);
        const median = rounds % 2 ? times[middle] : (times[middle - 1] + times[middle]) / 2;
        return {lang, median, times};
    }).sort((a,b) => a.median - b.median);
}

export function queueMaze() {
    const rows = load('maze-series');
    const names = ["Foundation · Forge", "Rattle · O3", "Foundation · LLVM", "Foundation · C via GCC", "Rattle · Dev", "Rattle · Whole", "Rust · glibc", "Rust · musl", "Go", "C · GCC", "C · GCC musl", "C · Clang"];
    const phase = key => Object.fromEntries(series(
        rows.filter(row => row.phase === key)
            .map(row => ({...row, round: Number(row.round) - (key === 'run' ? 2 : 0)})),
        'milliseconds', names, 12
    ).map(({lang, median}) => [lang, median]));
    const first = phase('first'), repeat = phase('repeat'), run = phase('run');
    return names.map(lang => ({lang, first: first[lang], repeat: repeat[lang], run: run[lang]}));
}

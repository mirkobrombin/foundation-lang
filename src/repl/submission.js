export function firstWord(source) {
    return /^\w+/.exec(source)?.[0] ?? '';
}

export function assignment(source) {
    return /^[a-zA-Z_]\w*\s*(?:[+*/%\-]=|=(?!=))/.test(source);
}

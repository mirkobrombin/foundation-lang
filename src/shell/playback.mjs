let timer = 0;

export function previousTimer() {
    return timer;
}

export function storeTimer(value) {
    timer = value;
}

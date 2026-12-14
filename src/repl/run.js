self.onmessage = async ({ data: { code, marker } }) => {
    const url = URL.createObjectURL(new Blob([code], { type: 'text/javascript' }));
    let lines = [];
    console.log = value => {
        if (value === marker) {
            lines = [];
        } else if (lines.length < 200) {
            lines.push(String(value));
        }
    };
    try {
        const module = await import(/* @vite-ignore */ url);
        const value = module.Evaluate();
        self.postMessage({ value, lines });
    } catch (error) {
        self.postMessage({ error: error.message, lines });
    } finally {
        URL.revokeObjectURL(url);
    }
};

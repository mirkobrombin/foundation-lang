const tokens = /(?<comment>\/\/[^\n]*|\/\*[\s\S]*?(?:\*\/|$))|(?<string>"(?:\\[^\n]|[^"\\\n])*(?:"|(?=\n|$))|'(?:\\[^\n]|[^'\\\n])*(?:'|(?=\n|$)))|(?<attribute>@[a-zA-Z_]\w*)|(?<number>\b(?:0x[\da-fA-F_]+|0b[01_]+|0o[0-7_]+|\d[\d_]*(?:\.\d[\d_]*)?(?:[eE][+-]?\d[\d_]*)?)\b)|(?<word>[a-zA-Z_]\w*)/g;
const keywords = new Set((
    'action as attribute break capture case const continue contract ctor default delegate discard ' +
    'edit else enum extends extern false fn for from if implements import in let match methods new ' +
    'on own package pipeline replace return saga select service spawn state state_machine step ' +
    'struct task timeout to true unsafe var view while with'
).split(' '));
const types = /^(?:[iu](?:8|16|32|64|128|size)|f(?:32|64)|bool|void|String|Option|Result)$/;

export function paintSource(root, source) {
    const content = document.createDocumentFragment();
    let start = 0;
    for (const match of source.matchAll(tokens)) {
        const { word, comment, string, attribute } = match.groups;
        const value = match[0];
        let kind;
        if (word) {
            if (keywords.has(word)) kind = 'keyword';
            else if (types.test(word)) kind = 'type';
        } else {
            kind = comment ? 'comment' : string ? 'string' : attribute ? 'attribute' : 'number';
        }
        if (!kind) continue;
        content.append(source.slice(start, match.index));
        const token = document.createElement('span');
        token.className = kind;
        token.textContent = value;
        content.append(token);
        start = match.index + value.length;
    }
    content.append(source.slice(start) + '\n');
    root.replaceChildren(content);
}

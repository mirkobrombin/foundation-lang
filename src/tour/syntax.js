import { paint } from '../reference/highlight.js';

export function paintSource(root, source) {
    root.replaceChildren(paint(source, true));
}

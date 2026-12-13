import { docs } from '../../docs.mjs';

export function GET() {
    const entries = Object.values(docs).flatMap(({ path, title, headings }) => [
        [title, path], ...(headings || []).map(({ text, slug }) => [title + ' / ' + text, path + '#' + slug]),
    ]);
    return Response.json(entries);
}

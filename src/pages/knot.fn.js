import { source } from '../knot.mjs';

export function GET() {
    return new Response(source, { headers: { 'Content-Type': 'text/plain; charset=utf-8' } });
}

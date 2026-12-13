import { programs } from '../../../examples.mjs';

export function getStaticPaths() {
    return Object.entries(programs).map(([name, source]) => ({
        params: { name },
        props: { source },
    }));
}

export function GET({ props }: { props: { source: string } }) {
    return new Response(props.source, {
        headers: { 'Content-Type': 'text/plain; charset=utf-8' },
    });
}

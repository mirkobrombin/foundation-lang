import { lessons, sdkSource } from '../../../tour/lessons.mjs';

export function getStaticPaths() {
    return lessons.map(lesson => ({ params: { name: lesson.id }, props: { source: sdkSource(lesson) } }));
}

export function GET({ props }: { props: { source: string } }) {
    return new Response(props.source, {
        headers: { 'Content-Type': 'text/plain; charset=utf-8' },
    });
}

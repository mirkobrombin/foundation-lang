import { docs, groups, writingGuide } from '../docs.mjs';
import { absolute, repository, sdkVersion } from '../site.mjs';

export function GET() {
  const entries = Object.values(docs).filter(({ file }) => file);
  const sections = Object.entries(groups).filter(([group]) => group !== 'proposals').map(([group, title]) => {
    const links = entries.filter(page => page.group === group).map(page => `- [${page.title}](${absolute(page.path)})`);
    return `## ${title}\n\n${links.join('\n')}`;
  });
  const parts = [
    '# Foundation',
    `> Foundation is a programming language with ownership, checked arithmetic and one toolchain for native programs, web servers and the browser. This page is about SDK ${sdkVersion}.`,
    `Source: ${repository}. The SDK includes foundation-mcp, a local MCP server: ${absolute('/docs/coding-agents/')}`,
    writingGuide(),
    ...sections,
  ];
  return new Response(parts.filter(Boolean).join('\n\n') + '\n', {
    headers: { 'Content-Type': 'text/plain; charset=utf-8' },
  });
}

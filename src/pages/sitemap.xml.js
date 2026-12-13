import { docs } from '../docs.mjs';
import { absolute, bookAlternates, coverFor, pages } from '../site.mjs';
import { escapeXml, xml } from '../xml.mjs';

export function GET() {
  const urls = Object.entries({ ...pages, ...docs }).filter(([, page]) => page.index !== false).map(([path, page]) => {
    const loc = escapeXml(absolute(path));
    const images = escapeXml(coverFor(path));
    const alternates = page.book ? bookAlternates(path).map(({ lang, url }) =>
      `<xhtml:link rel="alternate" hreflang="${lang}" href="${escapeXml(url)}"/>`).join('') : '';
    return `<url><loc>${loc}</loc><image:image><image:loc>${images}</image:loc></image:image>${alternates}</url>`;
  });
  return xml(`<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9" xmlns:image="http://www.google.com/schemas/sitemap-image/1.1" xmlns:xhtml="http://www.w3.org/1999/xhtml">
${urls.join('\n')}
</urlset>`);
}

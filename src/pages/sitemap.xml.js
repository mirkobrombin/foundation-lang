import { docs } from '../docs.mjs';
import { absolute, bookAlternates, coverFor, pages } from '../site.mjs';
import { Alternate, Sitemap, SitemapEntry } from '../feed.fn';

export function GET() {
  const entries = Object.entries({ ...pages, ...docs }).filter(([, page]) => page.index !== false).map(([path, page]) => {
    const alternates = page.book ? bookAlternates(path).map(({ lang, url }) => Alternate(lang, url)).join('') : '';
    return SitemapEntry(absolute(path), coverFor(path), alternates);
  });
  return new Response(Sitemap(entries.join('\n')), {
    headers: { 'Content-Type': 'application/xml; charset=utf-8' },
  });
}

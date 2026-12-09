import { absolute, news } from '../../site.mjs';
import { escapeXml, xml } from '../../xml.mjs';

export function GET() {
  const items = news.map(({ title, url, date, description }) => {
    const link = escapeXml(url);
    const pubDate = date ? '<pubDate>' + new Date(date).toUTCString() + '</pubDate>' : '';
    return `<item><title>${escapeXml(title)}</title><link>${link}</link><guid>${link}</guid><description>${escapeXml(description)}</description>${pubDate}</item>`;
  });
  return xml(`<rss version="2.0" xmlns:atom="http://www.w3.org/2005/Atom"><channel>
<title>Foundation news</title>
<link>${absolute('/news.html')}</link>
<description>Foundation language and SDK releases</description>
<language>en</language>
<atom:link href="${absolute('/news/feed.xml')}" rel="self" type="application/rss+xml"/>
${items.join('\n')}
</channel></rss>`, 'application/rss+xml');
}

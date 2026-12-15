import { absolute, news } from '../../site.mjs';
import { Rss, RssItem } from '../../feed.fn';

export function GET() {
  const items = news.map(({ title, url, date, description }) =>
    RssItem(title, url, date ? new Date(date).toUTCString() : '', description));
  return new Response(Rss(absolute('/news/'), absolute('/news/feed.xml'), items.join('\n')), {
    headers: { 'Content-Type': 'application/rss+xml; charset=utf-8' },
  });
}

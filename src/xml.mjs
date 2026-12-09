export function escapeXml(value) {
  const entities = { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&apos;' };
  return String(value).replace(/[&<>"']/g, (character) => entities[character]);
}

export function xml(body, type = 'application/xml') {
  return new Response('<?xml version="1.0" encoding="UTF-8"?>\n' + body + '\n', {
    headers: { 'Content-Type': type + '; charset=utf-8' },
  });
}

const maxBytes = 16 * 1024;
const loopback = new Set(['127.0.0.1', '::1', '::ffff:127.0.0.1']);

function reply(response, status, result) {
  response.writeHead(status, {
    'Content-Type': 'application/json; charset=utf-8',
    'Cache-Control': 'no-store',
  });
  response.end(JSON.stringify(result));
}

function sameOrigin(request) {
  if (!loopback.has(request.socket.remoteAddress)) return false;
  const host = request.headers.host;
  if (!/^(?:localhost|127\.0\.0\.1|\[::1\])(?::\d+)?$/.test(host ?? '')) return false;
  return request.headers.origin === 'http://' + host ||
    request.headers.origin === 'https://' + host;
}

export function installRepl(server, compile) {
  let busy = false;
  server.middlewares.use('/__foundation/repl', async (request, response) => {
    if (request.method !== 'POST' || !sameOrigin(request)) {
      reply(response, 403, { error: 'The REPL is available on localhost in development.' });
      return;
    }
    if (busy) {
      reply(response, 429, { error: 'Another REPL submission is compiling.' });
      return;
    }
    if (Number(request.headers['content-length']) > maxBytes) {
      reply(response, 413, { error: 'The REPL session is limited to 16 KiB.' });
      return;
    }
    const parts = [];
    let size = 0;
    try {
      for await (const chunk of request) {
        size += chunk.length;
        if (size > maxBytes) {
          reply(response, 413, { error: 'The REPL session is limited to 16 KiB.' });
          return;
        }
        parts.push(chunk);
      }
    } catch {
      if (!request.destroyed) reply(response, 400, { error: 'Could not read the submission.' });
      return;
    }
    if (busy) {
      reply(response, 429, { error: 'Another REPL submission is compiling.' });
      return;
    }
    busy = true;
    try {
      const source = new TextDecoder('utf-8', { fatal: true }).decode(Buffer.concat(parts));
      const { code, map } = await compile(source);
      const encoded = Buffer.from(JSON.stringify(map)).toString('base64');
      reply(response, 200, { code: code + '//# sourceMappingURL=data:application/json;base64,' + encoded });
    } catch (error) {
      reply(response, 422, { error: error.message });
    } finally {
      busy = false;
    }
  });
}

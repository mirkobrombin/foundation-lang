/* What the game and its editor both need: helpers that run copies of the program without a picture, and the files of the game. */
export function maker({ fine }) {
  const many = Math.max(1, Math.min(4, (navigator.hardwareConcurrency || 4) - 2)), helpers = [], jobs = new Map(), waiting = [], built = new Map(); let ids = 0
  const hire = () => { while (helpers.length < many) { const w = new Worker(new URL('./helper.js', import.meta.url), { type: 'module' }); w.job = 0; w.onerror = e => { const j = jobs.get(w.job); j && j.no(new Error(e.message || 'helper')) }; w.onmessage = e => { const m = e.data, j = jobs.get(m.id); if (!j) return; if (m.progress) { j.progress?.(m.progress); return } jobs.delete(m.id); w.job = 0; m.failed ? j.no(new Error(m.failed)) : j.yes(m.done); give() }; helpers.push(w) } }
  const give = () => { for (const w of helpers) if (!w.job && waiting.length) { const j = waiting.shift(); w.job = j.id; w.postMessage(j.job) } if (!waiting.length && !jobs.size) { for (const w of helpers.splice(0)) w.terminate() } }
  const ask = (job, watcher) => new Promise((yes, no) => { const id = job.id = ++ids; jobs.set(id, { yes, no, progress: watcher }); waiting.push({ id, job }); hire(); give() })
  function prepare(n) {
    if (built.has(n)) return built.get(n)
    const parts = Array(many).fill(0), job = { parts }; job.done = Promise.all(parts.map((_, k) => ask({ kind: 'chapter', which: n, part: k, parts: many, fine }, v => { parts[k] = v; job.watch?.(Math.min(...parts)) }))); built.set(n, job); return job
  }
  return { ask, prepare, built }
}

/* Writes a chapter that the helpers made into the tables of a program. Returns how many points it has and how long its order is. */
export function pour(game, got) {
  game.drop(); const all = new Uint8Array(game.memory.buffer), put = (which, from) => all.set(new Uint8Array(from), game.table(which)), first = got[0]
  put(1, first.order); put(2, first.scene); put(3, first.boxes); put(4, first.made); put(0, first.points)
  /* Every part holds the light of its own groups of 64 points. */
  const to = new Uint32Array(game.memory.buffer, game.table(0), first.points.byteLength / 4)
  for (let k = 1; k < got.length; k++) { const from = new Uint32Array(got[k].points); for (let i = k * 64; i < from.length / 6; i += 64 * got.length) for (let q = i; q < Math.min(i + 64, from.length / 6); q++) to[q * 6 + 5] = from[q * 6 + 5] }
  return [first.points.byteLength / 24, first.order.byteLength / 4]
}

const here = path => new URL(path, import.meta.url)

/* The pictures of the materials that were photographed. Without them the game paints those materials itself. */
export async function painter({ thumbs, painted }) {
  const photos = [], photographed = painted ? [] : [0, 1, 2, 4, 5, 7, 10, 11, 12, 13, 15, 19], small = n => thumbs ? { resizeWidth: n, resizeHeight: n, resizeQuality: 'high' } : {}
  const picture = async (n, size = 512) => createImageBitmap(await (await fetch(here(`pics/${n}.webp`))).blob(), { colorSpaceConversion: 'none', premultiplyAlpha: 'none', ...small(size) })
  await Promise.all(photographed.map(async i => { try { photos[i] = await Promise.all(['c', 'n', 'o'].map(k => picture(i + k))) } catch { photos[i] = undefined } }))
  return { photos, picture }
}

/* Makes the shapes that move. The ones that come from files have their own pictures, and without the file the game keeps the shape it carved. */
export async function dress(game, env, { ask, photos, picture, thumbs, painted, step }) {
  const shapes = Array.from({ length: 32 }, (_, i) => step(ask({ kind: 'shape', which: i, fine: thumbs ? 1 : 2 })).then(m => { if (!m.used) return; const all = new Uint8Array(game.memory.buffer), a = game.table(0), b = game.table(1); all.set(new Uint8Array(m.points), a); all.set(new Uint8Array(m.order), b); game.shape(i, env.js_mesh(a, m.count, b, m.used)) }))
  const models = painted ? [] : [{ shape: 0, file: 'santa', material: 24, coat: .22, rough: 1, deep: 1, metal: 0 }, { shape: 3, file: 'elf', material: 25, coat: .28, rough: 1, deep: 1, metal: 0 }, { shape: 2, file: 'ash', material: 26, coat: 0, rough: 1, deep: 1.2, metal: 0 }]
  await Promise.all(models.map(m => step((async () => {
    const [data, ...maps] = await Promise.all([fetch(here(`models/${m.file}.bin`)).then(r => r.arrayBuffer()), ...['c', 'n', 'o'].map(k => picture('../models/' + m.material + k, thumbs ? 1024 : 2048))]), [count, used] = new Uint32Array(data, 0, 2); photos[m.material] = maps
    m.make = () => { const all = new Uint8Array(game.memory.buffer), a = game.table(0), b = game.table(1); all.set(new Uint8Array(data, 8, count * 24), a); all.set(new Uint8Array(data, 8 + count * 24, used * 4), b); const mesh = env.js_mesh(a, count, b, used); game.shape(m.shape, mesh); game.dress(mesh, m.material, m.coat, m.rough, m.deep, m.metal) }
  })().catch(e => console.warn(m.file, String(e))))))
  await Promise.all(shapes); models.forEach(m => m.make?.())
}

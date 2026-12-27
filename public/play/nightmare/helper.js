/* Runs a second copy of the game without a picture: it makes shapes, sounds and the light of a chapter, and sends the results. */
let game, caught
const ready = (async () => {
  const libc = {}; for (const n of ['sin', 'cos', 'exp', 'atan2', 'tan', 'pow']) libc[n] = Math[n]
  const take = (at, bytes) => game.memory.buffer.slice(at, at + bytes)
  const own = {
    js_mesh(points, count, order, used) { caught = { points: take(points, count * 24), order: take(order, used * 4), count, used }; return 1 },
    js_sound(i, at, n) { caught = { samples: take(at, n * 4) } }
  }
  const env = new Proxy({ ...libc, ...own }, { get: (all, name) => all[name] || (() => 0), has: () => true })
  const module = await WebAssembly.compile(await (await fetch('nightmare.wasm')).arrayBuffer()), needs = {}
  for (const n of WebAssembly.Module.imports(module)) needs[n.name] = env[n.name]
  game = (await WebAssembly.instantiate(module, { env: needs })).exports
})()
onmessage = async e => {
  const job = e.data
  try {
    await ready; caught = null
    if (job.kind === 'shape') game.carve(job.which, job.fine)
    if (job.kind === 'sound') game.sound(job.which)
    if (job.kind === 'chapter') {
      const began = performance.now(); game.build(job.which, job.part, job.parts, job.fine); const built = performance.now() - began
      for (let k, last = 0; (k = game.bake()) < 100;) if (k > last + 4) { postMessage({ id: job.id, progress: last = k }) }
      const part = n => game.memory.buffer.slice(game.table(n), game.table(n) + game.bytes(n))
      caught = { built, took: performance.now() - began, points: part(0) }
      if (!job.part) Object.assign(caught, { order: part(1), scene: part(2), boxes: part(3), made: part(4) })
    }
    const found = caught || {}
    postMessage({ id: job.id, done: found }, Object.values(found).filter(x => x instanceof ArrayBuffer))
  } catch (error) { postMessage({ id: job.id, failed: String(error.stack || error) }) }
}

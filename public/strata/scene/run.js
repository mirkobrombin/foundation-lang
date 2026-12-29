import shaders from './shaders.js'
import { browser } from './strata.js'
import { sharp } from './sharp.js'

/* Without a graphics card a processor would draw a few pictures a second, so the page keeps the logo instead.
   Draws the blocks on a canvas, in a worker or in the page. Returns the function that takes what the page tells. */
export async function run(canvas, tell) {
  const gl = canvas.getContext('webgl2', { antialias: false, alpha: false, depth: false, powerPreference: 'high-performance', failIfMajorPerformanceCaveat: true })
  if (!gl) throw new Error('WebGL 2 is missing')
  const card = gl.getExtension('WEBGL_debug_renderer_info')
  if (/swiftshader|llvmpipe|software/i.test(gl.getParameter(card ? card.UNMASKED_RENDERER_WEBGL : gl.RENDERER))) throw new Error('There is no graphics card')
  let blocks
  const env = { ...browser(gl, shaders, () => blocks.memory) }
  for (const name of ['sin', 'cos', 'tan', 'exp', 'atan2']) env[name] = Math[name]
  blocks = (await WebAssembly.instantiate(await (await fetch(new URL('blocks.wasm', import.meta.url))).arrayBuffer(), { env })).instance.exports
  blocks.start()

  const film = { playing: true, zoom: 1, x: 0, y: 0 }
  const page = { film, width: 0, height: 0, progress: 0, x: 9, y: 9, held: -1, aside: 0, raise: 0, running: false, still: false }
  const next = globalThis.requestAnimationFrame ? call => requestAnimationFrame(call) : call => setTimeout(() => call(performance.now()), 16)
  let fitted = '', waiting = false, last = 0, shown = false, posed = '', told = -1

  /* A slow graphics card draws fewer points and a quick one more. The finished picture keeps its size. */
  const fine = sharp([0.45, 0.54, 0.62, 0.7, 0.77, 0.85, 0.93, 1], 5, () => fit())
  const fit = () => {
    const share = fine.step, wanted = [page.width, page.height, share].join()
    if (wanted === fitted || !page.width || !page.height) return
    fitted = wanted
    canvas.width = page.width
    canvas.height = page.height
    blocks.fit(page.width, page.height, share)
  }
  /* Tells the scene what the visitor does with the film, and the page how far the film is. */
  const direct = () => {
    const { seek = -1, playing, zoom, x, y } = page.film
    page.film.seek = -1
    const time = blocks.direct(seek, playing && !page.still ? 1 : 0, zoom, x, y)
    if (Math.abs(page.progress - 4) < 0.6 && Math.abs(time - told) > 0.04) tell({ time: told = time })
  }
  const draw = seconds => blocks.frame(seconds, page.progress, page.x, page.y, page.held, page.aside, page.raise)
  const frame = now => {
    waiting = false
    if (!page.running || gl.isContextLost()) return
    fit()
    const seconds = Math.min(0.05, (now - last) / 1000)
    if (last && now - last < 250) fine.tick(now - last)
    last = now
    direct()
    draw(seconds)
    show()
    again()
  }
  /* A context can be lost at any time, and some browsers give one that never draws. */
  const show = () => { if (gl.isContextLost()) tell('failed'); else if (!shown) { shown = true; tell('shown') } }
  canvas.addEventListener('webglcontextlost', () => tell('failed'))
  const again = () => { if (!waiting && page.running) { waiting = true; next(frame) } }

  return ({ film: wish, ...news }) => {
    Object.assign(page, news)
    if (news.page !== undefined) blocks.page(news.page)
    Object.assign(page.film, wish)
    if (!page.still) { if (!page.running) last = 0; return again() }
    /* Without motion the page shows each figure as a finished picture. */
    page.progress = Math.round(page.progress)
    page.x = page.y = 9
    const pose = [page.width, page.height, page.progress, page.aside, page.raise, page.held, ...Object.values(page.film)].join()
    if (!page.running || pose === posed) return
    posed = pose
    fit()
    direct()
    draw(3)
    for (let i = 0; i < 12; i++) draw(0)
    show()
  }
}

/* Makes and draws the film beside the page. */
import { film } from './film.js'

let eye, wanted, busy = false
const SIZES = [1280, 960, 720, 560, 440]
let slow = 0, seen = 0

async function draw() {
  busy = true
  while (wanted !== undefined) {
    const time = wanted, began = performance.now(); wanted = undefined
    await eye.draw(time); postMessage({ drawn: time })
    /* A card that cannot keep up gets a smaller picture. The first frames of a size do not count. */
    if (++seen > 6 && performance.now() - began > 46) slow++
    if (seen >= 30) {
      const next = SIZES.find(w => w < eye.width)
      if (slow > 12 && next) { eye.fit(next); }
      seen = slow = 0
    }
  }
  busy = false
}
onmessage = async e => {
  if (e.data.open) try { eye = await film(e.data.open, e.data.width, e.data.height, (news, give) => postMessage(news, give || []), true, e.data.episode) } catch (error) { postMessage({ broken: String(error?.stack || error) }) }
  if (e.data.show !== undefined) { wanted = e.data.show; if (!busy) draw() }
}

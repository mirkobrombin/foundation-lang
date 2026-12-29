/* Makes and draws the film beside the page. */
import { film } from './film.js'

let eye, wanted, busy = false
/* The picture keeps its size on a slow card. It draws a smaller share of it and fills in the rest from the frames before. */
const SHARES = [1, .85, .72, .6, .5], SMALLER = [1280, 960]
let slow = 0, quick = 0, seen = 0, climbs = 3

async function draw() {
  busy = true
  while (wanted !== undefined) {
    const time = wanted, began = performance.now(); wanted = undefined
    await eye.draw(time); postMessage({ drawn: time, width: eye.width, share: eye.share })
    /* A card that cannot keep up gets a smaller picture. The first frames of a size do not count. */
    const spent = performance.now() - began
    if (++seen > 6) { if (spent > 40) slow++; else if (spent < 22) quick++ }
    if (seen >= 30 && slow > 10) {
      const share = SHARES.find(s => s < eye.share), size = SMALLER.find(w => w < eye.width)
      if (share) eye.fit(eye.width, share); else if (size) eye.fit(size, eye.share)
      seen = slow = quick = 0
    } else if (seen >= 240) {
      /* A hard scene is over. */
      const more = SHARES.findLast(s => s > eye.share)
      if (more && climbs && quick > 220) { climbs--; eye.fit(eye.width, more) }
      seen = slow = quick = 0
    }
  }
  busy = false
}
onmessage = async e => {
  if (e.data.open) try { eye = await film(e.data.open, e.data.width, e.data.height, (news, give) => postMessage(news, give || []), true, e.data.episode) } catch (error) { postMessage({ broken: String(error?.stack || error) }) }
  if (e.data.show !== undefined) { wanted = e.data.show; if (!busy) draw() }
}

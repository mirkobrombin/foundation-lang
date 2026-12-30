/* The calculation of a page beside its picture, see `calculate` in program.js. */
import { start, words } from './program.js'
const room = await start(await (await fetch(new URL('./game.wasm', import.meta.url))).arrayBuffer())
room.start(0)
for (let done = 0, told = 0; done < 1;) {
  done = room.work()
  if (performance.now() - told > 200) { told = performance.now(); postMessage({ done }) }
}
postMessage({ record: words(room, 0), saved: words(room, 4) })

import { run } from './run.js'

let waiting = [], take
onmessage = async ({ data }) => {
  if (take) return take(data)
  waiting.push(data)
  if (!data.canvas) return
  try {
    const ready = await run(data.canvas, postMessage)
    for (const { canvas, ...news } of waiting) ready(news)
    take = ready
  } catch (error) {
    postMessage('failed')
  }
}

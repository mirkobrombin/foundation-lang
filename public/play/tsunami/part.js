// One part of the ocean in a worker. Neighbours send each other the rows at their common side before every step.
// The first message has the program, the files, the settings and the ports to the neighbours.
// `end` is the last minute. A part that is told to stop sets it a little later than its own minute, and the neighbours learn it with the rows, so
// that all parts end together.
let end = Infinity, now = 0, margin = 2
self.onmessage = event => { if (event.data.stop) end = Math.min(end, now + margin); else run(event.data).catch(error => postMessage({ error: String(error) })) }

async function run(work) {
  end = work.length; margin = work.parts + 1
  const { exports: c } = await WebAssembly.instantiate(work.program, { env: new Proxy({}, { get: (_, name) => () => { throw new Error(`the program stopped at ${name}`) } }) })
  const lend = bytes => { const at = c.room(bytes.length + 1); new Uint8Array(c.memory.buffer).set(bytes, at); new Uint8Array(c.memory.buffer)[at + bytes.length] = 0; return at }
  const files = [work.heights, work.near, work.fault].map(lend)
  const at = c.open(files[0], work.heights.length, files[1], work.near.length, files[2], work.minutes, work.floods, work.nested, work.which, work.parts)
  for (const file of files) c.free(file)
  if (!at) throw new Error('the table of the rupture cannot be read')
  const step = c.tell(at, 0), first = c.tell(at, 1), rows = c.tell(at, 2), columns = c.tell(at, 3), size = c.tell(at, 4)
  const turns = Math.round(60 / step), field = c.room(rows * columns * 4)
  const sides = [1, 0].filter(north => work.ports[north]).map(north => {
    const side = { north, port: work.ports[north], came: [], spare: [], wake: null }
    // A block goes back and forth: full of numbers to the neighbour and empty to its owner.
    side.port.onmessage = ({ data }) => { if (data.back) side.spare.push(data.back); else { end = Math.min(end, data.end); side.came.push(data.rows); side.wake?.() } }
    return side
  })
  const view = which => {
    c.field(at, which, field)
    return new Float32Array(c.memory.buffer, field, rows * columns).slice()
  }
  const breath = new MessageChannel()
  const breathe = () => new Promise(done => { breath.port1.onmessage = done; breath.port2.postMessage(0) })
  postMessage({ ready: { step, first, rows, columns, inner: [c.tell(at, 5), c.tell(at, 6)], turns: c.tell(at, 7) } })
  for (let minute = 1; minute <= end; minute++) {
    now = minute
    for (let turn = 0; turn < turns; turn++) {
      for (const side of sides) {
        c.give(at, side.north)
        const rowsOut = side.spare.pop() ?? new Float64Array(size)
        rowsOut.set(new Float64Array(c.memory.buffer, c.edge(at), size))
        side.port.postMessage({ rows: rowsOut, end }, [rowsOut.buffer])
      }
      for (const side of sides) {
        while (!side.came.length) await new Promise(done => { side.wake = done })
        const rowsIn = side.came.shift()
        new Float64Array(c.memory.buffer, c.edge(at), size).set(rowsIn)
        c.take(at, side.north)
        side.port.postMessage({ back: rowsIn }, [rowsIn.buffer])
      }
      c.advance(at)
    }
    c.watch(at, minute)
    const levels = Float64Array.from(work.places, ([latitude, longitude]) => c.level(at, latitude, longitude))
    const message = { minute, levels }
    if (minute % work.every === 0) message.field = view(0)
    postMessage(message, message.field ? [message.field.buffer] : [])
    if (minute % 5 === 0) await breathe()
  }
  postMessage({ done: { highest: view(1), arrival: view(2) } })
}

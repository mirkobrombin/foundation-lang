// A calculation in the workers of this browser: it cuts the ocean into parts, joins what they send and keeps the pictures.
export const region = minutes => ({ west: 100, south: -76, size: minutes / 60, columns: 190 * 60 / minutes, rows: 142 * 60 / minutes })

const land = -128
// What strata.web takes for a cell without a number.
export const nothing = -1e31
// A level as one byte: the signed square root, up to 4 metres. 1 stands for a quarter of a millimetre.
const code = level => level !== level ? land : Math.max(-127, Math.min(127, Math.round(Math.sign(level) * 127 * Math.sqrt(Math.abs(level) / 4))))
// The root of a level over 1 metre, as the globe wants it.
export const roots = new Float32Array(256).map((_, i) => { const q = (i << 24) >> 24; return q === land ? nothing : q / 127 * 2 })

export class Ocean {
  // work: program, heights, near, fault, minutes, floods, nested, length and places. told: called with this object after each minute.
  constructor(work, told) {
    Object.assign(this, { work, told, minute: 0, every: work.minutes === 20 ? 3 : 4, frames: [], started: performance.now() })
    this.region = region(work.minutes)
    // The pictures have cells of 20 arc-minutes, so that a day of them fits into the memory of a phone.
    this.share = 20 / work.minutes
    this.shown = region(20)
    this.levels = work.places.map(() => new Float64Array(work.length + 1))
    this.waiting = new Map()
    const parts = this.parts = Math.max(1, Math.min(8, Math.floor((navigator.hardwareConcurrency || 2) * 0.6)))
    const between = Array.from({ length: parts - 1 }, () => new MessageChannel())
    this.finished = new Promise((done, failed) => { this.done = done; this.failed = failed })
    this.ends = []
    this.workers = Array.from({ length: parts }, (_, which) => {
      const worker = new Worker('part.js')
      // The port to the south is at 0 and the one to the north at 1.
      const ports = [between[which - 1]?.port2 ?? null, between[which]?.port1 ?? null]
      worker.onmessage = ({ data }) => this.take(which, data)
      worker.onerror = event => this.failed(new Error(event.message))
      worker.postMessage({ ...work, fault: new TextEncoder().encode(work.fault), every: this.every, which, parts, ports }, ports.filter(Boolean))
      return worker
    })
    this.facts = []
  }

  take(which, data) {
    if (data.error) return this.failed(new Error(data.error))
    if (data.ready) { this.facts[which] = data.ready; this.step = data.ready.step; return }
    if (data.done) {
      this.ends[which] = data.done
      if (this.ends.filter(Boolean).length === this.parts) this.end()
      return
    }
    const known = this.waiting.get(data.minute) ?? { count: 0, fields: [] }
    data.levels.forEach((level, i) => { if (level === level) this.levels[i][data.minute] = level })
    if (data.field) known.fields[which] = data.field
    known.count++
    this.waiting.set(data.minute, known)
    if (known.count < this.parts) return
    this.waiting.delete(data.minute)
    if (known.fields.length) this.frames[data.minute / this.every] = this.packed(known.fields)
    this.minute = data.minute
    this.told(this)
  }

  packed(fields) {
    const { columns, rows } = this.shown, share = this.share, wide = this.region.columns, out = new Int8Array(columns * rows)
    if (share === 1) {
      let at = 0
      for (const field of fields) for (const level of field) out[at++] = code(level)
      return out
    }
    const whole = joined(fields)
    for (let row = 0; row < rows; row++) for (let column = 0; column < columns; column++) {
      let sum = 0, count = 0
      for (let y = 0; y < share; y++) for (let x = 0; x < share; x++) { const level = whole[(row * share + y) * wide + column * share + x]; if (level === level) { sum += level; count++ } }
      out[row * columns + column] = count * 2 >= share * share ? code(sum / count) : land
    }
    return out
  }

  picture(minute) { return mixed(this, minute) }

  has() { return this.frames.length > 0 }

  end() {
    this.seconds = (performance.now() - this.started) / 1000
    this.highest = joined(this.ends.map(end => end.highest))
    this.arrival = joined(this.ends.map(end => end.arrival))
    this.stop()
    this.complete = this.minute === this.work.length
    this.done(this)
  }

  stop() { for (const worker of this.workers) worker.terminate(); this.workers = [] }
}

// The levels at a minute between two pictures of a calculation, as signed roots.
export function mixed(ocean, minute) {
  const { frames } = ocean, at = Math.min(minute, ocean.minute) / ocean.every, low = Math.max(1, Math.min(Math.floor(at), frames.length - 1)), high = Math.min(low + 1, frames.length - 1)
  const a = frames[low], b = frames[high] ?? a, share = at < 1 ? 0 : Math.min(1, at - low), out = ocean.mixed ??= new Float32Array(a.length), start = Math.min(1, at)
  for (let i = 0; i < out.length; i++) out[i] = a[i] === land ? nothing : (roots[a[i] & 255] * (1 - share) + roots[b[i] & 255] * share) * start
  return out
}

function joined(fields) {
  const out = new Float32Array(fields.reduce((sum, field) => sum + field.length, 0))
  let at = 0
  for (const field of fields) { out.set(field, at); at += field.length }
  return out
}

// The table of a rupture moved by some km to the north and to the east, with `slip` times the slip.
export function changed(fault, north, east, slip) {
  if (!north && !east && slip === 1) return fault
  const lines = fault.split('\n'), names = lines.find(line => line && line[0] !== '#')
  const at = name => names.split(',').indexOf(name)
  return lines.map(line => {
    if (!line || line[0] === '#' || line === names) return line
    const fields = line.split(','), latitude = +fields[at('latitude')]
    fields[at('latitude')] = (latitude + north / 111.195).toFixed(5)
    fields[at('longitude')] = (+fields[at('longitude')] + east / 111.195 / Math.cos(latitude * Math.PI / 180)).toFixed(5)
    fields[at('slip_m')] = String(+fields[at('slip_m')] * slip)
    return fields.join(',')
  }).join('\n')
}

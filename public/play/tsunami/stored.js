// A calculation that the native program made before. It answers like an Ocean: pictures, highest level and arrival.
// tools/pictures.py writes the files: `still` has one picture, the highest levels and the arrivals, and `film` has all pictures.
import { mixed, nothing, region, roots } from './ocean.js'
import { unpacked } from './files.js'

export class Stored {
  constructor(folder, facts) {
    Object.assign(this, { folder, facts, minute: facts.hours * 60, complete: true, every: facts.every, frames: [], shown: region(facts.shown), region: region(facts.maps), started: folder })
  }

  async still() {
    const { still, print } = this.facts, cells = this.shown.columns * this.shown.rows, wide = this.region.columns * this.region.rows
    const bytes = await unpacked(`${this.folder}still.gz?${print.slice(0, 8)}`)
    this.only = { minute: still, field: values(new Int8Array(bytes.buffer, 0, cells)) }
    this.highest = Float32Array.from(new Int8Array(bytes.buffer, cells, wide), code => { const root = roots[code & 255]; return root === nothing ? NaN : Math.sign(root) * root * root })
    const low = bytes.subarray(cells + wide)
    this.arrival = Float32Array.from({ length: wide }, (_, i) => { const minute = low[i] | low[wide + i] << 8; return minute === 65535 ? NaN : minute })
  }

  // Loads all pictures, once.
  film() {
    return this.loading ??= (async () => {
      const { columns, rows } = this.shown, cells = columns * rows, { values, print } = this.facts
      const bytes = await unpacked(`${this.folder}film.gz?${print.slice(0, 8)}`), land = bytes.subarray(0, cells), frames = []
      // Each picture has the differences from the cell to the left.
      for (let at = cells; at < bytes.length; at += cells) {
        const frame = new Int8Array(cells)
        for (let row = 0; row < rows; row++) {
          let value = 0
          for (let i = row * columns; i < (row + 1) * columns; i++) { value = value + bytes[at + i] << 24 >> 24; frame[i] = land[i] ? -128 : value < 0 ? -values[-value] : values[value] }
        }
        frames[at / cells] = frame
      }
      this.frames = frames
    })()
  }

  has(minute) { return this.frames.length > 0 || minute === this.only?.minute }

  picture(minute) { return this.frames.length ? mixed(this, minute) : this.only.field }
}

const values = codes => Float32Array.from(codes, code => roots[code & 255])

// The files that the page loads, and the program with its functions.
export async function heights(name, wide) {
  const packed = await unpacked(`data/${name}.gz`), count = packed.length / 2, out = new Int16Array(count)
  // tools/pack.py: the lower bytes of the differences from left + below - (below left), then the upper ones.
  for (let i = 0; i < count; i++) {
    const z = packed[i] | packed[count + i] << 8, d = z >> 1 ^ -(z & 1), side = i % wide, up = i >= wide
    out[i] = d + (side ? out[i - 1] : 0) + (up ? out[i - wide] : 0) - (side && up ? out[i - wide - 1] : 0)
  }
  return out
}

export async function unpacked(path) {
  const answer = await fetch(path)
  if (!answer.ok) throw new Error(`${path}: ${answer.status}`)
  // Some servers unpack the file on the way.
  const bytes = new Uint8Array(await answer.arrayBuffer())
  if (bytes[0] !== 31 || bytes[1] !== 139) return bytes
  return new Uint8Array(await new Response(new Blob([bytes]).stream().pipeThrough(new DecompressionStream('gzip'))).arrayBuffer())
}

export async function text(path) {
  const answer = await fetch(path)
  if (!answer.ok) throw new Error(`${path}: ${answer.status}`)
  return answer.text()
}

// A CSV file as its names and one list of numbers for each column. An empty field is a NaN.
export function table(words) {
  const lines = words.split('\n').filter(line => line && line[0] !== '#'), names = lines[0].split(',')
  const columns = names.map(() => new Float64Array(lines.length - 1))
  for (let row = 1; row < lines.length; row++) lines[row].split(',').forEach((field, i) => { columns[i][row - 1] = field === '' ? NaN : +field })
  return { names, columns, rows: lines.length - 1 }
}

// The drawing uses these five functions of the browser. The calculation has its own, with the same digits everywhere.
const imports = env => new Proxy(env, { get: (known, name) => known[name] ?? (['sin', 'cos', 'tan', 'exp', 'atan2'].includes(name) ? Math[name] : () => { throw new Error(`the program stopped at ${name}`) }) })

// The functions of the program for texts and lists of the page.
export class Program {
  constructor(instance) { this.c = instance.exports }

  // `gl` is the context of the canvas for the globe. Without it the program computes and draws only charts.
  static async load(gl) {
    const module = await WebAssembly.compile(await (await fetch('game.wasm')).arrayBuffer())
    let program, env = {}
    if (gl) {
      const [{ default: shaders }, { browser }, coast] = await Promise.all([import('./shaders.js'), import('./strata.js'), fetch('coast.png').then(answer => answer.blob()).then(file => createImageBitmap(file, { colorSpaceConversion: 'none', premultiplyAlpha: 'none' }))])
      env = browser(gl, shaders, () => program.c.memory, [], ['500 FONT system-ui, sans-serif'], coast)
    }
    program = new Program(await WebAssembly.instantiate(module, { env: imports(env) }))
    program.module = module
    return program
  }

  // Calls a function whose lists and texts are copied to the memory of the program. `null` stays a null pointer.
  call(name, ...values) {
    const lent = []
    const given = values.map(value => {
      if (typeof value === 'string') value = new TextEncoder().encode(value + '\0')
      if (value === null) return 0
      if (!ArrayBuffer.isView(value)) return value
      const at = this.c.room(value.byteLength + 8)
      new Uint8Array(this.c.memory.buffer).set(new Uint8Array(value.buffer, value.byteOffset, value.byteLength), at)
      lent.push([at, value]); return at
    })
    const result = this.c[name](...given)
    this.back = lent.map(([at, value]) => new value.constructor(this.c.memory.buffer.slice(at, at + value.byteLength)))
    for (const [at] of lent) this.c.free(at)
    return result
  }

  words(name, ...values) {
    const at = this.call(name, ...values), bytes = new Uint8Array(this.c.memory.buffer)
    if (!at) return ''
    const words = new TextDecoder().decode(bytes.slice(at, bytes.indexOf(0, at)))
    this.c.free(at)
    return words
  }

  // Compares two series of one level for each minute.
  measure(computed, record) {
    const count = Math.min(computed.length, record.length)
    if (!this.call('measure', computed.slice(0, count), record.slice(0, count), count, new Float64Array(11))) return null
    const [arrivalRecord, , heightRecord, arrival, , height, metres, error, threeHours, delay, shape] = this.back[2]
    return { arrivalRecord, heightRecord, arrival, height, metres, error, threeHours, delay, shape }
  }

  correct(levels, latitude, longitude, fault, speeds, minutes, step) {
    this.call('correct', levels, levels.length, latitude, longitude, fault, speeds, minutes, step)
    return this.back[0]
  }
}

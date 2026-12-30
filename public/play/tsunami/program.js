/* Runs a program for its numbers, on a page or in a worker. */

/* Starts it. What it asks of the graphics card goes to `host`, which may get its functions later. Until then it gets 0. */
export async function start(code, host = {}) {
  const program = await WebAssembly.compile(code), env = {}
  for (const { name, kind } of WebAssembly.Module.imports(program)) if (kind === 'function') env[name] = Math[name] ?? ((...given) => host[name]?.(...given) ?? 0)
  return (await WebAssembly.instantiate(program, { env })).exports
}

/* A text that the program writes, by its number. */
export function words(room, which, wide = 640) {
  const from = room.save(which, wide), bytes = new Uint8Array(room.memory.buffer, from), text = new TextDecoder().decode(bytes.slice(0, bytes.indexOf(0)))
  room.free(from)
  return text
}

/* Gives a file with one number in each line, below remarks and a name, to `open` of the program. The answer is false when the program cannot use it. */
export function open(room, text) {
  const numbers = Float64Array.from(text.split('\n').filter(line => /^[-\d]/.test(line)), Number), at = room.lend(numbers.length * 8)
  new Float64Array(room.memory.buffer, at, numbers.length).set(numbers)
  const good = room.open(at, numbers.length)
  room.free(at)
  return good !== 0
}

/* Does the whole calculation again in a worker. `progress` hears of its part from 0 to 1. The answer has the texts 0 and 4 of the program: the
   record and the numbers of the page. */
export function calculate(progress) {
  return new Promise((well, badly) => {
    const worker = new Worker(new URL('./worker.js', import.meta.url), { type: 'module' })
    worker.onerror = event => { worker.terminate(); badly(new Error(event.message || 'The calculation could not start')) }
    worker.onmessage = ({ data }) => { if (data.record) { worker.terminate(); well(data) } else progress(data.done) }
  })
}

/* Lets the reader keep a text as a file. */
export function keep(name, text) {
  const link = Object.assign(document.createElement('a'), { download: name, href: URL.createObjectURL(new Blob([text], { type: 'text/plain' })) })
  link.click(); setTimeout(() => URL.revokeObjectURL(link.href), 1000)
}

/* Shows the fingerprint of `saved`, a record, and lets the button #calculate repeat the calculation. */
export function compare(saved, numbers) {
  const button = document.getElementById('calculate'), told = document.getElementById('calculated'), print = text => text.trim().split('\n').pop().replace('record ', '')
  document.getElementById('fingerprint').textContent = print(saved)
  button.disabled = false
  button.onclick = async () => {
    button.disabled = true; told.textContent = '0%'
    try {
      const made = await calculate(done => { told.textContent = `${Math.floor(done * 100)}%` })
      const same = made.record === saved && made.saved === numbers
      told.textContent = `${print(made.record)}, ${same ? 'equal' : 'different'}`; told.dataset.same = same
    } catch (error) { told.textContent = error.message }
    button.disabled = false
  }
}

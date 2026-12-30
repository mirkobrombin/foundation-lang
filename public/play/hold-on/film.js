/* Loads the film, makes its sounds and shapes, and draws its frames. It runs beside the page or in it. */
import shaders from './shaders.js'
import { browser } from './strata.js'

const RATE = 44100, LOUD = .74, breath = () => new Promise(done => setTimeout(done))

/* Makes all sounds with the program and mixes the whole film into one tape. */
export async function tapeOf(program, notes, sounds, step = () => {}, episode = 1) {
  for (let i = 0, left = 1; left > 0; i++) { const at = performance.now(); left = program.sound(i); (globalThis.sung ||= []).push(Math.round(performance.now() - at)); step(i); await breath() }
  program.score(episode); const from = program.opens(episode)
  return lay(sounds, notes.map(([which, when, ...rest]) => [which, when - from, ...rest]), program.length(episode))
}

/* Turns the notes into what one hears: the hall and an even loudness. */
export async function hear({ rate, dry, wet, hall }) {
  const room = new OfflineAudioContext(2, dry[0].length, rate)
  const tape = list => { const b = room.createBuffer(2, list[0].length, rate), s = room.createBufferSource(); list.forEach((v, i) => b.copyToChannel(v, i)); s.buffer = b; return s }
  /* The loud parts are held a little, then a warm bottom and some air on top, and a wall that nothing passes. */
  const even = room.createDynamicsCompressor(); even.threshold.value = -20; even.knee.value = 18; even.ratio.value = 2.2; even.attack.value = .012; even.release.value = .28
  const warm = room.createBiquadFilter(); warm.type = 'lowshelf'; warm.frequency.value = 160; warm.gain.value = 2.5
  const light = room.createBiquadFilter(); light.type = 'highshelf'; light.frequency.value = 5200; light.gain.value = 3
  const under = room.createBiquadFilter(); under.type = 'highpass'; under.frequency.value = 28
  const wall = room.createDynamicsCompressor(); wall.threshold.value = -4; wall.knee.value = 0; wall.ratio.value = 20; wall.attack.value = .001; wall.release.value = .12
  const gain = room.createGain(); gain.gain.value = LOUD; const end = room.createGain(); end.gain.value = .92
  even.connect(warm).connect(light).connect(under).connect(gain).connect(wall).connect(end).connect(room.destination)
  const far = room.createConvolver(); far.buffer = tape(hall).buffer; far.connect(even)
  const near = tape(dry), sent = tape(wet); near.connect(even); sent.connect(far); near.start(); sent.start()
  return room.startRendering()
}

/* Lays every note on the tape: once as it is, and once as far as it goes into the hall. */
function lay(sounds, notes, long) {
  const size = Math.ceil((long + 1) * RATE), dry = [0, 1].map(() => new Float32Array(size)), wet = [0, 1].map(() => new Float32Array(size))
  for (const [which, when, loud, side, speed, length, far, rise] of notes) {
    if (!(loud > 0)) continue
    const from = sounds[which], climb = Math.max(1, rise * RATE), start = Math.max(0, Math.round(when * RATE)), whole = Math.floor((from.length - 1) / speed), cut = length > 0 ? Math.floor(length * RATE) : Infinity
    const count = Math.min(whole, cut, size - start), tail = cut < whole ? Math.min(cut, .35 * RATE) : 0, turn = (Math.max(-1, Math.min(1, side)) + 1) * Math.PI / 4
    const left = Math.cos(turn) * loud * (1 - far * .45), right = Math.sin(turn) * loud * (1 - far * .45)
    for (let i = 0; i < count; i++) {
      const at = i * speed, k = at | 0, v = (from[k] + (from[k + 1] - from[k]) * (at - k)) * (tail && i > cut - tail ? (cut - i) / tail : 1) * (i < climb ? i / climb : 1), l = v * left, r = v * right, j = start + i
      dry[0][j] += l; dry[1][j] += r; wet[0][j] += l * far; wet[1][j] += r * far
    }
  }
  return { rate: RATE, dry, wet, hall: sounds.slice(-2) }
}

export async function film(canvas, width, height, tell, sounding, episode = 1) {
  canvas.width = width; canvas.height = height
  const gl = canvas.getContext('webgl2', { antialias: false, alpha: false, depth: false, preserveDrawingBuffer: true, powerPreference: 'high-performance' })
  if (!gl) throw new Error('This browser has no WebGL 2')
  let program
  const sounds = [], notes = [], costs = [], env = {
    ...browser(gl, shaders, () => program.memory),
    js_sound(which, from, count) { sounds[which] = new Float32Array(program.memory.buffer, from, count).slice() },
    js_note(...note) { notes.push(note) }
  }
  for (const name of ['sin', 'cos', 'tan', 'exp', 'atan2']) env[name] = Math[name]
  program = (await WebAssembly.instantiate(await (await fetch('game.wasm')).arrayBuffer(), { env })).instance.exports
  const long = program.length(episode), from = program.opens(episode), last = [0, 26, 34, 51, 52][episode]
  if (sounding) {
    const tape = await tapeOf(program, notes, sounds, i => tell({ part: i * .0029 }), episode); tell({ tape }, [...tape.dry, ...tape.wet].map(v => v.buffer))
  }
  for (let i = 0, left = 1; left > 0; i++) { const at = performance.now(); left = program.make(episode); costs.push(Math.round(performance.now() - at)); tell({ part: .24 + i * .62 / last }); await breath() }
  const me = {
    film: program, from, gl, costs, width, share: 1, sounds, notes,
    /* The size of the picture, and the share of it that every frame draws. The frames before fill in the rest. */
    fit(w, share = 1) { me.width = w; me.share = share; canvas.width = w; canvas.height = Math.round(w * height / width) & ~1; program.fit(canvas.width, canvas.height, share) },
    show(time) { program.frame(from + time); tell({ drawn: time }) },
    /* Draws a frame and waits until the card is done with it. */
    async draw(time) {
      program.frame(from + time); const mark = gl.fenceSync(gl.SYNC_GPU_COMMANDS_COMPLETE, 0); gl.flush()
      while (gl.clientWaitSync(mark, 0, 0) === gl.TIMEOUT_EXPIRED) await new Promise(done => setTimeout(done, 1))
      gl.deleteSync(mark)
    }
  }
  program.fit(width, height, 1)
  /* The first frame of each kind compiles what it needs. That belongs to the loading. */
  if (sounding) for (const [i, time] of [[], [1, 24, 45, 57, 75, 97, 109], [1, 18, 52, 80, 100, 125, 158], [1, 11, 45, 72, 90, 130, 170, 210, 240, 300, 330, 370, 410, 470], [1, 11, 19, 25, 31, 38, 44, 50, 57, 64, 73, 82, 92, 104, 117, 129, 138, 147, 156, 166, 177, 186, 195, 204, 214, 225, 234, 245, 256, 267, 278, 296, 312, 323, 336, 348, 361, 372, 383, 392, 401, 417, 432, 443, 452, 463, 472, 480, 493, 504, 518]][episode].entries()) { await me.draw(time); tell({ part: .9 + Math.min(i, 7) * .014 }) }
  tell({ ready: long })
  return me
}

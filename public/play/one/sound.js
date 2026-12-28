/* Music and sounds of the game. Nothing is loaded: every tone is made here. Each land has chords, a pace and a voice of its own, and the
   music goes over into the next one while the hero walks. */
const hz = note => 440 * 2 ** ((note - 69) / 12)
/* pace in seconds for a step, chords as notes, the melody picks from the chord and the scale; bright opens the filter. */
const LANDS = [
  { pace: .26, chords: [[48, 55, 64, 67], [53, 60, 65, 69], [45, 52, 60, 64], [43, 55, 59, 62]], voice: 'triangle', high: 24, bright: 2600, busy: .62 },
  { pace: .42, chords: [[45, 52, 57, 60], [41, 48, 57, 60], [38, 50, 53, 57], [40, 47, 56, 59]], voice: 'sine', high: 24, bright: 900, busy: .34 },
  { pace: .36, chords: [[50, 57, 62, 66], [47, 54, 62, 66], [43, 55, 59, 66], [45, 52, 61, 64]], voice: 'sine', high: 24, bright: 1500, busy: .46 },
  { pace: .24, chords: [[40, 47, 52, 55], [41, 48, 53, 57], [40, 47, 52, 55], [38, 45, 50, 53]], voice: 'sawtooth', high: 12, bright: 800, busy: .55 },
  { pace: .52, chords: [[52, 59, 64, 71], [48, 55, 64, 71], [50, 57, 66, 69], [47, 54, 62, 66]], voice: 'sine', high: 24, bright: 2200, busy: .28 },
  { pace: .34, chords: [[44, 51, 58, 63], [41, 48, 56, 60], [46, 53, 58, 61], [39, 51, 55, 58]], voice: 'triangle', high: 24, bright: 1300, busy: .50 },
  { pace: .60, chords: [[36, 43, 49, 54], [37, 44, 48, 55], [36, 42, 49, 55], [35, 42, 47, 54]], voice: 'sawtooth', high: 12, bright: 500, busy: .22 },
  { pace: .30, chords: [[50, 57, 62, 65], [48, 55, 60, 64], [46, 53, 58, 62], [45, 57, 61, 64]], voice: 'triangle', high: 12, bright: 1900, busy: .52 },
]

export function sound() {
  const room = new AudioContext(), out = room.createDynamicsCompressor(), all = room.createGain(), hall = room.createConvolver(), wet = room.createGain()
  all.gain.value = .55; wet.gain.value = .5; all.connect(out).connect(room.destination); hall.connect(wet).connect(all)
  const tail = room.createBuffer(2, room.sampleRate * 2.4, room.sampleRate)
  for (let c = 0; c < 2; c++) { const d = tail.getChannelData(c); for (let i = 0; i < d.length; i++) d[i] = (Math.random() * 2 - 1) * (1 - i / d.length) ** 3 }
  hall.buffer = tail
  const hiss = room.createBuffer(1, room.sampleRate, room.sampleRate); { const d = hiss.getChannelData(0); for (let i = 0; i < d.length; i++) d[i] = Math.random() * 2 - 1 }

  /* One tone that comes up in `rise` and dies in `fall` seconds. */
  function tone(when, note, loud, { voice = 'sine', rise = .006, fall = .6, bright = 4000, bend = 0, far = .5 } = {}) {
    const o = room.createOscillator(), g = room.createGain(), f = room.createBiquadFilter()
    o.type = voice; o.frequency.setValueAtTime(hz(note), when); if (bend) o.frequency.exponentialRampToValueAtTime(hz(note + bend), when + fall)
    f.type = 'lowpass'; f.frequency.value = bright
    g.gain.setValueAtTime(.0001, when); g.gain.linearRampToValueAtTime(loud, when + rise); g.gain.exponentialRampToValueAtTime(.0001, when + rise + fall)
    o.connect(f).connect(g); g.connect(all); if (far) { const s = room.createGain(); s.gain.value = far; g.connect(s).connect(hall) }
    o.start(when); o.stop(when + rise + fall + .05)
  }
  function noise(when, loud, fall, from, to, type = 'lowpass') {
    const s = room.createBufferSource(), g = room.createGain(), f = room.createBiquadFilter()
    s.buffer = hiss; f.type = type; f.frequency.setValueAtTime(from, when); f.frequency.exponentialRampToValueAtTime(to, when + fall)
    g.gain.setValueAtTime(loud, when); g.gain.exponentialRampToValueAtTime(.0001, when + fall); s.connect(f).connect(g); g.connect(all); g.connect(hall); s.start(when, Math.random() * .3, fall + .05)
  }
  /* What happened in the game, one bit for each. */
  const HEARD = [
    t => { const n = 76 + [0, 2, 4, 7, 9][Math.random() * 5 | 0]; tone(t, n, .10, { fall: .22 }); tone(t + .05, n + 7, .08, { fall: .3 }) },
    t => noise(t, .16, .18, 2600, 500, 'bandpass'),
    t => { tone(t, 38, .75, { fall: .5, bend: -14, far: .8 }); noise(t, .45, .6, 1400, 90) },
    t => [0, 4, 7, 12].forEach((n, i) => tone(t + i * .07, 52 + n, .16, { voice: 'triangle', fall: .7, far: 1 })),
    t => { tone(t, 50, .22, { fall: 1.2, bend: 24, far: 1 }); noise(t, .12, 1.0, 400, 5000, 'bandpass') },
    t => { tone(t, 46, .35, { voice: 'square', fall: .22, bend: -10, bright: 900 }) },
    t => [0, 12, 19, 24].forEach((n, i) => tone(t, 60 + n, .20 / (i + 1), { fall: 3.2 - i * .5, far: 1 })),
    t => { tone(t, 34, .5, { voice: 'sawtooth', fall: .5, bend: -8, bright: 700, far: 1 }); noise(t, .3, .35, 2200, 200) },
    t => [0, 4, 7, 11, 14].forEach((n, i) => tone(t + i * .11, 67 + n, .13, { fall: 1.0, far: 1 })),
    t => tone(t, 58, .10, { fall: .16, bend: 9, voice: 'triangle' }),
    t => { tone(t, 28, .5, { rise: .8, fall: 3.6, voice: 'sawtooth', bright: 320, bend: 9, far: 1 }); noise(t, .10, 4.2, 200, 1800, 'bandpass') },
  ]
  let next = room.currentTime + .1, step = 0, bar = 0, last = 7
  return {
    /* Called for every frame: which land, whether a guardian is near, and the bits of what happened. */
    play(land, danger, heard) {
      if (room.state !== 'running') return
      const now = room.currentTime
      for (let i = 0; i < HEARD.length; i++) if (heard & 1 << i) HEARD[i](now + .005)
      if (next < now) next = now + .05
      while (next < now + .15) {
        const m = LANDS[land] ?? LANDS[7], chord = m.chords[bar % 4], pace = danger ? .19 : m.pace
        if (step === 0) for (const [i, n] of chord.entries()) tone(next, n, i ? .035 : .10, { voice: i ? 'sawtooth' : 'triangle', rise: pace * 4, fall: pace * 15, bright: m.bright * .5, far: 1 })
        if (danger && step % 4 === 0) { tone(next, 36, .45, { fall: .22, bend: -12, far: .2 }); if (step % 8 === 4) noise(next, .12, .12, 3000, 900) }
        if (danger && step % 2 === 0) tone(next, chord[0] - (step % 8 === 6 ? 0 : 0), .13, { voice: 'sawtooth', fall: .16, bright: 520, far: .1 })
        /* The melody goes up and down the chord in small steps and rests often. */
        if (Math.random() < (step % 4 === 0 ? m.busy + .25 : m.busy * .6)) {
          last = Math.max(0, Math.min(7, last + [-2, -1, -1, 1, 1, 2][Math.random() * 6 | 0]))
          tone(next, chord[last % 4] + m.high + (last > 3 ? 12 : 0) - 12, .075, { voice: m.voice, fall: pace * 3.4, bright: m.bright, far: .9 })
        }
        next += pace; step = (step + 1) % 16; if (step === 0) bar++
      }
    },
    wake() { room.resume() },
    hush(on) { all.gain.setTargetAtTime(on ? 0 : .55, room.currentTime, .1) },
  }
}

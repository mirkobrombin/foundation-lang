import { sharp } from './sharp.js'

/* Runs the studio in a page: it brings the hand and the keys to the program, and does what only a page can do, such as saving files.
   With `scene`, the text of a project, it runs only the game. `reel` is a film in code that the program holds: what its host functions need,
   what has to be done before the editor starts, and its sound. */
export async function studio({ browser, shaders, program, picture, font, get, scene, reel }) {
  const view = document.getElementById('view'), typed = document.getElementById('typed'), note = document.getElementById('note'), query = new URLSearchParams(location.search)
  const gl = view.getContext('webgl2', { antialias: false, alpha: false, depth: false, powerPreference: 'high-performance', preserveDrawingBuffer: query.has('test') })
  if (!gl) throw new Error('This page needs WebGL 2')
  const photos = reel?.photos ?? [], small = Math.min(screen.width, screen.height) < 700, used = reel ? [] : scene ? materials(scene) : photographed, store = 'strata.studio' + (reel ? '.' + reel.name : '')
  await Promise.all([font(), ...used.map(async i => {
    try { photos[i] = await Promise.all(['c', 'n', 'o'].map(async k => createImageBitmap(await picture(i + k), { colorSpaceConversion: 'none' }))) } catch { photos[i] = undefined }
  })])

  let app, sounds
  const env = { ...browser(gl, shaders, () => app.memory, photos, ['400 FONT Outfit, system-ui, sans-serif', '600 FONT Outfit, system-ui, sans-serif']), js_studio_sound: which => play(which), ...reel?.env(() => app) }
  for (const name of ['sin', 'cos', 'tan', 'exp', 'atan2']) env[name] = Math[name]
  app = (await WebAssembly.instantiate(await program(), { env })).instance.exports
  await reel?.make(app, env)
  app.start(small ? 512 : 1024)

  const bytes = () => new Uint8Array(app.memory.buffer, app.text())
  const read = () => new TextDecoder().decode(bytes().slice(0, app.save()))
  const write = text => { const data = new TextEncoder().encode(text); if (data.length > 1 << 20) return 0; bytes().set(data); return app.load(data.length) }

  /* The picture gets fewer points when the machine cannot follow, and more when it has time left. */
  let filming = false
  const fit = () => {
    if (filming) return
    const scale = Math.min(devicePixelRatio || 1, small ? 2 : 2.5)
    view.width = Math.round(innerWidth * scale); view.height = Math.round(innerHeight * scale); app.size(innerWidth, innerHeight, scale, fine.step)
  }
  const fine = query.get('share') ? sharp([+query.get('share')], 0, fit) : sharp(small ? [0.48, 0.6, 0.7, 0.8, 0.9, 1] : [0.44, 0.56, 0.68, 0.8, 0.9, 1], small ? 1 : 3, fit)
  addEventListener('resize', fit)
  fit()

  if (scene) { write(scene); app.alone() } else {
    const old = localStorage.getItem(store)
    if (old && !query.has('new')) write(old); else if (reel) app.shoot()
  }

  /* Sounds are made of a few tones. */
  function play(which) {
    try {
      sounds ??= new AudioContext()
      const tones = { 1: [[880, 0, 0.09], [1320, 0.07, 0.16]], 2: [[523, 0, 0.16], [659, 0.13, 0.16], [784, 0.26, 0.16], [1047, 0.39, 0.5]], 3: [[190, 0, 0.12], [120, 0.1, 0.25]], 4: [[300, 0, 0.09]], 5: [[95, 0, 0.07]] }[which] ?? []
      for (const [pitch, from, long] of tones) {
        const tone = sounds.createOscillator(), loud = sounds.createGain(), at = sounds.currentTime + from
        tone.type = which === 3 ? 'sawtooth' : 'triangle'; tone.frequency.setValueAtTime(pitch, at); if (which === 4) tone.frequency.exponentialRampToValueAtTime(520, at + long)
        loud.gain.setValueAtTime(0.0001, at); loud.gain.exponentialRampToValueAtTime(which > 3 ? 0.05 : 0.12, at + 0.01); loud.gain.exponentialRampToValueAtTime(0.0001, at + long)
        tone.connect(loud).connect(sounds.destination); tone.start(at); tone.stop(at + long + 0.02)
      }
    } catch { /* A page without sound still plays. */ }
  }

  let stirred = performance.now()
  const wake = () => { stirred = performance.now() }
  const playing = () => app.tell(3) === 1
  const locked = () => document.pointerLockElement === view
  const way = { x: 0, y: 0 }, down = new Set()

  /* A mouse or a pen is the hand itself. The first finger is too, and two of them move the picture. */
  const fingers = new Map()
  const now = () => performance.now()
  let caught = 0, pressed = 0, gap = 0, middle, stick, turner
  view.addEventListener('pointerdown', event => {
    wake(); event.preventDefault(); view.focus({ preventScroll: true })
    if (event.pointerType !== 'touch') {
      if (playing() && !locked() && !app.tell(8)) { view.requestPointerLock?.(); return }
      app.land(event.clientX, event.clientY, 0); keys(event)
      const twice = event.timeStamp - pressed < 350; if (event.button === 0) pressed = event.timeStamp
      try { view.setPointerCapture(event.pointerId) } catch { /* The pointer has gone already. */ }
      app.press(event.button, 1, event.button === 0 && twice ? 1 : 0)
      return
    }
    fingers.set(event.pointerId, { x: event.clientX, y: event.clientY, from: event.timeStamp, sx: event.clientX, sy: event.clientY })
    if (playing()) {
      const jump = Math.hypot(event.clientX - (innerWidth - 80), event.clientY - (innerHeight - 100)) < 56
      if (jump) app.move(way.x, way.y, 0, 0, 1)
      else if (event.clientX < innerWidth * 0.45 && event.clientY > innerHeight * 0.45) stick = event.pointerId
      else turner = event.pointerId
    }
    if (fingers.size === 1) { app.land(event.clientX, event.clientY, 1); const twice = event.timeStamp - pressed < 350; pressed = event.timeStamp; app.press(0, 1, twice ? 1 : 0) }
    if (fingers.size === 2) { app.press(0, 0, 0); app.land(-1000, -1000, 1); [gap, middle] = spread() }
  })
  const spread = () => { const [a, b] = [...fingers.values()]; return [Math.hypot(a.x - b.x, a.y - b.y), { x: (a.x + b.x) / 2, y: (a.y + b.y) / 2 }] }
  view.addEventListener('pointermove', event => {
    wake()
    if (event.pointerType !== 'touch') {
      if (locked()) { /* A browser may report the way to its middle when it takes the pointer. */ if (Math.abs(event.movementX) + Math.abs(event.movementY) < 250 && now() - caught > 150) app.move(way.x, way.y, event.movementX * 0.0024, event.movementY * 0.0024, 0); return }
      keys(event); app.hand(event.clientX, event.clientY); return
    }
    const one = fingers.get(event.pointerId)
    if (!one) return
    const dx = event.clientX - one.x, dy = event.clientY - one.y
    one.x = event.clientX; one.y = event.clientY
    if (playing()) {
      if (event.pointerId === stick) lean(event); else if (event.pointerId === turner) app.move(way.x, way.y, dx * 0.006, dy * 0.005, 0)
      return
    }
    if (fingers.size === 1) app.hand(event.clientX, event.clientY)
    if (fingers.size === 2) { const [g, m] = spread(); app.pinch(m.x - middle.x, m.y - middle.y, Math.log(g / gap)); gap = g; middle = m }
  })
  const lean = event => {
    let x = (event.clientX - 90) / 45, y = (innerHeight - 110 - event.clientY) / 45
    const long = Math.max(1, Math.hypot(x, y)); way.x = x / long; way.y = y / long; app.move(way.x, way.y, 0, 0, 0)
  }
  const up = event => {
    wake()
    /* Browsers let sound begin only from inside an event. */
    if (reel) { sounds ??= new AudioContext(); sounds.resume() }
    if (app.tell(3) === 2 && !filming && performance.now() - shownAt > 600) { fingers.delete(event.pointerId); app.press(0, 0, 0); app.key(2); return }
    if (event.pointerType !== 'touch') { if (!locked()) { app.hand(event.clientX, event.clientY); app.press(event.button, 0, 0) } return }
    const many = fingers.size
    fingers.delete(event.pointerId)
    if (event.pointerId === stick) { stick = undefined; way.x = way.y = 0; app.move(0, 0, 0, 0, 0) }
    if (event.pointerId === turner) turner = undefined
    if (many === 1) {
      app.press(0, 0, 0)
      /* The keyboard of a phone opens only from inside this event, so the program looks at the finger now. */
      app.frame(0); after(); app.land(-1000, -1000, 1)
      if (app.tell(2)) { typed.value = ' '; typed.focus({ preventScroll: true }) } else typed.blur()
    }
  }
  view.addEventListener('pointerup', up)
  view.addEventListener('pointercancel', up)
  view.addEventListener('contextmenu', event => event.preventDefault())
  view.addEventListener('wheel', event => { wake(); event.preventDefault(); app.wheel(-Math.max(-3, Math.min(3, event.deltaY / (event.deltaMode ? 3 : 100)))) }, { passive: false })
  view.addEventListener('dragover', event => event.preventDefault())
  view.addEventListener('drop', async event => { event.preventDefault(); const file = event.dataTransfer.files[0]; if (file && !scene) app.told(write(await file.text()) ? 0 : 1) })

  const keys = event => app.held(event.shiftKey ? 1 : 0, event.ctrlKey || event.metaKey ? 1 : 0, event.altKey ? 1 : 0)
  const flying = { KeyW: 0, KeyS: 1, KeyA: 2, KeyD: 3, KeyE: 4, KeyQ: 5, ArrowUp: 0, ArrowDown: 1, ArrowLeft: 2, ArrowRight: 3 }
  const acts = { Delete: 12, Backspace: 12, KeyF: 17, KeyQ: 18, KeyW: 19, KeyE: 20, KeyR: 21, KeyP: 22, Space: 23, KeyG: 24 }
  let looking = false
  view.addEventListener('pointerdown', event => { if (event.button === 2) looking = true })
  view.addEventListener('pointerup', event => { if (event.button === 2) looking = false })
  addEventListener('keydown', event => {
    wake(); keys(event)
    const command = event.ctrlKey || event.metaKey
    if (playing()) {
      if (event.code === 'Escape') app.key(2)
      if (event.code === 'Space') { event.preventDefault(); if (!event.repeat) app.move(way.x, way.y, 0, 0, 1) }
      if (event.code in flying) { event.preventDefault(); down.add(event.code); steer() }
      return
    }
    if (app.tell(3) === 2) { if (event.code === 'Escape') { if (filming) stopFilm(false); else app.key(2) } return }
    if (app.tell(2)) {
      const plain = { Enter: 1, Tab: 1, Escape: 2, Backspace: 3, ArrowLeft: 5, ArrowRight: 6 }[event.key]
      if (event.key === 'Unidentified' || event.isComposing) return
      if (plain) { event.preventDefault(); app.key(plain) } else if ([...event.key].length === 1 && !command) { event.preventDefault(); app.letter(event.key.codePointAt(0)) }
      return
    }
    if (command) {
      const which = { KeyZ: event.shiftKey ? 11 : 10, KeyY: 11, KeyD: 13, KeyG: event.shiftKey ? 15 : 14, KeyA: 16 }[event.code]
      if (which) { event.preventDefault(); app.key(which) }
      if (event.code === 'KeyS') { event.preventDefault(); keep(); app.told(0) }
      if (event.code === 'KeyO') { event.preventDefault(); wishes[2]() }
      return
    }
    if (event.code === 'Escape') app.key(2)
    if ((looking || event.code.startsWith('Arrow')) && event.code in flying) { event.preventDefault(); app.fly(flying[event.code], 1); return }
    if (acts[event.code] && !event.repeat) { event.preventDefault(); app.key(acts[event.code]) }
  })
  addEventListener('keyup', event => { keys(event); if (event.code in flying) { down.delete(event.code); app.fly(flying[event.code], 0); if (playing()) steer() } })
  addEventListener('blur', () => { down.clear(); looking = false; for (let i = 0; i < 6; i++) app.fly(i, 0); way.x = way.y = 0; app.move(0, 0, 0, 0, 0); app.press(1, 0, 0); app.press(2, 0, 0) })
  const steer = () => { const on = (...codes) => codes.some(code => down.has(code)) ? 1 : 0; way.x = on('KeyD', 'ArrowRight') - on('KeyA', 'ArrowLeft'); way.y = on('KeyW', 'ArrowUp') - on('KeyS', 'ArrowDown'); app.move(way.x, way.y, 0, 0, 0) }
  typed?.addEventListener('beforeinput', event => {
    event.preventDefault(); wake()
    if (event.inputType === 'deleteContentBackward') app.key(3); else if (event.inputType === 'insertLineBreak') { app.key(1); typed.blur() } else for (const letter of event.data ?? '') app.letter(letter.codePointAt(0))
  })
  document.addEventListener('pointerlockchange', () => { caught = now(); if (!locked() && playing() && !app.tell(8)) { down.clear(); steer(); if (!scene) app.key(2) } })

  const give = (data, name, type) => { const link = document.createElement('a'); link.href = URL.createObjectURL(new Blob([data], { type })); link.download = name; link.click(); setTimeout(() => URL.revokeObjectURL(link.href), 60000) }
  const title = text => (/^name (.+)$/m.exec(text)?.[1] ?? 'Untitled').trim()
  const file = text => title(text).toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '') || 'untitled'
  const keep = () => { try { localStorage.setItem(store, read()) } catch { /* The page may not keep anything here. */ } }

  /* The sound of a film in code follows the time of the editor. */
  let shownAt = 0, tape, tapeAt = 0, tapeFrom = 0, tapeOut
  const listen = () => {
    if (app.tell(3) !== 2) shownAt = performance.now()
    const on = reel?.music && (app.tell(17) || app.tell(3) === 2) && app.tell(3) !== 1, time = app.tell(14)
    if (tape && (!on || Math.abs(tapeFrom + sounds.currentTime - tapeAt - time) > 0.25)) { tape.stop(); tape = undefined }
    if (on && !tape && time < reel.music.duration - 0.1) {
      sounds ??= new AudioContext(); sounds.resume(); tape = sounds.createBufferSource(); tape.buffer = reel.music; tape.connect(sounds.destination); if (tapeOut) tape.connect(tapeOut)
      tapeAt = sounds.currentTime; tapeFrom = time; tape.start(0, time)
    }
  }

  let stopFilm, away = false
  const wishes = {
    2() { const input = document.createElement('input'); input.type = 'file'; input.accept = '.strata,text/plain'; input.onchange = async () => { if (input.files[0] && !write(await input.files[0].text())) app.told(1) }; input.click() },
    3() { const text = read(); give(text, file(text) + '.strata', 'text/plain'); app.told(0) },
    async 4() { const text = read(); give(await single(text, title(text)), file(text) + '.html', 'text/html'); app.told(2) },
    5() { record() },
    6() { document.fullscreenElement ? document.exitFullscreen() : document.documentElement.requestFullscreen?.() },
    7() { sounds ??= new AudioContext(); sounds.resume(); if (!fingers.size && matchMedia('(hover: hover)').matches) view.requestPointerLock?.() },
    8() { app.frame(0); view.toBlob(data => give(data, file(read()) + '.png', 'image/png')) },
    9() { if (locked()) document.exitPointerLock(); way.x = way.y = 0 },
    10() { if (filming) stopFilm(true) },
    11() { app.shoot() },
    /* A game in code runs in a page of its own. It gets the numbers of every thing, and tells when the player comes back. */
    12() {
      const rows = []
      for (let i = 0, at; (at = app.row(i)); i++) rows.push([...new Float64Array(app.memory.buffer, at, 26)])
      away = true; reel.play(rows, () => { away = false; last = performance.now(); view.focus({ preventScroll: true }) })
    }
  }

  /* The film runs once in a window of its own size while the browser records it. */
  function record() {
    const text = read()
    if (!/^key \d+ 5 /m.test(text)) { app.told(5); return }
    const type = ['video/mp4;codecs=avc1.640028', 'video/webm;codecs=vp9', 'video/webm;codecs=vp8', 'video/webm'].find(t => globalThis.MediaRecorder?.isTypeSupported(t))
    if (!type || !view.captureStream) { app.told(4); return }
    filming = true; view.width = 1920; view.height = 1080; app.size(1920, 1080, 1, 1); app.film()
    const stream = view.captureStream(60)
    if (reel?.music) { sounds ??= new AudioContext(); tapeOut = sounds.createMediaStreamDestination(); stream.addTrack(tapeOut.stream.getAudioTracks()[0]) }
    const parts = [], recorder = new MediaRecorder(stream, { mimeType: type, videoBitsPerSecond: 24e6 })
    recorder.ondataavailable = event => parts.push(event.data)
    recorder.onstop = () => { filming = false; tapeOut = undefined; fit(); if (stopFilm.done) { give(new Blob(parts, { type }), file(text) + (type.includes('mp4') ? '.mp4' : '.webm'), type); app.told(3) } }
    stopFilm = done => { stopFilm.done = done; if (!done) app.key(2); recorder.stop() }
    recorder.start(500)
  }

  /* A game is one page with everything inside, so that it opens anywhere, also from a folder. */
  async function single(text, name) {
    const pack = async blob => { const data = new Uint8Array(await blob.arrayBuffer()); let all = ''; for (let i = 0; i < data.length; i += 32768) all += String.fromCharCode(...data.subarray(i, i + 32768)); return btoa(all) }
    const source = async path => (await (await get(path)).text()).replace(/^import .*$/gm, '').replace(/^export default /m, 'const shaders = ').replace(/^export (async )?function/gm, '$1function')
    const files = {}
    files.program = await pack(await (await get('game.wasm')).blob())
    files.font = await pack(await (await get('type/outfit.woff2')).blob())
    for (const i of materials(text)) for (const k of ['c', 'n', 'o']) try { files[i + k] = await pack(await picture(i + k)) } catch { /* The painted one takes its place. */ }
    const safe = value => JSON.stringify(value).replace(/</g, '\\u003c'), html = value => value.replace(/[&<>"]/g, c => `&#${c.charCodeAt(0)};`)
    return `<!doctype html>
<html lang="en">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, maximum-scale=1, viewport-fit=cover">
<title>${html(name)}</title>
<style>html, body { margin: 0; height: 100%; background: #141518; overflow: hidden; touch-action: none; user-select: none; -webkit-user-select: none } canvas { position: fixed; inset: 0; width: 100%; height: 100%; touch-action: none; outline: none } #note { position: fixed; inset: 0; display: grid; place-content: center; border: 0; width: 100%; color: #f3f4f6; background: #141518; font: 600 22px system-ui }</style>
<canvas id="view" tabindex="0" aria-label="${html(name)}"></canvas>
<button id="note">Press to play ${html(name)}</button>
<script type="module">
${await source('shaders.js')}
${await source('strata.js')}
${await source('sharp.js')}
${await source('studio.js')}
const files = ${safe(files)}, scene = ${safe(text)}
const bytes = name => Uint8Array.from(atob(files[name]), c => c.charCodeAt(0)), note = document.getElementById('note')
note.onclick = () => {
  note.disabled = true; note.textContent = 'One moment'
  studio({ browser, shaders, scene, program: async () => bytes('program').buffer, picture: async name => new Blob([bytes(name)], { type: 'image/webp' }), font: async () => document.fonts.add(await new FontFace('Outfit', bytes('font'), { weight: '100 900' }).load()) })
    .catch(error => { note.textContent = error.message })
}
<\/script>
</html>
`
  }

  let version = app.tell(0), last = performance.now(), drawn = 0, lively = false, cursor
  const cursors = ['default', 'pointer', 'text', 'ew-resize', 'grabbing']
  function after() {
    const wish = app.wish()
    if (wishes[wish]) wishes[wish](); else if (wish >= 20) reel?.level?.(wish - 19)
    if (playing() && app.tell(8) && locked()) document.exitPointerLock()
    const now = playing() && locked() ? 'none' : cursors[app.tell(1)]
    if (now !== cursor) view.style.cursor = cursor = now
    if (!scene && app.tell(0) !== version) { version = app.tell(0); keep() }
  }
  function frame(now) {
    requestAnimationFrame(frame)
    if (away) return
    const passed = Math.max(0, now - last) / 1000, busy = app.tell(3) || app.tell(17) || app.tell(16) || fingers.size
    drawn++
    /* Nothing moves in an editor that nobody touches, so it draws rarely then. */
    if (!busy && now - stirred > 2500 && drawn % 8) return
    last = now
    app.frame(Math.min(0.1, passed)); after(); listen()
    /* Only frames that follow each other tell how quick the machine is. */
    const goes = (busy || now - stirred < 2500) && !filming
    if (goes && lively) fine.tick(passed * 1000)
    lively = goes
  }
  note.style.display = 'none'
  view.focus({ preventScroll: true })
  requestAnimationFrame(frame)
  if (query.has('test')) globalThis.studioTest = { app, read, write, single, get share() { return fine.step } }
}

/* The materials that are photographs. */
const photographed = [12, 13, 15, 16, 17, 18, 19, 20, 21, 22, 23]
const materials = text => { const used = new Set([...text.matchAll(/^thing \S+ \S+ \S+ (\S+) (\S+)/gm)].flatMap(m => +m[2] < 0 ? [18] : [+m[2]])); return photographed.filter(i => used.has(i)) }

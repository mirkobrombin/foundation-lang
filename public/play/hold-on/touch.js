/* Plays a game with the fingers. The game fills the screen on its long side: a stick rises under the left thumb, the rest of the
 * screen looks around, and the buttons lie in an arc around the right thumb. A page gives the buttons and hears what happens.
 *
 * A page can take all of it, change how it looks or bring controls of its own:
 *   touch   the stick and the buttons. Its skin changes the colors and the sizes, and the style sheet of the page wins over the one here
 *   gate    the first screen with the name of the game
 *   wide    only the full screen on the long side, for controls that the page makes itself. size and point then speak of the turned page */

const css = `
.pad, .pad * { box-sizing: border-box; -webkit-tap-highlight-color: transparent; -webkit-touch-callout: none; user-select: none; -webkit-user-select: none; touch-action: none }
html.fingers, html.fingers body { overscroll-behavior: none; touch-action: none; overflow: hidden }
html.turned body { position: fixed; left: 0; top: 0; width: var(--long); height: var(--short); transform-origin: 0 0; transform: translateX(var(--short)) rotate(90deg) }
.pad { --left: env(safe-area-inset-left, 0px); --right: env(safe-area-inset-right, 0px); --low: env(safe-area-inset-bottom, 0px); --accent: #ff7a2f; --round: 50%; --ink: #fff; --glass: linear-gradient(#232a3bb8, #0e121cb8); --edge: #ffffff38;
  --lit: linear-gradient(#fffffff2, #e2e6efe6); --stick: radial-gradient(circle, #0e121c22 52%, #0e121c66 100%); --nub: radial-gradient(circle at 50% 35%, #fffffff2, #d5dae6d9);
   position: fixed; inset: 0; pointer-events: none; opacity: 1; transition: opacity .25s; font: 600 16px system-ui, sans-serif }
html.turned .pad { --left: env(safe-area-inset-top, 0px); --right: env(safe-area-inset-bottom, 0px); --low: env(safe-area-inset-left, 0px) }
.pad.quiet { opacity: 0 }
.pad.quiet * { pointer-events: none !important }
.pad .ring { position: absolute; width: 124px; height: 124px; margin: -62px; border-radius: 50%; opacity: .5; transition: opacity .2s;
  background: var(--stick); box-shadow: inset 0 0 0 1.5px var(--edge) }
.pad .nub { position: absolute; left: 50%; top: 50%; width: 54px; height: 54px; margin: -27px; border-radius: 50%; background: var(--nub); box-shadow: 0 3px 10px #0006 }
.pad .ring.held { opacity: 1 }
.pad .ring.far { box-shadow: inset 0 0 0 2.5px var(--accent) }
.pad button { position: absolute; display: grid; place-items: center; padding: 0; border: 0; border-radius: var(--round); color: var(--ink); pointer-events: auto;
  background: var(--glass); box-shadow: inset 0 0 0 1.5px var(--edge), 0 4px 14px #0005; transition: transform .09s, opacity .2s, background .15s, box-shadow .15s }
.pad button::after { content: ''; position: absolute; inset: -6px; border-radius: inherit }
.pad button svg { width: 56%; height: 56%; display: block; pointer-events: none; filter: drop-shadow(0 1px 1px #0006) }
.pad button.main { background: linear-gradient(color-mix(in srgb, var(--accent) 92%, #fff), color-mix(in srgb, var(--accent) 86%, #000)); box-shadow: inset 0 0 0 1.5px #ffffff59, 0 5px 18px #0006 }
.pad button.on { color: var(--accent); background: var(--lit); box-shadow: 0 0 0 2.5px var(--accent), 0 4px 16px #0006 }
.pad button.dim { opacity: .42 }
.pad button.down { transform: scale(.88); box-shadow: inset 0 0 0 2.5px #ffffffd9, 0 2px 6px #0005 }
.pad [hidden] { display: none !important }
.gate { position: fixed; inset: 0; z-index: 9; display: grid; place-content: center; justify-items: center; gap: 22px; color: #fff; text-align: center; background: radial-gradient(circle at 50% 42%, #0000 0, #05070cd9 90%); font: 600 16px system-ui, sans-serif; touch-action: none }
.gate b { font-size: clamp(44px, 15vmin, 92px); line-height: 1; font-weight: 800; letter-spacing: -.02em; text-shadow: 0 4px 24px #0009 }
.gate i { width: 84px; height: 84px; border-radius: 50%; display: grid; place-items: center; background: var(--accent, #ff7a2f); box-shadow: 0 8px 30px #0008 }
.gate i svg { width: 38px; margin-left: 6px }
@media (prefers-reduced-motion: no-preference) { .gate i { animation: gate 1.6s ease-in-out infinite } @keyframes gate { 50% { transform: scale(1.07) } } }
`

/* The sheet comes first in the page, so every rule of the page is stronger. */
let sheet = null
function dress() {
  if (sheet) return
  sheet = document.createElement('style')
  sheet.textContent = css
  document.head.prepend(sheet)
}

/* Draws an icon out of squares: every row is a word, and every letter but a dot is one square. A small o is a fainter one. */
export function squares(...rows) {
  const n = Math.max(rows.length, ...rows.map(row => row.length)), x0 = (n - rows[0].length) / 2, y0 = (n - rows.length) / 2
  const cell = (c, x, y) => c === '.' ? '' : `<rect x="${x + x0 + .05}" y="${y + y0 + .05}" width=".9" height=".9" rx=".16"${c === 'o' ? ' opacity=".5"' : ''}/>`
  return `<svg viewBox="0 0 ${n} ${n}" fill="currentColor" aria-hidden="true">${rows.map((row, y) => [...row].map((c, x) => cell(c, x, y)).join('')).join('')}</svg>`
}

/* Draws an icon out of lines, on a sheet of 24 by 24. */
export const lines = d => `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="${d}"/></svg>`

export const icons = {
  strike: lines('M20 4 9.500 14.500M20 4l-1 4.500L10.500 17 7 13.500 15.500 5zM5.500 12 12 18.500M8 16l-4 4'),
  use: lines('M8 12V6.500a1.500 1.500 0 0 1 3 0V11M11 10.500V4.500a1.500 1.500 0 0 1 3 0v6M14 11V6a1.500 1.500 0 0 1 3 0v8.500c0 3.500-2 6-5.500 6-3 0-4.300-1.500-5.500-3.700L4.200 13.600a1.500 1.500 0 0 1 2.500-1.600L8 13.500'),
  fire: lines('M12 3v4M12 17v4M3 12h4M17 12h4M12 5.500a6.500 6.500 0 1 0 0 13 6.500 6.500 0 0 0 0-13zM12 12h.01'),
  reload: lines('M19.500 12a7.500 7.500 0 1 1-2.300-5.400M19.500 3.500v4h-4'),
  swap: lines('M4 8.500h14M14.500 5 18 8.500 14.500 12M20 15.500H6M9.500 12 6 15.500 9.500 19'),
  light: lines('M9 3h6l-.500 5 1.500 3v8.500a1.500 1.500 0 0 1-1.500 1.500h-5A1.500 1.500 0 0 1 8 19.500V11l1.500-3zM9.500 8h5M12 13.500v2'),
  jump: lines('M6 12l6-6 6 6M6 19l6-6 6 6'),
  talk: lines('M5 5h14a1.500 1.500 0 0 1 1.500 1.500v8A1.500 1.500 0 0 1 19 16h-7l-4.500 4V16H5a1.500 1.500 0 0 1-1.500-1.500v-8A1.500 1.500 0 0 1 5 5zM8 10.500h.01M12 10.500h.01M16 10.500h.01'),
}

export const coarse = () => matchMedia('(pointer: coarse)').matches

const root = document.documentElement
const filled = () => document.fullscreenElement || document.webkitFullscreenElement

/* Fills the screen and turns it to its long side. Only a touch that ends may ask for this. A telephone that cannot do it, like one
 * that is locked upright, gets the page turned instead. */
export async function fill() {
  try { if (!filled()) await (root.requestFullscreen ?? root.webkitRequestFullscreen).call(root, { navigationUI: 'hide' }) } catch { /* The browser keeps its bars. */ }
  try { await screen.orientation.lock('landscape') } catch { /* The page turns by itself. */ }
}

/* The size of the picture, always wider than high where fingers play. */
export function size() {
  const w = innerWidth, h = innerHeight
  return root.classList.contains('turned') ? [h, w] : [w, h]
}

function settle() {
  const w = innerWidth, h = innerHeight
  root.style.setProperty('--long', `${h}px`)
  root.style.setProperty('--short', `${w}px`)
  root.classList.toggle('turned', root.classList.contains('fingers') && h > w)
}

/* Where a finger is in the picture. */
export const point = event => root.classList.contains('turned') ? [event.clientY, innerWidth - event.clientX] : [event.clientX, event.clientY]

/* Shows the name of the game and waits for the first touch, which also lets the page fill the screen and play sounds. */
export function gate(name, accent = '#ff7a2f') {
  dress()
  const wall = document.createElement('div')
  wall.className = 'gate'
  wall.style.setProperty('--accent', accent)
  wall.setAttribute('role', 'button')
  wall.setAttribute('aria-label', `Play ${name}`)
  wall.innerHTML = '<b></b><i><svg viewBox="0 0 24 24" fill="#fff" aria-hidden="true"><path d="M6 3.500v17a1 1 0 0 0 1.500.9l14-8.500a1 1 0 0 0 0-1.800l-14-8.500A1 1 0 0 0 6 3.500z"/></svg></i>'
  wall.firstChild.textContent = name
  document.body.append(wall)
  return new Promise(go => wall.addEventListener('click', async () => { await fill(); wall.remove(); go() }, { once: true }))
}

/* Keeps the picture on the long side of the screen and brings the full screen back with the next touch. resized hears every change. */
export function wide(resized) {
  dress()
  root.classList.add('fingers')
  const tag = document.querySelector('meta[name=viewport]')
  if (tag) tag.content = 'width=device-width, initial-scale=1, maximum-scale=1, user-scalable=no, viewport-fit=cover'
  addEventListener('contextmenu', event => event.preventDefault())
  addEventListener('click', () => { if (!filled() && !document.querySelector('.gate')) fill() })
  const again = () => { settle(); resized?.() }
  for (const name of ['resize', 'orientationchange', 'fullscreenchange', 'webkitfullscreenchange']) addEventListener(name, again)
  settle()
}

/* Gives a page its controls.
 *   actions  the buttons around the thumb, the main one first and up to four others: { key, name, icon }. at, two distances from the right and
 *            the lower edge, and wide, both in pixels, put a button somewhere else
 *   shapes   the buttons above them, in one row: { key, name, icon }
 *   press    hears the key of a button and release hears when the finger leaves it, look hears how far the finger went, tap hears a finger that touched the picture and may keep it
 *   runs     lets the stick tell a walk from a run
 *   skin     what it looks like, each part in the words of CSS: accent, round for the corners, ink for the icons, glass for the buttons, lit for a button that is on,
 *            edge for the thin line around, stick and nub
 * It returns stick, two numbers from -1 to 1 and a third that is 1 for a run, and set, which hides, dims or lights a button, and quiet, which takes all away for a scene. */
export function touch(view, { actions = [], shapes = [], press, release, look, tap, skin = {}, runs = false, resized }) {
  wide(resized)
  const pad = document.createElement('div'), stick = [0, 0, 0], fingers = new Map(), made = new Map()
  pad.className = 'pad'
  for (const part in skin) pad.style.setProperty(`--${part}`, skin[part])
  pad.innerHTML = '<div class="ring"><div class="nub"></div></div>'
  document.body.append(pad)
  const ring = pad.firstChild, nub = ring.firstChild, reach = 46

  const button = (item, spot, span, main) => {
    const place = item.at ?? spot, wide = item.wide ?? span
    const b = document.createElement('button')
    b.innerHTML = item.icon
    b.setAttribute('aria-label', item.name)
    b.className = main ? 'main' : ''
    b.style.cssText = `width:${wide}px;height:${wide}px;right:calc(${place[0]}px + var(--right));bottom:calc(${place[1]}px + var(--low))`
    /* A finger on a button may go on and look around. */
    b.addEventListener('pointerdown', event => {
      event.preventDefault()
      b.setPointerCapture(event.pointerId)
      b.classList.add('down')
      fingers.set(event.pointerId, { at: point(event), button: b, key: item.key })
      navigator.vibrate?.(8)
      press?.(item.key)
    })
    pad.append(b)
    made.set(item.key, b)
    return b
  }
  /* The main button in the corner, up to four others around it, and the shapes at the edge above. */
  const [main, ...others] = actions, corner = 26, big = 86, less = others.length > 3 ? 56 : 62
  if (main) button(main, [corner, corner - 4], big, true)
  others.forEach((item, i) => {
    const turn = Math.PI * (others.length > 3 ? [1.06, .86, .66, .46] : [1, .73, .5])[i], middle = corner + big / 2, far = others.length > 3 ? 126 : 92
    button(item, [middle - Math.cos(turn) * far - less / 2, middle - 4 + Math.sin(turn) * far - less / 2 - (i || others.length > 3 ? 0 : 8)], less, false)
  })
  shapes.forEach((item, i) => button(item, [corner - 6 + (shapes.length - 1 - i) * 58, 0], 48, false))
  for (const item of shapes) { const b = made.get(item.key); b.style.bottom = 'auto'; b.style.top = 'calc(16px + env(safe-area-inset-top, 0px))' }

  const rest = () => { ring.style.left = 'calc(96px + var(--left))'; ring.style.top = 'calc(100% - 92px - var(--low))'; nub.style.transform = ''; ring.classList.remove('held', 'far'); stick[0] = stick[1] = stick[2] = 0 }
  rest()

  view.addEventListener('pointerdown', event => {
    if (event.pointerType === 'mouse') return
    event.preventDefault()
    const at = point(event), [wide] = size()
    if (tap?.(...at)) return
    view.setPointerCapture(event.pointerId)
    const walks = at[0] < wide * .45 && ![...fingers.values()].some(f => f.walks)
    fingers.set(event.pointerId, { at, walks })
    if (walks) { ring.style.left = `${at[0]}px`; ring.style.top = `${at[1]}px`; ring.classList.add('held') }
  })
  addEventListener('pointermove', event => {
    const finger = fingers.get(event.pointerId)
    if (!finger) return
    const at = point(event), x = at[0] - finger.at[0], y = at[1] - finger.at[1]
    if (!finger.walks) { look?.(x, y); finger.at = at; return }
    const long = Math.hypot(x, y), share = Math.min(1, long / reach), push = share < .14 ? 0 : (share - .14) / .86
    stick[0] = long ? x / long * push : 0
    stick[1] = long ? -y / long * push : 0
    nub.style.transform = long ? `translate(${x / long * share * reach}px, ${y / long * share * reach}px)` : ''
    stick[2] = runs && long > reach * 1.4 ? 1 : 0
    ring.classList.toggle('far', runs ? stick[2] === 1 : share === 1)
    /* The stick follows a thumb that went too far. */
    if (long > reach * 1.7) {
      finger.at = [at[0] - x / long * reach * 1.7, at[1] - y / long * reach * 1.7]
      ring.style.left = `${finger.at[0]}px`
      ring.style.top = `${finger.at[1]}px`
    }
  })
  const leave = event => {
    const finger = fingers.get(event.pointerId)
    fingers.delete(event.pointerId)
    if (finger?.button) { finger.button.classList.remove('down'); release?.(finger.key) }
    if (finger?.walks) rest()
  }
  addEventListener('pointerup', leave)
  addEventListener('pointercancel', leave)

  return {
    stick,
    set(key, { hidden = false, dim = false, on = false }) {
      const b = made.get(key)
      if (!b) return
      if (b.hidden !== hidden) b.hidden = hidden
      b.classList.toggle('dim', dim)
      b.classList.toggle('on', on)
    },
    icon(key, icon, name) { const b = made.get(key); if (b.dataset.name !== name) { b.dataset.name = name; b.innerHTML = icon; b.setAttribute('aria-label', name) } },
    /* Forgets the fingers, for a pause in the middle of a touch. */
    free() { for (const f of fingers.values()) f.button?.classList.remove('down'); fingers.clear(); rest() },
    quiet(yes) { pad.classList.toggle('quiet', yes) },
  }
}

import { Globe } from './globe.js'
import { Program, heights, table, text } from './files.js'
import { Ocean, changed, nothing } from './ocean.js'
import { Stored } from './stored.js'
import { listed, results } from './tables.js'

const $ = id => document.getElementById(id)
const night = matchMedia('(prefers-color-scheme: dark)')
const clock = minutes => `${Math.floor(minutes / 60)}:${String(Math.floor(minutes % 60)).padStart(2, '0')}`

const gl = $('globe').getContext('webgl2', { antialias: false, alpha: false, depth: false })
const program = await Program.load(gl)
const words = {}
// The two events. `?event=2010` in the address opens the second one.
const events = {
  2011: { folder: 'data/', title: 'Tsunami of 11 March 2011', place: 'Japan', quake: '0:30', near: 1020, view: { north: 20, east: 180 }, first: '21418' },
  2010: { folder: 'data/2010/', title: 'Tsunami of 27 February 2010', place: 'Chile', quake: '1:00', near: 660, view: { north: -12, east: -118 }, first: '32412' },
}
const year = new URLSearchParams(location.search).get('event') === '2010' ? '2010' : '2011', event = events[year]
document.title = $('title').textContent = event.title
$('event').value = year; $('event').onchange = () => { location.search = $('event').value === '2011' ? '' : '?event=2010' }
for (const part of document.querySelectorAll('[data-event]')) part.hidden = part.dataset.event !== year
for (const link of document.querySelectorAll('.data')) link.href = event.folder + link.getAttribute('href').split('/').pop()
$('quake').textContent = event.quake
for (const name of document.querySelectorAll('.place')) name.textContent = event.place
await Promise.all(['fault', 'stations', 'levels', 'records', 'fingerprints.json', 'run.json'].map(async name => { words[name] = await text(`${event.folder}${name.includes('.') ? name : name + '.csv'}`) }))
words.speeds = await text('data/speeds.csv')
const places = table(words.stations), record = table(words.records), known = table(words.levels), prints = JSON.parse(words['fingerprints.json']), facts = JSON.parse(words['run.json'])
const buoys = Array.from({ length: places.rows }, (_, i) => {
  const name = String(places.columns[0][i]), seen = record.columns[record.names.indexOf(name)] ?? record.columns[0].map(() => NaN), minutes = record.columns[0], zero = minutes.indexOf(0)
  return { name, latitude: places.columns[1][i], longitude: places.columns[2][i], record: seen.slice(zero, zero + 1561), computed: known.columns[known.names.indexOf(name)], live: null }
})

// ------------------------------------------------------------------ map
// `stored` is the calculation that comes with the page and `live` the one of this browser. The globe shows one of them, `ocean`.
const stored = new Stored(event.folder, facts)
let live = null, ocean = stored, minute = facts.still, playing = false, what = 'level', chosen = buoys.findIndex(buoy => buoy.name === event.first), shown = ''
const kinds = ['level', 'highest', 'arrival']
const globe = gl ? new Globe(program, $('globe'), event.view) : null
if (!globe) $('stage').innerHTML = '<p>The globe needs WebGL2.</p>'

// Puts the picture of this minute, or the map of the whole calculation, on the globe.
function show() {
  $('now').textContent = clock(minute); $('time').value = minute
  mark()
  if (!globe) return
  const key = `${what} ${what === 'level' ? minute.toFixed(2) : ''} ${night.matches} ${ocean.started} ${ocean.minute} ${ocean.frames.length > 0}`
  if (key === shown) return
  shown = key
  globe.look(kinds.indexOf(what), night.matches)
  if (what === 'level') {
    if (ocean.has(minute)) globe.numbers(ocean.picture(minute), ocean.shown.size, ocean.shown.columns, ocean.shown.rows)
    else if (ocean === stored) film(); else globe.nothing()
  } else if (ocean[what]) {
    const part = what === 'highest' ? value => Math.sqrt(value / 2) : value => value / 1560
    globe.numbers(ocean[what].map(value => value === value ? part(value) : nothing), ocean.region.size, ocean.region.columns, ocean.region.rows)
  } else globe.nothing()
}

// The pictures of the stored calculation come when the time changes for the first time.
async function film() {
  if (stored.frames.length) return true
  $('source').textContent = 'Loading the levels of all hours.'
  try { await stored.film() } catch (error) { $('source').textContent = `The levels of all hours cannot be loaded. ${error.message}`; return false }
  source(); shown = ''; show()
  return true
}

// How a calculation was made, in words.
const cells = (minutes, close, floods) => `cells of ${minutes} arc-minutes${close ? `, ${close} near ${event.place}` : ''}${floods ? ', flooding' : ''}`
const ofStored = cells(facts.cells, facts.close, facts.floods)
const ofLive = () => `${cells(live.grid.minutes, live.grid.nested ? live.grid.minutes / 5 : 0, live.grid.floods)}${live.fault === words.fault ? '' : ', changed rupture'}`

function source() {
  $('source').textContent = ocean === stored ? `Stored calculation: ${ofStored}.` : `This browser: ${ofLive()}.`
  $('made').innerHTML = `Computed: ${ofStored}, delay of the solid Earth and of the sea water; commit <a href="https://github.com/mirkobrombin/strata/commit/${facts.commit}">${facts.commit.slice(0, 7)}</a>.` +
    (live ? ` This browser: ${ofLive()}${live.complete ? ', delay with the phase speeds of <code>modes.py</code>' : ''}.` : '')
}

function pins() {
  for (const [i, buoy] of buoys.entries()) {
    const { x, y, front } = globe.at(buoy.latitude, buoy.longitude)
    buoy.pin.hidden = !front; buoy.pin.style.transform = `translate(${x}px, ${y}px)`
    buoy.pin.setAttribute('aria-pressed', i === chosen)
  }
}
for (const [i, buoy] of buoys.entries()) {
  buoy.pin = Object.assign(document.createElement('button'), { type: 'button', tabIndex: -1, innerHTML: `<span>${buoy.name}</span>`, onclick: () => choose(i) })
  buoy.pin.setAttribute('aria-label', `Buoy ${buoy.name}`)
  $('buoys').append(buoy.pin)
  $('buoy').append(new Option(buoy.name, i))
}
if (globe) {
  globe.moved = pins
  $('globe').addEventListener('webglcontextlost', () => location.reload())
  $('globe').addEventListener('pointermove', event => {
    const box = $('globe').getBoundingClientRect(), place = globe.place(event.clientX - box.left, event.clientY - box.top)
    $('under').textContent = place ? `${Math.abs(place.latitude).toFixed(1)}\u00b0 ${place.latitude < 0 ? 'S' : 'N'}, ${(place.longitude > 180 ? 360 - place.longitude : place.longitude).toFixed(1)}\u00b0 ${place.longitude > 180 ? 'W' : 'E'}${numberAt(place)}` : ''
  })
  $('globe').addEventListener('pointerleave', () => { $('under').textContent = '' })
  $('in').onclick = () => globe.closer(1.4); $('out').onclick = () => globe.closer(1 / 1.4); $('home').onclick = () => globe.reset()
}

function numberAt(place) {
  if (what === 'level' ? !ocean.has(minute) : !ocean[what]) return ''
  const field = what === 'level' ? ocean.picture(minute) : ocean[what], cells = what === 'level' ? ocean.shown : ocean.region
  const column = Math.floor((place.longitude - cells.west) / cells.size), row = Math.floor((place.latitude - cells.south) / cells.size)
  const value = field && column >= 0 && column < cells.columns && row >= 0 && row < cells.rows ? field[row * cells.columns + column] : NaN
  if (!(value > -1e30)) return ''
  return what === 'arrival' ? `: ${clock(value)}` : `: ${((what === 'level' ? Math.sign(value) * value * value : value) * 100).toFixed(1).replace('-', '\u2212')} cm`
}

// ------------------------------------------------------------------ one buoy
let scale = null
function choose(which) { chosen = +which; $('buoy').value = chosen; chart(); if (globe) pins() }

function chart() {
  const buoy = buoys[chosen], wide = Math.max(300, $('chart').clientWidth), high = Math.round(Math.max(230, Math.min(330, wide * 0.55)))
  const start = Number.isFinite(buoy.measured?.arrival) ? buoy.measured.arrival : 0, whole = $('span')?.checked
  const from = whole ? 0 : Math.max(0, Math.floor(start / 60 * 2) / 2 - 0.5), to = whole ? 26 : Math.min(26, from + 6)
  const count = Math.min(buoy.record.length, buoy.computed.length)
  const second = buoy.live && Float64Array.from({ length: count }, (_, i) => i <= buoy.live.until && i < buoy.live.levels.length ? buoy.live.levels[i] : NaN)
  $('drawing').innerHTML = program.words('draw', `Buoy ${buoy.name}`, `computed, ${facts.cells} arc-minutes`, live ? `this browser, ${live.grid.minutes} arc-minutes` : '', buoy.record.slice(0, count), buoy.computed.slice(0, count), second || null, count, from, to, wide, high, night.matches ? 1 : 0)
  scale = { from, to, wide, left: 68, right: wide - 20 }
  $('where').textContent = `${Math.abs(buoy.latitude).toFixed(2)}\u00b0 ${buoy.latitude < 0 ? 'S' : 'N'}, ${Math.abs(buoy.longitude).toFixed(2)}\u00b0 ${buoy.longitude < 0 ? 'W' : 'E'}`
  $('early').hidden = from > 0
  numbers(); mark()
}

function numbers() {
  const buoy = buoys[chosen], first = buoy.measured ??= program.measure(buoy.computed, buoy.record)
  const mine = buoy.live && live?.complete ? program.measure(buoy.live.levels, buoy.record) : null
  if (!first) { $('numbers').innerHTML = '<tr><td>No record in the minutes of the first wave.</td></tr>'; return }
  const row = (name, ...cells) => `<tr><th scope="row">${name}</th>${cells.map(cell => `<td>${cell}</td>`).join('')}</tr>`, cm = metres => (metres * 100).toFixed(1)
  const error = (name, ...cells) => row(name, ...cells).replace('scope="row"', 'scope="row" colspan="2"')
  $('numbers').innerHTML = `<tr><th></th><th scope="col">Measured</th><th scope="col">Computed</th>${mine ? '<th scope="col">This browser</th>' : ''}</tr>` +
    row('Arrival, h:min', clock(first.arrivalRecord), clock(first.arrival), ...(mine ? [clock(mine.arrival)] : [])) +
    row('First crest, cm', cm(first.heightRecord), cm(first.height), ...(mine ? [cm(mine.height)] : [])) +
    error('Error of the first wave', first.error.toFixed(2), ...(mine ? [mine.error.toFixed(2)] : [])) +
    error('Error after the best shift in time', first.shape.toFixed(2), ...(mine ? [mine.shape.toFixed(2)] : []))
}

function mark() {
  if (!scale) return
  const svg = $('drawing').firstElementChild
  if (!svg) return
  const ratio = svg.clientWidth / scale.wide, at = minute / 60, line = $('line')
  line.hidden = at < scale.from || at > scale.to
  line.style.left = `${(scale.left + (scale.right - scale.left) * (at - scale.from) / (scale.to - scale.from)) * ratio}px`
  line.style.top = '56px'; line.style.height = `${svg.clientHeight - 100}px`
  const buoy = buoys[chosen], i = Math.round(minute), say = value => value === value && value !== undefined ? `${(value * 100).toFixed(1).replace('-', '\u2212')} cm` : 'no level'
  $('reading').textContent = `${clock(minute)}: measured ${say(buoy.record[i])}, computed ${say(buoy.computed[i])}`
}
const pointed = event => {
  const box = $('drawing').getBoundingClientRect(), share = ((event.clientX - box.left) / box.width * scale.wide - scale.left) / (scale.right - scale.left)
  if (share >= 0 && share <= 1) { minute = Math.round((scale.from + share * (scale.to - scale.from)) * 60); show() }
}
$('chart').addEventListener('pointerdown', event => { pointed(event); $('chart').onpointermove = pointed })
addEventListener('pointerup', () => { $('chart').onpointermove = null })

// ------------------------------------------------------------------ calculation
const grids = [
  { name: '20 arc-minutes', minutes: 20, nested: false, floods: false },
  { name: '10 arc-minutes', minutes: 10, nested: false, floods: false },
  { name: `10 arc-minutes, 2 near ${event.place}, flooding`, minutes: 10, nested: true, floods: true },
]
grids.forEach((grid, i) => $('grid').append(new Option(grid.name, i)))
const maps = {}
const whole = () => maps.pacific ??= heights('pacific5.i16', 2280)
const near = () => maps.japan ??= heights(year === '2011' ? 'near.i16' : '2010/near.i16', event.near)
const bytes = numbers => new Uint8Array(numbers.buffer)

async function calculate() {
  const grid = grids[$('grid').value], length = +$('hours').value * 60, fault = changed(words.fault, +$('north').value, +$('east').value, +$('slip').value)
  live?.stop()
  $('run').disabled = true; $('stop').disabled = false; $('made-files').hidden = true
  for (const buoy of buoys) buoy.live = null
  $('state').textContent = 'Loading the heights.'; $('progress').hidden = false
  try {
    const heights = bytes(await whole()), close = grid.nested ? bytes(await near()) : new Uint8Array(0)
    $('state').textContent = 'Displacement of the ground.'
    let drawn = 0
    const mine = live = new Ocean({ program: program.module, heights, near: close, fault, minutes: grid.minutes, floods: grid.floods, nested: grid.nested, length, places: buoys.map(buoy => [buoy.latitude, buoy.longitude]) }, state => {
      if (state !== live) return
      $('progress').value = state.minute / length
      $('state').textContent = `${clock(state.minute)} of ${clock(length)}`
      for (const [i, buoy] of buoys.entries()) buoy.live = { levels: state.levels[i], until: state.minute }
      const now = performance.now()
      if (ocean === live && !playing) { minute = state.minute; if (state.minute % state.every === 0) show() }
      if (now - drawn > 700) { drawn = now; chart() }
    })
    mine.grid = grid; mine.fault = fault
    ocean = live; $('both').hidden = false; $('which').value = 'browser'; source()
    globe?.rupture(fault)
    await mine.finished
    if (mine !== live) return
    finish(mine)
  } catch (error) { $('state').textContent = `The calculation stopped. ${error.message}` }
  $('run').disabled = false; $('stop').disabled = true
}

function finish(mine) {
  const count = mine.minute + 1, all = new Float64Array(count * (buoys.length + 1))
  for (let i = 0; i < count; i++) all[i] = i
  mine.levels.forEach((levels, i) => all.set(levels.subarray(0, count), count * (i + 1)))
  mine.print = program.words('print', all, all.length)
  const expected = mine.complete && mine.fault === words.fault ? prints[`${mine.work.minutes}${mine.work.nested ? ' near' : ''}${mine.work.floods ? ' flood' : ''} ${mine.work.length / 60}`] : null
  $('state').textContent = `${clock(mine.minute)} computed in ${mine.seconds.toFixed(0)} s with ${mine.parts} workers. Levels at the buoys: sha256:${mine.print}. ` +
    (expected ? expected === mine.print ? 'Same as the native program.' : `Different from the native program, which has sha256:${expected}.` : '')
  document.body.dataset.print = mine.print; document.body.dataset.same = expected === mine.print; document.body.dataset.seconds = mine.seconds
  $('made-files').hidden = false
  // The delay with the phase speeds of tools/modes.py.
  if (mine.complete) buoys.forEach((buoy, i) => { buoy.live.levels = program.correct(mine.levels[i].slice(), buoy.latitude, buoy.longitude, mine.fault, words.speeds, mine.work.minutes, mine.step) })
  source(); chart(); show()
}

$('settings').onsubmit = event => { event.preventDefault(); playing = false; $('play').textContent = 'Play'; calculate() }
$('stop').onclick = () => { live.workers.forEach(worker => worker.postMessage({ stop: true })) }

function save(name, content, type) {
  const link = Object.assign(document.createElement('a'), { href: URL.createObjectURL(new Blob([content], { type })), download: name })
  link.click(); setTimeout(() => URL.revokeObjectURL(link.href), 10000)
}
$('svg').onclick = () => save(`buoy-${buoys[chosen].name}.svg`, $('drawing').innerHTML, 'image/svg+xml')
$('csv').onclick = () => {
  const buoy = buoys[chosen], cell = value => value === value && value !== undefined ? value : ''
  const lines = Array.from(buoy.record, (level, i) => [i, cell(level), cell(buoy.computed[i]), buoy.live && i <= buoy.live.until ? cell(buoy.live.levels[i]) : ''].join(','))
  save(`buoy-${buoy.name}.csv`, `minute,measured_m,computed_m,computed_in_browser_m\n${lines.join('\n')}\n`, 'text/csv')
}
$('record').onclick = () => {
  const count = live.minute + 1, all = new Float64Array(count * buoys.length)
  live.levels.forEach((levels, i) => all.set(levels.subarray(0, count), count * i))
  const { heights, near, fault, minutes, floods, nested } = live.work
  save('tsunami-record.txt', program.words('record', heights, heights.length, near, near.length, fault, words.stations, minutes, floods, nested, all, count), 'text/plain')
}
$('netcdf').onclick = () => {
  const at = program.call('netcdf', live.work.minutes, live.highest, live.arrival, new Float64Array(1)), size = program.back[2][0]
  save('tsunami.nc', program.c.memory.buffer.slice(at, at + size), 'application/x-netcdf'); program.c.free(at)
}

// ------------------------------------------------------------------ time
let last = 0
function tick(now) {
  if (!playing) return
  const end = ocean.minute
  // One hour of the ocean in one second and a half.
  minute += Math.min(100, now - last) * 0.04; last = now
  if (minute >= end) { minute = end; if (ocean.complete || !$('run').disabled) { playing = false; $('play').textContent = 'Play' } }
  show(); requestAnimationFrame(tick)
}
$('play').onclick = async () => {
  if (!playing && ocean === stored && what === 'level' && !await film()) return
  playing = !playing; $('play').textContent = playing ? 'Pause' : 'Play'
  if (playing) { if (minute >= ocean.minute - 1) minute = 0; last = performance.now(); requestAnimationFrame(tick) }
}
$('time').oninput = () => { playing = false; $('play').textContent = 'Play'; minute = +$('time').value; show() }
$('what').onchange = () => { what = $('what').value; show() }
$('which').onchange = () => { ocean = $('which').value === 'stored' ? stored : live; minute = Math.min(minute, ocean.minute); source(); show() }
$('buoy').onchange = () => choose($('buoy').value)
$('span').onchange = chart
night.addEventListener('change', () => { show(); chart() })
new ResizeObserver(() => { if (Math.abs((scale?.wide ?? 0) - $('chart').clientWidth) > 2) chart() }).observe($('chart'))

// The heights around the whole Earth. ETOPO 2022 in cells of 15 arc-minutes gives the shades, and the coast has its own picture.
async function ground() { globe.heights(await heights('earth15.i16', 1440), 0, -90, 0.25, 1440, 720) }
source(); choose(chosen); mark()
if (globe) { globe.rupture(words.fault); ground(); await stored.still() }
show()

// ------------------------------------------------------------------ tables
for (const buoy of buoys) buoy.measured ??= program.measure(buoy.computed, buoy.record)
$('medians').textContent = results($('results'), buoys, which => { choose(which); $('buoy').scrollIntoView({ block: 'center' }) })
const [stages, study, island, both] = await Promise.all(['stages', 'study', 'island', 'events'].map(name => text(`data/${name}.csv`)))
listed($('stages'), stages, [['Model', row => { const [size, ...parts] = row.calculation.split('-'); return [`${size} arc-minutes`, ...parts.map(part => ({ none: '', flood: 'flooding', near: `${size / 5} near the rupture`, corrected: 'delay', modes: 'delay with the phase speeds of modes.py' })[part])].filter(Boolean).join(', ') }], ['Arrival, min', 'arrival_min'], ['First crest, ratio', 'crest'], ['Error, first wave', 'error_first_wave'], ['Error, three hours', 'error_3h'], ['Error, shifted', 'error_after_delay']])
listed($('blind'), both, [['Event', 'event'], ['Buoys', 'buoys'], ['Arrival, min', 'arrival_min'], ['First crest, ratio', 'crest'], ['Error, first wave', 'error_first_wave'], ['Error, three hours', 'error_3h'], ['Error, shifted', 'error_after_delay']])
listed($('study'), study, [['Buoy', 'buoy'], ['This model', 'error'], ['GeoClaw', 'geoclaw'], ['This model, shifted', 'error_shifted'], ['GeoClaw, shifted', 'geoclaw_shifted']])
listed($('island'), island, [['Program', 'program'], ['Wave 0.045 of the depth', 'a'], ['0.091', 'b'], ['0.181', 'c']])
document.body.dataset.ready = 1

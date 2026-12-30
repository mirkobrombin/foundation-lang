// The globe of strata.web on a canvas of this page: dragging, the wheel, two fingers and the keys. A picture is drawn only after something has changed.
const legend = 58

export class Globe {
  constructor(program, canvas, { north, east }) {
    Object.assign(this, { program, canvas, c: program.c, north, east, zoom: 1, home: { north, east }, out: program.c.room(32) })
    this.steer()
    new ResizeObserver(() => this.draw()).observe(canvas)
  }

  // what: 0 levels, 1 highest levels, 2 arrivals.
  look(what, dark) { this.c.look(what, dark ? 1 : 0); this.draw() }

  heights(data, west, south, size, columns, rows) { this.program.call('heights', data, west, south, size, columns, rows); this.draw() }

  numbers(data, size, columns, rows) { this.program.call('numbers', data, size, columns, rows); this.draw() }

  nothing() { this.c.nothing(); this.draw() }

  rupture(fault) { this.program.call('rupture', fault); this.draw() }

  radius() { return Math.min(this.canvas.clientWidth, this.canvas.clientHeight - legend) * 0.49 * this.zoom }

  at(latitude, longitude) {
    this.c.pin(latitude, longitude, this.out)
    const [x, y, deep] = new Float64Array(this.c.memory.buffer, this.out, 3)
    return { x, y, front: deep > 0.04 && y < this.canvas.clientHeight - legend }
  }

  place(x, y) {
    if (y > this.canvas.clientHeight - legend || !this.c.under(x, y, this.out)) return null
    const [latitude, longitude] = new Float64Array(this.c.memory.buffer, this.out, 2)
    return { latitude, longitude: (longitude + 360) % 360 }
  }

  draw() {
    this.waiting ||= requestAnimationFrame(() => {
      this.waiting = 0
      const sharp = Math.min(devicePixelRatio || 1, 3), wide = Math.round(this.canvas.clientWidth * sharp), high = Math.round(this.canvas.clientHeight * sharp)
      if (!wide || !high) return
      if (this.canvas.width !== wide || this.canvas.height !== high) { this.canvas.width = wide; this.canvas.height = high }
      this.c.frame(wide, high, sharp, this.north, this.east, this.radius())
      this.moved?.()
    })
  }

  turn(east, north) {
    this.east = (this.east + east + 540) % 360 - 180
    this.north = Math.max(-89, Math.min(89, this.north + north))
    this.draw()
  }

  closer(by) { this.zoom = Math.max(0.8, Math.min(16, this.zoom * by)); this.draw() }

  reset() { Object.assign(this, this.home, { zoom: 1 }); this.draw() }

  steer() {
    const canvas = this.canvas, fingers = new Map()
    let gap = 0
    canvas.addEventListener('pointerdown', event => { canvas.setPointerCapture(event.pointerId); fingers.set(event.pointerId, [event.clientX, event.clientY]); gap = 0 })
    canvas.addEventListener('pointermove', event => {
      const last = fingers.get(event.pointerId)
      if (!last) return
      const dx = (event.clientX - last[0]) / fingers.size, dy = (event.clientY - last[1]) / fingers.size, degree = 57.3 / this.radius()
      fingers.set(event.pointerId, [event.clientX, event.clientY])
      if (fingers.size === 2) {
        const [a, b] = [...fingers.values()], now = Math.hypot(a[0] - b[0], a[1] - b[1])
        if (gap) this.closer(now / gap)
        gap = now
      }
      this.turn(-dx * degree / Math.max(0.3, Math.cos(this.north * Math.PI / 180)), dy * degree)
    })
    for (const name of ['pointerup', 'pointercancel']) canvas.addEventListener(name, event => { fingers.delete(event.pointerId); gap = 0 })
    canvas.addEventListener('wheel', event => {
      // A page that scrolls keeps the wheel until the globe has been clicked.
      if (document.activeElement !== canvas && !event.ctrlKey) return
      event.preventDefault(); this.closer(Math.exp(-event.deltaY * 0.0015))
    }, { passive: false })
    canvas.addEventListener('keydown', event => {
      const by = 6 / this.zoom
      const act = { ArrowLeft: () => this.turn(-by, 0), ArrowRight: () => this.turn(by, 0), ArrowUp: () => this.turn(0, by), ArrowDown: () => this.turn(0, -by), '+': () => this.closer(1.2), '-': () => this.closer(1 / 1.2), 0: () => this.reset() }[event.key]
      if (act) { event.preventDefault(); act() }
    })
  }
}

/* The browser's side of strata.web: it lends the graphics card. What is drawn, and in which order, is decided in Foundation. */
const SCREEN = `#version 300 es
out vec2 spot;
void main() { vec2 p = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0; spot = p; gl_Position = vec4(p * 2.0 - 1.0, 0, 1); }`

const LAST = `#version 300 es
precision highp float;
precision highp sampler2D;
uniform sampler2D picture;
uniform ivec2 at;
out vec4 result;
void main() { ivec2 p = ivec2(gl_FragCoord.xy); result = vec4(texelFetch(picture, ivec2(p.x - at.x, textureSize(picture, 0).y - 1 - p.y + at.y), 0).rgb, 1); }`

/* Takes the coarser versions of a shape: where each begins in the order, how long it is, and how much of it is enough for a shadow. */
const thin = (made, slim, full) => {
  made.slim = slim; made.used = full; made.levels = [[0, full, slim[14]]]
  for (let i = 0; i < slim[1]; i++) made.levels.push([slim[6 + i] * 4, slim[10 + i], slim[15 + i]])
}

/* Returns the functions that the program imports. `memory` gives the memory of the program once it runs. `photos` has the three pictures
   of every material that is not painted: color, slope with roughness in blue, and how open it is. `fonts` are the names that strata.web
   writes with, as in CSS: FONT stands for the weight and the size. */
export function browser(gl, shaders, memory, photos = [], fonts = ['400 FONT sans-serif'], coast) {
  for (const name of ['EXT_color_buffer_float', 'EXT_color_buffer_half_float', 'OES_texture_float_linear']) gl.getExtension(name)
  const sharp = gl.getExtension('EXT_texture_filter_anisotropic')
  const programs = [null], images = [null], targets = [null], meshes = [null], given = new Map(), names = new Map(), empty = gl.createVertexArray(), batch = gl.createBuffer()
  const blocks = [gl.createBuffer(), gl.createBuffer()]
  let current, paper
  const bytes = () => new Uint8Array(memory().buffer), floats = (at, count) => new Float32Array(memory().buffer, at, count)
  const text = at => { const all = bytes(); let end = at; while (all[end]) end++; return new TextDecoder().decode(all.subarray(at, end)) }
  const name = at => { let found = names.get(at); if (found === undefined) names.set(at, found = text(at)); return found }
  const place = at => { const n = name(at); if (!(n in current.places)) current.places[n] = gl.getUniformLocation(current.program, n) || gl.getUniformLocation(current.program, n + '[0]'); return current.places[n] }
  const source = (n, end) => {
    if (n === 'screen' && end === '.vert') return SCREEN
    const [base, ...defines] = n.split('+'), found = shaders[base + end] || shaders[base]
    if (!found) throw new Error('No shader is called ' + base)
    return found.replace('#define WEB\n', '#define WEB\n' + defines.map(d => `#define ${d}\n`).join(''))
  }
  gl.bindBuffer(gl.UNIFORM_BUFFER, blocks[0]); gl.bufferData(gl.UNIFORM_BUFFER, 576, gl.DYNAMIC_DRAW)
  gl.bindBuffer(gl.UNIFORM_BUFFER, blocks[1]); gl.bufferData(gl.UNIFORM_BUFFER, 16 + 95 * 48, gl.DYNAMIC_DRAW)
  gl.bindBufferBase(gl.UNIFORM_BUFFER, 0, blocks[0]); gl.bindBufferBase(gl.UNIFORM_BUFFER, 1, blocks[1])
  gl.bindBuffer(gl.ARRAY_BUFFER, batch); gl.bufferData(gl.ARRAY_BUFFER, 200 * 48, gl.STREAM_DRAW)
  /* A shape without more bones for its points gives nothing for them. */
  gl.vertexAttrib4f(13, 0, 0, 0, 0)
  gl.frontFace(gl.CW); gl.clearDepth(0); gl.clearColor(0, 0, 0, 0)

  const link = (what, vertex, fragment) => {
    const program = gl.createProgram()
    for (const [kind, code] of [[gl.VERTEX_SHADER, vertex], [gl.FRAGMENT_SHADER, fragment]]) {
      const shader = gl.createShader(kind); gl.shaderSource(shader, code); gl.compileShader(shader); gl.attachShader(program, shader)
      if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) throw new Error(what + ': ' + gl.getShaderInfoLog(shader))
    }
    gl.linkProgram(program)
    if (!gl.getProgramParameter(program, gl.LINK_STATUS)) throw new Error(`${what} do not link: ${gl.getProgramInfoLog(program) || (gl.isContextLost() ? 'the graphics card was lost' : 'the driver gives no reason')}`)
    return program
  }
  const final = link('screen and last', SCREEN, LAST), corner = gl.getUniformLocation(final, 'at')
  let kept, keptIs = []

  /* Draws a finished picture on the page. The first row of the picture is the top one, so it turns around here. Some phones turn a blit wrongly, a draw never. */
  const present = (texture, x, y, w, h, much) => {
    gl.bindFramebuffer(gl.FRAMEBUFFER, null); gl.viewport(x, gl.drawingBufferHeight - y - h, w, h); gl.disable(gl.DEPTH_TEST); gl.disable(gl.CULL_FACE)
    if (much < 1) { gl.enable(gl.BLEND); gl.blendColor(0, 0, 0, much); gl.blendFunc(gl.CONSTANT_ALPHA, gl.ONE_MINUS_CONSTANT_ALPHA) } else gl.disable(gl.BLEND)
    gl.useProgram(final); gl.uniform2i(corner, x, gl.drawingBufferHeight - y - h); gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, texture); gl.bindVertexArray(empty); gl.drawArrays(gl.TRIANGLES, 0, 3)
    gl.disable(gl.BLEND)
  }

  /* The picture coast.png as a map for Globe in strata.web. It goes around the Earth without an edge. */
  const shore = picture => {
    const texture = gl.createTexture(), flat = new OffscreenCanvas(picture.width, picture.height).getContext('2d', { willReadFrequently: true }), one = new Uint8Array(picture.width * picture.height)
    flat.drawImage(picture, 0, 0)
    const from = flat.getImageData(0, 0, picture.width, picture.height).data; for (let i = 0; i < one.length; i++) one[i] = from[i * 4]
    gl.activeTexture(gl.TEXTURE15); gl.bindTexture(gl.TEXTURE_2D, texture); gl.texStorage2D(gl.TEXTURE_2D, Math.floor(Math.log2(picture.width)) + 1, gl.R8, picture.width, picture.height)
    gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1); gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, picture.width, picture.height, gl.RED, gl.UNSIGNED_BYTE, one); gl.pixelStorei(gl.UNPACK_ALIGNMENT, 4)
    gl.generateMipmap(gl.TEXTURE_2D); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR)
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.REPEAT); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE)
    return images.push({ texture, kind: gl.TEXTURE_2D }) - 1
  }

  /* The letters that were written so far lie next to each other in one picture. */
  const open = () => {
    const side = 2048, pen = new OffscreenCanvas(256, 256).getContext('2d', { willReadFrequently: true }), texture = gl.createTexture(), array = gl.createVertexArray(), rows = gl.createBuffer()
    pen.textBaseline = 'alphabetic'; pen.fillStyle = pen.strokeStyle = '#fff'
    gl.activeTexture(gl.TEXTURE15); gl.bindTexture(gl.TEXTURE_2D, texture); gl.texStorage2D(gl.TEXTURE_2D, 1, gl.R8, side, side)
    for (const what of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, what, gl.NEAREST)
    gl.bindVertexArray(array); gl.bindBuffer(gl.ARRAY_BUFFER, rows)
    for (let i = 0; i < 6; i++) { gl.enableVertexAttribArray(i); gl.vertexAttribPointer(i, 4, gl.FLOAT, false, 96, i * 16); gl.vertexAttribDivisor(i, 1) }
    gl.bindVertexArray(null)
    return paper = { side, pen, array, rows, image: images.push({ texture, kind: gl.TEXTURE_2D }) - 1, x: 1, y: 1, high: 0 }
  }
  /* Finds room for what the pen drew and copies it there. Returns nothing when the picture is full. */
  const lay = (w, h) => {
    const p = paper; if (p.x + w + 1 > p.side) { p.x = 1; p.y += p.high + 1; p.high = 0 }
    if (p.y + h + 1 > p.side) return
    const from = p.pen.getImageData(0, 0, w, h).data, to = new Uint8Array(w * h); for (let i = 0; i < to.length; i++) to[i] = from[i * 4 + 3]
    gl.activeTexture(gl.TEXTURE15); gl.bindTexture(gl.TEXTURE_2D, images[p.image].texture); gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1); gl.texSubImage2D(gl.TEXTURE_2D, 0, p.x, p.y, w, h, gl.RED, gl.UNSIGNED_BYTE, to); gl.pixelStorei(gl.UNPACK_ALIGNMENT, 4)
    const at = [p.x, p.y]; p.x += w + 1; p.high = Math.max(p.high, h); return at
  }

  /* Before each draw, every image that the program reads takes the place it had when the program was linked. */
  const ready = () => { for (const s of current.samplers) { const image = images[given.get(s.name)]; gl.activeTexture(gl.TEXTURE0 + s.unit); gl.bindTexture(s.kind, image && image.kind === s.kind ? image.texture : null) } }
  const FORMATS = [
    ['RGBA16F', 'LINEAR', 0], ['RGBA8', 'NEAREST', 0], ['DEPTH_COMPONENT32F', 'NEAREST', 0], ['DEPTH_COMPONENT32F', 'LINEAR', 0], ['DEPTH_COMPONENT32F', 'LINEAR', 0],
    ['R11F_G11F_B10F', 'NEAREST', 0], ['RGBA8', 'LINEAR', 1], ['RGBA8', 'LINEAR', 1], ['RGBA16F', 'LINEAR', 0]]

  /* A shape from its points and its order. With `slim` the order goes on with coarser versions, see Slim in strata.web. */
  /* Numbers of shapes that were dropped. A new shape takes one of them. */
  const vacant = []
  const shape = (points, order, slim) => {
    const used = order.length, array = gl.createVertexArray(), buffers = [gl.createBuffer(), gl.createBuffer()]
    gl.bindVertexArray(array); gl.bindBuffer(gl.ARRAY_BUFFER, buffers[0]); gl.bufferData(gl.ARRAY_BUFFER, points, gl.STATIC_DRAW)
    gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 24, 0); gl.vertexAttribPointer(1, 4, gl.BYTE, true, 24, 12); gl.vertexAttribPointer(2, 4, gl.UNSIGNED_BYTE, true, 24, 16); gl.vertexAttribPointer(3, 4, gl.UNSIGNED_BYTE, false, 24, 20)
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, buffers[1]); gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, order, gl.STATIC_DRAW)
    gl.bindBuffer(gl.ARRAY_BUFFER, batch)
    for (let i = 0; i < 7; i++) { gl.enableVertexAttribArray(i); if (i > 3) { gl.vertexAttribPointer(i, 4, gl.FLOAT, false, 48, (i - 4) * 16); gl.vertexAttribDivisor(i, 1) } }
    gl.bindVertexArray(null)
    const made = { array, buffers, used, levels: [[0, used, used]] }
    if (slim) thin(made, slim, slim.full)
    if (vacant.length) { const at = vacant.pop(); meshes[at] = made; return at }
    return meshes.push(made) - 1
  }

  return {
    js_source(at, body) { shaders[text(at)] = shaders.bind + text(body) },
    js_program(vertex, fragment) {
      const v = text(vertex), f = text(fragment), program = link(v + ' and ' + f, source(v, '.vert'), source(f, '.frag'))
      gl.useProgram(program)
      const samplers = [], kinds = { [gl.SAMPLER_2D]: gl.TEXTURE_2D, [gl.SAMPLER_2D_SHADOW]: gl.TEXTURE_2D, [gl.SAMPLER_2D_ARRAY]: gl.TEXTURE_2D_ARRAY, [gl.SAMPLER_3D]: gl.TEXTURE_3D, [gl.SAMPLER_2D_ARRAY_SHADOW]: gl.TEXTURE_2D_ARRAY }
      for (let i = 0; i < gl.getProgramParameter(program, gl.ACTIVE_UNIFORMS); i++) {
        const one = gl.getActiveUniform(program, i)
        if (kinds[one.type]) { gl.uniform1i(gl.getUniformLocation(program, one.name), samplers.length); samplers.push({ name: one.name, unit: samplers.length, kind: kinds[one.type] }) }
      }
      for (const [i, n] of ['Frame', 'Lamps'].entries()) { const at = gl.getUniformBlockIndex(program, n); if (at !== gl.INVALID_INDEX) gl.uniformBlockBinding(program, at, i) }
      return programs.push({ program, samplers, places: {} }) - 1
    },
    js_use(which) { current = programs[which]; gl.useProgram(current.program) },
    js_block(which, at, count) { gl.bindBuffer(gl.UNIFORM_BUFFER, blocks[which]); gl.bufferSubData(gl.UNIFORM_BUFFER, 0, floats(at, count)) },
    js_list(n, at, count) { const l = place(n); if (l) gl.uniform4fv(l, floats(at, count * 4)) },
    js_matrix(n, at) { const l = place(n); if (l) gl.uniformMatrix4fv(l, false, floats(at, 16)) },
    js_modes(x, y, z, w) { if (current.modes === undefined) current.modes = gl.getUniformLocation(current.program, 'modes'); if (current.modes) gl.uniform4i(current.modes, x, y, z, w) },
    js_give(n, image) { given.set(name(n), image) },
    js_image(old, kind, w, h, layers) {
      if (old) gl.deleteTexture(images[old].texture)
      const [format, filter, repeats] = FORMATS[kind], shape = kind === 4 || kind === 6 ? gl.TEXTURE_2D_ARRAY : gl.TEXTURE_2D, texture = gl.createTexture()
      gl.activeTexture(gl.TEXTURE15); gl.bindTexture(shape, texture)
      const levels = repeats ? Math.floor(Math.log2(Math.max(w, h))) + 1 : 1
      if (shape === gl.TEXTURE_2D) gl.texStorage2D(shape, levels, gl[format], w, h); else gl.texStorage3D(shape, levels, gl[format], w, h, layers)
      gl.texParameteri(shape, gl.TEXTURE_MIN_FILTER, repeats ? gl.LINEAR_MIPMAP_LINEAR : gl[filter]); gl.texParameteri(shape, gl.TEXTURE_MAG_FILTER, gl[filter])
      gl.texParameteri(shape, gl.TEXTURE_WRAP_S, repeats || kind === 8 ? gl.REPEAT : gl.CLAMP_TO_EDGE); gl.texParameteri(shape, gl.TEXTURE_WRAP_T, repeats ? gl.REPEAT : gl.CLAMP_TO_EDGE)
      if (repeats && sharp) gl.texParameteri(shape, sharp.TEXTURE_MAX_ANISOTROPY_EXT, 8)
      if (kind === 3 || kind === 4) { gl.texParameteri(shape, gl.TEXTURE_COMPARE_MODE, gl.COMPARE_REF_TO_TEXTURE); gl.texParameteri(shape, gl.TEXTURE_COMPARE_FUNC, gl.GEQUAL) }
      const image = { texture, kind: shape }
      if (old) { images[old] = image; return old }
      return images.push(image) - 1
    },
    /* The grid of Around: two boxes on top of each other. */
    js_volume(old, at, wide, tall, deep) {
      if (old) gl.deleteTexture(images[old].texture)
      const texture = gl.createTexture()
      gl.activeTexture(gl.TEXTURE15); gl.bindTexture(gl.TEXTURE_3D, texture); gl.texStorage3D(gl.TEXTURE_3D, 1, gl.RGBA16F, wide, tall * 2, deep)
      gl.pixelStorei(gl.UNPACK_ALIGNMENT, 4); gl.texSubImage3D(gl.TEXTURE_3D, 0, 0, 0, 0, wide, tall * 2, deep, gl.RGBA, gl.FLOAT, floats(at, wide * tall * deep * 8))
      for (const side of [gl.TEXTURE_WRAP_S, gl.TEXTURE_WRAP_T, gl.TEXTURE_WRAP_R]) gl.texParameteri(gl.TEXTURE_3D, side, gl.CLAMP_TO_EDGE)
      gl.texParameteri(gl.TEXTURE_3D, gl.TEXTURE_MIN_FILTER, gl.LINEAR); gl.texParameteri(gl.TEXTURE_3D, gl.TEXTURE_MAG_FILTER, gl.LINEAR)
      const image = { texture, kind: gl.TEXTURE_3D }
      if (old) { images[old] = image; return old }
      return images.push(image) - 1
    },
    js_target(old, a, b, c, d, depth, layer) {
      if (old) gl.deleteFramebuffer(targets[old].frame)
      const frame = gl.createFramebuffer(), colors = [a, b, c, d].filter(Boolean)
      gl.bindFramebuffer(gl.FRAMEBUFFER, frame)
      const attach = (where, which) => { const image = images[which]; if (image.kind === gl.TEXTURE_2D) gl.framebufferTexture2D(gl.FRAMEBUFFER, where, gl.TEXTURE_2D, image.texture, 0); else gl.framebufferTextureLayer(gl.FRAMEBUFFER, where, image.texture, 0, layer) }
      colors.forEach((which, i) => attach(gl.COLOR_ATTACHMENT0 + i, which))
      if (depth) attach(gl.DEPTH_ATTACHMENT, depth)
      gl.drawBuffers(colors.length ? colors.map((_, i) => gl.COLOR_ATTACHMENT0 + i) : [gl.NONE])
      if (gl.checkFramebufferStatus(gl.FRAMEBUFFER) !== gl.FRAMEBUFFER_COMPLETE) throw new Error('This graphics card cannot draw into the images of the scene')
      const made = { frame, first: a }
      if (old) { targets[old] = made; return old }
      return targets.push(made) - 1
    },
    js_bind(target, w, h, clear) { gl.bindFramebuffer(gl.FRAMEBUFFER, targets[target].frame); gl.viewport(0, 0, w, h); if (clear) { gl.depthMask(true); gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT) } },
    js_state(depth, write, blend, cull) {
      for (const [on, what] of [[depth, gl.DEPTH_TEST], [blend, gl.BLEND], [cull, gl.CULL_FACE]]) on ? gl.enable(what) : gl.disable(what)
      gl.depthFunc(gl.GEQUAL); gl.depthMask(!!write)
      /* The third way of blending leaves the fourth value of the target as it was. */
      if (blend === 3) gl.blendFuncSeparate(gl.ONE, gl.ONE_MINUS_SRC_ALPHA, gl.ZERO, gl.ONE); else if (blend) gl.blendFunc(gl.ONE, blend === 1 ? gl.ONE_MINUS_SRC_ALPHA : gl.ONE)
    },
    js_photo(old, material, part) {
      const picture = photos[material]?.[part]
      if (old) { gl.deleteTexture(images[old].texture); images[old] = null }
      if (!picture) return 0
      const texture = gl.createTexture()
      gl.activeTexture(gl.TEXTURE15); gl.bindTexture(gl.TEXTURE_2D, texture)
      gl.pixelStorei(gl.UNPACK_COLORSPACE_CONVERSION_WEBGL, gl.NONE)
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, gl.RGBA, gl.UNSIGNED_BYTE, picture)
      gl.generateMipmap(gl.TEXTURE_2D)
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR)
      const image = { texture, kind: gl.TEXTURE_2D }
      if (old) { images[old] = image; return old }
      return images.push(image) - 1
    },
    js_mips(which) { const image = images[which]; gl.activeTexture(gl.TEXTURE15); gl.bindTexture(image.kind, image.texture); gl.generateMipmap(image.kind) },
    shape,
    js_mesh(points, count, order, used) { return shape(bytes().subarray(points, points + count * 24), new Uint32Array(memory().buffer, order, used)) },
    /* Two more bones for every point of a shape: their numbers, then how much the point follows each. */
    js_bones(which, at, count) {
      const m = meshes[which], more = gl.createBuffer(); m.buffers.push(more)
      gl.bindVertexArray(m.array); gl.bindBuffer(gl.ARRAY_BUFFER, more); gl.bufferData(gl.ARRAY_BUFFER, bytes().subarray(at, at + count * 4), gl.STATIC_DRAW)
      gl.enableVertexAttribArray(13); gl.vertexAttribPointer(13, 4, gl.UNSIGNED_BYTE, false, 4, 0); gl.vertexAttribDivisor(13, 0); gl.bindVertexArray(null)
    },
    /* The order of a shape may go on with coarser versions of it. A level with 8 added is for shadows. */
    js_levels(which, at, full) {
      thin(meshes[which], floats(at, 19).slice(), full)
    },
    js_slim(which, to) { const slim = meshes[which]?.slim; if (slim) floats(to, 19).set(slim) },
    js_drop(which) { const m = meshes[which]; if (!m) return; vacant.push(which); gl.deleteVertexArray(m.array); if (m.free) { gl.deleteVertexArray(m.free); gl.deleteBuffer(m.rows) } for (const b of m.buffers) gl.deleteBuffer(b); meshes[which] = null },
    js_copies(at, count) { gl.bindBuffer(gl.ARRAY_BUFFER, batch); gl.bufferData(gl.ARRAY_BUFFER, 200 * 48, gl.STREAM_DRAW); gl.bufferSubData(gl.ARRAY_BUFFER, 0, floats(at, count)) },
    js_draw(which, copies, level) { const m = meshes[which]; if (!m) return; const [first, all, fronts] = m.levels[level & 7], used = level & 8 ? fronts : all; ready(); gl.bindVertexArray(m.array); gl.drawElementsInstanced(gl.TRIANGLES, used, gl.UNSIGNED_INT, first, copies) },
    /* Draws copies that have a place of their own, with nine rows of four numbers for each. */
    js_solids(which, at, copies, level) {
      const m = meshes[which]; if (!m) return
      if (!m.free) {
        m.free = gl.createVertexArray(); m.rows = gl.createBuffer(); gl.bindVertexArray(m.free); gl.bindBuffer(gl.ARRAY_BUFFER, m.buffers[0])
        gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 24, 0); gl.vertexAttribPointer(1, 4, gl.BYTE, true, 24, 12); gl.vertexAttribPointer(2, 4, gl.UNSIGNED_BYTE, true, 24, 16); gl.vertexAttribPointer(3, 4, gl.UNSIGNED_BYTE, false, 24, 20)
        gl.bindBuffer(gl.ARRAY_BUFFER, m.rows); for (let i = 0; i < 13; i++) { gl.enableVertexAttribArray(i); if (i > 3) { gl.vertexAttribPointer(i, 4, gl.FLOAT, false, 144, (i - 4) * 16); gl.vertexAttribDivisor(i, 1) } }
        gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, m.buffers[1])
      }
      ready(); gl.bindVertexArray(m.free); gl.bindBuffer(gl.ARRAY_BUFFER, m.rows); gl.bufferData(gl.ARRAY_BUFFER, floats(at, copies * 36), gl.STREAM_DRAW); const [first, all, fronts] = m.levels[level & 7], used = level & 8 ? fronts : all; gl.drawElementsInstanced(gl.TRIANGLES, used, gl.UNSIGNED_INT, first, copies)
    },
    /* Draws a letter for strata.web and tells where it lies: its place in the picture, its size, how far it stands from the pen and how
       far the pen moves on. Returns 0 when there is no more room. */
    js_letter(font, size, code, out) {
      if (!paper) open()
      const pen = paper.pen, letter = String.fromCodePoint(code); pen.font = fonts[font].replace('FONT', size + 'px')
      const m = pen.measureText(letter), left = Math.ceil(m.actualBoundingBoxLeft) + 1, up = Math.ceil(m.actualBoundingBoxAscent) + 1, w = Math.min(256, left + Math.ceil(m.actualBoundingBoxRight) + 1), h = Math.min(256, up + Math.ceil(m.actualBoundingBoxDescent) + 1)
      let at = [0, 0]; if (letter.trim()) { pen.clearRect(0, 0, 256, 256); pen.fillText(letter, left, up); at = lay(w, h); if (!at) return 0 }
      floats(out, 7).set([...at, letter.trim() ? w : 0, h, -left, -up, m.width]); return 1
    },
    /* Draws a sign from the text of an SVG path on a square of 24. A path that starts with an exclamation mark is filled. */
    js_sign(path, size, out) {
      if (!paper) open()
      const pen = paper.pen, t = name(path), solid = t[0] === '!', p = new Path2D(solid ? t.slice(1) : t)
      pen.clearRect(0, 0, 256, 256); pen.save(); pen.scale(size / 24, size / 24); pen.lineWidth = 1.8; pen.lineCap = pen.lineJoin = 'round'; solid ? pen.fill(p, 'evenodd') : pen.stroke(p); pen.restore()
      const at = lay(size, size); if (!at) return 0; floats(out, 7).set([...at, size, size, 0, 0, size]); return 1
    },
    js_wipe() { if (paper) { paper.x = paper.y = 1; paper.high = 0 } },
    /* Takes a net of numbers for Globe: 0 values as floats, 1 heights as 16-bit whole numbers. The first row is the southernmost. */
    js_net(which, at, w, h) {
      const n = which ? 'heightMap' : 'fieldMap', whole = which === 1, old = images[given.get(n)]; let texture = old && old.w === w && old.h === h && old.texture
      gl.activeTexture(gl.TEXTURE15)
      if (!texture) {
        texture = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, texture); gl.texStorage2D(gl.TEXTURE_2D, 1, whole ? gl.R16F : gl.R32F, w, h)
        for (const what of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, what, whole ? gl.LINEAR : gl.NEAREST)
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.REPEAT); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE)
        if (old) { gl.deleteTexture(old.texture); Object.assign(old, { texture, w, h }) } else given.set(n, images.push({ texture, kind: gl.TEXTURE_2D, w, h }) - 1)
      } else gl.bindTexture(gl.TEXTURE_2D, texture)
      gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, w, h, gl.RED, gl.FLOAT, whole ? Float32Array.from(new Int16Array(memory().buffer, at, w * h)) : floats(at, w * h))
    },
    /* Draws quads over the finished picture, in the order of the list. */
    js_paper(at, count, w, h) {
      if (!paper) open()
      if (coast) { given.set('coastMap', shore(coast)); coast = undefined }
      given.set('paperMap', paper.image); ready(); gl.bindFramebuffer(gl.FRAMEBUFFER, null); gl.viewport(0, 0, w, h); gl.disable(gl.DEPTH_TEST); gl.disable(gl.CULL_FACE); gl.enable(gl.BLEND); gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA)
      gl.bindVertexArray(paper.array); gl.bindBuffer(gl.ARRAY_BUFFER, paper.rows); gl.bufferData(gl.ARRAY_BUFFER, floats(at, count * 24), gl.STREAM_DRAW); gl.drawArraysInstanced(gl.TRIANGLE_STRIP, 0, 4, count)
    },
    js_triangle() { ready(); gl.bindVertexArray(empty); gl.drawArrays(gl.TRIANGLES, 0, 3) },
    js_show(target, x, y, w, h) { present(images[targets[target].first].texture, x, y, w, h, 1) },
    /* Keeps a copy of a finished picture, and lays it over the next ones, so that one place can melt into another. */
    js_keep(target, w, h) {
      gl.bindFramebuffer(gl.FRAMEBUFFER, targets[target].frame); gl.activeTexture(gl.TEXTURE15); gl.bindTexture(gl.TEXTURE_2D, kept ||= gl.createTexture())
      for (const [k, v] of [[gl.TEXTURE_MIN_FILTER, gl.NEAREST], [gl.TEXTURE_MAG_FILTER, gl.NEAREST], [gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE], [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE]]) gl.texParameteri(gl.TEXTURE_2D, k, v)
      gl.copyTexImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, 0, 0, w, h, 0); keptIs = [w, h]
    },
    js_melt(x, y, w, h, much) { if (kept && keptIs[0] === w && keptIs[1] === h) present(kept, x, y, w, h, much) }
  }
}

/* Loads somebody with bones. `url` is the file of the shape without its ending, and beside it are its three pictures, which end in c, n
   and o. `take` asks the program for memory. Returns the shape and where the program finds its bones, see Skeleton in strata.web. */
export async function person(env, photos, memory, take, url, material) {
  const picture = async kind => createImageBitmap(await (await fetch(`${url}${kind}.webp`)).blob(), { premultiplyAlpha: 'none', colorSpaceConversion: 'none' })
  const [data, ...maps] = await Promise.all([file(url + '.bin'), picture('c'), picture('n'), picture('o')])
  photos[material] = maps
  const [count, used] = new Uint32Array(data, 0, 2), at = place(memory, take, data), points = at + 8, more = points + count * 24, order = more + count * 4
  const mesh = env.js_mesh(points, count, order, used)
  env.js_bones(mesh, more, count)
  return { mesh, bones: place(memory, take, data.slice(8 + count * 28 + used * 4)) }
}

/* Loads a model that stands still, as tools/model writes it: `url` is its name without any ending. Its materials take the numbers from
   `material` on. Pictures wider than `most` get smaller, for phones. Returns its shapes, each with its name, its mesh, its material and where its pictures begin and how far they go. */
export async function model(env, photos, url, material, most = 4096) {
  const [list, data] = await Promise.all([file(url + '.json').then(b => JSON.parse(new TextDecoder().decode(b))), file(url + '.bin')])
  const plain = { premultiplyAlpha: 'none', colorSpaceConversion: 'none' }
  const picture = async name => {
    const whole = await createImageBitmap(await (await fetch(`${url}${name}.webp`)).blob(), plain), share = most / Math.max(whole.width, whole.height)
    if (share >= 1) return whole
    const small = await createImageBitmap(whole, { ...plain, resizeWidth: whole.width * share, resizeHeight: whole.height * share, resizeQuality: 'high' })
    whole.close()
    return small
  }
  await Promise.all(Array.from({ length: list.materials }, async (_, i) => { photos[material + i] = await Promise.all(['c', 'n', 'o'].map(kind => picture(i + kind))) }))
  return list.shapes.map(s => ({ ...s, material: material + s.material, mesh: env.shape(new Uint8Array(data, s.at, s.points * 24), new Uint32Array(data, s.at + s.points * 24, s.order), full(s)) }))
}

/* The number of a name, as KeyOf in strata.web finds it. */
export const keyOf = name => { let sum = 7; for (const byte of new TextEncoder().encode(name)) sum = (sum * 31 + byte) % 16777213; return sum }
const full = s => { const slim = new Float32Array(s.slim); return Object.assign(slim, { full: s.full }) }

/* Loads a file into the memory of the program and returns where it is. */
export async function load(memory, take, url) { return place(memory, take, await file(url)) }

const file = async url => { const r = await fetch(url); if (!r.ok) throw new Error(`${url}: ${r.status}`); return r.arrayBuffer() }
const place = (memory, take, data) => { const at = take(data.byteLength); new Uint8Array(memory().buffer).set(new Uint8Array(data), at); return at }
